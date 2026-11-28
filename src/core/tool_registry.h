#pragma once

#include "base/json.h"

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace cutefish::eva {

enum class PermissionLevel {
    ReadOnly,    // Safe to run automatically (e.g. list files, system info)
    SystemState, // Modifies desktop/system settings
    Destructive, // Executes arbitrary commands or deletes/writes files
};

struct ToolSpec
{
    std::string name;
    std::string description;
    PermissionLevel permission = PermissionLevel::ReadOnly;
    std::vector<std::string> parameters; // parameter names for prompt schema
};

struct ToolResult
{
    bool ok = false;
    std::string output;
    std::string error;
};

using ToolHandler = std::function<ToolResult(const cutefish::base::json::Value& args)>;

// Requests user approval for non-ReadOnly tools. Return true to allow.
using ApprovalHandler = std::function<bool(const ToolSpec& spec, const cutefish::base::json::Value& args)>;

class ToolRegistry
{
public:
    void registerTool(ToolSpec spec, ToolHandler handler);
    std::optional<ToolSpec> findTool(const std::string& name) const;
    std::vector<ToolSpec> listTools() const;

    // Generates a concise tool-schema prompt block for local LLMs.
    std::string buildSystemPromptSection() const;

    ToolResult execute(const std::string& name,
                       const cutefish::base::json::Value& args,
                       const ApprovalHandler& approvalHandler = nullptr) const;

private:
    struct Entry
    {
        ToolSpec spec;
        ToolHandler handler;
    };
    std::vector<Entry> m_entries;
    std::unordered_map<std::string, size_t> m_index;
};

} // namespace cutefish::eva
