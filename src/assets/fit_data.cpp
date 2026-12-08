#include "assets/fit_data.h"

#include "assets/attachment.h"
#include "assets/model_asset.h"
#include "assets/weapon.h"
#include "assets/xmodel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

namespace wb::assets {
namespace {

std::string ToLower(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(),
	               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return text;
}

std::string Trim(const std::string& text) {
	const std::size_t first = text.find_first_not_of(" \t\r\n");
	if (first == std::string::npos) {
		return std::string();
	}
	const std::size_t last = text.find_last_not_of(" \t\r\n");
	return text.substr(first, last - first + 1);
}

// The mwx Create-a-Class rows that HMW's own customweapons.csv does not list: the 11 MWR DLC
// guns, the 8 CoD4 guns and the AW crossbow (stock_weapons::in_cac_scope in
// F:\hmw-client\src\client\component\stock_weapons.cpp). Keep this list in sync with that file.
const char* const kMwxCacScope[] = {
    "h1_xmlar",  "h1_aprast", "h1_augast", "h1_febsmg",  "h1_aprsmg", "h1_augsmg",
    "h1_junlmg", "h1_kam12",  "h1_junsnp", "h1_aprpst",  "h1_augpst",
    "h1_g3",     "h1_m14",    "h1_mp44",   "h1_skorpion", "h1_m60e4", "h1_saw",
    "h1_dragunov", "h1_remington700",
    "h2_mp7",    "h2_fmg9",   "h2_pm9",    "h2_mp412",
    "iw5_exocrossbow",
};

// The crossbow has no statstable row; mwx adds the ACOG and reflex kits in
// data\mwx\ui_scripts\aw_weapons\__init__.lua (crossbow-type specials are exempt from the
// class kits, which is why the list is spelled out here).
const char* const kCrossbowAttachments[] = {"acog", "reflex"};

const char* ClassAbbreviation(const std::string& weaponClass) {
	if (weaponClass == "weapon_assault") return "ast";
	if (weaponClass == "weapon_smg") return "smg";
	if (weaponClass == "weapon_heavy") return "lmg";
	if (weaponClass == "weapon_shotgun") return "sht";
	if (weaponClass == "weapon_secondary_shotgun") return "sht";
	if (weaponClass == "weapon_sniper") return "snp";
	if (weaponClass == "weapon_pistol") return "pst";
	if (weaponClass == "weapon_secondary_machine_pistol") return "pst";
	return "";
}

std::vector<std::vector<std::string>> ReadCsv(const std::filesystem::path& path) {
	std::vector<std::vector<std::string>> rows;
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		return rows;
	}
	std::string line;
	while (std::getline(in, line)) {
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}
		std::vector<std::string> row;
		std::string cell;
		bool quoted = false;
		for (std::size_t i = 0; i < line.size(); ++i) {
			const char c = line[i];
			if (quoted) {
				if (c == '"') {
					if (i + 1 < line.size() && line[i + 1] == '"') {
						cell.push_back('"');
						++i;
					} else {
						quoted = false;
					}
				} else {
					cell.push_back(c);
				}
			} else if (c == '"') {
				quoted = true;
			} else if (c == ',') {
				row.push_back(cell);
				cell.clear();
			} else {
				cell.push_back(c);
			}
		}
		row.push_back(cell);
		rows.push_back(row);
	}
	return rows;
}

std::map<std::string, std::string> LoadLocalize(const std::filesystem::path& path) {
	std::map<std::string, std::string> strings;
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		return strings;
	}
	try {
		const nlohmann::json json = nlohmann::json::parse(in);
		if (json.is_object()) {
			for (auto it = json.begin(); it != json.end(); ++it) {
				if (it.value().is_string()) {
					strings[it.key()] = it.value().get<std::string>();
				}
			}
		}
	} catch (const std::exception&) {
		strings.clear();
	}
	return strings;
}

