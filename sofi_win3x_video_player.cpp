#include "sofi_win3x_video_player.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <xaudio2.h>
#include <mmreg.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cwctype>
#include <deque>
#include <mutex>
#include <new>
#include <thread>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "xaudio2.lib")

using Microsoft::WRL::ComPtr;

namespace
{
    static std::mutex& SofiVideoLogMutex()
    {
        static std::mutex value;
        return value;
    }

    static void SofiVideoLog(const wchar_t* message)
    {
        wchar_t modulePath[MAX_PATH] = {};
        DWORD length = GetModuleFileNameW(NULL, modulePath, MAX_PATH);
        if (!length || length >= MAX_PATH) return;
        std::wstring base(modulePath, length);
        const size_t slash = base.find_last_of(L"\\/");
        if (slash == std::wstring::npos) return;
        base.resize(slash + 1);
        const std::wstring folder = base + L"Video";
        CreateDirectoryW(folder.c_str(), NULL);
        const std::wstring logPath = folder + L"\\sofi_video_debug.log";
        SYSTEMTIME now = {};
        GetLocalTime(&now);
        wchar_t line[2048] = {};
        _snwprintf_s(line, _countof(line), _TRUNCATE,
            L"[%04u-%02u-%02u %02u:%02u:%02u.%03u] %s\r\n",
            now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
            now.wSecond, now.wMilliseconds, message ? message : L"(null)");
        OutputDebugStringW(line);
        std::lock_guard<std::mutex> lock(SofiVideoLogMutex());
        HANDLE file = CreateFileW(logPath.c_str(), FILE_APPEND_DATA,
            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            WriteFile(file, line, (DWORD)(wcslen(line) * sizeof(wchar_t)), &written, NULL);
            CloseHandle(file);
        }
    }

    const LONGLONG SOFI_HNS_PER_SECOND = 10000000LL;
    const size_t SOFI_MAX_VIDEO_QUEUE = 12;
    const size_t SOFI_MAX_VIDEO_QUEUE_BYTES = 64u * 1024u * 1024u;
    const unsigned int SOFI_MAX_AUDIO_QUEUE = 80;

    static bool IsMp4Path(const std::wstring& path)
    {
        const size_t dot = path.find_last_of(L'.');
        if (dot == std::wstring::npos) return false;
        std::wstring extension = path.substr(dot);
        for (size_t i = 0; i < extension.size(); ++i)
            extension[i] = (wchar_t)towlower(extension[i]);
        return extension == L".mp4";
    }

    static void FindMp4Files(const std::wstring& directory, std::vector<std::wstring>& files, unsigned int depth)
    {
        if (depth > 8) return;

        const std::wstring pattern = directory + L"\\*";
        WIN32_FIND_DATAW data;
        HANDLE search = FindFirstFileW(pattern.c_str(), &data);
        if (search == INVALID_HANDLE_VALUE) return;

        do
        {
            if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
                continue;

            const std::wstring fullPath = directory + L"\\" + data.cFileName;
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            {
                FindMp4Files(fullPath, files, depth + 1);
            }
            else if (IsMp4Path(fullPath))
            {
                files.push_back(fullPath);
            }
        } while (FindNextFileW(search, &data));

        FindClose(search);
    }

    static bool IsFailed(HRESULT hr)
    {
        return FAILED(hr);
    }
}

struct SofiWin3xVideoPlayer::Impl : public IXAudio2VoiceCallback
{
    struct AudioBuffer
    {
        std::vector<BYTE> bytes;
        AudioBuffer* next;
        AudioBuffer() : next(NULL) {}
    };

    std::thread worker;
    std::atomic<bool> stopRequested;
    std::atomic<bool> workerActive;
    std::atomic<bool> ready;
    std::atomic<bool> failed;
    std::atomic<float> volume;

    mutable std::mutex frameMutex;
    std::condition_variable wake;
    std::deque<SofiWin3xVideoFrame> frames;
    size_t queuedVideoBytes;
    bool wallClockReady;
    std::chrono::steady_clock::time_point wallClockStart;
    double wallClockBaseSeconds;

