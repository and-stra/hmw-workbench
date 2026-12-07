#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <DirectXMath.h>

namespace wb::assets {

class AssetStream;

struct BoneData {
	std::string name;
	int parent = -1;
	DirectX::XMFLOAT4 localQuat{0.0f, 0.0f, 0.0f, 1.0f};
	DirectX::XMFLOAT3 localPos{0.0f, 0.0f, 0.0f};
	DirectX::XMFLOAT4 worldQuat{0.0f, 0.0f, 0.0f, 1.0f};
	DirectX::XMFLOAT3 worldPos{0.0f, 0.0f, 0.0f};
	DirectX::XMFLOAT3 tagPosition{0.0f, 0.0f, 0.0f};
	bool hasTagPosition = false;
	std::int16_t tagAngle[4] = {0, 0, 0, 0};
	float bindTransWeight = 1.0f;

	bool IsTag() const { return name.rfind("tag_", 0) == 0; }
};

struct XModelData {
	std::string name;
	std::filesystem::path path;
	std::uint8_t numBones = 0;
	std::uint8_t numRootBones = 0;
	std::uint8_t numSurfs = 0;
	std::uint8_t numLods = 0;
	std::uint16_t flags = 0;
	float scale = 1.0f;
	DirectX::XMFLOAT3 boundsMid{0.0f, 0.0f, 0.0f};
	DirectX::XMFLOAT3 boundsHalf{0.0f, 0.0f, 0.0f};
	std::vector<BoneData> bones;
	std::vector<std::string> materialNames;
	std::array<std::string, 6> lodSurfaces;
	// Composite model parts (the .xmb of a "weapon + attachment" model carries no surfaces,
	// only the list of part models). Loaded by ModelAsset when lodSurfaces is empty.
	std::vector<std::string> compositeModels;
	std::vector<std::uint8_t> partClassification;
};

// Reads an x64-zt H1 .xmb (tagged asset stream with the raw XModel struct followed by
// its arrays, strings and sub-asset names). World bone transforms are computed from the
// base pose (baseMat) for the static preview.
XModelData LoadXModel(const std::filesystem::path& path);

// Parses an already-open .xmb stream (used by the round-trip writer with a recorder).
XModelData ParseXModel(AssetStream& stream);

} // namespace wb::assets
