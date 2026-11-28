#pragma once

#include "core/llm_client.h"
#include "core/tool_registry.h"

#include <functional>
#include <string>
#include <vector>

namespace cutefish::eva {

struct AgentCallbacks
{
    std::function<void(const std::string& delta)> onToken;
    std::function<void(const std::string& toolName, const cutefish::base::json::Value& args)> onToolCall;
    std::function<void(const std::string& toolName, const ToolResult& result)> onToolResult;
    ApprovalHandler approveTool;
};

// Multi-turn ReAct / tool-calling agent session with multilingual & vision support.
class AgentSession
{
public:
    AgentSession(ToolRegistry& tools, LlmCompletionFn llm);

    void setLanguage(std::string language); // e.g. "auto", "en", "hi", "ja", "es"
    const std::string& language() const { return m_language; }

    void reset();
    const std::vector<ChatMessage>& history() const { return m_history; }

    // Runs up to maxSteps of LLM -> tool-call -> observation -> LLM.
    std::string runTurn(const std::string& userInput,
                        const AgentCallbacks& callbacks = {},
                        int maxSteps = 5,
                        const std::vector<std::string>& imagePaths = {});

private:
    ToolRegistry& m_tools;
    LlmCompletionFn m_llm;
    std::string m_language = "auto";
    std::vector<ChatMessage> m_history;
};

} // namespace cutefish::eva
