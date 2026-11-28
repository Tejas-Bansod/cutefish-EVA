#pragma once

#include "core/tool_registry.h"

namespace cutefish::eva {

// Registers built-in OS tools:
//   - system_info (ReadOnly)
//   - list_files (ReadOnly)
//   - read_file (ReadOnly)
//   - run_command (Destructive)
void registerBuiltinOsTools(ToolRegistry& registry);

} // namespace cutefish::eva
