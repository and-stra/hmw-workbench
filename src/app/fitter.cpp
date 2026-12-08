#include "app/application.h"

#include "app/fit_math.h"
#include "app/fitter.h"
#include "app/settings.h"
#include "assets/attachment.h"
#include "assets/fit_data.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include <imgui.h>
#include <ImGuizmo.h>

namespace wb {
namespace {

constexpr float kMmPerInch = 25.4f;

std::string ToLower(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(),
	               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return text;
}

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

// R = Rz(yaw) * Ry(pitch) * Rx(roll); the inverse decomposition below uses the same convention,
// so a quaternion round-trips exactly (checked by -fit-selftest).

const commands::TagEditInfo* FindTag(const commands::Workbench& workbench, const std::string& name) {
	if (name.empty()) {
		return nullptr;
	}
	const std::vector<commands::TagEditInfo> tags = workbench.EditableTags();
	for (const commands::TagEditInfo& tag : tags) {
		if (tag.name == name) {
			return &tag;
		}
	}
	return nullptr;
}

int ClassOrder(const std::string& weaponClass) {
	if (weaponClass == "weapon_assault") return 0;
	if (weaponClass == "weapon_smg") return 1;
	if (weaponClass == "weapon_sniper") return 2;
	if (weaponClass == "weapon_heavy") return 3;
	if (weaponClass == "weapon_shotgun") return 4;
	if (weaponClass == "weapon_pistol") return 5;
	if (weaponClass == "weapon_secondary_machine_pistol") return 6;
	if (weaponClass == "weapon_secondary_shotgun") return 7;
	if (weaponClass == "weapon_projectile") return 8;
	if (weaponClass == "weapon_melee") return 9;
	return 10;
}

bool Contains(const std::vector<std::string>& list, const std::string& value) {
	return std::find(list.begin(), list.end(), value) != list.end();
}

void Erase(std::vector<std::string>& list, const std::string& value) {
	list.erase(std::remove(list.begin(), list.end(), value), list.end());
}

bool SameBlock(const assets::FitTagBlock& a, const assets::FitTagBlock& b) {
	return a.model == b.model && a.tagState == b.tagState && a.parent == b.parent &&
	       a.hasFitted == b.hasFitted && a.hasOriginal == b.hasOriginal &&
	       (!a.hasFitted || assets::SameTransform(a.fitted, b.fitted)) &&
	       (!a.hasOriginal || assets::SameTransform(a.original, b.original));
}

bool SameGun(const assets::FitGun& a, const assets::FitGun& b) {
	if (a.attachments.size() != b.attachments.size()) {
		return false;
	}
	for (std::size_t i = 0; i < a.attachments.size(); ++i) {
		const assets::FitAttachment& left = a.attachments[i];
		const assets::FitAttachment& right = b.attachments[i];
		if (left.name != right.name || left.state != right.state || left.note != right.note ||
		    left.tag != right.tag || left.variant != right.variant ||
		    !SameBlock(left.view, right.view) || !SameBlock(left.world, right.world)) {
			return false;
		}
	}
	return true;
}

} // namespace

void Application::FitLoadTables() {
	if (fitter_.tablesLoaded) {
		return;
	}
	const std::filesystem::path deployed = ResolvePath(exeDir_, settings_.cacTables);
	const std::filesystem::path stock = ResolvePath(exeDir_, settings_.stockTables);
	const std::filesystem::path localize = ResolvePath(exeDir_, settings_.localizeFile);
	assets::CacTable table;
	std::string error;
	if (!assets::LoadCacTable(workbench_.Roots(), deployed, stock, localize, table, error)) {
		fitter_.tableError = error;
		return;
	}
	fitter_.table = std::move(table);
	fitter_.tablesLoaded = true;
	fitter_.tableError.clear();
}

void Application::FitOpenGun(const std::string& ref) {
	FitLoadTables();
	if (!fitter_.tablesLoaded) {
		fitter_.status = "CAC tables: " + fitter_.tableError;
		return;
	}
	const assets::CacWeapon* weapon = nullptr;
	for (const assets::CacWeapon& candidate : fitter_.table.weapons) {
		if (candidate.ref == ref) {
			weapon = &candidate;
			break;
		}
	}
	if (weapon == nullptr) {
		fitter_.status = "unknown gun " + ref;
		return;
	}
	if (!weapon->reason.empty() || !weapon->defFound) {
		fitter_.status = ref + ": " + (weapon->reason.empty() ? "cannot open" : weapon->reason);
		return;
	}

	assets::FitGun gun;
	const std::filesystem::path fitDir = ResolvePath(exeDir_, settings_.fitDir);
	const std::filesystem::path path = assets::FitGunPath(fitDir, ref);
	const bool existed = std::filesystem::exists(path);
	std::string error;
	if (existed) {
		if (!assets::LoadFitGun(path, gun, error)) {
			fitter_.status = error;
			return;
		}
	} else {
		if (!assets::PrefillFitGun(workbench_.Roots(), fitter_.table, *weapon, gun, error)) {
			fitter_.status = "prefill " + ref + ": " + error;
			return;
		}
	}

	// Merge attachments the def gained since the json was written (and drop nothing: the user's
	// notes and disabled flags stay).
	assets::FitGun fresh;
	if (assets::PrefillFitGun(workbench_.Roots(), fitter_.table, *weapon, fresh, error)) {
		for (const assets::FitAttachment& entry : fresh.attachments) {
			if (assets::FindFitAttachment(gun, entry.name) == nullptr) {
				gun.attachments.push_back(entry);
			}
		}
	}
	gun.weapon = weapon->ref;
	gun.weaponDef = weapon->def;
	gun.weaponClass = weapon->weaponClass;
	gun.viewModel = weapon->viewModel;
	gun.worldModel = weapon->worldModel;
	assets::MarkDefAttachments(gun, *weapon);

	fitter_.selectedGun = ref;
	fitter_.gun = std::move(gun);
	fitter_.gunPath = path;
	fitter_.gunLoaded = true;
	fitter_.world = false;
	fitter_.firstPerson = false;
	fitter_.ads = false;
	fitter_.selectedAttachment.clear();
	fitter_.mounted.clear();
	fitter_.undo.clear();
	fitter_.dirty = false;
	fitter_.editValid = false;
	std::snprintf(fitter_.note, sizeof(fitter_.note), "%s", "");
	fitter_.status = std::string(existed ? "opened " : "created ") + ref + " (" +
	                 std::to_string(fitter_.gun.attachments.size()) + " attachments)";
	if (!existed) {
		FitSave(true);
	}
	FitReloadScene();
}

void Application::FitReloadScene() {
	if (!fitter_.gunLoaded) {
		return;
	}
	std::string error;
	if (!workbench_.LoadWeapon(fitter_.gun.weaponDef, "", fitter_.firstPerson, error, fitter_.world)) {
		fitter_.status = "load " + fitter_.gun.weaponDef + ": " + error;
		return;
	}
	FitApplyToDocument();
	workbench_.SetRestPose(fitter_.world);
	workbench_.SetShowReticles(fitter_.reticles);
	// Re-mount what was mounted before the reload (attachment names survive the weapon load).
	for (const std::string& name : fitter_.mounted) {
		std::string attachError;
		if (!workbench_.Attach(name, attachError)) {
			fitter_.status = "mount " + name + ": " + attachError;
		}
	}
	if (fitter_.firstPerson) {
		workbench_.SetViewMode(commands::ViewMode::FirstPerson);
	} else {
		workbench_.SetViewMode(commands::ViewMode::Orbit);
		workbench_.FrameCamera();
	}
	workbench_.SetAds(fitter_.ads);
	fitter_.editValid = false;
}

void Application::FitApplyToDocument() {
	if (!fitter_.gunLoaded) {
		return;
	}
	// One value per tag: the selected attachment wins, then an adjusted one, otherwise the first
	// non-disabled one (an attachment can share its tag with another, e.g. reflex and reflexmwr).
	std::map<std::string, const assets::FitAttachment*> planned;
	std::map<std::string, assets::FitTransform> transforms;
	std::map<std::string, int> priority;
	for (const assets::FitAttachment& attachment : fitter_.gun.attachments) {
		if (attachment.state == assets::FitState::Disabled || attachment.tag.empty()) {
			continue;
		}
		const assets::FitTagBlock& block = fitter_.world ? attachment.world : attachment.view;
		if (!block.hasFitted) {
			continue;
		}
		const int rank = attachment.name == fitter_.selectedAttachment
		                     ? 2
		                     : (attachment.state == assets::FitState::Adjusted ? 1 : 0);
		const auto found = priority.find(attachment.tag);
		if (found != priority.end() && found->second > rank) {
			continue;
		}
		priority[attachment.tag] = rank;
		planned[attachment.tag] = &attachment;
		transforms[attachment.tag] = block.fitted;
	}
	for (const auto& [tag, transform] : transforms) {
		std::string error;
		if (FindTag(workbench_, tag) != nullptr) {
			if (!workbench_.MoveTagLocal(tag, transform.pos, transform.rot, error)) {
				fitter_.status = "move " + tag + ": " + error;
			}
		} else {
			const assets::FitAttachment* attachment = planned[tag];
			const assets::FitTagBlock& block = fitter_.world ? attachment->world : attachment->view;
			if (!workbench_.AddTag(tag, block.parent, "", transform.pos, transform.rot, error)) {
				fitter_.status = "add " + tag + ": " + error;
			}
		}
	}
}

void Application::FitRefreshEdit() {
	fitter_.editValid = false;
	if (!fitter_.gunLoaded || fitter_.selectedAttachment.empty()) {
		return;
	}
	const assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, fitter_.selectedAttachment);
	if (attachment == nullptr) {
		return;
	}
	const assets::FitTagBlock& block = fitter_.world ? attachment->world : attachment->view;
	assets::FitTransform transform{};
	if (block.hasFitted) {
		transform = block.fitted;
	}
	if (const commands::TagEditInfo* tag = FindTag(workbench_, attachment->tag)) {
		transform.pos = tag->localPos;
		transform.rot = tag->localQuat;
	}
	fitter_.editPosMm = {transform.pos.x * kMmPerInch, transform.pos.y * kMmPerInch,
	                     transform.pos.z * kMmPerInch};
	fitter_.editEulerDeg = EulerDegFromQuat(transform.rot);
	fitter_.editValid = true;
}

