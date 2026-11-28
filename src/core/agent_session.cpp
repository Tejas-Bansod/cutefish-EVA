#include "core/agent_session.h"

#include "base/json.h"

#include <optional>
#include <string>

namespace json = cutefish::base::json;

namespace cutefish::eva {

namespace {

struct ParsedToolCall
{
    std::string tool;
    json::Value arguments;
};

std::optional<ParsedToolCall> tryParseToolCall(const std::string& text)
{
    size_t start = text.find('{');
    size_t end = text.rfind('}');
    if (start == std::string::npos || end == std::string::npos || end <= start)
        return std::nullopt;

    auto parsed = json::Value::parse(text.substr(start, end - start + 1));
    if (!parsed || !parsed->isObject())
        return std::nullopt;

    std::string tool = (*parsed)["tool"].toString();
    if (tool.empty())
        return std::nullopt;

    json::Value args = (*parsed)["arguments"];
    if (args.isNull())
        args = json::Value::object();

    return ParsedToolCall{std::move(tool), std::move(args)};
}

} // namespace

AgentSession::AgentSession(ToolRegistry& tools, LlmCompletionFn llm)
    : m_tools(tools)
    , m_llm(std::move(llm))
{
    reset();
}

void AgentSession::setLanguage(std::string language)
{
    m_language = language.empty() ? "auto" : std::move(language);
    reset();
}

void AgentSession::reset()
{
    m_history.clear();
    std::string langRule = (m_language == "auto")
        ? "Reply in the same language as the user's message."
        : ("Always reply in language code '" + m_language + "'.");
    m_history.push_back(ChatMessage{
        "system",
        "You are EVA, the native multimodal AI assistant for Cutefish OS.\n" +
            langRule + "\n" + m_tools.buildSystemPromptSection(),
        {},
    });
}

std::string AgentSession::runTurn(const std::string& userInput,
                                  const AgentCallbacks& callbacks,
                                  int maxSteps,
                                  const std::vector<std::string>& imagePaths)
{
    // Keep system prompt + recent turns so small local models stay focused.
    constexpr size_t kMaxHistory = 9; // 1 system + 8 recent messages
    if (m_history.size() > kMaxHistory) {
        m_history.erase(m_history.begin() + 1,
                        m_history.begin() + static_cast<std::ptrdiff_t>(m_history.size() - (kMaxHistory - 1)));
    }
    m_history.push_back(ChatMessage{"user", userInput, imagePaths});

    for (int step = 0; step < maxSteps; ++step) {
        LlmResponse resp = m_llm(m_history, nullptr);
        if (!resp.ok) {
            std::string err = "Error: " + resp.error;
            if (callbacks.onToken)
                callbacks.onToken(err);
            return err;
        }

        if (auto call = tryParseToolCall(resp.content)) {
            m_history.push_back(ChatMessage{"assistant", resp.content, {}});
            if (callbacks.onToolCall)
                callbacks.onToolCall(call->tool, call->arguments);

            ToolResult res = m_tools.execute(call->tool, call->arguments, callbacks.approveTool);
            if (callbacks.onToolResult)
                callbacks.onToolResult(call->tool, res);

            json::Value obs = json::Value::object({
                {"tool", call->tool},
                {"ok", res.ok},
                {"output", res.output},
                {"error", res.error},
            });
            m_history.push_back(ChatMessage{"user", "Tool result: " + obs.serialize(true), {}});
            continue;
        }

        m_history.push_back(ChatMessage{"assistant", resp.content, {}});
        if (callbacks.onToken)
            callbacks.onToken(resp.content);
        return resp.content;
    }

    std::string limitMsg = "Stopped after reaching maximum tool-call steps.";
    if (callbacks.onToken)
        callbacks.onToken(limitMsg);
    return limitMsg;
}

} // namespace cutefish::eva