// Every cell of a statstable row that names a known attachment, in column order.
std::vector<std::string> AttachmentCells(const std::vector<std::string>& row,
                                         const std::set<std::string>& known) {
	std::vector<std::string> out;
	for (std::size_t i = 0; i < row.size(); ++i) {
		const std::string cell = Trim(row[i]);
		if (cell.empty()) {
			continue;
		}
		if (known.find(ToLower(cell)) != known.end()) {
			out.push_back(ToLower(cell));
		}
	}
	return out;
}

struct StatRow {
	std::string weaponClass;
	std::string nameKey;
	std::vector<std::string> attachments;
};

struct KitRow {
	std::vector<std::string> attachments;
	std::vector<std::string> classes;
};

std::string RootBoneOf(const std::vector<std::filesystem::path>& roots, const std::string& model,
                       std::map<std::string, std::string>& cache) {
	const auto cached = cache.find(model);
	if (cached != cache.end()) {
		return cached->second;
	}
	std::string root;
	const std::optional<std::filesystem::path> path = FindModelFile(roots, model);
	if (path.has_value()) {
		try {
			const XModelData data = LoadXModel(*path);
			if (!data.bones.empty()) {
				root = data.bones.front().name;
			}
		} catch (const std::exception&) {
			root.clear();
		}
	}
	cache[model] = root;
	return root;
}

void CollectAttachmentTags(const std::vector<std::filesystem::path>& roots,
                           const std::set<std::string>& names,
                           std::map<std::string, std::string>& out) {
	std::map<std::string, std::string> modelCache;
	for (const std::string& name : names) {
		const std::optional<std::filesystem::path> path = FindAttachmentFile(roots, name);
		if (!path.has_value()) {
			continue;
		}
		try {
			const AttachmentAsset attachment = LoadAttachment(*path);
			std::string model;
			if (!attachment.viewModels.empty()) {
				model = attachment.viewModels.front();
			} else if (!attachment.worldModels.empty()) {
				model = attachment.worldModels.front();
			}
			if (model.empty()) {
				continue;
			}
			const std::string root = RootBoneOf(roots, model, modelCache);
			if (!root.empty()) {
				out[name] = root;
			}
		} catch (const std::exception&) {
			continue;
		}
	}
}

nlohmann::json TransformJson(const FitTransform& transform) {
	nlohmann::json json;
	json["pos"] = {transform.pos.x, transform.pos.y, transform.pos.z};
	json["rot"] = {transform.rot.x, transform.rot.y, transform.rot.z, transform.rot.w};
	return json;
}

FitTransform TransformFromJson(const nlohmann::json& json) {
	FitTransform transform;
	if (json.contains("pos") && json["pos"].is_array() && json["pos"].size() == 3) {
		transform.pos = {json["pos"][0].get<float>(), json["pos"][1].get<float>(),
		                 json["pos"][2].get<float>()};
	}
	if (json.contains("rot") && json["rot"].is_array() && json["rot"].size() == 4) {
		transform.rot = {json["rot"][0].get<float>(), json["rot"][1].get<float>(),
		                 json["rot"][2].get<float>(), json["rot"][3].get<float>()};
	}
	return transform;
}

nlohmann::json BlockJson(const FitTagBlock& block) {
	nlohmann::json json;
	json["model"] = block.model;
	json["tagState"] = block.tagState;
	json["parent"] = block.parent;
	json["original"] = block.hasOriginal ? TransformJson(block.original) : nlohmann::json(nullptr);
	json["fitted"] = block.hasFitted ? TransformJson(block.fitted) : nlohmann::json(nullptr);
	return json;
}

FitTagBlock BlockFromJson(const nlohmann::json& json) {
	FitTagBlock block;
	if (!json.is_object()) {
		return block;
	}
	block.model = json.value("model", std::string());
	block.tagState = json.value("tagState", std::string("missing"));
	block.parent = json.value("parent", std::string());
	if (json.contains("original") && json["original"].is_object()) {
		block.original = TransformFromJson(json["original"]);
		block.hasOriginal = true;
	}
	if (json.contains("fitted") && json["fitted"].is_object()) {
		block.fitted = TransformFromJson(json["fitted"]);
		block.hasFitted = true;
	}
	return block;
}

} // namespace

