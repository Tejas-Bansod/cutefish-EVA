#include "core/agent_session.h"
#include "core/llm_client.h"
#include "core/os_tools.h"
#include "core/tool_registry.h"
#include "core/voice_io.h"

#include <csignal>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char* argv[])
{
    std::signal(SIGPIPE, SIG_IGN);

    std::string host = "127.0.0.1";
    uint16_t port = 11434;
    std::string model = "mock-cutefish-local";
    std::string language = "auto";
    bool autoApprove = false;
    bool speakReply = false;
    std::vector<std::string> initialImages;
    std::string singlePrompt;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--host" && i + 1 < argc) {
            host = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            port = static_cast<uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--model" && i + 1 < argc) {
            model = argv[++i];
        } else if (arg == "--lang" && i + 1 < argc) {
            language = argv[++i];
        } else if (arg == "--image" && i + 1 < argc) {
            initialImages.push_back(argv[++i]);
        } else if (arg == "--speak") {
            speakReply = true;
        } else if (arg == "--auto-approve") {
            autoApprove = true;
        } else if (arg == "-h" || arg == "--help") {
            std::cout << "Usage: " << argv[0] << " [options] [prompt]\n"
                      << "  --host <addr>     AI Studio host (default: 127.0.0.1)\n"
                      << "  --port <port>     AI Studio port (default: 11434)\n"
                      << "  --model <id>      Model ID (default: mock-cutefish-local)\n"
                      << "  --lang <code>     Language code or 'auto' (default: auto)\n"
                      << "  --image <path>    Attach image for Vision model\n"
                      << "  --speak           Speak EVA's reply aloud (TTS)\n"
                      << "  --auto-approve    Approve gated tools without prompting\n"
                      << "\nInteractive commands:\n"
                      << "  /listen           Record 5s mic audio -> whisper.cpp -> EVA\n"
                      << "  /image <path>     Attach an image to your next message\n"
                      << "  /lang <code>      Switch reply language\n"
                      << "  /speak            Toggle voice output\n";
            return 0;
        } else {
            if (!singlePrompt.empty())
                singlePrompt += " ";
            singlePrompt += arg;
        }
    }

    cutefish::eva::ToolRegistry tools;
    cutefish::eva::registerBuiltinOsTools(tools);

    cutefish::eva::HttpLlmClient client(host, port, model);
    cutefish::eva::VoiceIO voice(host, port);
    cutefish::eva::AgentSession session(
        tools,
        [&](const auto& msgs, const auto& onDelta) { return client.complete(msgs, onDelta); });
    session.setLanguage(language);

    cutefish::eva::AgentCallbacks callbacks;
    callbacks.onToken = [](const std::string& delta) { std::cout << delta << std::flush; };
    callbacks.onToolCall = [](const std::string& name, const cutefish::base::json::Value& args) {
        std::cout << "\n[EVA tool] " << name << " " << args.serialize(true) << "\n";
    };
    callbacks.onToolResult = [](const std::string& name, const cutefish::eva::ToolResult& res) {
        std::cout << "[EVA obs] " << name << (res.ok ? " (ok)" : " (err: " + res.error + ")") << "\n";
    };
    callbacks.approveTool = [&](const cutefish::eva::ToolSpec& spec, const cutefish::base::json::Value& args) {
        if (autoApprove)
            return true;
        std::cout << "Allow tool '" << spec.name << "' with " << args.serialize(true) << "? [y/N]: " << std::flush;
        std::string ans;
        std::getline(std::cin, ans);
        return !ans.empty() && (ans[0] == 'y' || ans[0] == 'Y');
    };

    if (!singlePrompt.empty()) {
        std::string reply = session.runTurn(singlePrompt, callbacks, 5, initialImages);
        std::cout << "\n";
        if (speakReply)
            voice.speak(reply, language == "auto" ? "en" : language);
        return 0;
    }

    std::cout << "Cutefish EVA (multimodal | /listen, /image <path>, /lang <code>, /speak, exit)\n";
    std::vector<std::string> pendingImages = std::move(initialImages);
    std::string line;
    while (true) {
        std::cout << "\nyou> " << std::flush;
        if (!std::getline(std::cin, line))
            break;
        if (line == "exit" || line == "quit")
            break;
        if (line.empty())
            continue;
        if (line.rfind("/image ", 0) == 0) {
            pendingImages.push_back(line.substr(7));
            std::cout << "Attached image (" << pendingImages.size() << " pending)\n";
            continue;
        }
        if (line.rfind("/lang ", 0) == 0) {
            language = line.substr(6);
            session.setLanguage(language);
            std::cout << "Language set to: " << language << "\n";
            continue;
        }
        if (line == "/speak") {
            speakReply = !speakReply;
            std::cout << "TTS " << (speakReply ? "enabled" : "disabled") << "\n";
            continue;
        }
        if (line == "/clear") {
            session.reset();
            std::cout << "Conversation cleared.\n";
            continue;
        }
        if (line == "/listen") {
            std::cout << "Listening (5s)...\n";
            auto res = voice.listenOnce(5, language == "auto" ? "en" : language);
            if (!res.ok) {
                std::cout << "Listen failed: " << res.error << "\n";
                continue;
            }
            std::cout << "heard> " << res.text << "\n";
            line = res.text;
        }

        std::cout << "eva> " << std::flush;
        std::string reply = session.runTurn(line, callbacks, 5, pendingImages);
        pendingImages.clear();
        std::cout << "\n";
        if (speakReply)
            voice.speak(reply, language == "auto" ? "en" : language);
    }
    return 0;
}
