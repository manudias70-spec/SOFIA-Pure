#pragma once

#include <string>
#include <vector>
#include <memory>

struct SofiWin3xVideoFrame
{
    int width;
    int height;
    double timestampSeconds;
    std::vector<unsigned char> rgba;

    SofiWin3xVideoFrame() : width(0), height(0), timestampSeconds(0.0) {}
};

class SofiWin3xVideoPlayer
{
public:
    SofiWin3xVideoPlayer();
    ~SofiWin3xVideoPlayer();

    SofiWin3xVideoPlayer(const SofiWin3xVideoPlayer&) = delete;
    SofiWin3xVideoPlayer& operator=(const SofiWin3xVideoPlayer&) = delete;

    bool OpenFile(const std::wstring& path);
    bool OpenFirstVideoInDirectory(const std::wstring& directory);
    void Close();

    bool IsWorkerActive() const;
    bool IsReady() const;
    void SetVolume(float volume);
    double GetPlaybackTimeSeconds() const;
    bool TakeDueFrame(double playbackTimeSeconds, SofiWin3xVideoFrame& frame);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