void Application::FitSelectAttachment(const std::string& name) {
	if (!fitter_.gunLoaded) {
		return;
	}
	fitter_.selectedAttachment = name;
	const assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, name);
	if (attachment == nullptr) {
		return;
	}
	std::snprintf(fitter_.note, sizeof(fitter_.note), "%s", attachment->note.c_str());
	selectedTag_ = attachment->tag;
	showGizmo_ = true;
	if (attachment->state != assets::FitState::Disabled && !Contains(fitter_.mounted, name)) {
		std::string error;
		if (workbench_.Attach(name, error)) {
			fitter_.mounted.push_back(name);
		} else {
			fitter_.status = "mount " + name + ": " + error;
		}
	}
	FitApplyToDocument();
	FitRefreshEdit();
}

void Application::FitSetState(assets::FitState state) {
	if (!fitter_.gunLoaded || fitter_.selectedAttachment.empty()) {
		return;
	}
	assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, fitter_.selectedAttachment);
	if (attachment == nullptr) {
		return;
	}
	FitPushUndo();
	attachment->state = state;
	if (state == assets::FitState::Ok) {
		// Reset both models to the in-game value. A tag the build adds has no in-game value.
		bool reset = false;
		for (assets::FitTagBlock* block : {&attachment->view, &attachment->world}) {
			if (block->hasOriginal) {
				block->fitted = block->original;
				block->hasFitted = true;
				reset = true;
			}
		}
		if (!reset) {
			attachment->state = assets::FitState::Adjusted;
			fitter_.status = fitter_.selectedAttachment + ": added tag, use adjusted";
		}
		FitApplyToDocument();
	}
	if (state == assets::FitState::Disabled) {
		workbench_.Detach(fitter_.selectedAttachment);
		Erase(fitter_.mounted, fitter_.selectedAttachment);
	}
	fitter_.dirty = true;
	fitter_.dirtyTime = ImGui::GetTime();
	fitter_.status = fitter_.selectedAttachment + ": " + assets::FitStateName(state);
	FitRefreshEdit();
}

