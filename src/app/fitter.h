#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "assets/fit_data.h"

namespace wb {

// Runtime state of the Fitter mode (FIT-1). The window itself is drawn by
// Application::DrawFitterWindow in app/fitter.cpp; the data lives in
// F:\hmw-workspace\fit\<weapon>.json (docs/fit-format.md).
struct FitterState {
	bool visible = false;
	bool tablesLoaded = false;
	std::string tableError;
	assets::CacTable table;

	char gunFilter[96] = {};
	std::string selectedGun;      // CAC ref
	assets::FitGun gun;
	std::filesystem::path gunPath;
	bool gunLoaded = false;

	bool world = false;           // edit the world model instead of the view model
	bool firstPerson = false;
	bool ads = false;
	bool reticles = false;        // reticle overlays draw opaque in the workbench

	std::string selectedAttachment;
	std::string status;
	std::vector<std::string> mounted; // attachments mounted in the scene

	std::vector<assets::FitGun> undo;
	bool dirty = false;
	double dirtyTime = 0.0;
	bool autoSave = true;
	bool gizmoUsing = false;

	float stepMm = 1.0f;
	float stepDeg = 0.5f;
	char note[256] = {};
	char tagName[96] = {};
	char copyFrom[96] = {};

	// Local edit state of the selected tag (mirrors the document unless the user is editing).
	bool editValid = false;
	DirectX::XMFLOAT3 editPosMm{0.0f, 0.0f, 0.0f};
	DirectX::XMFLOAT3 editEulerDeg{0.0f, 0.0f, 0.0f};
};

} // namespace wb
