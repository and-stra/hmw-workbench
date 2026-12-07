#include "assets/model_asset.h"

#include "assets/asset_stream.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <unordered_map>

#include <DirectXMath.h>

namespace wb::assets {
namespace {

std::string ToLower(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(),
	               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return text;
}

std::optional<std::filesystem::path> FindRelativeFile(const std::vector<std::filesystem::path>& roots,
                                                      const std::filesystem::path& relative) {
	for (const auto& root : roots) {
		const std::filesystem::path candidate = root / relative;
		std::error_code ec;
		if (std::filesystem::is_regular_file(candidate, ec) && !ec) {
			return candidate;
		}
	}
	return std::nullopt;
}

int ScoreTexture(const std::string& image, std::uint8_t semantic, std::uint32_t typeHash) {
	const std::string lower = ToLower(image);
	int score = 0;
	const auto has = [&lower](const char* needle) { return lower.find(needle) != std::string::npos; };
	const auto ends = [&lower](const char* suffix) {
		const std::size_t length = std::strlen(suffix);
		return lower.size() >= length && lower.compare(lower.size() - length, length, suffix) == 0;
	};
	const bool camoOverlay = has("camo") || has("transparent") || has("placeholder");

	if (semantic == 2) {
		// The exact slots of the H1/H2 camo-ready materials decide: "c" is the base colour the
		// game shows with no camo selected, dc1 is the camo design (camo_transparent_col, a red
		// placeholder), "m" is the camo mask. Name scoring alone picked the placeholder for the
		// guns whose part is called "..._details_camo" ("detail" scored -15): the AA-12/F2000
		// red barrel and magazine. (REPLY-Q20-7b part 2.)
		if (typeHash == kTextureTypeColorC) {
			score += 30;
		} else if (typeHash == kTextureTypeColor1) {
			score -= 25;
		} else if (typeHash == kTextureTypeColorM) {
			score -= 40;
		}
		if (ends("_c") || ends("_col") || ends("_color")) {
			score += 10;
		} else if (has("col")) {
			score += 6;
		}
		if (camoOverlay || has("mask") || has("spc") || has("nml") || has("occ") || has("env")) {
			score -= 15;
		}
	} else if (semantic == 5) {
		if (typeHash == kTextureTypeNormal1) {
			score += 30;
		} else if (typeHash == kTextureTypeNormalA1) {
			score -= 25; // camo normal
		}
		if (ends("_n") || ends("_nml") || ends("_normal")) {
			score += 10;
		} else if (has("nml") || has("normal")) {
			score += 6;
		}
		if (camoOverlay || has("spc") || has("occ")) {
			score -= 15;
		}
	} else if (semantic == 8) {
		if (typeHash == kTextureTypeSpecular1) {
			score += 30;
		} else if (typeHash == kTextureTypeSpecularCamo) {
			score -= 25; // camo specular
		}
		if (ends("_s") || ends("_spc") || ends("_spec")) {
			score += 10;
		} else if (has("spc") || has("spec")) {
			score += 6;
		}
		if (camoOverlay || has("occ") || has("env")) {
			score -= 15;
		}
	}
	return score;
}

int LoadImageCached(ModelAsset& model, std::map<std::string, int>& cache,
                    const std::filesystem::path& path) {
	const std::string key = ToLower(path.string());
	const auto cached = cache.find(key);
	if (cached != cache.end()) {
		return cached->second;
	}
	int index = -1;
	try {
		ImageData image = LoadImageFile(path);
		if (!image.available) {
			model.warnings.push_back("texture " + image.name + ": " + image.note);
		}
		index = static_cast<int>(model.images.size());
		model.images.push_back(std::move(image));
	} catch (const std::exception& e) {
		model.warnings.push_back(std::string("texture ") + path.filename().string() + ": " + e.what());
	}
	cache[key] = index;
	return index;
}

// Guards the composite-part recursion (a corrupt .xmb could name itself as its part).
struct CompositeDepthGuard {
	int& depth;
	explicit CompositeDepthGuard(int& value) : depth(value) { ++depth; }
	~CompositeDepthGuard() { --depth; }
};
thread_local int g_compositeDepth = 0;

} // namespace

std::optional<std::filesystem::path> FindModelFile(const std::vector<std::filesystem::path>& roots,
                                                   const std::string& name) {
	return FindRelativeFile(roots, std::filesystem::path("xmodel") / (name + ".xmb"));
}

std::optional<std::filesystem::path> FindXSurfaceFile(const std::vector<std::filesystem::path>& roots,
                                                      const std::string& name) {
	return FindRelativeFile(roots, std::filesystem::path("xsurface") / (name + ".xsb"));
}

std::optional<std::filesystem::path> FindMaterialFile(const std::vector<std::filesystem::path>& roots,
                                                      const std::string& name) {
	std::optional<std::filesystem::path> path =
	    FindRelativeFile(roots, std::filesystem::path("materials") / (name + ".json"));
	if (path.has_value()) {
		return path;
	}
	// "ms/" sub-materials share the base material's json in these dumps.
	if (name.rfind("ms/", 0) == 0) {
		return FindRelativeFile(roots,
		                        std::filesystem::path("materials") / ("m/" + name.substr(3) + ".json"));
	}
	return std::nullopt;
}

bool LoadModelAsset(const std::string& name, const std::vector<std::filesystem::path>& roots,
                    ModelAsset& out, std::string& error, bool loadImages) {
	const std::optional<std::filesystem::path> modelPath = FindModelFile(roots, name);
	if (!modelPath.has_value()) {
		error = "model not found in any asset root (xmodel/" + name + ".xmb)";
		return false;
	}
	return LoadModelAssetFromFile(*modelPath, roots, out, error, loadImages);
}

bool LoadModelAssetFromFile(const std::filesystem::path& modelPath,
                            const std::vector<std::filesystem::path>& roots, ModelAsset& out,
                            std::string& error, bool loadImages) {
	out = ModelAsset{};
	out.name = modelPath.stem().string();

	try {
		out.model = LoadXModel(modelPath);
	} catch (const std::exception& e) {
		error = std::string("xmodel: ") + e.what();
		return false;
	}

	const std::string& surfaceName = out.model.lodSurfaces[0];
	if (surfaceName.empty()) {
		// Composite model (e.g. an M79 with its sight, or the USP's slide): the .xmb has no
		// surfaces of its own, only the part models. Load the parts; the first one carries the
		// geometry and the rest are rendered with it (they share the model's origin).
		if (out.model.compositeModels.empty()) {
			error = "xmodel has no LOD0 surface set";
			return false;
		}
		if (g_compositeDepth >= 4) {
			error = "composite model nested too deep";
			return false;
		}
		const CompositeDepthGuard depthGuard(g_compositeDepth);
		const std::string stubName = out.name;
		std::vector<std::string> stubWarnings = out.warnings;
		// Copy the part names: `out` is replaced by the first part inside the loop.
		const std::vector<std::string> partNames = out.model.compositeModels;
		std::vector<ModelAsset> parts;
		bool havePrimary = false;
		for (const std::string& part : partNames) {
			const std::optional<std::filesystem::path> partPath = FindModelFile(roots, part);
			if (!partPath.has_value()) {
				stubWarnings.push_back("composite part " + part + ": xmodel not found");
				continue;
			}
			ModelAsset partAsset;
			std::string partError;
			if (!LoadModelAssetFromFile(*partPath, roots, partAsset, partError, loadImages)) {
				stubWarnings.push_back("composite part " + part + ": " + partError);
				continue;
			}
			if (!havePrimary) {
				out = std::move(partAsset);
				havePrimary = true;
			} else {
				parts.push_back(std::move(partAsset));
			}
		}
		if (!havePrimary) {
			error = "composite model: no part loaded";
			return false;
		}
		out.name = stubName;
		out.warnings.insert(out.warnings.begin(), stubWarnings.begin(), stubWarnings.end());
		out.compositeParts = std::move(parts);
		// Union bounds so the icon/orbit camera frames every part.
		for (const ModelAsset& part : out.compositeParts) {
			const float minX = std::min(out.boundsCenter.x - out.boundsHalf.x,
			                            part.boundsCenter.x - part.boundsHalf.x);
			const float maxX = std::max(out.boundsCenter.x + out.boundsHalf.x,
			                            part.boundsCenter.x + part.boundsHalf.x);
			const float minY = std::min(out.boundsCenter.y - out.boundsHalf.y,
			                            part.boundsCenter.y - part.boundsHalf.y);
			const float maxY = std::max(out.boundsCenter.y + out.boundsHalf.y,
			                            part.boundsCenter.y + part.boundsHalf.y);
			const float minZ = std::min(out.boundsCenter.z - out.boundsHalf.z,
			                            part.boundsCenter.z - part.boundsHalf.z);
			const float maxZ = std::max(out.boundsCenter.z + out.boundsHalf.z,
			                            part.boundsCenter.z + part.boundsHalf.z);
			out.boundsCenter = {(minX + maxX) * 0.5f, (minY + maxY) * 0.5f, (minZ + maxZ) * 0.5f};
			out.boundsHalf = {(maxX - minX) * 0.5f, (maxY - minY) * 0.5f, (maxZ - minZ) * 0.5f};
		}
		return true;
	}
	const std::optional<std::filesystem::path> surfacePath = FindXSurfaceFile(roots, surfaceName);
	if (!surfacePath.has_value()) {
		error = "surface set " + surfaceName + ".xsb not found in any asset root";
		return false;
	}

	try {
		out.surfaceSet = LoadXSurface(*surfacePath);
	} catch (const std::exception& e) {
		error = "xsurface " + surfaceName + ": " + e.what();
		return false;
	}

	// Bounds fallback if the xmodel does not carry useful bounds.
	DirectX::XMFLOAT3 minBounds(1.0e30f, 1.0e30f, 1.0e30f);
	DirectX::XMFLOAT3 maxBounds(-1.0e30f, -1.0e30f, -1.0e30f);
	bool haveVertices = false;
	for (const SurfaceData& surface : out.surfaceSet.surfaces) {
		for (const SurfaceVertex& vertex : surface.vertices) {
			minBounds.x = std::min(minBounds.x, vertex.position.x);
			minBounds.y = std::min(minBounds.y, vertex.position.y);
			minBounds.z = std::min(minBounds.z, vertex.position.z);
			maxBounds.x = std::max(maxBounds.x, vertex.position.x);
			maxBounds.y = std::max(maxBounds.y, vertex.position.y);
			maxBounds.z = std::max(maxBounds.z, vertex.position.z);
			haveVertices = true;
		}
	}
	const bool modelBoundsValid = out.model.boundsHalf.x > 1.0e-4f || out.model.boundsHalf.y > 1.0e-4f ||
	                              out.model.boundsHalf.z > 1.0e-4f;
	if (modelBoundsValid) {
		out.boundsCenter = out.model.boundsMid;
		out.boundsHalf = out.model.boundsHalf;
	} else if (haveVertices) {
		out.boundsCenter = DirectX::XMFLOAT3((minBounds.x + maxBounds.x) * 0.5f, (minBounds.y + maxBounds.y) * 0.5f,
		                                     (minBounds.z + maxBounds.z) * 0.5f);
		out.boundsHalf = DirectX::XMFLOAT3((maxBounds.x - minBounds.x) * 0.5f, (maxBounds.y - minBounds.y) * 0.5f,
		                                   (maxBounds.z - minBounds.z) * 0.5f);
	}

	// Material slots in surface order.
	std::unordered_map<std::string, int> materialIndexByName;
	for (std::size_t i = 0; i < out.surfaceSet.surfaces.size(); ++i) {
		SurfaceData& surface = out.surfaceSet.surfaces[i];
		if (i < out.model.materialNames.size()) {
			surface.materialName = out.model.materialNames[i];
		}
		if (surface.materialName.empty()) {
			continue;
		}
		auto found = materialIndexByName.find(surface.materialName);
		if (found == materialIndexByName.end()) {
			const int index = static_cast<int>(out.materials.size());
			materialIndexByName[surface.materialName] = index;
			out.materials.push_back(MaterialSlot{});
			MaterialSlot& slot = out.materials.back();
			slot.material.name = surface.materialName;

			const std::optional<std::filesystem::path> materialPath = FindMaterialFile(roots, surface.materialName);
			if (materialPath.has_value()) {
				try {
					slot.material = LoadMaterial(*materialPath);
					slot.jsonFound = true;
				} catch (const std::exception& e) {
					slot.error = e.what();
					out.warnings.push_back("material " + surface.materialName + ": " + e.what());
				}
			} else {
				slot.error = "material json not found";
				out.warnings.push_back("material " + surface.materialName + ": json not found");
			}
			found = materialIndexByName.find(surface.materialName);
		}
		surface.materialIndex = found->second;
	}

	// Pick color/normal/specular textures per material.
	std::map<std::string, int> imageCache;
	for (MaterialSlot& slot : out.materials) {
		slot.textures.reserve(slot.material.textures.size());
		for (const MaterialTextureDef& def : slot.material.textures) {
			MaterialTextureInfo info;
			info.imageName = def.image;
			info.semantic = def.semantic;
			info.typeHash = def.typeHash;
			const std::optional<std::filesystem::path> imagePath = FindImageFile(roots, def.image);
			info.fileFound = imagePath.has_value();
			slot.textures.push_back(std::move(info));
		}

		if (!loadImages) {
			continue;
		}

		// Camo mask: the "m" slot that the H1/H2 camo-ready materials carry next to the
		// base colour ("c"), normal and specular textures. Loaded once and used as the
		// blend factor against the selected camo texture.
		for (std::size_t i = 0; i < slot.textures.size(); ++i) {
			MaterialTextureInfo& info = slot.textures[i];
			if (info.semantic != 2 || info.typeHash != kTextureTypeColorM || !info.fileFound) {
				continue;
			}
			const std::optional<std::filesystem::path> imagePath = FindImageFile(roots, info.imageName);
			if (!imagePath.has_value()) {
				continue;
			}
			const int imageIndex = LoadImageCached(out, imageCache, *imagePath);
			if (imageIndex < 0) {
				continue;
			}
			info.imageIndex = imageIndex;
			info.dataAvailable = out.images[static_cast<std::size_t>(imageIndex)].available;
			if (info.dataAvailable) {
				slot.camoMaskImage = imageIndex;
			}
			break;
		}

		struct Candidate {
			std::size_t index;
			int score;
		};
		for (const std::uint8_t role : {std::uint8_t{2}, std::uint8_t{5}, std::uint8_t{8}}) {
			std::vector<Candidate> candidates;
			for (std::size_t i = 0; i < slot.textures.size(); ++i) {
				if (slot.textures[i].semantic == role && slot.textures[i].fileFound) {
					candidates.push_back({i, ScoreTexture(slot.textures[i].imageName, role,
				                                     slot.textures[i].typeHash)});
				}
			}
			std::stable_sort(candidates.begin(), candidates.end(),
			                 [](const Candidate& a, const Candidate& b) { return a.score > b.score; });

			int chosen = -1;
			for (const Candidate& candidate : candidates) {
				MaterialTextureInfo& info = slot.textures[candidate.index];
				const std::optional<std::filesystem::path> imagePath = FindImageFile(roots, info.imageName);
				if (!imagePath.has_value()) {
					continue;
				}
				const int imageIndex = LoadImageCached(out, imageCache, *imagePath);
				if (imageIndex < 0) {
					continue;
				}
				info.imageIndex = imageIndex;
				info.dataAvailable = out.images[static_cast<std::size_t>(imageIndex)].available;
				if (chosen < 0 && info.dataAvailable) {
					chosen = imageIndex;
				}
			}
			if (role == 2) {
				slot.colorImage = chosen;
			} else if (role == 5) {
				slot.normalImage = chosen;
			} else {
				slot.specularImage = chosen;
				if (chosen >= 0) {
					const std::uint32_t format =
					    static_cast<std::uint32_t>(out.images[static_cast<std::size_t>(chosen)].format);
					// A two-channel (BC5) "specular" image is a normal map.
					const bool normalMap = format == 82u || format == 83u || format == 84u;
					// `os0` materials (H2's opacity/specular packing, e.g. the M79's wood) point
					// their specular slot at the part's normal map: sampled as a specular mask it
					// tints the stock blue/purple. The channel layout is not decoded here.
					const bool packed = slot.material.techniqueSet.find("os0") != std::string::npos;
					if (normalMap || packed) {
						out.warnings.push_back(
						    "specular " + out.images[static_cast<std::size_t>(chosen)].name +
						    (normalMap ? " is a BC5 normal map" : " is an os0 packed map") +
						    ", ignored");
						slot.specularImage = -1;
					}
				}
			}
		}
	}

	return true;
}

} // namespace wb::assets

