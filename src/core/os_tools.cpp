#include "core/os_tools.h"

#include "base/json.h"
#include "core/rag_index.h"

#include <sys/utsname.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
namespace json = cutefish::base::json;

namespace cutefish::eva {

void registerBuiltinOsTools(ToolRegistry& registry)
{
    registry.registerTool(
        ToolSpec{
            "system_info",
            "Get OS kernel, architecture, and CPU core count.",
            PermissionLevel::ReadOnly,
            {},
        },
        [](const json::Value&) -> ToolResult {
            utsname u{};
            ::uname(&u);
            json::Value info = json::Value::object({
                {"sysname", std::string(u.sysname)},
                {"nodename", std::string(u.nodename)},
                {"release", std::string(u.release)},
                {"machine", std::string(u.machine)},
                {"cpu_cores", static_cast<int64_t>(std::thread::hardware_concurrency())},
            });
            return {true, info.serialize(false), ""};
        });

    registry.registerTool(
        ToolSpec{
            "list_files",
            "List files and directories inside a given path.",
            PermissionLevel::ReadOnly,
            {"path"},
        },
        [](const json::Value& args) -> ToolResult {
            std::string path = args["path"].toString(".");
            std::error_code ec;
            if (!fs::exists(path, ec) || !fs::is_directory(path, ec))
                return {false, "", "Not a directory: " + path};

            json::Value::Array entries;
            int count = 0;
            for (const auto& entry : fs::directory_iterator(path, ec)) {
                if (count++ >= 100)
                    break;
                entries.push_back(json::Value::object({
                    {"name", entry.path().filename().string()},
                    {"is_dir", entry.is_directory(ec)},
                }));
            }
            return {true, json::Value(std::move(entries)).serialize(true), ""};
        });

    registry.registerTool(
        ToolSpec{
            "read_file",
            "Read the text contents of a file (up to 8 KB).",
            PermissionLevel::ReadOnly,
            {"path"},
        },
        [](const json::Value& args) -> ToolResult {
            std::string path = args["path"].toString();
            if (path.empty())
                return {false, "", "Missing 'path' argument"};
            std::ifstream in(path, std::ios::binary);
            if (!in)
                return {false, "", "Cannot open file: " + path};
            std::string content(8192, '\0');
            in.read(content.data(), static_cast<std::streamsize>(content.size()));
            content.resize(static_cast<size_t>(in.gcount()));
            return {true, std::move(content), ""};
        });

    registry.registerTool(
        ToolSpec{
            "run_command",
            "Execute a shell command on the local system (requires user approval).",
            PermissionLevel::Destructive,
            {"command"},
        },
        [](const json::Value& args) -> ToolResult {
            std::string cmd = args["command"].toString();
            if (cmd.empty())
                return {false, "", "Missing 'command' argument"};
            std::array<char, 1024> buf{};
            std::string output;
            FILE* pipe = ::popen((cmd + " 2>&1").c_str(), "r");
            if (!pipe)
                return {false, "", "Failed to spawn command"};
            while (::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
                output += buf.data();
                if (output.size() > 16384)
                    break;
            }
            int status = ::pclose(pipe);
            return {status == 0, output, status == 0 ? "" : "Command exited with non-zero status"};
        });

    static RagIndex s_ragIndex;
    registry.registerTool(
        ToolSpec{
            "index_docs",
            "Index text/markdown/code files in a directory for local RAG search.",
            PermissionLevel::ReadOnly,
            {"path"},
        },
        [](const json::Value& args) -> ToolResult {
            std::string path = args["path"].toString(".");
            size_t count = s_ragIndex.indexDirectory(path);
            return {true,
                    "Indexed " + std::to_string(count) + " files (" +
                        std::to_string(s_ragIndex.chunkCount()) + " chunks).",
                    ""};
        });

    registry.registerTool(
        ToolSpec{
            "search_docs",
            "Search indexed local documents by keyword query.",
            PermissionLevel::ReadOnly,
            {"query"},
        },
        [](const json::Value& args) -> ToolResult {
            std::string query = args["query"].toString();
            if (query.empty())
                return {false, "", "Missing 'query' argument"};
            auto hits = s_ragIndex.search(query, 5);
            json::Value::Array arr;
            for (const auto& h : hits) {
                arr.push_back(json::Value::object({
                    {"source", h.chunk.sourcePath},
                    {"score", h.score},
                    {"snippet", h.chunk.text},
                }));
            }
            return {true, json::Value(std::move(arr)).serialize(true), ""};
        });

    registry.registerTool(
        ToolSpec{
            "write_file",
            "Write text content to a file path (requires user approval).",
            PermissionLevel::Destructive,
            {"path", "content"},
        },
        [](const json::Value& args) -> ToolResult {
            std::string path = args["path"].toString();
            std::string content = args["content"].toString();
            if (path.empty())
                return {false, "", "Missing 'path' argument"};
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out)
                return {false, "", "Cannot write file: " + path};
            out.write(content.data(), static_cast<std::streamsize>(content.size()));
            return {true, "Wrote " + std::to_string(content.size()) + " bytes to " + path, ""};
        });

