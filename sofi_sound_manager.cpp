#include "sofi_sound_manager.h"

#if defined(_WIN32)
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <utility>

SofiSoundManager::Sound::Sound(Sound&& other) noexcept
    : format(other.format), samples(std::move(other.samples)), voice(other.voice)
{
    other.voice = nullptr;
}

SofiSoundManager::Sound& SofiSoundManager::Sound::operator=(Sound&& other) noexcept
{
    if (this != &other)
    {
        format = other.format;
        samples = std::move(other.samples);
        voice = other.voice;
        other.voice = nullptr;
    }
    return *this;
}

SofiSoundManager::SofiSoundManager()
    : enabled(true), volume(0.65f), engine(nullptr), masteringVoice(nullptr)
{
}

SofiSoundManager::~SofiSoundManager()
{
    Shutdown();
}

bool SofiSoundManager::Initialize()
{
    if (IsInitialized()) return true;
    Shutdown();

    HRESULT hr = XAudio2Create(&engine, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr) || !engine)
    {
        engine = nullptr;
        return false;
    }

    hr = engine->CreateMasteringVoice(&masteringVoice);
    if (FAILED(hr) || !masteringVoice)
    {
        Shutdown();
        return false;
    }

    masteringVoice->SetVolume(enabled ? volume : 0.0f);
    return true;
}

void SofiSoundManager::Shutdown()
{
    UnloadAll();

    if (masteringVoice)
    {
        masteringVoice->DestroyVoice();
        masteringVoice = nullptr;
    }

    if (engine)
    {
        engine->StopEngine();
        engine->Release();
        engine = nullptr;
    }
}

bool SofiSoundManager::ReadPcm16Wav(const std::string& filePath, WAVEFORMATEX& format, std::vector<uint8_t>& samples)
{
    std::ifstream file(filePath.c_str(), std::ios::binary);
    if (!file) return false;

    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (bytes.size() < 12 || std::memcmp(&bytes[0], "RIFF", 4) != 0 ||
        std::memcmp(&bytes[8], "WAVE", 4) != 0)
        return false;

    bool foundFormat = false;
    bool foundData = false;
    WAVEFORMATEX parsed;
    ZeroMemory(&parsed, sizeof(parsed));

    size_t offset = 12;
    while (offset + 8 <= bytes.size())
    {
        const uint8_t* chunk = &bytes[offset];
        const uint32_t chunkSize = (uint32_t)chunk[4] |
            ((uint32_t)chunk[5] << 8) | ((uint32_t)chunk[6] << 16) | ((uint32_t)chunk[7] << 24);
        offset += 8;

        if ((size_t)chunkSize > bytes.size() - offset) return false;

        if (std::memcmp(chunk, "fmt ", 4) == 0)
        {
            if (chunkSize < 16) return false;
            const uint8_t* p = &bytes[offset];
            parsed.wFormatTag = (WORD)(p[0] | (p[1] << 8));
            parsed.nChannels = (WORD)(p[2] | (p[3] << 8));
            parsed.nSamplesPerSec = (DWORD)p[4] | ((DWORD)p[5] << 8) |
                ((DWORD)p[6] << 16) | ((DWORD)p[7] << 24);
            parsed.nAvgBytesPerSec = (DWORD)p[8] | ((DWORD)p[9] << 8) |
                ((DWORD)p[10] << 16) | ((DWORD)p[11] << 24);
            parsed.nBlockAlign = (WORD)(p[12] | (p[13] << 8));
            parsed.wBitsPerSample = (WORD)(p[14] | (p[15] << 8));
            parsed.cbSize = 0;
            foundFormat = true;
        }
        else if (std::memcmp(chunk, "data", 4) == 0)
        {
            if (chunkSize == 0) return false;
            samples.assign(bytes.begin() + offset, bytes.begin() + offset + chunkSize);
            foundData = true;
        }

        offset += chunkSize + (chunkSize & 1u);
    }

    if (!foundFormat || !foundData || parsed.wFormatTag != WAVE_FORMAT_PCM ||
        parsed.wBitsPerSample != 16 || (parsed.nChannels != 1 && parsed.nChannels != 2) ||
        parsed.nSamplesPerSec < 8000 || parsed.nSamplesPerSec > 192000 ||
        parsed.nBlockAlign != parsed.nChannels * 2 ||
        samples.size() % parsed.nBlockAlign != 0 ||
        parsed.nAvgBytesPerSec != parsed.nSamplesPerSec * parsed.nBlockAlign)
        return false;

    format = parsed;
    return true;
}

