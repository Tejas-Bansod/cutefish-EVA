#include "core/agent_session.h"
#include "core/llm_client.h"
#include "core/os_tools.h"
#include "core/rag_index.h"
#include "core/tool_registry.h"
#include "core/voice_io.h"

#include "base/json.h"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
namespace json = cutefish::base::json;

int main()
{
    cutefish::eva::ToolRegistry registry;
    cutefish::eva::registerBuiltinOsTools(registry);

    // 1. ReadOnly tool runs without approval handler.
    {
        auto res = registry.execute("system_info", json::Value::object());
        assert(res.ok);
        assert(res.output.find("cpu_cores") != std::string::npos);
    }

    // 2. Destructive tool is denied when approval handler is absent or returns false.
    {
        auto resDenied = registry.execute("run_command", json::Value::object({{"command", "echo hi"}}));
        assert(!resDenied.ok);
        assert(resDenied.error.find("denied") != std::string::npos);

        auto resApproved = registry.execute(
            "run_command",
            json::Value::object({{"command", "echo cutefish-eva-ok"}}),
            [](const cutefish::eva::ToolSpec& spec, const json::Value&) {
                return spec.name == "run_command";
            });
        assert(resApproved.ok);
        assert(resApproved.output.find("cutefish-eva-ok") != std::string::npos);
    }

    // 3. AgentSession multi-step tool-calling loop with a mock LLM.
    {
        int callCount = 0;
        cutefish::eva::AgentSession session(
            registry,
            [&](const std::vector<cutefish::eva::ChatMessage>& msgs, const auto&) -> cutefish::eva::LlmResponse {
                ++callCount;
                if (callCount == 1) {
                    return {true, R"({"tool":"list_files","arguments":{"path":"."}})", ""};
                }
                // Second turn should contain the tool result observation.
                assert(msgs.back().content.find("Tool result:") != std::string::npos);
                return {true, "Found your workspace files.", ""};
            });

        bool sawToolCall = false;
        bool sawToolResult = false;
        cutefish::eva::AgentCallbacks cb;
        cb.onToolCall = [&](const std::string& name, const json::Value&) {
            if (name == "list_files")
                sawToolCall = true;
        };
        cb.onToolResult = [&](const std::string& name, const cutefish::eva::ToolResult& res) {
            if (name == "list_files" && res.ok)
                sawToolResult = true;
        };

        std::string reply = session.runTurn("What files are here?", cb);
        assert(sawToolCall);
        assert(sawToolResult);
        assert(reply == "Found your workspace files.");
    }

    // 4. Local RAG index search.
    {
        cutefish::eva::RagIndex rag;
        rag.addText("cutefish_notes.md", "Cutefish AI Studio runs llama.cpp on localhost port 11434.");
        rag.addText("other.md", "Wayland compositor handles window placement.");
        auto hits = rag.search("llama.cpp port 11434", 2);
        assert(!hits.empty());
        assert(hits[0].chunk.sourcePath == "cutefish_notes.md");
    }

    // 5. Multilingual system prompt + Vision base64 encoding + permission-gated write_file/open_path.
    {
        cutefish::eva::AgentSession multiSession(
            registry,
            [](const std::vector<cutefish::eva::ChatMessage>&, const auto&) -> cutefish::eva::LlmResponse {
                return {true, "ok", ""};
            });
        multiSession.setLanguage("hi");
        assert(multiSession.history().front().content.find("'hi'") != std::string::npos);

        fs::path tmpImg = fs::temp_directory_path() / "cutefish_eva_test.png";
        {
            std::ofstream f(tmpImg, std::ios::binary);
            f << "PNGDATA";
        }
        std::string uri = cutefish::eva::HttpLlmClient::encodeImageDataUri(tmpImg.string());
        assert(uri.rfind("data:image/png;base64,", 0) == 0);
        fs::remove(tmpImg);

        auto deniedOpen = registry.execute("open_path", json::Value::object({{"path", "/tmp"}}));
        assert(!deniedOpen.ok);

        fs::path tmpOut = fs::temp_directory_path() / "cutefish_eva_write_test.txt";
        auto wrote = registry.execute(
            "write_file",
            json::Value::object({{"path", tmpOut.string()}, {"content", "hello eva"}}),
            [](const cutefish::eva::ToolSpec&, const json::Value&) { return true; });
        assert(wrote.ok);
        assert(fs::exists(tmpOut));
        fs::remove(tmpOut);
    }

    std::cout << "All cutefish-EVA tests passed!\n";
    return 0;
}
