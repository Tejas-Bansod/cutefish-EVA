#include "core/llm_client.h"

#include "base/json.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
namespace json = cutefish::base::json;

namespace cutefish::eva {

namespace {

std::string base64Encode(const std::string& bytes)
{
    static constexpr const char kTable[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    uint32_t val = 0;
    int valb = -6;
    for (unsigned char c : bytes) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(kTable[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6)
        out.push_back(kTable[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4)
        out.push_back('=');
    return out;
}

std::string imageMimeType(const fs::path& p)
{
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (ext == ".png")
        return "image/png";
    if (ext == ".webp")
        return "image/webp";
    if (ext == ".gif")
        return "image/gif";
    return "image/jpeg";
}

} // namespace

std::string HttpLlmClient::encodeImageDataUri(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string raw = ss.str();
    if (raw.empty())
        return {};
    return "data:" + imageMimeType(path) + ";base64," + base64Encode(raw);
}

HttpLlmClient::HttpLlmClient(std::string host, uint16_t port, std::string model)
    : m_host(std::move(host))
    , m_port(port)
    , m_model(std::move(model))
{
}

LlmResponse HttpLlmClient::complete(const std::vector<ChatMessage>& messages,
                                    const std::function<void(const std::string& delta)>& onDelta) const
{
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return {false, "", "socket() failed"};

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(m_port);
    if (::inet_pton(AF_INET, m_host.c_str(), &addr.sin_addr) != 1) {
        ::close(fd);
        return {false, "", "Invalid host address: " + m_host};
    }

    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return {false, "", "Could not connect to " + m_host + ":" + std::to_string(m_port)};
    }

    json::Value::Array msgArr;
    msgArr.reserve(messages.size());
    for (const auto& m : messages) {
        if (m.imagePaths.empty()) {
            msgArr.push_back(json::Value::object({
                {"role", m.role},
                {"content", m.content},
            }));
        } else {
            json::Value::Array parts;
            parts.push_back(json::Value::object({
                {"type", "text"},
                {"text", m.content},
            }));
            for (const auto& imgPath : m.imagePaths) {
                std::string uri = encodeImageDataUri(imgPath);
                if (!uri.empty()) {
                    parts.push_back(json::Value::object({
                        {"type", "image_url"},
                        {"image_url", json::Value::object({{"url", uri}})},
                    }));
                }
            }
            msgArr.push_back(json::Value::object({
                {"role", m.role},
                {"content", std::move(parts)},
            }));
        }
    }

    const bool stream = static_cast<bool>(onDelta);
    json::Value body = json::Value::object({
        {"model", m_model},
        {"stream", stream},
        {"temperature", 0.2},
        {"messages", std::move(msgArr)},
    });
    std::string payload = body.serialize(true);

    std::ostringstream req;
    req << "POST /v1/chat/completions HTTP/1.1\r\n"
        << "Host: " << m_host << ":" << m_port << "\r\n"
        << "Content-Type: application/json\r\n"
        << "Content-Length: " << payload.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << payload;
    std::string reqStr = req.str();
    ::send(fd, reqStr.data(), reqStr.size(), MSG_NOSIGNAL);

    std::string buf;
    char chunk[4096];
    if (!stream) {
        while (true) {
            ssize_t n = ::recv(fd, chunk, sizeof(chunk), 0);
            if (n <= 0)
                break;
            buf.append(chunk, static_cast<size_t>(n));
        }
        ::close(fd);
        size_t pos = buf.find("\r\n\r\n");
        if (pos == std::string::npos)
            return {false, "", "Malformed HTTP response"};
        auto parsed = json::Value::parse(buf.substr(pos + 4));
        if (!parsed)
            return {false, "", "Invalid JSON response"};
        const auto& choices = (*parsed)["choices"];
        if (!choices.isArray() || choices.size() == 0)
            return {false, "", (*parsed)["error"]["message"].toString("No choices returned")};
        return {true, choices[0]["message"]["content"].toString(), ""};
    }

    std::string fullContent;
    bool headersSkipped = false;
    while (true) {
        ssize_t n = ::recv(fd, chunk, sizeof(chunk), 0);
        if (n <= 0)
            break;
        buf.append(chunk, static_cast<size_t>(n));
        if (!headersSkipped) {
            size_t pos = buf.find("\r\n\r\n");
            if (pos == std::string::npos)
                continue;
            buf.erase(0, pos + 4);
            headersSkipped = true;
        }
        size_t nl;
        while ((nl = buf.find("\n\n")) != std::string::npos) {
            std::string ev = buf.substr(0, nl);
            buf.erase(0, nl + 2);
            if (ev.rfind("data: ", 0) == 0) {
                std::string data = ev.substr(6);
                if (data == "[DONE]") {
                    ::close(fd);
                    return {true, fullContent, ""};
                }
                if (auto parsed = json::Value::parse(data)) {
                    const auto& choices = (*parsed)["choices"];
                    if (choices.isArray() && choices.size() > 0) {
                        std::string delta = choices[0]["delta"]["content"].toString();
                        if (!delta.empty()) {
                            fullContent += delta;
                            onDelta(delta);
                        }
                    }
                }
            }
        }
    }
    ::close(fd);
    return {true, fullContent, ""};
}

} // namespace cutefish::eva
