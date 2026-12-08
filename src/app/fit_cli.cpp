#include "app/fit_cli.h"

#include "app/commands.h"
#include "app/fit_math.h"
#include "assets/fit_data.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <string>

namespace wb {
namespace {

constexpr float kMmPerInch = 25.4f;

std::filesystem::path ResolvePath(const std::filesystem::path& exeDir, const std::string& raw) {
	if (raw.empty()) {
		return std::filesystem::path();
	}
	std::filesystem::path path(raw);
	if (path.is_relative()) {
		path = exeDir / path;
	}
	return path;
}

bool LoadTable(const Settings& settings, const std::filesystem::path& exeDir,
               const std::vector<std::filesystem::path>& roots, assets::CacTable& table,
               std::string& error) {
	return assets::LoadCacTable(roots, ResolvePath(exeDir, settings.cacTables),
	                            ResolvePath(exeDir, settings.stockTables),
	                            ResolvePath(exeDir, settings.localizeFile), table, error);
}

const assets::CacWeapon* FindWeapon(const assets::CacTable& table, const std::string& ref) {
	for (const assets::CacWeapon& weapon : table.weapons) {
		if (weapon.ref == ref) {
			return &weapon;
		}
	}
	return nullptr;
}

// Loads fit\<ref>.json, or creates it from the in-game values (and writes it when `save`).
bool EnsureGun(const Settings& settings, const std::filesystem::path& exeDir,
               const std::vector<std::filesystem::path>& roots, const assets::CacTable& table,
               const std::string& ref, assets::FitGun& gun, std::filesystem::path& path,
               std::string& error, bool save) {
	const std::filesystem::path fitDir = ResolvePath(exeDir, settings.fitDir);
	path = assets::FitGunPath(fitDir, ref);
	const assets::CacWeapon* weapon = FindWeapon(table, ref);
	if (std::filesystem::exists(path)) {
		if (!assets::LoadFitGun(path, gun, error)) {
			return false;
		}
		if (weapon != nullptr) {
			assets::MarkDefAttachments(gun, *weapon);
		}
		return true;
	}
	if (weapon == nullptr) {
		error = "unknown gun " + ref;
		return false;
	}
	if (!weapon->defFound) {
		error = ref + ": " + (weapon->reason.empty() ? "cannot open" : weapon->reason);
		return false;
	}
	if (!assets::PrefillFitGun(roots, table, *weapon, gun, error)) {
		return false;
	}
	if (save) {
		gun.saved = assets::FitTimestamp();
		return assets::SaveFitGun(path, gun, error);
	}
	gun.saved.clear();
	return true;
}

void PrintFitGunSummary(const assets::FitGun& gun, std::FILE* out) {
	std::fprintf(out, "%s (%s, %s)\n", gun.weapon.c_str(), gun.weaponDef.c_str(),
	             gun.weaponClass.c_str());
	std::fprintf(out, "  view %s | world %s | saved %s\n", gun.viewModel.c_str(),
	             gun.worldModel.empty() ? "(none)" : gun.worldModel.c_str(), gun.saved.c_str());
	for (const assets::FitAttachment& attachment : gun.attachments) {
		std::fprintf(out, "  %-22s %-9s tag %-18s", attachment.name.c_str(),
		             assets::FitStateName(attachment.state),
		             attachment.tag.empty() ? "-" : attachment.tag.c_str());
		if (attachment.view.hasFitted) {
			std::fprintf(out, " view %.4f %.4f %.4f", attachment.view.fitted.pos.x,
			             attachment.view.fitted.pos.y, attachment.view.fitted.pos.z);
		}
		if (attachment.world.hasFitted) {
			std::fprintf(out, " world %.4f %.4f %.4f", attachment.world.fitted.pos.x,
			             attachment.world.fitted.pos.y, attachment.world.fitted.pos.z);
		}
		if (!attachment.note.empty()) {
			std::fprintf(out, "  note: %s", attachment.note.c_str());
		}
		std::fputc('\n', out);
	}
}

} // namespace

int RunFitDataCommand(const Settings& settings, const std::filesystem::path& exeDir,
                      const std::vector<std::filesystem::path>& roots, const std::string& command,
                      const std::vector<std::string>& args) {
	assets::CacTable table;
	std::string error;
	if (!LoadTable(settings, exeDir, roots, table, error)) {
		std::fprintf(stderr, "fit %s: %s\n", command.c_str(), error.c_str());
		return 1;
	}

	if (command == "selftest") {
		std::mt19937 random(1234);
		std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
		double maxError = 0.0;
		for (int i = 0; i < 500; ++i) {
			DirectX::XMFLOAT4 quat{dist(random), dist(random), dist(random), dist(random)};
			const float length = std::sqrt(quat.x * quat.x + quat.y * quat.y + quat.z * quat.z +
			                               quat.w * quat.w);
			if (length < 1.0e-3f) {
				continue;
			}
			quat = {quat.x / length, quat.y / length, quat.z / length, quat.w / length};
			const DirectX::XMFLOAT3 euler = EulerDegFromQuat(quat);
			const DirectX::XMFLOAT4 back = QuatFromEulerDeg(euler);
			// q and -q are the same rotation: compare component-wise up to the sign.
			const double direct = std::max({std::abs(quat.x - back.x), std::abs(quat.y - back.y),
			                                std::abs(quat.z - back.z), std::abs(quat.w - back.w)});
			const double negated = std::max({std::abs(quat.x + back.x), std::abs(quat.y + back.y),
			                                 std::abs(quat.z + back.z), std::abs(quat.w + back.w)});
			const double quatError = std::min(direct, negated);
			maxError = std::max(maxError, quatError);
		}
		std::printf("fit selftest: euler round trip max error %.3g (500 quaternions)\n", maxError);
		return maxError < 1.0e-5 ? 0 : 1;
	}

	if (command == "list") {
		const std::filesystem::path outPath = args.empty() ? std::filesystem::path() : args.front();
		std::FILE* out = stdout;
		std::FILE* file = nullptr;
		if (!outPath.empty() && _wfopen_s(&file, outPath.c_str(), L"w") == 0 && file != nullptr) {
			out = file;
		}
		int openable = 0;
		int listed = 0;
		for (const assets::CacWeapon& weapon : table.weapons) {
			++listed;
			if (!weapon.reason.empty() || !weapon.defFound) {
				std::fprintf(out, "%-16s %-22s %-34s %s\n", weapon.ref.c_str(), weapon.weaponClass.c_str(),
				             weapon.def.c_str(),
				             weapon.reason.empty() ? "cannot open" : weapon.reason.c_str());
				continue;
			}
			++openable;
			std::fprintf(out, "%-16s %-22s %-34s view %s | world %s | %zu def / %zu CAC attachments\n",
			             weapon.ref.c_str(), weapon.weaponClass.c_str(), weapon.def.c_str(),
			             weapon.viewModel.c_str(), weapon.worldModel.c_str(),
			             weapon.defAttachments.size(), weapon.cacAttachments.size());
		}
		std::fprintf(out, "\n%zu CAC rows, %d openable, %d listed with a reason\n", table.weapons.size(),
		             openable, listed - openable);
		if (file != nullptr) {
			std::fclose(file);
			std::printf("wrote %s (%zu rows, %d openable)\n", outPath.string().c_str(),
			            table.weapons.size(), openable);
		}
		return 0;
	}

	if (command == "export") {
		if (args.empty()) {
			std::fprintf(stderr, "usage: -fit-export <weapon|all> [file]\n");
			return 2;
		}
		const std::string target = args[0];
		const std::filesystem::path outPath = args.size() > 1 ? args[1] : std::filesystem::path();
		std::FILE* out = stdout;
		std::FILE* file = nullptr;
		if (!outPath.empty() && _wfopen_s(&file, outPath.c_str(), L"w") == 0 && file != nullptr) {
			out = file;
		}
		const std::filesystem::path fitDir = ResolvePath(exeDir, settings.fitDir);
		if (target == "all") {
			int count = 0;
			std::error_code ec;
			for (std::filesystem::directory_iterator it(fitDir, ec), end; !ec && it != end;
			     it.increment(ec)) {
				if (!it->is_regular_file() || it->path().extension() != ".json") {
					continue;
				}
				assets::FitGun gun;
				std::string loadError;
				if (!assets::LoadFitGun(it->path(), gun, loadError)) {
					std::fprintf(out, "# %s: %s\n", it->path().filename().string().c_str(),
					             loadError.c_str());
					continue;
				}
				std::fputs(assets::ExportFitGun(gun).c_str(), out);
				std::fputc('\n', out);
				++count;
			}
			if (count == 0) {
				std::fprintf(out, "# no fit json in %s\n", fitDir.string().c_str());
			}
		} else {
			assets::FitGun gun;
			std::filesystem::path path;
			if (!EnsureGun(settings, exeDir, roots, table, target, gun, path, error, false)) {
				std::fprintf(stderr, "fit export %s: %s\n", target.c_str(), error.c_str());
				return 1;
			}
			std::fputs(assets::ExportFitGun(gun).c_str(), out);
		}
		if (file != nullptr) {
			std::fclose(file);
			std::printf("wrote %s\n", outPath.string().c_str());
		}
		return 0;
	}

	if (command == "audit") {
		// Every openable CAC gun: can the workbench render its view and world model, and does
		// every attachment find its tag? Counts material jsons and loadable textures.
		struct ModelAudit {
			int materials = 0;
			int missingJson = 0;
			int textures = 0;
			int missingPixels = 0;
		};
		std::map<std::string, bool> imageCache;
		const auto imageOk = [&roots, &imageCache](const std::string& name) {
			const std::optional<std::filesystem::path> path = assets::FindImageFile(roots, name);
			if (!path.has_value()) {
				return false;
			}
			const std::string key = path->string();
			const auto cached = imageCache.find(key);
			if (cached != imageCache.end()) {
				return cached->second;
			}
			bool ok = false;
			try {
				ok = assets::LoadImageFile(*path).available;
			} catch (const std::exception&) {
				ok = false;
			}
			imageCache[key] = ok;
			return ok;
		};
		const auto auditAsset = [&imageOk](const assets::ModelAsset& asset, ModelAudit& out) {
			const auto walk = [&](const auto& self, const assets::ModelAsset& part) -> void {
				for (const assets::MaterialSlot& slot : part.materials) {
					++out.materials;
					if (!slot.jsonFound) {
						++out.missingJson;
					}
					for (const assets::MaterialTextureInfo& texture : slot.textures) {
						if (texture.imageName.empty()) {
							continue;
						}
						++out.textures;
						if (!imageOk(texture.imageName)) {
							++out.missingPixels;
						}
					}
				}
				for (const assets::ModelAsset& child : part.compositeParts) {
					self(self, child);
				}
			};
			walk(walk, asset);
		};
		const auto auditModel = [&roots, &auditAsset](const std::string& modelName, ModelAudit& out) {
			if (modelName.empty()) {
				return true;
			}
			assets::ModelAsset asset;
			std::string error;
			if (!assets::LoadModelAsset(modelName, roots, asset, error, false)) {
				return false;
			}
			auditAsset(asset, out);
			return true;
		};

		const std::filesystem::path outPath = args.empty() ? std::filesystem::path() : args.front();
		std::FILE* out = stdout;
		std::FILE* file = nullptr;
		if (!outPath.empty() && _wfopen_s(&file, outPath.c_str(), L"w") == 0 && file != nullptr) {
			out = file;
		}
		int guns = 0;
		int clean = 0;
		int failed = 0;
		for (const assets::CacWeapon& weapon : table.weapons) {
			if (!weapon.isGun || !weapon.reason.empty() || !weapon.defFound) {
				continue;
			}
			++guns;
			ModelAudit view;
			ModelAudit world;
			const bool viewOk = auditModel(weapon.viewModel, view);
			const bool worldOk = weapon.worldModel.empty() || auditModel(weapon.worldModel, world);
			assets::FitGun gun;
			std::filesystem::path path;
			std::string gunError;
			std::string missingTags;
			if (assets::PrefillFitGun(roots, table, weapon, gun, gunError)) {
				for (const assets::FitAttachment& attachment : gun.attachments) {
					if (attachment.mountTag.empty() || !attachment.inDef) {
						continue;
					}
					if (attachment.view.tagState == "missing" && !attachment.view.model.empty()) {
						missingTags += " " + attachment.name + "(view)";
					}
					if (attachment.world.tagState == "missing" && !attachment.world.model.empty()) {
						missingTags += " " + attachment.name + "(world)";
					}
				}
			}
			const bool ok = viewOk && worldOk && view.missingJson == 0 && world.missingJson == 0 &&
			                view.missingPixels == 0 && world.missingPixels == 0 && missingTags.empty();
			if (ok) {
				++clean;
			} else {
				++failed;
			}
			std::fprintf(out, "%-16s %-14s view %s %d/%d mats, %d/%d px | world %s %d/%d mats, %d/%d px%s\n",
			             weapon.ref.c_str(), weapon.weaponClass.c_str(), viewOk ? "ok " : "FAIL",
			             view.missingJson, view.materials, view.missingPixels, view.textures,
			             worldOk ? "ok " : "FAIL", world.missingJson, world.materials,
			             world.missingPixels, world.textures,
			             missingTags.empty() ? "" : (" | missing tags:" + missingTags).c_str());
		}
		std::fprintf(out, "\n%d guns audited, %d clean, %d with gaps\n", guns, clean, failed);
		if (file != nullptr) {
			std::fclose(file);
			std::printf("wrote %s (%d guns, %d clean, %d with gaps)\n", outPath.string().c_str(), guns,
			            clean, failed);
		}
		return 0;
	}

	if (command == "prefill") {
		const std::string target = args.empty() ? std::string("all") : args[0];
		const std::filesystem::path fitDir = ResolvePath(exeDir, settings.fitDir);
		int created = 0;
		int kept = 0;
		int skipped = 0;
		for (const assets::CacWeapon& weapon : table.weapons) {
			if (!weapon.isGun) {
				continue;
			}
			if (target != "all" && weapon.ref != target) {
				continue;
			}
			if (!weapon.reason.empty() || !weapon.defFound) {
				++skipped;
				continue;
			}
			const std::filesystem::path path = assets::FitGunPath(fitDir, weapon.ref);
			bool refresh = true;
			if (std::filesystem::exists(path)) {
				assets::FitGun existing;
				std::string loadError;
				if (assets::LoadFitGun(path, existing, loadError)) {
					// Keep a gun that has user work (adjusted/disabled/note); refresh an untouched
					// one so it follows a data-model fix (resolved model names, new attachments).
					for (const assets::FitAttachment& attachment : existing.attachments) {
						if (attachment.state != assets::FitState::Ok || !attachment.note.empty()) {
							refresh = false;
							break;
						}
					}
				}
				if (!refresh) {
					++kept;
					continue;
				}
			}
			assets::FitGun gun;
			if (!assets::PrefillFitGun(roots, table, weapon, gun, error)) {
				std::fprintf(stderr, "%s: %s\n", weapon.ref.c_str(), error.c_str());
				++skipped;
				continue;
			}
			gun.saved = assets::FitTimestamp();
			if (!assets::SaveFitGun(path, gun, error)) {
				std::fprintf(stderr, "%s: %s\n", weapon.ref.c_str(), error.c_str());
				++skipped;
				continue;
			}
			++created;
		}
		if (!assets::WriteFitIndex(fitDir, error)) {
			std::fprintf(stderr, "index: %s\n", error.c_str());
			return 1;
		}
		std::printf("fit prefill: %d created, %d kept, %d skipped (%s)\n", created, kept, skipped,
		            fitDir.string().c_str());
		return 0;
	}

	if (command == "show") {
		if (args.empty()) {
			std::fprintf(stderr, "usage: -fit-show <weapon>\n");
			return 2;
		}
		assets::FitGun gun;
		std::filesystem::path path;
		if (!EnsureGun(settings, exeDir, roots, table, args[0], gun, path, error, false)) {
			std::fprintf(stderr, "fit show %s: %s\n", args[0].c_str(), error.c_str());
			return 1;
		}
		PrintFitGunSummary(gun, stdout);
		std::printf("\n%s\n", assets::ExportFitGun(gun).c_str());
		return 0;
	}

	if (command == "move" || command == "disable" || command == "enable") {
		if (args.size() < 2) {
			std::fprintf(stderr, "usage: -fit-%s <weapon> <attachment> [view|world dx dy dz]\n",
			             command.c_str());
			return 2;
		}
		assets::FitGun gun;
		std::filesystem::path path;
		if (!EnsureGun(settings, exeDir, roots, table, args[0], gun, path, error, true)) {
			std::fprintf(stderr, "fit %s %s: %s\n", command.c_str(), args[0].c_str(), error.c_str());
			return 1;
		}
		assets::FitAttachment* attachment = assets::FindFitAttachment(gun, args[1]);
		if (attachment == nullptr) {
			std::fprintf(stderr, "%s has no attachment %s\n", args[0].c_str(), args[1].c_str());
			return 1;
		}
		if (command == "disable") {
			attachment->state = assets::FitState::Disabled;
		} else if (command == "enable") {
			attachment->state = assets::FitState::Ok;
		} else {
			if (args.size() < 6) {
				std::fprintf(stderr, "usage: -fit-move <weapon> <attachment> <view|world> <dx> <dy> <dz> (mm)\n");
				return 2;
			}
			const bool world = args[2] == "world";
			assets::FitTagBlock& block = world ? attachment->world : attachment->view;
			if (block.model.empty()) {
				std::fprintf(stderr, "%s has no %s model\n", args[0].c_str(), world ? "world" : "view");
				return 1;
			}
			if (!block.hasFitted) {
				block.fitted = block.hasOriginal ? block.original : assets::FitTransform{};
				block.hasFitted = true;
			}
			block.fitted.pos.x += std::stof(args[3]) / kMmPerInch;
			block.fitted.pos.y += std::stof(args[4]) / kMmPerInch;
			block.fitted.pos.z += std::stof(args[5]) / kMmPerInch;
			if (block.tagState != "added") {
				block.tagState = block.hasOriginal ? "existing" : "added";
			}
			attachment->state = assets::FitState::Adjusted;
		}
		gun.saved = assets::FitTimestamp();
		if (!assets::SaveFitGun(path, gun, error)) {
			std::fprintf(stderr, "fit save: %s\n", error.c_str());
			return 1;
		}
		const std::filesystem::path fitDir = ResolvePath(exeDir, settings.fitDir);
		(void)assets::WriteFitIndex(fitDir, error);
		PrintFitGunSummary(gun, stdout);
		return 0;
	}

	std::fprintf(stderr, "unknown fit command: %s\n", command.c_str());
	return 2;
}

bool ApplyFitToWorkbench(commands::Workbench& workbench, const Settings& settings,
                         const std::filesystem::path& exeDir, const std::string& ref,
                         std::string& summary, std::string& error) {
	assets::CacTable table;
	if (!LoadTable(settings, exeDir, workbench.Roots(), table, error)) {
		return false;
	}
	assets::FitGun gun;
	std::filesystem::path path;
	if (!EnsureGun(settings, exeDir, workbench.Roots(), table, ref, gun, path, error, false)) {
		return false;
	}
	const bool world = workbench.IsWorldModel();
	int moved = 0;
	int added = 0;
	std::map<std::string, assets::FitTransform> planned;
	for (const assets::FitAttachment& attachment : gun.attachments) {
		if (attachment.state == assets::FitState::Disabled || attachment.tag.empty()) {
			continue;
		}
		const assets::FitTagBlock& block = world ? attachment.world : attachment.view;
		if (!block.hasFitted || planned.find(attachment.tag) != planned.end()) {
			continue;
		}
		planned[attachment.tag] = block.fitted;
	}
	for (const auto& [tag, transform] : planned) {
		bool exists = false;
		for (const commands::TagEditInfo& info : workbench.EditableTags()) {
			if (info.name == tag) {
				exists = true;
				break;
			}
		}
		std::string tagError;
		if (exists) {
			if (workbench.MoveTagLocal(tag, transform.pos, transform.rot, tagError)) {
				++moved;
			}
		} else {
			std::string parent;
			for (const assets::FitAttachment& attachment : gun.attachments) {
				const assets::FitTagBlock& block = world ? attachment.world : attachment.view;
				if (attachment.tag == tag) {
					parent = block.parent;
					break;
				}
			}
			if (workbench.AddTag(tag, parent, "", transform.pos, transform.rot, tagError)) {
				++added;
			}
		}
	}
	int mounted = 0;
	int disabled = 0;
	for (const assets::FitAttachment& attachment : gun.attachments) {
		if (attachment.state == assets::FitState::Disabled) {
			++disabled;
			continue;
		}
		// -fit-apply previews the fits: mount what actually has a fitted value (an untouched gun
		// mounts nothing, so -attach still decides what the screenshot shows).
		const assets::FitTagBlock& block = world ? attachment.world : attachment.view;
		const bool fitted = block.hasFitted &&
		                    (!block.hasOriginal || !assets::SameTransform(block.fitted, block.original));
		if (!fitted || attachment.mountTag.empty()) {
			continue;
		}
		std::string attachError;
		if (workbench.Attach(attachment.name, attachError)) {
			++mounted;
		}
	}
	char text[256];
	std::snprintf(text, sizeof(text), "fit %s: %d tags moved, %d added, %d attachments mounted, %d disabled",
	              gun.weapon.c_str(), moved, added, mounted, disabled);
	summary = text;
	return true;
}

} // namespace wb