void Application::FitResetSelected() {
	if (!fitter_.gunLoaded || fitter_.selectedAttachment.empty()) {
		return;
	}
	assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, fitter_.selectedAttachment);
	if (attachment == nullptr) {
		return;
	}
	FitPushUndo();
	bool any = false;
	for (assets::FitTagBlock* block : {&attachment->view, &attachment->world}) {
		if (block->hasOriginal) {
			block->fitted = block->original;
			block->hasFitted = true;
			any = true;
		}
	}
	attachment->state = any ? assets::FitState::Ok : attachment->state;
	FitApplyToDocument();
	fitter_.dirty = true;
	fitter_.dirtyTime = ImGui::GetTime();
	fitter_.status = fitter_.selectedAttachment + ": reset to the in-game value";
	FitRefreshEdit();
}

void Application::FitPushUndo() {
	if (!fitter_.gunLoaded) {
		return;
	}
	if (!fitter_.undo.empty() && SameGun(fitter_.undo.back(), fitter_.gun)) {
		return;
	}
	fitter_.undo.push_back(fitter_.gun);
	if (fitter_.undo.size() > 64) {
		fitter_.undo.erase(fitter_.undo.begin());
	}
}

void Application::FitUndo() {
	if (fitter_.undo.empty()) {
		fitter_.status = "nothing to undo";
		return;
	}
	fitter_.gun = fitter_.undo.back();
	fitter_.undo.pop_back();
	fitter_.dirty = true;
	fitter_.dirtyTime = ImGui::GetTime();
	FitApplyToDocument();
	FitRefreshEdit();
	fitter_.status = "undo";
}

void Application::FitSave(bool force) {
	if (!fitter_.gunLoaded) {
		return;
	}
	if (!force && !fitter_.dirty) {
		return;
	}
	fitter_.gun.saved = assets::FitTimestamp();
	std::string error;
	if (!assets::SaveFitGun(fitter_.gunPath, fitter_.gun, error)) {
		fitter_.status = error;
		return;
	}
	const std::filesystem::path fitDir = ResolvePath(exeDir_, settings_.fitDir);
	if (!assets::WriteFitIndex(fitDir, error)) {
		fitter_.status = error;
	} else {
		fitter_.status = "saved " + fitter_.gunPath.filename().string() + " + INDEX.md";
	}
	fitter_.dirty = false;
}