    registry.registerTool(
        ToolSpec{
            "open_path",
            "Open an existing file, folder, or http/https URL with the default desktop application (requires user approval).",
            PermissionLevel::SystemState,
            {"path"},
        },
        [](const json::Value& args) -> ToolResult {
            std::string target = args["path"].toString();
            if (target.empty())
                return {false, "", "Missing 'path' argument"};
            const bool isUrl = target.rfind("http://", 0) == 0 || target.rfind("https://", 0) == 0;
            std::error_code ec;
            if (!isUrl && !fs::exists(target, ec))
                return {false, "", "Path does not exist: " + target};
            std::string cmd = "xdg-open '" + target + "' >/dev/null 2>&1 &";
            int rc = std::system(cmd.c_str());
            return {rc == 0, "Opened " + target, rc == 0 ? "" : "xdg-open failed"};
        });

    registry.registerTool(
        ToolSpec{
            "launch_app",
            "Launch a desktop application by name or executable (e.g. google-chrome, firefox, code, nautilus) (requires user approval).",
            PermissionLevel::SystemState,
            {"app"},
        },
        [](const json::Value& args) -> ToolResult {
            std::string app = args["app"].toString();
            if (app.empty())
                return {false, "", "Missing 'app' argument"};

            std::string low = app;
            std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });

            std::vector<std::string> candidates = {app};
            if (low == "chrome" || low == "google chrome" || low == "google-chrome") {
                candidates = {"google-chrome", "google-chrome-stable", "chromium", "chromium-browser"};
            } else if (low == "browser" || low == "firefox") {
                candidates = {"firefox", "google-chrome", "chromium"};
            } else if (low == "terminal") {
                candidates = {"x-terminal-emulator", "gnome-terminal", "konsole", "xfce4-terminal"};
            } else if (low == "files" || low == "file manager") {
                candidates = {"nautilus", "dolphin", "thunar", "pcmanfm"};
            }

            std::string resolved;
            for (const auto& c : candidates) {
                std::string check = "command -v '" + c + "' >/dev/null 2>&1";
                if (std::system(check.c_str()) == 0) {
                    resolved = c;
                    break;
                }
            }
            if (resolved.empty())
                return {false, "", "Application not found in PATH: " + app};

            std::string cmd = "nohup '" + resolved + "' >/dev/null 2>&1 &";
            int rc = std::system(cmd.c_str());
            return {rc == 0, "Launched " + resolved, rc == 0 ? "" : "Failed to launch " + resolved};
        });

    registry.registerTool(
        ToolSpec{
            "capture_screen",
            "Capture a screenshot to a temporary PNG file for vision inspection.",
            PermissionLevel::ReadOnly,
            {},
        },
        [](const json::Value&) -> ToolResult {
            fs::path out = fs::temp_directory_path() / "cutefish_eva_screen.png";
            std::string cmd = "grim '" + out.string() + "' >/dev/null 2>&1";
            if (std::system(cmd.c_str()) != 0 || !fs::exists(out))
                return {false, "", "Screenshot tool (grim) unavailable or failed"};
            return {true, out.string(), ""};
        });
}

} // namespace cutefish::eva
