# Cutefish EVA (`cutefish-EVA`)

OS-native AI agent for Cutefish OS, built in C++20 on `Cutefish::ToolkitBase` and `cutefish-aistudio`.

## Features (Phase 3)
- **Tool Registry & Permission Gate (`src/core/tool_registry.*`):** Categorizes tools as `ReadOnly`, `SystemState`, or `Destructive` with explicit user-approval hooks.
- **Built-in OS Tools (`src/core/os_tools.cpp`):** `system_info`, `list_files`, `read_file`, and approval-gated `run_command`.
- **ReAct Agent Loop (`src/core/agent_session.*`):** Multi-step tool-calling loop wired to `HttpLlmClient` (`127.0.0.1:11434`).
- **CLI (`cutefish-eva-cli`) & optional `Cutefish::Toolkit` GUI (`cutefish-eva-gui`).**

## Build & Test

```bash
cmake -G Ninja -B build
cmake --build build
ctest --test-dir build --output-on-failure
```
# cutefish-EVA