void Application::FitApplyEditValue() {
	if (!fitter_.gunLoaded || fitter_.selectedAttachment.empty()) {
		return;
	}
	assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, fitter_.selectedAttachment);
	if (attachment == nullptr) {
		return;
	}
	assets::FitTagBlock& block = fitter_.world ? attachment->world : attachment->view;
	if (block.model.empty()) {
		return;
	}
	assets::FitTransform transform;
	transform.pos = {fitter_.editPosMm.x / kMmPerInch, fitter_.editPosMm.y / kMmPerInch,
	                 fitter_.editPosMm.z / kMmPerInch};
	transform.rot = QuatFromEulerDeg(fitter_.editEulerDeg);
	block.fitted = transform;
	block.hasFitted = true;
	if (block.tagState != "added") {
		block.tagState = block.hasOriginal ? "existing" : "added";
	}
	if (attachment->state != assets::FitState::Disabled) {
		attachment->state = assets::FitState::Adjusted;
	}
	std::string error;
	if (FindTag(workbench_, attachment->tag) != nullptr) {
		if (!workbench_.MoveTagLocal(attachment->tag, transform.pos, transform.rot, error)) {
			fitter_.status = error;
		}
	} else {
		if (!workbench_.AddTag(attachment->tag, block.parent, "", transform.pos, transform.rot, error)) {
			fitter_.status = error;
		}
	}
	fitter_.dirty = true;
	fitter_.dirtyTime = ImGui::GetTime();
}

void Application::FitAddTag() {
	if (!fitter_.gunLoaded || fitter_.selectedAttachment.empty()) {
		return;
	}
	assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, fitter_.selectedAttachment);
	if (attachment == nullptr || attachment->tag.empty()) {
		return;
	}
	assets::FitTagBlock& block = fitter_.world ? attachment->world : attachment->view;
	if (block.model.empty()) {
		fitter_.status = fitter_.world ? "this gun has no world model" : "this gun has no view model";
		return;
	}
	FitPushUndo();
	assets::FitTransform transform{};
	std::string parent = block.parent;
	if (block.hasFitted) {
		transform = block.fitted;
	} else {
		// Start at the nearest existing tag of the same family (tag_acog_2 -> tag_acog).
		std::vector<std::string> names;
		for (const commands::TagEditInfo& tag : workbench_.EditableTags()) {
			names.push_back(tag.name);
		}
		const std::vector<std::string> nearest = assets::NearestTags(attachment->tag, names, 1);
		if (!nearest.empty()) {
			for (const commands::TagEditInfo& tag : workbench_.EditableTags()) {
				if (tag.name == nearest.front()) {
					transform.pos = tag.localPos;
					transform.rot = tag.localQuat;
					parent = tag.parent;
					break;
				}
			}
		}
	}
	std::string error;
	if (!workbench_.AddTag(attachment->tag, parent, "", transform.pos, transform.rot, error)) {
		fitter_.status = "add " + attachment->tag + ": " + error;
		return;
	}
	block.tagState = "added";
	block.parent = parent;
	block.fitted = transform;
	block.hasFitted = true;
	attachment->state = assets::FitState::Adjusted;
	fitter_.dirty = true;
	fitter_.dirtyTime = ImGui::GetTime();
	fitter_.status = "added " + attachment->tag + " on " + block.model;
	FitRefreshEdit();
}

void Application::FitSyncFromDocument() {
	if (!fitter_.gunLoaded || fitter_.selectedAttachment.empty()) {
		return;
	}
	assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, fitter_.selectedAttachment);
	if (attachment == nullptr) {
		return;
	}
	assets::FitTagBlock& block = fitter_.world ? attachment->world : attachment->view;
	const commands::TagEditInfo* tag = FindTag(workbench_, attachment->tag);
	if (tag == nullptr) {
		return;
	}
	assets::FitTransform live;
	live.pos = tag->localPos;
	live.rot = tag->localQuat;
	if (block.hasFitted && assets::SameTransform(block.fitted, live)) {
		return;
	}
	// A gizmo drag is one undo step (pushed when the drag starts), not one per frame.
	block.fitted = live;
	block.hasFitted = true;
	if (block.tagState != "added") {
		block.tagState = block.hasOriginal ? "existing" : "added";
	}
	if (attachment->state != assets::FitState::Disabled) {
		attachment->state = assets::FitState::Adjusted;
	}
	fitter_.dirty = true;
	fitter_.dirtyTime = ImGui::GetTime();
}

void Application::FitCopyFrom(const std::string& sourceRef) {
	if (!fitter_.gunLoaded || fitter_.selectedAttachment.empty()) {
		return;
	}
	const std::filesystem::path fitDir = ResolvePath(exeDir_, settings_.fitDir);
	assets::FitGun source;
	std::string error;
	if (!assets::LoadFitGun(assets::FitGunPath(fitDir, sourceRef), source, error)) {
		fitter_.status = error;
		return;
	}
	const assets::FitAttachment* from = assets::FindFitAttachment(source, fitter_.selectedAttachment);
	if (from == nullptr) {
		fitter_.status = sourceRef + " has no " + fitter_.selectedAttachment + " fit";
		return;
	}
	assets::FitAttachment* to = assets::FindFitAttachment(fitter_.gun, fitter_.selectedAttachment);
	if (to == nullptr) {
		return;
	}
	FitPushUndo();
	struct CopiedBlock {
		assets::FitTagBlock* target;
		const assets::FitTagBlock* origin;
	};
	const CopiedBlock blocks[2] = {{&to->view, &from->view}, {&to->world, &from->world}};
	for (const CopiedBlock& entry : blocks) {
		if (entry.origin->model.empty() || !entry.origin->hasFitted) {
			continue;
		}
		entry.target->fitted = entry.origin->fitted;
		entry.target->hasFitted = true;
		entry.target->tagState = entry.origin->tagState;
		if (entry.target->parent.empty()) {
			entry.target->parent = entry.origin->parent;
		}
	}
	to->state = assets::FitState::Adjusted;
	FitApplyToDocument();
	fitter_.dirty = true;
	fitter_.dirtyTime = ImGui::GetTime();
	fitter_.status = "copied " + fitter_.selectedAttachment + " from " + sourceRef;
	FitRefreshEdit();
}