bool SameTransform(const FitTransform& a, const FitTransform& b) {
	const auto near = [](float x, float y) { return std::abs(x - y) < 1.0e-4f; };
	return near(a.pos.x, b.pos.x) && near(a.pos.y, b.pos.y) && near(a.pos.z, b.pos.z) &&
	       near(a.rot.x, b.rot.x) && near(a.rot.y, b.rot.y) && near(a.rot.z, b.rot.z) &&
	       near(a.rot.w, b.rot.w);
}

const char* FitStateName(FitState state) {
	switch (state) {
	case FitState::Adjusted:
		return "adjusted";
	case FitState::Disabled:
		return "disabled";
	case FitState::Ok:
	default:
		return "ok";
	}
}

FitState ParseFitState(const std::string& text) {
	if (text == "adjusted") {
		return FitState::Adjusted;
	}
	if (text == "disabled") {
		return FitState::Disabled;
	}
	return FitState::Ok;
}

FitAttachment* FindFitAttachment(FitGun& gun, const std::string& name) {
	for (FitAttachment& attachment : gun.attachments) {
		if (attachment.name == name) {
			return &attachment;
		}
	}
	return nullptr;
}

const FitAttachment* FindFitAttachment(const FitGun& gun, const std::string& name) {
	for (const FitAttachment& attachment : gun.attachments) {
		if (attachment.name == name) {
			return &attachment;
		}
	}
	return nullptr;
}

std::filesystem::path FitGunPath(const std::filesystem::path& fitDir, const std::string& weapon) {
	return fitDir / (weapon + ".json");
}

std::string FitTimestamp() {
	std::time_t now = std::time(nullptr);
	std::tm local{};
	localtime_s(&local, &now);
	char buffer[32] = {};
	std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &local);
	return buffer;
}

bool LoadFitGun(const std::filesystem::path& path, FitGun& out, std::string& error) {
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		error = "cannot open " + path.string();
		return false;
	}
	nlohmann::json json;
	try {
		json = nlohmann::json::parse(in);
	} catch (const std::exception& e) {
		error = path.string() + ": " + e.what();
		return false;
	}
	out = FitGun{};
	out.version = json.value("version", 1);
	out.weapon = json.value("weapon", std::string());
	out.weaponDef = json.value("weaponDef", std::string());
	out.weaponClass = json.value("class", std::string());
	out.viewModel = json.value("viewModel", std::string());
	out.worldModel = json.value("worldModel", std::string());
	out.saved = json.value("saved", std::string());
	if (json.contains("attachments") && json["attachments"].is_array()) {
		for (const auto& entry : json["attachments"]) {
			if (!entry.is_object()) {
				continue;
			}
			FitAttachment attachment;
			attachment.name = entry.value("name", std::string());
			if (attachment.name.empty()) {
				continue;
			}
			attachment.state = ParseFitState(entry.value("state", std::string("ok")));
			attachment.note = entry.value("note", std::string());
			attachment.mountTag = entry.value("mountTag", std::string());
			attachment.tag = entry.value("tag", attachment.mountTag);
			attachment.variant = entry.value("variant", std::string());
			if (entry.contains("view")) {
				attachment.view = BlockFromJson(entry["view"]);
			}
			if (entry.contains("world")) {
				attachment.world = BlockFromJson(entry["world"]);
			}
			out.attachments.push_back(attachment);
		}
	}
	if (out.weapon.empty()) {
		error = path.string() + ": no weapon ref";
		return false;
	}
	return true;
}

