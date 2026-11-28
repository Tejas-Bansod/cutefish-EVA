#include "core/tool_registry.h"

#include <sstream>

namespace json = cutefish::base::json;

namespace cutefish::eva {

void ToolRegistry::registerTool(ToolSpec spec, ToolHandler handler)
{
    if (auto it = m_index.find(spec.name); it != m_index.end()) {
        m_entries[it->second] = Entry{std::move(spec), std::move(handler)};
        return;
    }
    m_index[spec.name] = m_entries.size();
    m_entries.push_back(Entry{std::move(spec), std::move(handler)});
}

std::optional<ToolSpec> ToolRegistry::findTool(const std::string& name) const
{
    if (auto it = m_index.find(name); it != m_index.end())
        return m_entries[it->second].spec;
    return std::nullopt;
}

std::vector<ToolSpec> ToolRegistry::listTools() const
{
    std::vector<ToolSpec> out;
    out.reserve(m_entries.size());
    for (const auto& e : m_entries)
        out.push_back(e.spec);
    return out;
}

std::string ToolRegistry::buildSystemPromptSection() const
{
    std::ostringstream oss;
    oss << "RULES:\n"
        << "1. For normal greetings, chat, or general knowledge questions (e.g. 'hello', 'who is the CEO of Google'), reply directly in plain text WITHOUT calling any tool.\n"
        << "2. ONLY call a tool when the user explicitly asks to inspect files/folders, open a file/app, check system info, or run a command. Never guess file contents.\n"
        << "3. To call a tool, reply ONLY with a single JSON object:\n"
        << "User: list files in /home/tejas/Music\n"
        << R"(Assistant: {"tool":"list_files","arguments":{"path":"/home/tejas/Music"}})" << "\n"
        << "User: open chrome browser\n"
        << R"(Assistant: {"tool":"launch_app","arguments":{"app":"chrome"}})" << "\n"
        << "User: hello\n"
        << "Assistant: Hello! How can I help you today?\n\n"
        << "Available tools:\n";
    for (const auto& e : m_entries) {
        oss << "- " << e.spec.name << ": " << e.spec.description << " (params: ";
        for (size_t i = 0; i < e.spec.parameters.size(); ++i) {
            if (i > 0)
                oss << ", ";
            oss << e.spec.parameters[i];
        }
        oss << ")\n";
    }
    return oss.str();
}

ToolResult ToolRegistry::execute(const std::string& name,
                                 const json::Value& args,
                                 const ApprovalHandler& approvalHandler) const
{
    auto it = m_index.find(name);
    if (it == m_index.end())
        return {false, "", "Unknown tool: " + name};

    const Entry& entry = m_entries[it->second];
    if (entry.spec.permission != PermissionLevel::ReadOnly) {
        if (!approvalHandler || !approvalHandler(entry.spec, args))
            return {false, "", "Tool execution denied by user: " + name};
    }

    return entry.handler(args);
}

} // namespace cutefish::eva
