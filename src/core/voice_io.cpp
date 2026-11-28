#include "core/voice_io.h"

#include "base/json.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;
namespace json = cutefish::base::json;

namespace cutefish::eva {

namespace {

bool commandExists(const char* name)
{
    std::string cmd = std::string("command -v ") + name + " >/dev/null 2>&1";
    return std::system(cmd.c_str()) == 0;
}

std::string shellEscape(const std::string& s)
{
    std::string out = "'";
    for (char c : s) {
        if (c == '\'')
            out += "'\\''";
        else
            out += c;
    }
    out += "'";
    return out;
}

} // namespace

VoiceIO::VoiceIO(std::string host, uint16_t port)
    : m_host(std::move(host))
    , m_port(port)
{
}

ListenResult VoiceIO::listenOnce(int seconds, const std::string& language) const
{
    if (seconds <= 0)
        seconds = 5;

    fs::path wavPath = fs::temp_directory_path() / "cutefish_eva_mic.wav";
    fs::remove(wavPath);

    std::string recCmd;
    if (commandExists("pw-record")) {
        recCmd = "timeout " + std::to_string(seconds) +
                 " pw-record --rate=16000 --channels=1 --format=s16 " + shellEscape(wavPath.string()) +
                 " >/dev/null 2>&1 || true";
    } else if (commandExists("arecord")) {
        recCmd = "arecord -d " + std::to_string(seconds) +
                 " -f S16_LE -r 16000 -c 1 -q " + shellEscape(wavPath.string());
    } else {
        return {false, "", "Neither pw-record nor arecord is available for mic capture"};
    }

    std::system(recCmd.c_str());
    if (!fs::exists(wavPath) || fs::file_size(wavPath) < 44) {
        fs::remove(wavPath);
        return {false, "", "No audio recorded"};
    }

    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        fs::remove(wavPath);
        return {false, "", "socket() failed"};
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(m_port);
    ::inet_pton(AF_INET, m_host.c_str(), &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        fs::remove(wavPath);
        return {false, "", "Could not connect to cutefish-aistudiod for transcription"};
    }

    json::Value body = json::Value::object({
        {"file", wavPath.string()},
        {"language", language},
    });
    std::string payload = body.serialize(true);

    std::ostringstream req;
    req << "POST /v1/audio/transcriptions HTTP/1.1\r\n"
        << "Host: " << m_host << ":" << m_port << "\r\n"
        << "Content-Type: application/json\r\n"
        << "Content-Length: " << payload.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << payload;
    std::string reqStr = req.str();
    ::send(fd, reqStr.data(), reqStr.size(), MSG_NOSIGNAL);

    std::string resp;
    char buf[4096];
    while (true) {
        ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0)
            break;
        resp.append(buf, static_cast<size_t>(n));
    }
    ::close(fd);
    fs::remove(wavPath);

    size_t pos = resp.find("\r\n\r\n");
    if (pos == std::string::npos)
        return {false, "", "Malformed transcription response"};
    auto parsed = json::Value::parse(resp.substr(pos + 4));
    if (!parsed)
        return {false, "", "Invalid JSON transcription response"};
    if (parsed->contains("error"))
        return {false, "", (*parsed)["error"]["message"].toString("Transcription failed")};

    return {true, (*parsed)["text"].toString(), ""};
}

bool VoiceIO::speak(const std::string& text, const std::string& language) const
{
    if (text.empty())
        return false;

    std::string cmd;
    if (commandExists("espeak-ng")) {
        cmd = "espeak-ng -v " + shellEscape(language.empty() ? "en" : language) + " " + shellEscape(text) +
              " >/dev/null 2>&1";
    } else if (commandExists("spd-say")) {
        cmd = "spd-say -w " + shellEscape(text) + " >/dev/null 2>&1";
    } else {
        return false;
    }
    return std::system(cmd.c_str()) == 0;
}

} // namespace cutefish::eva