bool SaveFitGun(const std::filesystem::path& path, const FitGun& gun, std::string& error) {
	std::error_code ec;
	std::filesystem::create_directories(path.parent_path(), ec);
	nlohmann::json json;
	json["version"] = gun.version;
	json["weapon"] = gun.weapon;
	json["weaponDef"] = gun.weaponDef;
	json["class"] = gun.weaponClass;
	json["viewModel"] = gun.viewModel;
	json["worldModel"] = gun.worldModel;
	json["saved"] = gun.saved.empty() ? FitTimestamp() : gun.saved;
	json["attachments"] = nlohmann::json::array();
	for (const FitAttachment& attachment : gun.attachments) {
		nlohmann::json entry;
		entry["name"] = attachment.name;
		entry["state"] = FitStateName(attachment.state);
		if (!attachment.note.empty()) {
			entry["note"] = attachment.note;
		}
		entry["mountTag"] = attachment.mountTag;
		entry["tag"] = attachment.tag.empty() ? attachment.mountTag : attachment.tag;
		if (!attachment.variant.empty()) {
			entry["variant"] = attachment.variant;
		}
		if (!attachment.view.model.empty()) {
			entry["view"] = BlockJson(attachment.view);
		}
		if (!attachment.world.model.empty()) {
			entry["world"] = BlockJson(attachment.world);
		}
		json["attachments"].push_back(std::move(entry));
	}
	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	if (!out) {
		error = "cannot write " + path.string();
		return false;
	}
	out << json.dump(2) << "\n";
	return true;
}

bool ReadModelTag(const std::vector<std::filesystem::path>& roots, const std::string& model,
                  const std::string& tag, FitTransform& out, std::string& parent,
                  std::string& error) {
	std::string current = model;
	for (int depth = 0; depth < 4; ++depth) {
		const std::optional<std::filesystem::path> path = FindModelFile(roots, current);
		if (!path.has_value()) {
			error = "model not found: " + current;
			return false;
		}
		XModelData data;
		try {
			data = LoadXModel(*path);
		} catch (const std::exception& e) {
			error = current + ": " + e.what();
			return false;
		}
		for (const BoneData& bone : data.bones) {
			if (bone.name != tag) {
				continue;
			}
			out.pos = bone.localPos;
			out.rot = bone.localQuat;
			parent = bone.parent >= 0 ? data.bones[static_cast<std::size_t>(bone.parent)].name
			                          : std::string();
			return true;
		}
		// A composite .xmb carries no bones of its own; the first part is the model the
		// workbench poses and the zone build edits.
		if (data.compositeModels.empty()) {
			error = current + " has no " + tag;
			return false;
		}
		current = data.compositeModels.front();
	}
	error = model + ": composite models nested too deep";
	return false;
}

std::string ResolveFitModelName(const std::vector<std::filesystem::path>& roots,
                                const std::string& model) {
	std::string current = model;
	for (int depth = 0; depth < 4; ++depth) {
		const std::optional<std::filesystem::path> path = FindModelFile(roots, current);
		if (!path.has_value()) {
			return current;
		}
		XModelData data;
		try {
			data = LoadXModel(*path);
		} catch (const std::exception&) {
			return current;
		}
		if (data.compositeModels.empty()) {
			return current;
		}
		current = data.compositeModels.front();
	}
	return current;
}