bool SofiSoundManager::LoadWav(const std::string& id, const std::string& filePath)
{
    if (!IsInitialized() || id.empty()) return false;

    Sound sound;
    if (!ReadPcm16Wav(filePath, sound.format, sound.samples)) return false;

    HRESULT hr = engine->CreateSourceVoice(&sound.voice, &sound.format);
    if (FAILED(hr) || !sound.voice) return false;

    std::map<std::string, Sound>::iterator existing = sounds.find(id);
    if (existing != sounds.end())
    {
        if (existing->second.voice) existing->second.voice->DestroyVoice();
        sounds.erase(existing);
    }
    sounds.insert(std::make_pair(id, std::move(sound)));
    return true;
}

void SofiSoundManager::UnloadAll()
{
    for (std::map<std::string, Sound>::iterator it = sounds.begin(); it != sounds.end(); ++it)
    {
        if (it->second.voice)
        {
            it->second.voice->Stop(0);
            it->second.voice->FlushSourceBuffers();
            it->second.voice->DestroyVoice();
            it->second.voice = nullptr;
        }
    }
    sounds.clear();
}

bool SofiSoundManager::Play(const std::string& id)
{
    if (!enabled || !IsInitialized()) return false;
    std::map<std::string, Sound>::iterator it = sounds.find(id);

    // Fresh Win3x installations have no saved sound preferences yet.
    // Load the packaged defaults lazily, without overriding a user-selected WAV.
    if (it == sounds.end() && (id == "select" || id == "enter"))
    {
        char executablePath[MAX_PATH] = {};
        const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
        if (pathLength > 0 && pathLength < MAX_PATH)
        {
            char* lastSeparator = strrchr(executablePath, '\\');
            if (!lastSeparator) lastSeparator = strrchr(executablePath, '/');
            if (lastSeparator)
            {
                *(lastSeparator + 1) = '\\0';
                const std::string fileName = (id == "select") ? "SELECT.WAV" : "ENTER.WAV";
                const std::string defaultPath = std::string(executablePath) + "audio\\win3x\\" + fileName;
                LoadWav(id, defaultPath);
                it = sounds.find(id);
            }
        }
    }

    if (it == sounds.end() || !it->second.voice || it->second.samples.empty()) return false;

    IXAudio2SourceVoice* voice = it->second.voice;
    voice->Stop(0);
    voice->FlushSourceBuffers();

    XAUDIO2_BUFFER buffer;
    ZeroMemory(&buffer, sizeof(buffer));
    buffer.AudioBytes = (UINT32)it->second.samples.size();
    buffer.pAudioData = &it->second.samples[0];
    buffer.Flags = XAUDIO2_END_OF_STREAM;

    if (FAILED(voice->SubmitSourceBuffer(&buffer))) return false;
    return SUCCEEDED(voice->Start(0));
}

bool SofiSoundManager::IsPlaying(const std::string& id) const
{
    if (!IsInitialized()) return false;
    std::map<std::string, Sound>::const_iterator it = sounds.find(id);
    if (it == sounds.end() || !it->second.voice) return false;

    XAUDIO2_VOICE_STATE state;
    ZeroMemory(&state, sizeof(state));
    it->second.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    return state.BuffersQueued != 0;
}

bool SofiSoundManager::PlayAndWait(const std::string& id)
{
    if (!Play(id)) return false;

    std::map<std::string, Sound>::iterator it = sounds.find(id);
    if (it == sounds.end() || !it->second.voice) return false;

    // Keep the audio engine alive until XAudio2 has consumed the complete WAV buffer.
    // There is deliberately no timeout: shutdown must never truncate the exit sound.
    XAUDIO2_VOICE_STATE state;
    do
    {
        it->second.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (state.BuffersQueued == 0) return true;
        Sleep(10);
    } while (true);
}

void SofiSoundManager::Stop(const std::string& id)
{
    std::map<std::string, Sound>::iterator it = sounds.find(id);
    if (it == sounds.end() || !it->second.voice) return;
    it->second.voice->Stop(0);
    it->second.voice->FlushSourceBuffers();
}

void SofiSoundManager::SetEnabled(bool value)
{
    enabled = value;
    const float effectiveVolume = enabled ? volume : 0.0f;
    if (masteringVoice) masteringVoice->SetVolume(effectiveVolume);
}

void SofiSoundManager::SetVolume(float value)
{
    volume = (std::max)(0.0f, (std::min)(1.0f, value));
    const float effectiveVolume = enabled ? volume : 0.0f;
    if (masteringVoice) masteringVoice->SetVolume(effectiveVolume);
}

SofiSoundManager& SofiSystemSounds()
{
    static SofiSoundManager manager;
    return manager;
}
#endif
