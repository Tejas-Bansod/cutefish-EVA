#pragma once

#include <cstdint>
#include <string>

namespace cutefish::eva {

struct ListenResult
{
    bool ok = false;
    std::string text;
    std::string error;
};

// Local voice input (PipeWire/ALSA -> cutefish-aistudiod whisper.cpp)
// and speech output (espeak-ng / spd-say).
class VoiceIO
{
public:
    VoiceIO(std::string host = "127.0.0.1", uint16_t port = 11434);

    // Records `seconds` of 16 kHz mono audio and transcribes via /v1/audio/transcriptions.
    ListenResult listenOnce(int seconds = 5, const std::string& language = "en") const;

    // Speaks text aloud using available system TTS (espeak-ng or spd-say).
    bool speak(const std::string& text, const std::string& language = "en") const;

private:
    std::string m_host;
    uint16_t m_port;
};

} // namespace cutefish::eva