    mutable std::mutex audioMutex;
    IXAudio2* audioEngine;
    IXAudio2MasteringVoice* masteringVoice;
    IXAudio2SourceVoice* sourceVoice;
    bool audioStarted;
    DWORD audioSampleRate;
    std::atomic<unsigned int> pendingAudio;
    std::atomic<AudioBuffer*> finishedAudio;
    std::atomic<bool> audioClockReady;
    std::atomic<LONGLONG> audioBaseTime;
    std::atomic<UINT64> audioBaseSamples;
    std::atomic<DWORD> audioClockRate;

    std::wstring filePath;

    Impl()
        : stopRequested(false), workerActive(false), ready(false), failed(false), volume(0.70f),
          queuedVideoBytes(0), wallClockReady(false), wallClockBaseSeconds(0.0),
          audioEngine(NULL), masteringVoice(NULL), sourceVoice(NULL), audioStarted(false),
          audioSampleRate(0), pendingAudio(0), finishedAudio(NULL),
          audioClockReady(false), audioBaseTime(0), audioBaseSamples(0), audioClockRate(0)
    {
    }

    ~Impl()
    {
        StopAndJoin();
    }

    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}

    void STDMETHODCALLTYPE OnBufferEnd(void* context) override
    {
        AudioBuffer* buffer = static_cast<AudioBuffer*>(context);
        if (buffer)
        {
            AudioBuffer* head = finishedAudio.load(std::memory_order_relaxed);
            do
            {
                buffer->next = head;
            } while (!finishedAudio.compare_exchange_weak(head, buffer,
                std::memory_order_release, std::memory_order_relaxed));
            pendingAudio.fetch_sub(1, std::memory_order_acq_rel);
            wake.notify_one();
        }
    }

    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override
    {
        failed.store(true, std::memory_order_release);
        wake.notify_one();
    }

    void CollectFinishedAudio()
    {
        AudioBuffer* buffer = finishedAudio.exchange(NULL, std::memory_order_acquire);
        while (buffer)
        {
            AudioBuffer* next = buffer->next;
            delete buffer;
            buffer = next;
        }
    }

    bool InitializeAudio(IMFMediaType* nativeAudioType, ComPtr<IMFMediaType>& decodedAudioType)
    {
        if (!nativeAudioType) return false;

        UINT32 channels = 0;
        UINT32 sampleRate = 0;
        if (FAILED(nativeAudioType->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels)) ||
            FAILED(nativeAudioType->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &sampleRate)) ||
            channels == 0 || sampleRate == 0)
            return false;

        ComPtr<IMFMediaType> outputType;
        HRESULT hr = MFCreateMediaType(&outputType);
        if (FAILED(hr)) return false;

        hr = outputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        if (SUCCEEDED(hr)) hr = outputType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels);
        if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate);
        if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, channels * 2);
        if (SUCCEEDED(hr)) hr = outputType->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, sampleRate * channels * 2);
        if (FAILED(hr)) return false;

        hr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, NULL, outputType.Get());
        if (FAILED(hr)) return false;

        hr = reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, &decodedAudioType);
        if (FAILED(hr)) return false;

        WAVEFORMATEX* waveFormat = NULL;
        UINT32 waveFormatSize = 0;
        hr = MFCreateWaveFormatExFromMFMediaType(decodedAudioType.Get(), &waveFormat, &waveFormatSize, MFWaveFormatExConvertFlag_Normal);
        if (FAILED(hr) || !waveFormat) return false;

        {
            std::lock_guard<std::mutex> lock(audioMutex);
            HRESULT xa = XAudio2Create(&audioEngine, 0, XAUDIO2_DEFAULT_PROCESSOR);
            if (SUCCEEDED(xa))
                xa = audioEngine->CreateMasteringVoice(&masteringVoice);
            if (SUCCEEDED(xa))
                xa = audioEngine->CreateSourceVoice(&sourceVoice, waveFormat, 0,
                    XAUDIO2_DEFAULT_FREQ_RATIO, this, NULL, NULL);

            if (SUCCEEDED(xa))
            {
                audioSampleRate = waveFormat->nSamplesPerSec;
                sourceVoice->SetVolume(volume.load(std::memory_order_relaxed), XAUDIO2_COMMIT_NOW);
                audioClockRate.store(audioSampleRate, std::memory_order_release);
            }
            else
            {
                if (sourceVoice) { sourceVoice->DestroyVoice(); sourceVoice = NULL; }
                if (masteringVoice) { masteringVoice->DestroyVoice(); masteringVoice = NULL; }
                if (audioEngine) { audioEngine->Release(); audioEngine = NULL; }
            }
        }

        CoTaskMemFree(waveFormat);
        return sourceVoice != NULL;
    }

    void DestroyAudio()
    {
        {
            std::lock_guard<std::mutex> lock(audioMutex);
            if (sourceVoice)
            {
                sourceVoice->Stop(0);
                sourceVoice->FlushSourceBuffers();
            }
        }

        for (unsigned int i = 0; i < 200 && pendingAudio.load(std::memory_order_acquire) != 0; ++i)
        {
            CollectFinishedAudio();
            Sleep(5);
        }

        {
            std::lock_guard<std::mutex> lock(audioMutex);
            if (sourceVoice)
            {
                sourceVoice->DestroyVoice();
                sourceVoice = NULL;
            }
            if (masteringVoice)
            {
                masteringVoice->DestroyVoice();
                masteringVoice = NULL;
            }
            if (audioEngine)
            {
                audioEngine->Release();
                audioEngine = NULL;
            }
        }

        CollectFinishedAudio();
        audioClockReady.store(false, std::memory_order_release);
        pendingAudio.store(0, std::memory_order_release);
        audioStarted = false;
        audioSampleRate = 0;
    }

    bool SubmitAudioSample(IMFSample* sample, LONGLONG timestamp)
    {
        if (!sample) return false;

        ComPtr<IMFMediaBuffer> mediaBuffer;
        HRESULT hr = sample->ConvertToContiguousBuffer(&mediaBuffer);
        if (FAILED(hr)) return false;

        BYTE* sourceBytes = NULL;
        DWORD maxLength = 0;
        DWORD currentLength = 0;
        hr = mediaBuffer->Lock(&sourceBytes, &maxLength, &currentLength);
        if (FAILED(hr)) return false;

        if (currentLength == 0)
        {
            mediaBuffer->Unlock();
            return true;
        }

        AudioBuffer* buffer = new (std::nothrow) AudioBuffer();
        if (!buffer)
        {
            mediaBuffer->Unlock();
            return false;
        }
        try
        {
            buffer->bytes.assign(sourceBytes, sourceBytes + currentLength);
        }
        catch (...)
        {
            mediaBuffer->Unlock();
            delete buffer;
            return false;
        }
        mediaBuffer->Unlock();

        bool submitted = false;
        {
            std::lock_guard<std::mutex> lock(audioMutex);
            if (sourceVoice)
            {
                if (!audioClockReady.load(std::memory_order_acquire))
                {
                    XAUDIO2_VOICE_STATE state = {};
                    sourceVoice->GetState(&state, 0);
                    audioBaseTime.store(timestamp, std::memory_order_release);
                    audioBaseSamples.store(state.SamplesPlayed, std::memory_order_release);
                    audioClockReady.store(true, std::memory_order_release);
                }

                XAUDIO2_BUFFER xaBuffer = {};
                xaBuffer.AudioBytes = (UINT32)buffer->bytes.size();
                xaBuffer.pAudioData = buffer->bytes.data();
                xaBuffer.pContext = buffer;
                pendingAudio.fetch_add(1, std::memory_order_acq_rel);
                hr = sourceVoice->SubmitSourceBuffer(&xaBuffer, NULL);
                if (SUCCEEDED(hr))
                {
                    if (!audioStarted)
                    {
                        sourceVoice->Start(0);
                        audioStarted = true;
                    }
                    submitted = true;
                }
                else
                {
                    pendingAudio.fetch_sub(1, std::memory_order_acq_rel);
                }
            }
        }

        if (!submitted) delete buffer;
        return submitted;
    }

    bool QueueVideoSample(IMFSample* sample, LONGLONG timestamp,
        int width, int height, LONG stride)
    {
        if (!sample || width <= 0 || height <= 0) return false;
        if (width > 3840 || height > 2160) return false;

        ComPtr<IMFMediaBuffer> mediaBuffer;
        HRESULT hr = sample->ConvertToContiguousBuffer(&mediaBuffer);
        if (FAILED(hr)) return false;

        BYTE* sourceBytes = NULL;
        DWORD maxLength = 0;
        DWORD currentLength = 0;
        hr = mediaBuffer->Lock(&sourceBytes, &maxLength, &currentLength);
        if (FAILED(hr)) return false;

        const LONG rowStride = (stride == 0 ? width * 4 : stride);
        const size_t sourceRowBytes = (size_t)(rowStride < 0 ? -rowStride : rowStride);
        const size_t requiredBytes = sourceRowBytes * (size_t)height;
        if (sourceRowBytes < (size_t)width * 4 || requiredBytes > currentLength)
        {
            mediaBuffer->Unlock();
            return false;
        }

        SofiWin3xVideoFrame frame;
        frame.width = width;
        frame.height = height;
        frame.timestampSeconds = (double)timestamp / (double)SOFI_HNS_PER_SECOND;
        const size_t frameBytes = (size_t)width * (size_t)height * 4;
        if (frameBytes > SOFI_MAX_VIDEO_QUEUE_BYTES)
        {
            mediaBuffer->Unlock();
            return false;
        }
        try
        {
            frame.rgba.resize(frameBytes);
        }
        catch (...)
        {
            mediaBuffer->Unlock();
            return false;
        }

        for (int y = 0; y < height; ++y)
        {
            const BYTE* sourceRow = sourceBytes +
                (rowStride >= 0 ? (size_t)y * sourceRowBytes : (size_t)(height - 1 - y) * sourceRowBytes);
            unsigned char* targetRow = frame.rgba.data() + (size_t)y * (size_t)width * 4;
            for (int x = 0; x < width; ++x)
            {
                const BYTE* pixel = sourceRow + (size_t)x * 4;
                targetRow[x * 4 + 0] = pixel[2];
                targetRow[x * 4 + 1] = pixel[1];
                targetRow[x * 4 + 2] = pixel[0];
                targetRow[x * 4 + 3] = 255;
            }
        }

        mediaBuffer->Unlock();

        {
            std::lock_guard<std::mutex> lock(frameMutex);
            if (!wallClockReady)
            {
                wallClockBaseSeconds = frame.timestampSeconds;
                wallClockStart = std::chrono::steady_clock::now();
                wallClockReady = true;
            }
            while (!frames.empty() &&
                (frames.size() >= SOFI_MAX_VIDEO_QUEUE ||
                 queuedVideoBytes + frameBytes > SOFI_MAX_VIDEO_QUEUE_BYTES))
            {
                queuedVideoBytes -= frames.front().rgba.size();
                frames.pop_front();
            }
            try
            {
                frames.push_back(std::move(frame));
                queuedVideoBytes += frameBytes;
            }
            catch (...)
            {
                return false;
            }
        }
        wake.notify_one();
        return true;
    }

    double GetPlaybackTimeSeconds() const
    {
        {
            std::lock_guard<std::mutex> lock(audioMutex);
            if (sourceVoice && audioClockReady.load(std::memory_order_acquire))
            {
                XAUDIO2_VOICE_STATE state = {};
                sourceVoice->GetState(&state, 0);
                const UINT64 baseSamples = audioBaseSamples.load(std::memory_order_acquire);
                const DWORD rate = audioClockRate.load(std::memory_order_acquire);
                const LONGLONG baseTime = audioBaseTime.load(std::memory_order_acquire);
                const UINT64 played = state.SamplesPlayed >= baseSamples ? state.SamplesPlayed - baseSamples : 0;
                if (rate != 0)
                    return (double)baseTime / (double)SOFI_HNS_PER_SECOND +
                        (double)played / (double)rate;
            }
        }

        std::lock_guard<std::mutex> lock(frameMutex);
        if (!wallClockReady) return 0.0;
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - wallClockStart;
        return wallClockBaseSeconds + elapsed.count();
    }

    bool TakeDueFrame(double playbackTimeSeconds, SofiWin3xVideoFrame& frame)
    {
        std::lock_guard<std::mutex> lock(frameMutex);
        bool found = false;
        while (!frames.empty() && frames.front().timestampSeconds <= playbackTimeSeconds + 0.008)
        {
            queuedVideoBytes -= frames.front().rgba.size();
            frame = std::move(frames.front());
            frames.pop_front();
            found = true;
        }
        if (found) wake.notify_one();
        return found;
    }

    void ResetPlaybackClock()
    {
        audioClockReady.store(false, std::memory_order_release);
        std::lock_guard<std::mutex> lock(frameMutex);
        frames.clear();
        queuedVideoBytes = 0;
        wallClockReady = false;
    }

    void StopAndJoin()
    {
        stopRequested.store(true, std::memory_order_release);
        wake.notify_all();
        if (worker.joinable()) worker.join();
        workerActive.store(false, std::memory_order_release);
        ready.store(false, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(frameMutex);
            frames.clear();
            queuedVideoBytes = 0;
            wallClockReady = false;
        }
        CollectFinishedAudio();
    }

    void Run()
    {
        workerActive.store(true, std::memory_order_release);

        SofiVideoLog(L"PLAYER_WORKER_START");
        const HRESULT comResult = CoInitializeEx(NULL, COINIT_MULTITHREADED);
        const bool comInitialized = SUCCEEDED(comResult);
        HRESULT hr = comInitialized ? MFStartup(MF_VERSION) : comResult;

        { wchar_t msg[160]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"COM_INIT hr=0x%08X initialized=%d", (unsigned)comResult, comInitialized ? 1 : 0); SofiVideoLog(msg); }
        { wchar_t msg[160]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"MFSTARTUP hr=0x%08X", (unsigned)hr); SofiVideoLog(msg); }
        if (FAILED(hr))
        {
            wchar_t msg[128]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"WORKER_ABORT_MFSTARTUP hr=0x%08X", (unsigned)hr); SofiVideoLog(msg);
            workerActive.store(false, std::memory_order_release);
            if (comInitialized) CoUninitialize();
            return;
        }

        ComPtr<IMFAttributes> attributes;
        hr = MFCreateAttributes(&attributes, 2);
        if (SUCCEEDED(hr))
            hr = attributes->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);

        ComPtr<IMFSourceReader> sourceReader;
        if (SUCCEEDED(hr))
            hr = MFCreateSourceReaderFromURL(filePath.c_str(), attributes.Get(), &sourceReader);
        { wchar_t msg[1200]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"SOURCE_READER_OPEN hr=0x%08X path=%s", (unsigned)hr, filePath.c_str()); SofiVideoLog(msg); }

        reader = sourceReader;
        ComPtr<IMFMediaType> nativeVideoType;
        ComPtr<IMFMediaType> videoOutputType;
        ComPtr<IMFMediaType> decodedVideoType;
        UINT32 width = 0, height = 0;
        LONG stride = 0;
        bool hasAudio = false;

        if (SUCCEEDED(hr))
            hr = reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);

        if (SUCCEEDED(hr))
            hr = reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);

        if (SUCCEEDED(hr))
        {
            HRESULT videoHr = reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &nativeVideoType);
            if (SUCCEEDED(videoHr))
            {
                videoHr = MFCreateMediaType(&videoOutputType);
                if (SUCCEEDED(videoHr)) videoHr = videoOutputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
                if (SUCCEEDED(videoHr)) videoHr = videoOutputType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
                if (SUCCEEDED(videoHr)) videoHr = reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, videoOutputType.Get());
                if (SUCCEEDED(videoHr)) videoHr = reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, &decodedVideoType);
                if (SUCCEEDED(videoHr)) videoHr = MFGetAttributeSize(decodedVideoType.Get(), MF_MT_FRAME_SIZE, &width, &height);
                UINT32 strideValue = 0;
                if (SUCCEEDED(videoHr))
                {
                    if (SUCCEEDED(decodedVideoType->GetUINT32(MF_MT_DEFAULT_STRIDE, &strideValue)))
                        stride = (LONG)strideValue;
                    else
                        stride = (LONG)(width * 4);
                }
                hr = videoHr;
            }
            else hr = videoHr;
        }

        ComPtr<IMFMediaType> nativeAudioType;
        ComPtr<IMFMediaType> decodedAudioType;
        if (SUCCEEDED(hr))
        {
            if (SUCCEEDED(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, &nativeAudioType)))
            {
                if (SUCCEEDED(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE)))
                    hasAudio = InitializeAudio(nativeAudioType.Get(), decodedAudioType);
                else
                    hasAudio = false;
            }
        }

        if (SUCCEEDED(hr))
            reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);

        { wchar_t msg[256]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"VIDEO_CONFIG hr=0x%08X width=%u height=%u stride=%ld audio=%d", (unsigned)hr, width, height, stride, hasAudio ? 1 : 0); SofiVideoLog(msg); }
        if (SUCCEEDED(hr) && width > 0 && height > 0)
        {
            ready.store(true, std::memory_order_release);
            SofiVideoLog(L"VIDEO_READY");
        }
        else
        {
            failed.store(true, std::memory_order_release);
            SofiVideoLog(L"VIDEO_CONFIG_FAILED");
        }

        UINT64 readSamples = 0;
        UINT64 videoSamples = 0;
        UINT64 queuedFrames = 0;
        bool videoEnded = false;
        bool audioEnded = !hasAudio;
        bool audioStreamEnded = !hasAudio;

        while (SUCCEEDED(hr) && !stopRequested.load(std::memory_order_acquire) &&
            !failed.load(std::memory_order_acquire))
        {
            CollectFinishedAudio();

            // If the audio stream ends before video, keep the video clock moving
            // after XAudio2 has consumed its final submitted buffer.
            if (audioStreamEnded && !videoEnded &&
                pendingAudio.load(std::memory_order_acquire) == 0 &&
                audioClockReady.load(std::memory_order_acquire))
            {
                const double handoffTime = GetPlaybackTimeSeconds();
                audioClockReady.store(false, std::memory_order_release);
                std::lock_guard<std::mutex> lock(frameMutex);
                wallClockBaseSeconds = handoffTime;
                wallClockStart = std::chrono::steady_clock::now();
                wallClockReady = true;
            }

            if (pendingAudio.load(std::memory_order_acquire) >= SOFI_MAX_AUDIO_QUEUE)
            {
                std::unique_lock<std::mutex> lock(frameMutex);
                wake.wait_for(lock, std::chrono::milliseconds(4), [this]()
                {
                    return stopRequested.load(std::memory_order_acquire) ||
                        pendingAudio.load(std::memory_order_acquire) < SOFI_MAX_AUDIO_QUEUE;
                });
                continue;
            }

            DWORD actualStream = 0;
            DWORD flags = 0;
            LONGLONG timestamp = 0;
            ComPtr<IMFSample> sample;
            hr = reader->ReadSample(MF_SOURCE_READER_ANY_STREAM, 0,
                &actualStream, &flags, &timestamp, &sample);
            ++readSamples;
            if (FAILED(hr))
            {
                wchar_t msg[160]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"READ_SAMPLE_FAILED hr=0x%08X reads=%llu", (unsigned)hr, (unsigned long long)readSamples); SofiVideoLog(msg);
                break;
            }
            if (readSamples <= 12 || (readSamples % 300) == 0)
            {
                wchar_t msg[256]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"READ_SAMPLE n=%llu stream=%u flags=0x%08X timestamp=%lld sample=%d", (unsigned long long)readSamples, actualStream, flags, timestamp, sample ? 1 : 0); SofiVideoLog(msg);
            }

            if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
            {
                ComPtr<IMFMediaType> streamType;
                GUID majorType = GUID_NULL;
                if (SUCCEEDED(reader->GetCurrentMediaType(actualStream, &streamType)))
                    streamType->GetGUID(MF_MT_MAJOR_TYPE, &majorType);

                if (majorType == MFMediaType_Video) videoEnded = true;
                else if (majorType == MFMediaType_Audio)
                {
                    audioEnded = true;
                    audioStreamEnded = true;
                }
                else
                {
                    videoEnded = true;
                    audioEnded = true;
                    audioStreamEnded = true;
                }
            }

            if (sample)
            {
                ComPtr<IMFMediaType> streamType;
                GUID majorType = GUID_NULL;
                if (SUCCEEDED(reader->GetCurrentMediaType(actualStream, &streamType)))
                    streamType->GetGUID(MF_MT_MAJOR_TYPE, &majorType);

                if (majorType == MFMediaType_Video)
                {
                    ++videoSamples;
                    const bool queued = QueueVideoSample(sample.Get(), timestamp, (int)width, (int)height, stride);
                    if (queued) ++queuedFrames;
                    if (videoSamples <= 12 || !queued || (videoSamples % 300) == 0)
                    {
                        wchar_t msg[256]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"VIDEO_SAMPLE n=%llu queued=%d framesQueued=%llu timestamp=%lld", (unsigned long long)videoSamples, queued ? 1 : 0, (unsigned long long)queuedFrames, timestamp); SofiVideoLog(msg);
                    }
                }
                else if (majorType == MFMediaType_Audio && hasAudio)
                    SubmitAudioSample(sample.Get(), timestamp);
            }

            if (videoEnded && audioEnded)
            {
                for (unsigned int i = 0; i < 200 && pendingAudio.load(std::memory_order_acquire) != 0 &&
                    !stopRequested.load(std::memory_order_acquire); ++i)
                {
                    CollectFinishedAudio();
                    Sleep(5);
                }
                if (stopRequested.load(std::memory_order_acquire)) break;

                PROPVARIANT position;
                PropVariantInit(&position);
                position.vt = VT_I8;
                position.hVal.QuadPart = 0;
                HRESULT seekHr = reader->SetCurrentPosition(GUID_NULL, position);
                PropVariantClear(&position);
                if (FAILED(seekHr)) break;

                videoEnded = false;
                audioEnded = !hasAudio;
                audioStreamEnded = !hasAudio;
                ResetPlaybackClock();
            }
        }

        { wchar_t msg[256]; _snwprintf_s(msg, _countof(msg), _TRUNCATE, L"WORKER_EXIT hr=0x%08X reads=%llu videoSamples=%llu queuedFrames=%llu failed=%d", (unsigned)hr, (unsigned long long)readSamples, (unsigned long long)videoSamples, (unsigned long long)queuedFrames, failed.load() ? 1 : 0); SofiVideoLog(msg); }
        ready.store(false, std::memory_order_release);
        DestroyAudio();

        // Release every Media Foundation interface before MFShutdown and COM teardown.
        reader.Reset();
        decodedAudioType.Reset();
        nativeAudioType.Reset();
        decodedVideoType.Reset();
        videoOutputType.Reset();
        nativeVideoType.Reset();
        sourceReader.Reset();
        attributes.Reset();

        if (SUCCEEDED(hr) && failed.load(std::memory_order_acquire))
            hr = E_FAIL;

        MFShutdown();
        if (comInitialized) CoUninitialize();
        workerActive.store(false, std::memory_order_release);
    }

    ComPtr<IMFSourceReader> reader;
};