void Application::FitToggleMount(const std::string& name) {
	if (Contains(fitter_.mounted, name)) {
		workbench_.Detach(name);
		Erase(fitter_.mounted, name);
		return;
	}
	std::string error;
	if (workbench_.Attach(name, error)) {
		fitter_.mounted.push_back(name);
	} else {
		fitter_.status = "mount " + name + ": " + error;
	}
}

void Application::DrawFitterWindow() {
	if (!fitter_.visible) {
		return;
	}
	FitLoadTables();
	ImGui::SetNextWindowSize(ImVec2(660.0f, 840.0f), ImGuiCond_FirstUseEver);
	const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(mainViewport->WorkPos.x + mainViewport->WorkSize.x - 700.0f,
	                               mainViewport->WorkPos.y + 40.0f),
	                        ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("Fitter", &fitter_.visible)) {
		ImGui::End();
		return;
	}

	if (!fitter_.tablesLoaded) {
		ImGui::TextWrapped("CAC tables: %s", fitter_.tableError.c_str());
		if (ImGui::Button("Retry")) {
			fitter_.tablesLoaded = false;
			FitLoadTables();
		}
		ImGui::End();
		return;
	}

	// ---- gun list ----
	ImGui::SetNextItemWidth(-120.0f);
	ImGui::InputTextWithHint("##gun_filter", "search gun / ref / class", fitter_.gunFilter,
	                         sizeof(fitter_.gunFilter));
	ImGui::SameLine();
	if (ImGui::Button("Reload tables")) {
		fitter_.tablesLoaded = false;
		FitLoadTables();
	}
	int guns = 0;
	for (const assets::CacWeapon& weapon : fitter_.table.weapons) {
		if (weapon.isGun) {
			++guns;
		}
	}
	ImGui::TextDisabled("%zu CAC rows (%d guns), %zu attachments known", fitter_.table.weapons.size(),
	                    guns, fitter_.table.attachmentTag.size());

	const std::string filter = ToLower(fitter_.gunFilter);
	if (ImGui::BeginChild("##gun_list", ImVec2(0.0f, 230.0f), ImGuiChildFlags_Borders)) {
		std::vector<std::string> classes;
		for (const assets::CacWeapon& weapon : fitter_.table.weapons) {
			if (std::find(classes.begin(), classes.end(), weapon.weaponClass) == classes.end()) {
				classes.push_back(weapon.weaponClass);
			}
		}
		std::sort(classes.begin(), classes.end(), [](const std::string& a, const std::string& b) {
			const int orderA = ClassOrder(a);
			const int orderB = ClassOrder(b);
			return orderA != orderB ? orderA < orderB : a < b;
		});
		for (const std::string& weaponClass : classes) {
			std::vector<const assets::CacWeapon*> entries;
			for (const assets::CacWeapon& weapon : fitter_.table.weapons) {
				if (weapon.weaponClass != weaponClass) {
					continue;
				}
				if (!filter.empty() &&
				    ToLower(weapon.ref + " " + weapon.name + " " + weapon.nameKey + " " + weaponClass)
				            .find(filter) == std::string::npos) {
					continue;
				}
				entries.push_back(&weapon);
			}
			if (entries.empty()) {
				continue;
			}
			std::sort(entries.begin(), entries.end(),
			          [](const assets::CacWeapon* a, const assets::CacWeapon* b) {
				          return a->ref < b->ref;
			          });
			char header[128];
			std::snprintf(header, sizeof(header), "%s (%zu)", weaponClass.c_str(), entries.size());
			if (!ImGui::TreeNodeEx(header, ImGuiTreeNodeFlags_DefaultOpen)) {
				continue;
			}
			for (const assets::CacWeapon* weapon : entries) {
				std::string label = weapon->name.empty() ? weapon->ref : weapon->name;
				label += "  [" + weapon->ref + "]";
				if (!weapon->isGun) {
					label += "  (not a gun)";
				} else if (!weapon->reason.empty()) {
					label += "  (cannot open)";
				}
				if (ImGui::Selectable(label.c_str(), weapon->ref == fitter_.selectedGun)) {
					FitOpenGun(weapon->ref);
				}
				if (ImGui::IsItemHovered()) {
					if (!weapon->reason.empty()) {
						ImGui::SetTooltip("%s", weapon->reason.c_str());
					} else {
						ImGui::SetTooltip("%s\nview %s\nworld %s\n%zu def attachments, %zu CAC kits",
						                  weapon->def.c_str(), weapon->viewModel.c_str(),
						                  weapon->worldModel.empty() ? "(none)" : weapon->worldModel.c_str(),
						                  weapon->defAttachments.size(), weapon->cacAttachments.size());
					}
				}
			}
			ImGui::TreePop();
		}
	}
	ImGui::EndChild();

	if (!fitter_.gunLoaded) {
		if (!fitter_.status.empty()) {
			ImGui::TextWrapped("%s", fitter_.status.c_str());
		}
		ImGui::End();
		return;
	}

	// ---- gun header + view controls ----
	ImGui::SeparatorText((fitter_.gun.weapon + "  " + fitter_.gun.weaponClass).c_str());
	ImGui::TextDisabled("def %s | view %s | world %s", fitter_.gun.weaponDef.c_str(),
	                    fitter_.gun.viewModel.c_str(),
	                    fitter_.gun.worldModel.empty() ? "(none)" : fitter_.gun.worldModel.c_str());
	bool world = fitter_.world;
	if (ImGui::RadioButton("View model", !world)) {
		fitter_.world = false;
		FitReloadScene();
	}
	ImGui::SameLine();
	if (ImGui::RadioButton("World model", world)) {
		fitter_.world = true;
		FitReloadScene();
	}
	ImGui::SameLine();
	bool firstPerson = fitter_.firstPerson;
	if (ImGui::Checkbox("First person", &firstPerson)) {
		fitter_.firstPerson = firstPerson;
		workbench_.SetViewMode(firstPerson ? commands::ViewMode::FirstPerson : commands::ViewMode::Orbit);
		if (!firstPerson) {
			workbench_.FrameCamera();
		}
	}
	ImGui::SameLine();
	bool ads = fitter_.ads;
	if (ImGui::Checkbox("ADS", &ads)) {
		fitter_.ads = ads;
		workbench_.SetAds(ads);
	}
	ImGui::SameLine();
	if (ImGui::Button("Frame")) {
		workbench_.FrameCamera();
	}
	ImGui::SameLine();
	bool hidePlaceholders = workbench_.HidePlaceholderSurfaces();
	if (ImGui::Checkbox("Hide placeholders", &hidePlaceholders)) {
		workbench_.SetHidePlaceholderSurfaces(hidePlaceholders);
	}
	ImGui::SameLine();
	bool reticles = fitter_.reticles;
	if (ImGui::Checkbox("Reticles", &reticles)) {
		fitter_.reticles = reticles;
		workbench_.SetShowReticles(reticles);
	}

	// ---- attachment list ----
	ImGui::SeparatorText("Attachments (weapon def attachments[] + CAC kits)");
	if (ImGui::BeginChild("##fit_attachments", ImVec2(0.0f, 220.0f), ImGuiChildFlags_Borders)) {
		for (const assets::FitAttachment& attachment : fitter_.gun.attachments) {
			ImGui::PushID(attachment.name.c_str());
			bool mounted = Contains(fitter_.mounted, attachment.name);
			if (ImGui::Checkbox("##mount", &mounted)) {
				FitToggleMount(attachment.name);
			}
			ImGui::SameLine();
			const char* state = assets::FitStateName(attachment.state);
			ImVec4 color(0.75f, 0.85f, 0.75f, 1.0f);
			if (attachment.state == assets::FitState::Adjusted) {
				color = ImVec4(1.0f, 0.78f, 0.35f, 1.0f);
			} else if (attachment.state == assets::FitState::Disabled) {
				color = ImVec4(0.9f, 0.4f, 0.4f, 1.0f);
			}
			ImGui::TextColored(color, "%-8s", state);
			ImGui::SameLine();
			std::string label = attachment.name;
			if (!attachment.tag.empty()) {
				label += "  " + attachment.tag;
			} else {
				label += "  (no model)";
			}
			if (!attachment.inDef) {
				label += "  (CAC kit only)";
			}
			if (attachment.view.tagState == "missing" && attachment.world.tagState == "missing" &&
			    !attachment.tag.empty()) {
				label += "  (tag missing)";
			}
			if (ImGui::Selectable(label.c_str(), attachment.name == fitter_.selectedAttachment)) {
				FitSelectAttachment(attachment.name);
			}
			ImGui::PopID();
		}
	}
	ImGui::EndChild();

	// ---- selected attachment ----
	if (fitter_.selectedAttachment.empty()) {
		ImGui::TextDisabled("Pick an attachment to mount and fit it.");
	} else {
		assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, fitter_.selectedAttachment);
		if (attachment != nullptr) {
			FitSyncFromDocument();
			if (!ImGui::IsAnyItemActive()) {
				FitRefreshEdit();
			}
			ImGui::SeparatorText(fitter_.selectedAttachment.c_str());
			if (ImGui::Button("ok (in-game)")) {
				FitSetState(assets::FitState::Ok);
			}
			ImGui::SameLine();
			if (ImGui::Button("adjusted")) {
				FitSetState(assets::FitState::Adjusted);
			}
			ImGui::SameLine();
			if (ImGui::Button("disabled")) {
				FitSetState(assets::FitState::Disabled);
			}
			ImGui::SameLine();
			if (ImGui::Button("Undo")) {
				FitUndo();
			}
			ImGui::SameLine();
			if (ImGui::Button("Reset")) {
				FitResetSelected();
			}

			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::InputTextWithHint("##note", "note (optional)", fitter_.note, sizeof(fitter_.note))) {
				attachment->note = fitter_.note;
				fitter_.dirty = true;
				fitter_.dirtyTime = ImGui::GetTime();
			}

			assets::FitTagBlock& block = fitter_.world ? attachment->world : attachment->view;
			if (block.model.empty()) {
				ImGui::TextColored(ImVec4(0.9f, 0.6f, 0.3f, 1.0f), "this gun has no %s model",
				                   fitter_.world ? "world" : "view");
			} else {
				ImGui::Text("model %s | tag %s | %s | parent %s", block.model.c_str(),
				            attachment->tag.empty() ? "(unknown)" : attachment->tag.c_str(),
				            block.tagState.c_str(), block.parent.empty() ? "(root)" : block.parent.c_str());
				if (attachment->tag.empty()) {
					ImGui::TextColored(ImVec4(0.9f, 0.6f, 0.3f, 1.0f),
					                   "no mount tag known for this attachment (no model in the dumps)");
				} else if (block.tagState == "missing") {
					ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f),
					                   "the model has no %s yet", attachment->tag.c_str());
					ImGui::SameLine();
					if (ImGui::Button("Add tag")) {
						FitAddTag();
					}
				}
				float position[3] = {fitter_.editPosMm.x, fitter_.editPosMm.y, fitter_.editPosMm.z};
				ImGui::SetNextItemWidth(-FLT_MIN);
				if (ImGui::DragFloat3("position (mm)", position, fitter_.stepMm, -5000.0f, 5000.0f,
				                      "%.2f")) {
					fitter_.editPosMm = {position[0], position[1], position[2]};
					FitApplyEditValue();
				}
				if (ImGui::IsItemActivated()) {
					FitPushUndo();
				}
				float rotation[3] = {fitter_.editEulerDeg.x, fitter_.editEulerDeg.y,
				                     fitter_.editEulerDeg.z};
				ImGui::SetNextItemWidth(-FLT_MIN);
				if (ImGui::DragFloat3("rotation (deg)", rotation, fitter_.stepDeg, -180.0f, 180.0f,
				                      "%.2f")) {
					fitter_.editEulerDeg = {rotation[0], rotation[1], rotation[2]};
					FitApplyEditValue();
				}
				if (ImGui::IsItemActivated()) {
					FitPushUndo();
				}
				ImGui::SetNextItemWidth(120.0f);
				ImGui::DragFloat("step mm", &fitter_.stepMm, 0.1f, 0.1f, 100.0f, "%.1f");
				ImGui::SameLine();
				ImGui::SetNextItemWidth(120.0f);
				ImGui::DragFloat("step deg", &fitter_.stepDeg, 0.1f, 0.1f, 45.0f, "%.1f");
				if (block.hasOriginal) {
					ImGui::TextDisabled("in-game: pos %.3f %.3f %.3f in (%.1f %.1f %.1f mm)", block.original.pos.x,
					                    block.original.pos.y, block.original.pos.z,
					                    block.original.pos.x * kMmPerInch, block.original.pos.y * kMmPerInch,
					                    block.original.pos.z * kMmPerInch);
				} else {
					ImGui::TextDisabled("in-game: no such tag (the build adds it)");
				}
			}

			// copy a fit from another gun
			ImGui::SetNextItemWidth(-160.0f);
			if (ImGui::BeginCombo("##copy_from", fitter_.copyFrom[0] ? fitter_.copyFrom : "copy fit from...")) {
				std::error_code ec;
				const std::filesystem::path fitDir = ResolvePath(exeDir_, settings_.fitDir);
				for (std::filesystem::directory_iterator it(fitDir, ec), end; !ec && it != end;
				     it.increment(ec)) {
					if (!it->is_regular_file() || it->path().extension() != ".json") {
						continue;
					}
					const std::string ref = it->path().stem().string();
					if (ref == fitter_.gun.weapon) {
						continue;
					}
					if (ImGui::Selectable(ref.c_str(), ref == fitter_.copyFrom)) {
						std::snprintf(fitter_.copyFrom, sizeof(fitter_.copyFrom), "%s", ref.c_str());
						FitCopyFrom(ref);
					}
				}
				ImGui::EndCombo();
			}
			ImGui::SameLine();
			if (ImGui::Button("Copy")) {
				if (fitter_.copyFrom[0]) {
					FitCopyFrom(fitter_.copyFrom);
				} else {
					fitter_.status = "pick a source gun first";
				}
			}
		}
	}

	ImGui::Separator();
	bool autoSave = fitter_.autoSave;
	if (ImGui::Checkbox("Autosave", &autoSave)) {
		fitter_.autoSave = autoSave;
	}
	ImGui::SameLine();
	if (ImGui::Button("Save now")) {
		FitSave(true);
	}
	ImGui::SameLine();
	if (ImGui::Button("Export (zone build)")) {
		ImGui::SetClipboardText(assets::ExportFitGun(fitter_.gun).c_str());
		fitter_.status = "zone-build export copied to the clipboard";
	}
	ImGui::TextDisabled("%s%s", fitter_.gunPath.string().c_str(), fitter_.dirty ? "  *unsaved*" : "");
	if (!fitter_.status.empty()) {
		ImGui::TextWrapped("%s", fitter_.status.c_str());
	}

	// Autosave after 1 s idle; the undo step of a gizmo drag is pushed on the first frame of the drag.
	if (ImGuizmo::IsUsing() && !fitter_.gizmoUsing) {
		FitPushUndo();
	}
	fitter_.gizmoUsing = ImGuizmo::IsUsing();
	if (fitter_.dirty && fitter_.autoSave && ImGui::GetTime() - fitter_.dirtyTime > 1.0) {
		FitSave(false);
	}

	ImGui::End();
}