bool LoadCacTable(const std::vector<std::filesystem::path>& roots,
                  const std::filesystem::path& deployedTables,
                  const std::filesystem::path& stockTables,
                  const std::filesystem::path& localizeFile, CacTable& out, std::string& error) {
	out = CacTable{};
	const std::filesystem::path customweapons = deployedTables / "customweapons.csv";
	const std::filesystem::path deployedStats = deployedTables / "statstable.csv";
	const std::filesystem::path deployedKits = deployedTables / "attachkits.csv";
	const std::filesystem::path stockStats = stockTables / "statstable.csv";
	if (!std::filesystem::exists(customweapons)) {
		error = "CAC table not found: " + customweapons.string();
		return false;
	}

	const std::map<std::string, std::string> localize = LoadLocalize(localizeFile);

	// ---- statstable: class, name key and the attachment cells per ref ----
	std::map<std::string, StatRow> statRows;
	std::set<std::string> knownAttachments;

	const auto addStatRows = [&statRows](const std::filesystem::path& path, bool overrideRows,
	                                     std::set<std::string>& known) {
		const std::vector<std::vector<std::string>> rows = ReadCsv(path);
		for (const auto& row : rows) {
			if (row.size() < 5 || row[2].rfind("weapon_", 0) != 0) {
				continue;
			}
			const std::string ref = ToLower(Trim(row[4]));
			if (ref.empty()) {
				continue;
			}
			StatRow entry;
			entry.weaponClass = Trim(row[2]);
			entry.nameKey = Trim(row[3]);
			// Attachment names are the cells from column 11 up to the stats block; scanning the
			// whole row and filtering to known attachment names is column-layout independent
			// (stock rows carry one extra trailing column, HMW rows have 67).
			entry.attachments = AttachmentCells(row, known);
			const auto found = statRows.find(ref);
			if (found == statRows.end() || overrideRows) {
				statRows[ref] = entry;
			}
		}
	};

	// The attachment names come from the attachment jsons in the roots (the deployed
	// statstable cells of the h1_* rows are not in the HMW table).
	std::vector<std::string> attachmentList = ListAttachments(roots);
	for (const std::string& name : attachmentList) {
		knownAttachments.insert(ToLower(name));
	}
	addStatRows(deployedStats, true, knownAttachments);
	addStatRows(stockStats, false, knownAttachments);

	// ---- attachkits: attachment refs per weapon class ----
	std::map<std::string, std::vector<KitRow>> kitsByClass;
	for (const auto& row : ReadCsv(deployedKits)) {
		if (row.size() < 7 || Trim(row[1]).empty() || Trim(row[1]) == "none") {
			continue;
		}
		KitRow kit;
		for (std::size_t i = 2; i < 6 && i < row.size(); ++i) {
			const std::string cell = ToLower(Trim(row[i]));
			if (!cell.empty()) {
				kit.attachments.push_back(cell);
			}
		}
		std::string classes = row[6];
		std::string token;
		std::istringstream stream(classes);
		while (stream >> token) {
			kit.classes.push_back(ToLower(token));
		}
		for (const std::string& abbreviation : kit.classes) {
			kitsByClass[abbreviation].push_back(kit);
		}
	}

	// ---- the CAC rows ----
	struct Row {
		std::string ref;
		std::string weaponClass;
		bool isGun = true;
	};
	std::vector<Row> rows;
	std::set<std::string> seen;
	for (const auto& row : ReadCsv(customweapons)) {
		if (row.size() < 3) {
			continue;
		}
		const std::string ref = ToLower(Trim(row[0]));
		const std::string weaponClass = Trim(row[1]);
		if (ref.empty() || weaponClass.rfind("weapon_", 0) != 0) {
			continue; // perks and other non-weapon groups
		}
		if (!seen.insert(ref).second) {
			continue;
		}
		Row entry;
		entry.ref = ref;
		entry.weaponClass = weaponClass;
		entry.isGun = weaponClass != "weapon_melee";
		rows.push_back(entry);
	}
	for (const char* ref : kMwxCacScope) {
		if (!seen.insert(ref).second) {
			continue;
		}
		Row entry;
		entry.ref = ref;
		const auto stat = statRows.find(ref);
		if (stat != statRows.end()) {
			entry.weaponClass = stat->second.weaponClass;
		} else if (std::string(ref) == "iw5_exocrossbow") {
			entry.weaponClass = "weapon_sniper"; // QUEUE-19: in scope as a sniper
		}
		rows.push_back(entry);
	}

	std::set<std::string> allAttachmentNames;
	for (Row& row : rows) {
		CacWeapon weapon;
		weapon.ref = row.ref;
		weapon.def = row.ref + "_mp";
		weapon.weaponClass = row.weaponClass;
		weapon.isGun = row.isGun;
		weapon.inCac = true;
		const auto stat = statRows.find(row.ref);
		if (stat != statRows.end()) {
			if (weapon.weaponClass.empty()) {
				weapon.weaponClass = stat->second.weaponClass;
			}
			weapon.nameKey = stat->second.nameKey;
			weapon.cacAttachments = stat->second.attachments;
		}
		const auto localized = localize.find(weapon.nameKey);
		weapon.name = localized != localize.end() ? localized->second : weapon.nameKey;
		if (!weapon.isGun) {
			weapon.reason = "melee weapon (no attachments to fit)";
		}

		if (weapon.isGun) {
			// HMW's own rows offer the attachkits of their class; the mwx-added MWR rows list
			// their attachments in the statstable row (the MWR kits), so do not mix the two.
			const bool hmwRow = row.ref.rfind("h2_", 0) == 0 || row.ref == "at4" ||
			                    row.ref == "stinger" || row.ref == "javelin";
			if (hmwRow) {
				const char* abbreviation = ClassAbbreviation(weapon.weaponClass);
				const auto kits = kitsByClass.find(abbreviation);
				if (kits != kitsByClass.end()) {
					for (const KitRow& kit : kits->second) {
						for (const std::string& attachment : kit.attachments) {
							if (std::find(weapon.cacAttachments.begin(), weapon.cacAttachments.end(),
							              attachment) == weapon.cacAttachments.end()) {
								weapon.cacAttachments.push_back(attachment);
							}
						}
					}
				}
			} else if (row.ref == "iw5_exocrossbow") {
				weapon.cacAttachments.clear();
				for (const char* attachment : kCrossbowAttachments) {
					weapon.cacAttachments.emplace_back(attachment);
				}
			}

			const std::optional<std::filesystem::path> weaponPath = FindWeaponFile(roots, weapon.def);
			if (!weaponPath.has_value()) {
				weapon.reason = "no weapons/" + weapon.def + ".json in the asset roots";
			} else {
				try {
					const WeaponAsset def = LoadWeapon(*weaponPath);
					weapon.defFound = true;
					weapon.viewModel = def.gunModel;
					weapon.worldModel = def.worldModel;
					weapon.defAttachments = def.attachments;
					if (weapon.viewModel.empty()) {
						weapon.reason = "weapon def has no gunModel";
					} else if (!FindModelFile(roots, weapon.viewModel).has_value()) {
						weapon.reason = "view model " + weapon.viewModel + " is not in the asset roots";
					}
				} catch (const std::exception& e) {
					weapon.reason = std::string("weapon def: ") + e.what();
				}
			}
		}

		for (const std::string& attachment : weapon.defAttachments) {
			allAttachmentNames.insert(ToLower(attachment));
		}
		for (const std::string& attachment : weapon.cacAttachments) {
			allAttachmentNames.insert(ToLower(attachment));
		}
		out.weapons.push_back(std::move(weapon));
	}

	CollectAttachmentTags(roots, allAttachmentNames, out.attachmentTag);

	if (out.weapons.empty()) {
		error = "no CAC weapon rows in " + customweapons.string();
		return false;
	}
	return true;
}

