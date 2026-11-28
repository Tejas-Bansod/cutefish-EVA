#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace cutefish::eva {

struct ChatMessage
{
    std::string role;    // "system", "user", "assistant"
    std::string content;
    std::vector<std::string> imagePaths; // Optional local images for Vision models
};

struct LlmResponse
{
    bool ok = false;
    std::string content;
    std::string error;
};

using LlmCompletionFn = std::function<LlmResponse(const std::vector<ChatMessage>& messages,
                                                  const std::function<void(const std::string& delta)>& onDelta)>;

// OpenAI-compatible HTTP/SSE client targeting cutefish-aistudiod (127.0.0.1:11434).
class HttpLlmClient
{
public:
    HttpLlmClient(std::string host = "127.0.0.1", uint16_t port = 11434, std::string model = "mock-cutefish-local");

    LlmResponse complete(const std::vector<ChatMessage>& messages,
                         const std::function<void(const std::string& delta)>& onDelta = nullptr) const;

    // Encodes a local image file as a data:image/...;base64,... URI for Vision APIs.
    static std::string encodeImageDataUri(const std::string& path);

private:
    std::string m_host;
    uint16_t m_port;
    std::string m_model;
};

} // namespace cutefish::eva
