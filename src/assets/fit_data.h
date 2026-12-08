#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <DirectXMath.h>

namespace wb::assets {

// One tag transform in game space: local position (inches, X forward / Y left / Z up) and
// local rotation quaternion, exactly what the .xmb tag stores and -info prints.
struct FitTransform {
	DirectX::XMFLOAT3 pos{0.0f, 0.0f, 0.0f};
	DirectX::XMFLOAT4 rot{0.0f, 0.0f, 0.0f, 1.0f};
};

bool SameTransform(const FitTransform& a, const FitTransform& b);

enum class FitState { Ok, Adjusted, Disabled };

const char* FitStateName(FitState state);
FitState ParseFitState(const std::string& text);

// One model of a gun (view = gunModel, world = worldModel) and the tag the attachment needs.
struct FitTagBlock {
	std::string model;               // xmodel the values belong to (empty = no such model)
	std::string tagState = "missing"; // existing | added | missing
	std::string parent;
	bool hasOriginal = false;        // false when the model has no such tag
	FitTransform original{};
	bool hasFitted = false;
	FitTransform fitted{};
};

struct FitAttachment {
	std::string name;      // attachment asset name (weapons/<def>.json attachments[])
	bool inDef = false;    // true when the gun's def lists it (the assets the game builds)
	FitState state = FitState::Ok;
	std::string note;
	std::string mountTag;  // root bone of the attachment model (the tag H1 mounts it on)
	std::string tag;       // tag the zone build writes (differs -> per-gun variant needed)
	std::string variant;   // non-empty when tag != mountTag
	FitTagBlock view;
	FitTagBlock world;
};

// One per-gun json, F:\hmw-workspace\fit\<weapon>.json (docs/fit-format.md).
struct FitGun {
	int version = 1;
	std::string weapon;     // CAC ref, e.g. h2_m4
	std::string weaponDef;  // weapon asset name, e.g. h2_m4_mp
	std::string weaponClass;
	std::string viewModel;
	std::string worldModel;
	std::string saved;      // ISO timestamp of the last write
	std::vector<FitAttachment> attachments;
};

FitAttachment* FindFitAttachment(FitGun& gun, const std::string& name);
const FitAttachment* FindFitAttachment(const FitGun& gun, const std::string& name);

// ---- per-gun json ----
bool LoadFitGun(const std::filesystem::path& path, FitGun& out, std::string& error);
bool SaveFitGun(const std::filesystem::path& path, const FitGun& gun, std::string& error);
std::filesystem::path FitGunPath(const std::filesystem::path& fitDir, const std::string& weapon);
std::string FitTimestamp();

// ---- CAC weapon table ----
struct CacWeapon {
	std::string ref;         // h2_m4
	std::string def;         // h2_m4_mp
	std::string weaponClass; // weapon_assault
	std::string nameKey;     // WEAPON_M4
	std::string name;        // localized (falls back to the key)
	std::string reason;      // why it cannot be opened (empty = openable)
	bool defFound = false;
	bool inCac = false;      // offered by the CAC (HMW customweapons row or the mwx scope list)
	bool isGun = true;       // false for melee/perk rows that only exist to be listed
	std::string viewModel;
	std::string worldModel;
	std::vector<std::string> defAttachments; // weapons/<def>.json attachments[]
	std::vector<std::string> cacAttachments; // statstable cells / attachkits for the class
};

struct CacTable {
	std::vector<CacWeapon> weapons;
	std::vector<std::string> warnings;
	std::map<std::string, std::string> attachmentTag; // attachment -> mount tag (root bone)
};

// Reads the deployed CAC tables (customweapons.csv, statstable.csv, attachkits.csv), the stock
// MWR statstable (the mwx-added h1_* rows) and the localization table. The weapon defs are
// loaded from the asset roots; the attachment mount tags come from the .xmb root bones.
bool LoadCacTable(const std::vector<std::filesystem::path>& roots,
                  const std::filesystem::path& deployedTables,
                  const std::filesystem::path& stockTables,
                  const std::filesystem::path& localizeFile, CacTable& out, std::string& error);

// Fills a fresh FitGun with the current in-game values: one entry per attachment of the gun,
// view/world tag from the gun models, state ok. `table.attachmentTag` gives the mount tag.
bool PrefillFitGun(const std::vector<std::filesystem::path>& roots, const CacTable& table,
                   const CacWeapon& weapon, FitGun& out, std::string& error);

// Sets FitAttachment::inDef from the gun's def attachments (a loaded json keeps the flag of the
// run that wrote it, so re-derive it after every load).
void MarkDefAttachments(FitGun& gun, const CacWeapon& weapon);

// Reads one tag of one model (xmb only, no surfaces). Composite models (the .xmb holds only part
// names, e.g. `attach_rpd_vm` -> `wpn_h2_rpd_vm`) are followed to the part that carries the
// bones/tags; that part is the file a zone build edits. Returns false when the model or the tag
// is not found; `error` says which.
bool ReadModelTag(const std::vector<std::filesystem::path>& roots, const std::string& model,
                  const std::string& tag, FitTransform& out, std::string& parent, std::string& error);

// The xmodel that carries the bones/tags for a def model: composite stubs are resolved to their
// first part (what the workbench edits and a zone build writes).
std::string ResolveFitModelName(const std::vector<std::filesystem::path>& roots,
                                const std::string& model);

// ---- zone-build export ----
// Text a zone build needs from one gun: tags to add/move per model, attachment variants for a
// tag that is not the attachment's mount tag, disabled attachments to drop from the def.
std::string ExportFitGun(const FitGun& gun);

// Writes fit\INDEX.md from the json files (sorted by class, then ref).
bool WriteFitIndex(const std::filesystem::path& fitDir, std::string& error);

} // namespace wb::assets