bool PrefillFitGun(const std::vector<std::filesystem::path>& roots, const CacTable& table,
                   const CacWeapon& weapon, FitGun& out, std::string& error) {
	out = FitGun{};
	out.weapon = weapon.ref;
	out.weaponDef = weapon.def;
	out.weaponClass = weapon.weaponClass;
	out.viewModel = ResolveFitModelName(roots, weapon.viewModel);
	out.worldModel = ResolveFitModelName(roots, weapon.worldModel);
	out.saved = FitTimestamp();

	std::vector<std::string> names = weapon.defAttachments;
	for (const std::string& extra : weapon.cacAttachments) {
		if (std::find(names.begin(), names.end(), extra) == names.end()) {
			names.push_back(extra);
		}
	}
	std::string firstError;
	for (const std::string& name : names) {
		FitAttachment attachment;
		attachment.name = ToLower(name);
		attachment.inDef = std::find(weapon.defAttachments.begin(), weapon.defAttachments.end(),
		                             name) != weapon.defAttachments.end();
		const auto tag = table.attachmentTag.find(attachment.name);
		if (tag != table.attachmentTag.end()) {
			attachment.mountTag = tag->second;
			attachment.tag = attachment.mountTag;
		}

		const auto fillBlock = [&](FitTagBlock& block, const std::string& model) {
			if (model.empty()) {
				return;
			}
			block.model = model;
			if (attachment.mountTag.empty()) {
				block.tagState = "missing";
				return;
			}
			FitTransform transform;
			std::string parent;
			std::string tagError;
			if (ReadModelTag(roots, model, attachment.mountTag, transform, parent, tagError)) {
				block.tagState = "existing";
				block.parent = parent;
				block.original = transform;
				block.hasOriginal = true;
				block.fitted = transform;
				block.hasFitted = true;
			} else {
				block.tagState = "missing";
				if (firstError.empty() && !tagError.empty()) {
					firstError = tagError;
				}
			}
		};
		fillBlock(attachment.view, out.viewModel);
		fillBlock(attachment.world, out.worldModel);
		out.attachments.push_back(std::move(attachment));
	}
	if (!firstError.empty() && out.attachments.empty()) {
		error = firstError;
		return false;
	}
	return true;
}

