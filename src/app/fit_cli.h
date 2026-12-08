#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "app/settings.h"

namespace wb {

namespace commands {
class Workbench;
}

// Data-only Fitter commands (no renderer, no window): list, export, show, move, disable, enable,
// selftest. `args` are the words after the command on the command line.
int RunFitDataCommand(const Settings& settings, const std::filesystem::path& exeDir,
                      const std::vector<std::filesystem::path>& roots, const std::string& command,
                      const std::vector<std::string>& args);

// -fit-apply <ref>: applies the saved tag values to the loaded weapon (view or world model) and
// mounts every non-disabled attachment that has a model. Used by -screenshot and by the Fitter.
bool ApplyFitToWorkbench(commands::Workbench& workbench, const Settings& settings,
                         const std::filesystem::path& exeDir, const std::string& ref,
                         std::string& summary, std::string& error);

} // namespace wb
