#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace wb {

class Renderer;

namespace commands {
class Workbench;
}

// Offscreen review render shared by `-screenshot` and the MCP `screenshot` tool.
struct ShotOptions {
	int width = 1600;
	int height = 900;
	bool bones = false;
	bool wire = false;
	bool crosshair = false;
	bool markTags = false;
	std::string caption;
	int sheet = 0; // > 0: contact sheet of the current animation with this many cells
	// QUEUE-19 icons: icon renders need no ground grid and a keyable background (the default is
	// the app's dark scene colour).
	bool grid = true;
	float clearColor[4] = {0.105f, 0.115f, 0.135f, 1.0f};
	float lightBoost = 1.0f;
	// QUEUE-19 icon mode: the studio icon render (4x supersampled HDR, ACES tonemap, sRGB
	// encode) with the MWR preset's framing and light tuning. The path decides the format:
	// .tga -> uncompressed BGRA TGA (x64-zt reads it without COM), anything else -> PNG.
	bool icon = false;
	float iconYaw = 90.0f;
	float iconPitch = 8.0f;
	float iconMargin = 0.0f;
	// 0 = keep the IconSettings default (single source of truth for the preset)
	float iconExposure = 0.0f;
	float iconKeyIntensity = 0.0f;
	float iconFillIntensity = 0.0f;
	float iconRimIntensity = 0.0f;
	float iconSkyAmbient = 0.0f;
	float iconGroundAmbient = 0.0f;
};

bool RenderShot(commands::Workbench& workbench, Renderer& renderer, const ShotOptions& options,
                const std::filesystem::path& output, std::string& error);

// QUEUE-19 icon mode: render the three MWR icon sizes for the loaded weapon/world model into
// outDir as <name>_icon_cac/_icon_header/_icon_hud.tga (x64-zt) plus .png copies (review).
bool RenderIconSet(commands::Workbench& workbench, Renderer& renderer, const std::string& name,
                   const std::filesystem::path& outDir, std::string& error);

// Export one image asset (mip 0) as an RGBA PNG - used to compare our icons against the stock
// MWR CAC icons (`-image <name> -out <file.png>`).
bool ExportImagePng(const std::vector<std::filesystem::path>& roots, const std::string& name,
                    const std::filesystem::path& out, std::string& error);

} // namespace wb