int Application::RunFitSelfTest() {
	int failures = 0;
	const auto check = [&failures](bool ok, const std::string& what) {
		std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
		if (!ok) {
			++failures;
		}
	};

	FitLoadTables();
	check(fitter_.tablesLoaded, "CAC tables load (" + fitter_.tableError + ")");
	FitOpenGun("h2_m4");
	check(fitter_.gunLoaded, "open h2_m4 (" + fitter_.status + ")");
	FitSelectAttachment("reflexmwr");
	assets::FitAttachment* attachment = assets::FindFitAttachment(fitter_.gun, "reflexmwr");
	check(attachment != nullptr && attachment->view.hasFitted,
	      "reflexmwr is prefilled with the in-game view value");
	if (attachment != nullptr && attachment->view.hasFitted) {
		FitResetSelected();
		const float originalZ = attachment->view.fitted.pos.z;
		FitRefreshEdit();
		fitter_.editPosMm.z += 5.0f;
		FitApplyEditValue();
		check(std::abs(attachment->view.fitted.pos.z - (originalZ + 5.0f / kMmPerInch)) < 1.0e-3f,
		      "move +5 mm writes the fitted value");
		check(attachment->state == assets::FitState::Adjusted, "move sets the state to adjusted");
		const float expected = attachment->view.fitted.pos.z;
		FitSave(true);
		FitOpenGun("h2_m4");
		const assets::FitAttachment* again = assets::FindFitAttachment(fitter_.gun, "reflexmwr");
		check(again != nullptr && std::abs(again->view.fitted.pos.z - expected) < 1.0e-4f,
		      "reopen: the view value round trips");
		check(again != nullptr && again->state == assets::FitState::Adjusted,
		      "reopen: the state is still adjusted");
		const commands::TagEditInfo* tag = FindTag(workbench_, "tag_reflex");
		check(tag != nullptr && std::abs(tag->localPos.z - expected) < 1.0e-4f,
		      "reopen: the scene tag matches the json");
		fitter_.world = true;
		FitReloadScene();
		const commands::TagEditInfo* worldTag = FindTag(workbench_, "tag_reflex");
		const assets::FitAttachment* worldAttachment = assets::FindFitAttachment(fitter_.gun, "reflexmwr");
		std::printf("  world tag %s z %.4f | json world z %.4f | model %s\n",
		            worldTag == nullptr ? "(none)" : "tag_reflex",
		            worldTag == nullptr ? 0.0f : worldTag->localPos.z,
		            worldAttachment == nullptr || !worldAttachment->world.hasFitted
		                ? 0.0f
		                : worldAttachment->world.fitted.pos.z,
		            workbench_.EditableModelName().c_str());
		check(worldTag != nullptr && worldAttachment != nullptr && worldAttachment->world.hasFitted &&
		          std::abs(worldTag->localPos.z - worldAttachment->world.fitted.pos.z) < 1.0e-4f,
		      "world model applies its own (unchanged) value");
		fitter_.world = false;
		FitReloadScene();
	}

	FitSelectAttachment("reflexmwr");
	FitSetState(assets::FitState::Disabled);
	FitSave(true);
	FitOpenGun("h2_m4");
	const assets::FitAttachment* disabled = assets::FindFitAttachment(fitter_.gun, "reflexmwr");
	check(disabled != nullptr && disabled->state == assets::FitState::Disabled,
	      "reopen: disabled stays disabled");
	std::ifstream indexFile(ResolvePath(exeDir_, settings_.fitDir) / "INDEX.md");
	const std::string indexText((std::istreambuf_iterator<char>(indexFile)),
	                            std::istreambuf_iterator<char>());
	check(indexText.find("h2_m4") != std::string::npos &&
	          indexText.find("reflexmwr") != std::string::npos,
	      "INDEX.md lists the gun and the disabled attachment");

	// Leave the test gun at its in-game values again.
	FitSelectAttachment("reflexmwr");
	FitResetSelected();
	FitSave(true);

	// Every openable CAC gun must open in the Fitter (the same path the UI uses).
	int opened = 0;
	int failed = 0;
	for (const assets::CacWeapon& weapon : fitter_.table.weapons) {
		if (!weapon.isGun || !weapon.reason.empty() || !weapon.defFound) {
			continue;
		}
		FitOpenGun(weapon.ref);
		if (fitter_.gunLoaded && fitter_.selectedGun == weapon.ref) {
			++opened;
		} else {
			++failed;
			std::printf("FAIL open %s: %s\n", weapon.ref.c_str(), fitter_.status.c_str());
		}
	}
	check(failed == 0, "every openable CAC gun opens (" + std::to_string(opened) + " opened, " +
	                       std::to_string(failed) + " failed)");
	return failures;
}

} // namespace wb