SofiWin3xVideoPlayer::SofiWin3xVideoPlayer() : m_impl(new Impl()) {}

SofiWin3xVideoPlayer::~SofiWin3xVideoPlayer()
{
    Close();
}

bool SofiWin3xVideoPlayer::OpenFile(const std::wstring& path)
{
    if (!m_impl || path.empty()) return false;
    Close();
    m_impl->filePath = path;
    m_impl->stopRequested.store(false, std::memory_order_release);
    m_impl->failed.store(false, std::memory_order_release);
    try
    {
        m_impl->worker = std::thread(&Impl::Run, m_impl.get());
    }
    catch (...)
    {
        m_impl->workerActive.store(false, std::memory_order_release);
        return false;
    }
    return true;
}

bool SofiWin3xVideoPlayer::OpenFirstVideoInDirectory(const std::wstring& directory)
{
    std::vector<std::wstring> files;
    FindMp4Files(directory, files, 0);
    if (files.empty())
    {
        wchar_t msg[MAX_PATH + 64]; _snwprintf_s(msg, _countof(msg), _TRUNCATE,
            L"NO_MP4_FOUND_IN_DIRECTORY: %s", directory.c_str());
        SofiVideoLog(msg);
        return false;
    }
    {
        wchar_t msg[128]; _snwprintf_s(msg, _countof(msg), _TRUNCATE,
            L"MP4_SCAN_COMPLETE: found=%u", (unsigned)files.size());
        SofiVideoLog(msg);
    }

    std::sort(files.begin(), files.end(), [](const std::wstring& a, const std::wstring& b)
    {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    });
    return OpenFile(files.front());
}