void MarkDefAttachments(FitGun& gun, const CacWeapon& weapon) {
	for (FitAttachment& attachment : gun.attachments) {
		attachment.inDef = std::find(weapon.defAttachments.begin(), weapon.defAttachments.end(),
		                             attachment.name) != weapon.defAttachments.end();
	}
}

std::string ExportFitGun(const FitGun& gun) {
	std::ostringstream out;
	out << "# fit export: " << gun.weapon << " (" << gun.weaponDef << ", " << gun.weaponClass
	    << ")\n";
	out << "# source: fit\\" << gun.weapon << ".json" << (gun.saved.empty() ? "" : " saved " + gun.saved)
	    << "\n";
	out << "gun " << gun.weapon << "\n";

	const auto exportModel = [&out, &gun](const std::string& model,
	                                      const std::function<const FitTagBlock&(const FitAttachment&)>& blockOf) {
		if (model.empty()) {
			return;
		}
		struct Planned {
			std::string tag;
			std::string tagState;
			std::string parent;
			FitTransform transform{};
			std::vector<std::string> attachments;
		};
		std::vector<Planned> planned;
		std::vector<std::string> conflicts;
		int unchanged = 0;
		for (const FitAttachment& attachment : gun.attachments) {
			if (attachment.state == FitState::Disabled) {
				continue;
			}
			const FitTagBlock& block = blockOf(attachment);
			if (!block.hasFitted || attachment.tag.empty()) {
				continue;
			}
			// Only what the build has to write: a new tag, or a value that differs from the
			// in-game one. An "ok" attachment (or an adjusted one that ended at the same value)
			// needs nothing.
			const bool changed = !block.hasOriginal || !SameTransform(block.fitted, block.original);
			if (!changed) {
				++unchanged;
				continue;
			}
			const auto found = std::find_if(planned.begin(), planned.end(), [&attachment](const Planned& entry) {
				return entry.tag == attachment.tag;
			});
			if (found == planned.end()) {
				Planned entry;
				entry.tag = attachment.tag;
				entry.tagState = block.tagState == "added" ? "add" : "move";
				entry.parent = block.parent;
				entry.transform = block.fitted;
				entry.attachments.push_back(attachment.name);
				planned.push_back(entry);
			} else {
				found->attachments.push_back(attachment.name);
				if (!SameTransform(found->transform, block.fitted)) {
					conflicts.push_back(attachment.name);
				}
			}
		}
		out << "model " << model << "\n";
		if (planned.empty()) {
			out << "  (no tag change)\n";
		}
		if (unchanged > 0) {
			out << "  (" << unchanged << " attachment" << (unchanged == 1 ? "" : "s")
			    << " at the in-game value)\n";
		}
		for (const Planned& entry : planned) {
			char line[512];
			std::snprintf(line, sizeof(line),
			              "  %s %s parent %s pos %.6f %.6f %.6f rot %.6f %.6f %.6f %.6f  (%s)\n",
			              entry.tagState.c_str(), entry.tag.c_str(),
			              entry.parent.empty() ? "(root)" : entry.parent.c_str(), entry.transform.pos.x,
			              entry.transform.pos.y, entry.transform.pos.z, entry.transform.rot.x,
			              entry.transform.rot.y, entry.transform.rot.z, entry.transform.rot.w,
			              [&entry]() {
				              std::string list;
				              for (const std::string& name : entry.attachments) {
					              if (!list.empty()) list += ",";
					              list += name;
				              }
				              return list;
			              }()
			                  .c_str());
			out << line;
		}
		for (const std::string& name : conflicts) {
			out << "  conflict: " << name << " shares " << "a tag with another attachment but needs a "
			    << "different transform\n";
			out << "  variant " << name << " -> " << name << "_" << gun.weapon << " (rename the root "
			    << "bone of its view/world model to a gun-unique tag, add that tag here, point the def "
			    << "attachments[] entry at the variant)\n";
		}
	};
	exportModel(gun.viewModel, [](const FitAttachment& attachment) -> const FitTagBlock& {
		return attachment.view;
	});
	exportModel(gun.worldModel, [](const FitAttachment& attachment) -> const FitTagBlock& {
		return attachment.world;
	});

	for (const FitAttachment& attachment : gun.attachments) {
		if (attachment.state == FitState::Disabled) {
			out << "disabled " << attachment.name
			    << "  (drop from the def attachments[], the statstable row and mp/attachkits.csv)\n";
		}
		if (!attachment.variant.empty()) {
			out << "variant " << attachment.name << " -> " << attachment.variant << " (tag "
			    << attachment.tag << ")\n";
		}
	}
	return out.str();
}

