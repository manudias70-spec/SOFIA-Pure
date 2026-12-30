#pragma once

#if defined(_WIN32)
#include <windows.h>
#include "xaudio2redist.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Audio owned by SOFIA Space UI only. It does not use ZillaLib or DOSBox audio.
class SofiSoundManager
{
public:
    SofiSoundManager();
    ~SofiSoundManager();

    bool Initialize();
    void Shutdown();
    bool LoadWav(const std::string& id, const std::string& filePath);
    void UnloadAll();
    bool Play(const std::string& id);
    bool IsPlaying(const std::string& id) const;
    bool PlayAndWait(const std::string& id);
    void Stop(const std::string& id);
    void SetEnabled(bool enabled);
    void SetVolume(float volume);
    bool IsInitialized() const { return engine != nullptr && masteringVoice != nullptr; }

private:
    struct Sound
    {
        WAVEFORMATEX format;
        std::vector<uint8_t> samples;
        IXAudio2SourceVoice* voice;
        Sound() : voice(nullptr) { ZeroMemory(&format, sizeof(format)); }
        Sound(const Sound&) = delete;
        Sound& operator=(const Sound&) = delete;
        Sound(Sound&& other) noexcept;
        Sound& operator=(Sound&& other) noexcept;
    };

    bool enabled;
    float volume;
    IXAudio2* engine;
    IXAudio2MasteringVoice* masteringVoice;
    std::map<std::string, Sound> sounds;

    bool ReadPcm16Wav(const std::string& filePath, WAVEFORMATEX& format, std::vector<uint8_t>& samples);
};

SofiSoundManager& SofiSystemSounds();
#endif