void SofiWin3xVideoPlayer::Close()
{
    if (m_impl) m_impl->StopAndJoin();
}

bool SofiWin3xVideoPlayer::IsWorkerActive() const
{
    return m_impl && m_impl->workerActive.load(std::memory_order_acquire);
}

bool SofiWin3xVideoPlayer::IsReady() const
{
    return m_impl && m_impl->ready.load(std::memory_order_acquire);
}

void SofiWin3xVideoPlayer::SetVolume(float volume)
{
    if (!m_impl) return;
    volume = (std::max)(0.0f, (std::min)(1.0f, volume));
    m_impl->volume.store(volume, std::memory_order_release);

    std::lock_guard<std::mutex> lock(m_impl->audioMutex);
    if (m_impl->sourceVoice)
        m_impl->sourceVoice->SetVolume(volume, XAUDIO2_COMMIT_NOW);
}

double SofiWin3xVideoPlayer::GetPlaybackTimeSeconds() const
{
    return m_impl ? m_impl->GetPlaybackTimeSeconds() : 0.0;
}

bool SofiWin3xVideoPlayer::TakeDueFrame(double playbackTimeSeconds, SofiWin3xVideoFrame& frame)
{
    return m_impl && m_impl->TakeDueFrame(playbackTimeSeconds, frame);
}

#else

struct SofiWin3xVideoPlayer::Impl {};
SofiWin3xVideoPlayer::SofiWin3xVideoPlayer() : m_impl(new Impl()) {}
SofiWin3xVideoPlayer::~SofiWin3xVideoPlayer() {}
bool SofiWin3xVideoPlayer::OpenFile(const std::wstring&) { return false; }
bool SofiWin3xVideoPlayer::OpenFirstVideoInDirectory(const std::wstring&) { return false; }
void SofiWin3xVideoPlayer::Close() {}
bool SofiWin3xVideoPlayer::IsWorkerActive() const { return false; }
bool SofiWin3xVideoPlayer::IsReady() const { return false; }
void SofiWin3xVideoPlayer::SetVolume(float) {}
double SofiWin3xVideoPlayer::GetPlaybackTimeSeconds() const { return 0.0; }
bool SofiWin3xVideoPlayer::TakeDueFrame(double, SofiWin3xVideoFrame&) { return false; }

#endif