bool WriteFitIndex(const std::filesystem::path& fitDir, std::string& error) {
	std::vector<FitGun> guns;
	std::error_code ec;
	for (std::filesystem::directory_iterator it(fitDir, ec), end; !ec && it != end; it.increment(ec)) {
		if (!it->is_regular_file() || it->path().extension() != ".json") {
			continue;
		}
		FitGun gun;
		std::string loadError;
		if (LoadFitGun(it->path(), gun, loadError)) {
			guns.push_back(std::move(gun));
		}
	}
	std::sort(guns.begin(), guns.end(), [](const FitGun& a, const FitGun& b) {
		if (a.weaponClass != b.weaponClass) {
			return a.weaponClass < b.weaponClass;
		}
		return a.weapon < b.weapon;
	});
	std::ostringstream out;
	out << "# Attachment fit index\n\n";
	out << "Generated by the hmw-workbench Fitter from `fit\\*.json` (docs/fit-format.md). "
	       "`ok` = in-game value, `adjusted` = a fitted tag, `disabled` = not offered for the gun.\n\n";
	out << "| gun | class | view model | adjusted | disabled | last edit |\n";
	out << "|---|---|---|---|---|---|\n";
	for (const FitGun& gun : guns) {
		std::string adjusted;
		std::string disabled;
		for (const FitAttachment& attachment : gun.attachments) {
			if (attachment.state == FitState::Adjusted) {
				adjusted += (adjusted.empty() ? "" : ", ") + attachment.name;
			} else if (attachment.state == FitState::Disabled) {
				disabled += (disabled.empty() ? "" : ", ") + attachment.name;
			}
		}
		out << "| " << gun.weapon << " | " << gun.weaponClass << " | " << gun.viewModel << " | "
		    << (adjusted.empty() ? "-" : adjusted) << " | " << (disabled.empty() ? "-" : disabled)
		    << " | " << gun.saved << " |\n";
	}
	out << "\n" << guns.size() << " guns have a fit json.\n";
	std::error_code createError;
	std::filesystem::create_directories(fitDir, createError);
	std::ofstream file(fitDir / "INDEX.md", std::ios::binary | std::ios::trunc);
	if (!file) {
		error = "cannot write " + (fitDir / "INDEX.md").string();
		return false;
	}
	file << out.str();
	return true;
}

} // namespace wb::assets
