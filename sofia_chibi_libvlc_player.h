#pragma once

// SOFI CHIBI video output. libVLC decodes on its own worker threads;
// OpenGL texture creation and updates happen only on the ImGui/UI thread.
#include <windows.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <array>
#include <mutex>
#include <algorithm>
#include <cstring>

extern "C" { void* SDL_GL_GetProcAddress(const char* proc); }

class SofiChibiLibVlcPlayer
{
private:
	struct libvlc_instance_t;
	struct libvlc_media_t;
	struct libvlc_media_player_t;

	typedef libvlc_instance_t* (__cdecl *FnLibVlcNew)(int, const char* const*);
	typedef void (__cdecl *FnLibVlcRelease)(libvlc_instance_t*);
	typedef libvlc_media_t* (__cdecl *FnMediaNewPath)(libvlc_instance_t*, const char*);
	typedef void (__cdecl *FnMediaAddOption)(libvlc_media_t*, const char*);
	typedef void (__cdecl *FnMediaRelease)(libvlc_media_t*);
	typedef libvlc_media_player_t* (__cdecl *FnPlayerNewFromMedia)(libvlc_media_t*);
	typedef void (__cdecl *FnPlayerRelease)(libvlc_media_player_t*);
	typedef int (__cdecl *FnPlayerPlay)(libvlc_media_player_t*);
	typedef void (__cdecl *FnPlayerStop)(libvlc_media_player_t*);
	typedef int (__cdecl *FnAudioSetVolume)(libvlc_media_player_t*, int);
	typedef void (__cdecl *FnPlayerSetPause)(libvlc_media_player_t*, int);
	typedef void (__cdecl *FnPlayerSetMedia)(libvlc_media_player_t*, libvlc_media_t*);
	typedef int (__cdecl *FnPlayerGetState)(libvlc_media_player_t*);
	typedef void (__cdecl *FnVideoSetCallbacks)(libvlc_media_player_t*, void* (__cdecl *)(void*, void**), void (__cdecl *)(void*, void*, void* const*), void (__cdecl *)(void*, void*), void*);
	typedef void (__cdecl *FnVideoSetFormatCallbacks)(libvlc_media_player_t*, unsigned (__cdecl *)(void**, char*, unsigned*, unsigned*, unsigned*, unsigned*), void (__cdecl *)(void*));

	typedef void (APIENTRY *FnGlGenTextures)(int, unsigned int*);
	typedef void (APIENTRY *FnGlDeleteTextures)(int, const unsigned int*);
	typedef void (APIENTRY *FnGlBindTexture)(unsigned int, unsigned int);
	typedef void (APIENTRY *FnGlTexParameteri)(unsigned int, unsigned int, int);
	typedef void (APIENTRY *FnGlTexImage2D)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
	typedef void (APIENTRY *FnGlTexSubImage2D)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
	typedef void (APIENTRY *FnGlPixelStorei)(unsigned int, int);

	struct FrameSlot
	{
		std::vector<unsigned char> pixels;
		bool writing;
		uint64_t sequence;
		FrameSlot() : writing(false), sequence(0) {}
	};

	HMODULE mDll;
	libvlc_instance_t* mInstance;
	libvlc_media_player_t* mPlayer;
	FnLibVlcRelease mInstanceRelease;
	FnMediaNewPath mMediaNewPath;
	FnMediaAddOption mMediaAddOption;
	FnMediaRelease mMediaRelease;
	FnPlayerNewFromMedia mPlayerNewFromMedia;
	FnPlayerRelease mPlayerRelease;
	FnPlayerPlay mPlayerPlay;
	FnPlayerStop mPlayerStop;
	FnAudioSetVolume mAudioSetVolume;
	FnPlayerSetPause mPlayerSetPause;
	FnPlayerSetMedia mPlayerSetMedia;
	FnPlayerGetState mPlayerGetState;
	int mVolume;
	bool mPaused;
	std::wstring mTransitionPath;
	std::wstring mActionsDirectory;
	std::wstring mActionPath;
	bool mActionMode;
	std::vector<std::wstring> mRestVideos;
	size_t mRestVideoIndex;
	bool mPlayingTransition;
	std::wstring mCurrentClip;
	FnVideoSetCallbacks mVideoSetCallbacks;
	FnVideoSetFormatCallbacks mVideoSetFormatCallbacks;

	FnGlGenTextures mGlGenTextures;
	FnGlDeleteTextures mGlDeleteTextures;
	FnGlBindTexture mGlBindTexture;
	FnGlTexParameteri mGlTexParameteri;
	FnGlTexImage2D mGlTexImage2D;
	FnGlTexSubImage2D mGlTexSubImage2D;
	FnGlPixelStorei mGlPixelStorei;
	bool mGlFunctionsLoaded;

	std::array<FrameSlot, 4> mFrames;
	std::mutex mFrameMutex;
	int mLatestFrame;
	int mNextFrame;
	uint64_t mFrameSequence;
	uint64_t mLastUploadedSequence;
	unsigned int mFrameWidth;
	unsigned int mFrameHeight;
	std::vector<unsigned char> mUploadBuffer;

	unsigned int mTexture;
	unsigned int mTextureWidth;
	unsigned int mTextureHeight;
	bool mAttempted;
	bool mStarted;
	std::string mStatus;

	static bool ToUtf8(const std::wstring& input, std::string& output)
	{
		const int needed = WideCharToMultiByte(CP_UTF8, 0, input.c_str(), -1, NULL, 0, NULL, NULL);
		if (needed <= 1) return false;
		std::vector<char> buffer((size_t)needed);
		if (!WideCharToMultiByte(CP_UTF8, 0, input.c_str(), -1, buffer.data(), needed, NULL, NULL)) return false;
		output.assign(buffer.data());
		return true;
	}

	static bool GetExecutableDirectory(std::wstring& directory)
	{
		wchar_t path[32768] = {};
		const DWORD length = GetModuleFileNameW(NULL, path, (DWORD)(sizeof(path) / sizeof(path[0])));
		if (!length || length >= sizeof(path) / sizeof(path[0])) return false;
		std::wstring fullPath(path, length);
		const size_t slash = fullPath.find_last_of(L"\\/");
		if (slash == std::wstring::npos) return false;
		directory.assign(fullPath, 0, slash);
		return true;
	}

	template <typename T>
	bool LoadVlcFunction(T& function, const char* name)
	{
		function = reinterpret_cast<T>(GetProcAddress(mDll, name));
		return function != NULL;
	}

	static std::wstring EscapePowerShellLiteral(const std::wstring& value)
	{
		std::wstring escaped;
		for (size_t i = 0; i < value.size(); ++i)
		{
			if (value[i] == (wchar_t)0x27) escaped += L"''";
			else escaped += value[i];
		}
		return escaped;
	}

	static bool InstallVlcRuntime(const std::wstring& archivePath, const std::wstring& destinationPath)
	{
		if (!CreateDirectoryW(destinationPath.c_str(), NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
			return false;

		const std::wstring script = L"$ErrorActionPreference='Stop'; Expand-Archive -LiteralPath '" +
			EscapePowerShellLiteral(archivePath) + L"' -DestinationPath '" +
			EscapePowerShellLiteral(destinationPath) + L"' -Force; if (!(Test-Path -LiteralPath '" +
			EscapePowerShellLiteral(destinationPath + L"\\libvlc.dll") + L"')) { exit 3 }";
		std::wstring command = L"powershell.exe -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" + script + L"\"";
		std::vector<wchar_t> mutableCommand(command.begin(), command.end());
		mutableCommand.push_back(0);

		STARTUPINFOW startup = {};
		startup.cb = sizeof(startup);
		PROCESS_INFORMATION process = {};
		if (!CreateProcessW(NULL, mutableCommand.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW,
			NULL, NULL, &startup, &process))
			return false;

		WaitForSingleObject(process.hProcess, INFINITE);
		DWORD exitCode = 1;
		GetExitCodeProcess(process.hProcess, &exitCode);
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
		return exitCode == 0;
	}

	bool LoadVlc()
	{
		std::wstring base;
		if (!GetExecutableDirectory(base))
		{
			mStatus = "No se pudo localizar la carpeta del programa.";
			return false;
		}

		const std::wstring videoDirectory = base + L"\\Video";
		const std::wstring vlcDirectory = videoDirectory + L"\\VLC";
		// The source ZIP contains its own SOFI_STATION_LIVE_VIDEOS root folder.
		// Prefer the extracted nested layout, but also accept a flattened folder.
		const std::wstring extractedRoot = videoDirectory + L"\\SOFI_STATION_LIVE_VIDEOS";
		const std::wstring nestedRoot = extractedRoot + L"\\SOFI_STATION_LIVE_VIDEOS";
		const std::wstring liveRoot = (GetFileAttributesW(nestedRoot.c_str()) != INVALID_FILE_ATTRIBUTES)
			? nestedRoot : extractedRoot;
		const std::wstring transitionDirectory = liveRoot + L"\\00_INTRO_COMUN";
		const std::wstring restDirectory = liveRoot + L"\\01_REPOSO_STANDBY_Y_TRANSICIONES";
		mActionsDirectory = liveRoot + L"\\02_ACCIONES_PM";
		mTransitionPath = transitionDirectory + L"\\02_Transicion_VHS.mp4";
		const std::wstring dllPath = vlcDirectory + L"\\libvlc.dll";
		const std::wstring coreDllPath = vlcDirectory + L"\\libvlccore.dll";
		const std::wstring pluginsPath = vlcDirectory + L"\\plugins";
		const std::wstring runtimeArchive = videoDirectory + L"\\VLC-runtime.zip";
		if (GetFileAttributesW(mTransitionPath.c_str()) == INVALID_FILE_ATTRIBUTES)
		{
			mStatus = "Falta 00_INTRO_COMUN\\02_Transicion_VHS.mp4.";
			return false;
		}
		mRestVideos.clear();
		WIN32_FIND_DATAW findData = {};
		const std::wstring searchPattern = restDirectory + L"\\*.mp4";
		HANDLE findHandle = FindFirstFileW(searchPattern.c_str(), &findData);
		if (findHandle != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
					mRestVideos.push_back(restDirectory + L"\\" + findData.cFileName);
			} while (FindNextFileW(findHandle, &findData));
			FindClose(findHandle);
		}
		std::sort(mRestVideos.begin(), mRestVideos.end());
		if (mRestVideos.empty())
		{
			mStatus = "No se encontraron MP4 en 01_REPOSO_STANDBY_Y_TRANSICIONES.";
			return false;
		}
		mRestVideoIndex = 0;
		mPlayingTransition = true;
		if (GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES ||
			GetFileAttributesW(coreDllPath.c_str()) == INVALID_FILE_ATTRIBUTES ||
			GetFileAttributesW(pluginsPath.c_str()) == INVALID_FILE_ATTRIBUTES)
		{
			if (GetFileAttributesW(runtimeArchive.c_str()) == INVALID_FILE_ATTRIBUTES)
			{
				mStatus = "Falta Video\\VLC-runtime.zip";
				return false;
			}
			mStatus = "Instalando bibliotecas de video...";
			if (!InstallVlcRuntime(runtimeArchive, vlcDirectory) ||
				GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES ||
				GetFileAttributesW(coreDllPath.c_str()) == INVALID_FILE_ATTRIBUTES ||
				GetFileAttributesW(pluginsPath.c_str()) == INVALID_FILE_ATTRIBUTES)
			{
				mStatus = "No se pudo instalar el runtime de VLC.";
				return false;
			}
		}

		std::string pluginsUtf8;
		if (!ToUtf8(pluginsPath, pluginsUtf8))
		{
			mStatus = "No se pudieron preparar las rutas de VLC.";
			return false;
		}

		mDll = LoadLibraryExW(dllPath.c_str(), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
		if (!mDll)
		{
			mStatus = "No se pudo cargar libvlc.dll.";
			return false;
		}

		FnLibVlcNew createInstance = NULL;
		if (!LoadVlcFunction(createInstance, "libvlc_new") ||
			!LoadVlcFunction(mInstanceRelease, "libvlc_release") ||
			!LoadVlcFunction(mMediaNewPath, "libvlc_media_new_path") ||
			!LoadVlcFunction(mMediaAddOption, "libvlc_media_add_option") ||
			!LoadVlcFunction(mMediaRelease, "libvlc_media_release") ||
			!LoadVlcFunction(mPlayerNewFromMedia, "libvlc_media_player_new_from_media") ||
			!LoadVlcFunction(mPlayerRelease, "libvlc_media_player_release") ||
			!LoadVlcFunction(mPlayerPlay, "libvlc_media_player_play") ||
			!LoadVlcFunction(mPlayerStop, "libvlc_media_player_stop") ||
			!LoadVlcFunction(mAudioSetVolume, "libvlc_audio_set_volume") ||
			!LoadVlcFunction(mPlayerSetPause, "libvlc_media_player_set_pause") ||
			!LoadVlcFunction(mPlayerSetMedia, "libvlc_media_player_set_media") ||
			!LoadVlcFunction(mPlayerGetState, "libvlc_media_player_get_state") ||
			!LoadVlcFunction(mVideoSetCallbacks, "libvlc_video_set_callbacks") ||
			!LoadVlcFunction(mVideoSetFormatCallbacks, "libvlc_video_set_format_callbacks"))
		{
			mStatus = "La DLL de VLC no contiene todas las funciones necesarias.";
			return false;
		}

		const std::string pluginOption = "--plugin-path=" + pluginsUtf8;
		const char* arguments[] = { "--no-video-title-show", pluginOption.c_str() };
		mInstance = createInstance(2, arguments);
		if (!mInstance)
		{
			mStatus = "libVLC no pudo inicializarse. Revisá Video\\VLC\\plugins.";
			return false;
		}

		if (!PlayClip(mTransitionPath, true))
			return false;
		return true;
	}

	bool PlayClip(const std::wstring& clipPath, bool isTransition)
	{
		std::string clipUtf8;
		if (!ToUtf8(clipPath, clipUtf8))
		{
			mStatus = "No se pudo preparar la ruta del vídeo.";
			return false;
		}
		libvlc_media_t* media = mMediaNewPath(mInstance, clipUtf8.c_str());
		if (!media)
		{
			mStatus = "libVLC no pudo abrir el siguiente MP4.";
			return false;
		}

		if (!mPlayer)
		{
			mPlayer = mPlayerNewFromMedia(media);
			mMediaRelease(media);
			if (!mPlayer)
			{
				mStatus = "libVLC no pudo crear el reproductor.";
				return false;
			}
			mVideoSetCallbacks(mPlayer, &LockFrame, &UnlockFrame, &DisplayFrame, this);
			mVideoSetFormatCallbacks(mPlayer, &SetupVideoFormat, &CleanupVideoFormat);
		}
		else
		{
			mPlayerStop(mPlayer);
			mPlayerSetMedia(mPlayer, media);
			mMediaRelease(media);
		}

		if (mPlayerPlay(mPlayer) != 0)
		{
			mStatus = "libVLC no pudo iniciar el siguiente vídeo.";
			return false;
		}
		mStarted = true;
		mPaused = false;
		mPlayingTransition = isTransition;
		mCurrentClip = clipPath;
		mAudioSetVolume(mPlayer, mVolume);
		const size_t slash = clipPath.find_last_of(L"\\/");
		const std::wstring fileName = (slash == std::wstring::npos) ? clipPath : clipPath.substr(slash + 1);
		std::string displayName;
		ToUtf8(fileName, displayName);
		mStatus = "Reproduciendo " + displayName + ".";
		return true;
	}

	void AdvancePlaylistIfEnded()
	{
		if (!mPlayer || !mStarted || mPaused || !mPlayerGetState) return;
		// libvlc_state_t: Ended=6, Error=7.
		const int state = mPlayerGetState(mPlayer);
		if (state != 6 && state != 7) return;

		if (mPlayingTransition)
		{
			if (mActionMode) PlayClip(mActionPath, false);
			else
			{
				if (mRestVideoIndex >= mRestVideos.size()) mRestVideoIndex = 0;
				PlayClip(mRestVideos[mRestVideoIndex++], false);
			}
		}
		else if (mActionMode) PlayClip(mActionPath, false);
		else PlayClip(mTransitionPath, true);
	}

	bool LoadGlFunctions()
	{
		mGlGenTextures = reinterpret_cast<FnGlGenTextures>(SDL_GL_GetProcAddress("glGenTextures"));
		mGlDeleteTextures = reinterpret_cast<FnGlDeleteTextures>(SDL_GL_GetProcAddress("glDeleteTextures"));
		mGlBindTexture = reinterpret_cast<FnGlBindTexture>(SDL_GL_GetProcAddress("glBindTexture"));
		mGlTexParameteri = reinterpret_cast<FnGlTexParameteri>(SDL_GL_GetProcAddress("glTexParameteri"));
		mGlTexImage2D = reinterpret_cast<FnGlTexImage2D>(SDL_GL_GetProcAddress("glTexImage2D"));
		mGlTexSubImage2D = reinterpret_cast<FnGlTexSubImage2D>(SDL_GL_GetProcAddress("glTexSubImage2D"));
		mGlPixelStorei = reinterpret_cast<FnGlPixelStorei>(SDL_GL_GetProcAddress("glPixelStorei"));
		mGlFunctionsLoaded = mGlGenTextures && mGlDeleteTextures && mGlBindTexture &&
			mGlTexParameteri && mGlTexImage2D && mGlTexSubImage2D && mGlPixelStorei;
		return mGlFunctionsLoaded;
	}

	void InitializeFrameBuffers(unsigned int width, unsigned int height)
	{
		std::lock_guard<std::mutex> lock(mFrameMutex);
		mFrameWidth = width;
		mFrameHeight = height;
		const size_t bytes = (size_t)width * (size_t)height * 4;
		for (size_t i = 0; i < mFrames.size(); ++i)
		{
			mFrames[i].pixels.assign(bytes, 0);
			mFrames[i].writing = false;
			mFrames[i].sequence = 0;
		}
		mLatestFrame = -1;
		mNextFrame = 0;
		mFrameSequence = 0;
		mLastUploadedSequence = 0;
	}

	void ClearFrameBuffers()
	{
		std::lock_guard<std::mutex> lock(mFrameMutex);
		for (size_t i = 0; i < mFrames.size(); ++i)
		{
			mFrames[i].pixels.clear();
			mFrames[i].writing = false;
			mFrames[i].sequence = 0;
		}
		mLatestFrame = -1;
		mFrameWidth = 0;
		mFrameHeight = 0;
		mLastUploadedSequence = 0;
	}

	static unsigned __cdecl SetupVideoFormat(void** opaque, char* chroma, unsigned* width,
		unsigned* height, unsigned* pitches, unsigned* lines)
	{
		if (!opaque || !*opaque || !chroma || !width || !height || !pitches || !lines) return 0;
		SofiChibiLibVlcPlayer* self = static_cast<SofiChibiLibVlcPlayer*>(*opaque);
		if (!*width || !*height || *width > 8192 || *height > 8192) return 0;
		memcpy(chroma, "RV32", 4);
		*pitches = (*width) * 4;
		*lines = *height;
		self->InitializeFrameBuffers(*width, *height);
		return 1;
	}

	static void __cdecl CleanupVideoFormat(void* opaque)
	{
		SofiChibiLibVlcPlayer* self = static_cast<SofiChibiLibVlcPlayer*>(opaque);
		if (self) self->ClearFrameBuffers();
	}

	static void* __cdecl LockFrame(void* opaque, void** planes)
	{
		SofiChibiLibVlcPlayer* self = static_cast<SofiChibiLibVlcPlayer*>(opaque);
		if (!self || !planes) return NULL;
		std::lock_guard<std::mutex> lock(self->mFrameMutex);
		for (size_t attempt = 0; attempt < self->mFrames.size(); ++attempt)
		{
			const int index = (self->mNextFrame + (int)attempt) % (int)self->mFrames.size();
			FrameSlot& slot = self->mFrames[(size_t)index];
			if (index == self->mLatestFrame || slot.writing || slot.pixels.empty()) continue;
			slot.writing = true;
			self->mNextFrame = (index + 1) % (int)self->mFrames.size();
			planes[0] = slot.pixels.data();
			return &slot;
		}
		planes[0] = NULL;
		return NULL;
	}

	static void __cdecl UnlockFrame(void* opaque, void* picture, void* const*)
	{
		SofiChibiLibVlcPlayer* self = static_cast<SofiChibiLibVlcPlayer*>(opaque);
		FrameSlot* slot = static_cast<FrameSlot*>(picture);
		if (!self || !slot) return;
		std::lock_guard<std::mutex> lock(self->mFrameMutex);
		slot->writing = false;
		slot->sequence = ++self->mFrameSequence;
		self->mLatestFrame = (int)(slot - &self->mFrames[0]);
	}

	static void __cdecl DisplayFrame(void*, void*) {}

	bool CopyLatestFrame()
	{
		std::lock_guard<std::mutex> lock(mFrameMutex);
		if (mLatestFrame < 0 || mFrameWidth == 0 || mFrameHeight == 0) return false;
		const FrameSlot& slot = mFrames[(size_t)mLatestFrame];
		if (slot.sequence == mLastUploadedSequence || slot.pixels.empty()) return false;
		mUploadBuffer.resize(slot.pixels.size());
		memcpy(mUploadBuffer.data(), slot.pixels.data(), slot.pixels.size());
		mLastUploadedSequence = slot.sequence;
		return true;
	}

	void ReleaseTexture()
	{
		if (mTexture && mGlFunctionsLoaded && mGlDeleteTextures)
			mGlDeleteTextures(1, &mTexture);
		mTexture = 0;
		mTextureWidth = 0;
		mTextureHeight = 0;
	}

public:
	SofiChibiLibVlcPlayer()
		: mDll(NULL), mInstance(NULL), mPlayer(NULL), mInstanceRelease(NULL),
		  mMediaNewPath(NULL), mMediaAddOption(NULL), mMediaRelease(NULL),
		  mPlayerNewFromMedia(NULL), mPlayerRelease(NULL), mPlayerPlay(NULL), mPlayerStop(NULL),
		  mPlayerSetMedia(NULL), mPlayerGetState(NULL), mVideoSetCallbacks(NULL), mVideoSetFormatCallbacks(NULL),
		  mRestVideoIndex(0), mPlayingTransition(true), mActionMode(false),
		  mGlGenTextures(NULL), mGlDeleteTextures(NULL), mGlBindTexture(NULL),
		  mGlTexParameteri(NULL), mGlTexImage2D(NULL), mGlTexSubImage2D(NULL),
		  mGlPixelStorei(NULL), mGlFunctionsLoaded(false), mLatestFrame(-1),
		  mNextFrame(0), mFrameSequence(0), mLastUploadedSequence(0),
		  mFrameWidth(0), mFrameHeight(0), mTexture(0), mTextureWidth(0),
		  mTextureHeight(0), mAttempted(false), mStarted(false), mPlayerSetPause(NULL), mVolume(70), mPaused(false), mStatus("Esperando reproducción.")
	{
	}

	~SofiChibiLibVlcPlayer()
	{
		Stop(false);
	}

	bool Start()
	{
		if (mStarted && mPlayer) return true;
		if (mAttempted) return false;
		mAttempted = true;
		if (!LoadVlc())
		{
			const std::string error = mStatus;
			Stop(false);
			mAttempted = true;
			mStatus = error;
			return false;
		}
		return true;
	}

	unsigned int UpdateTexture()
	{
		if (!mStarted || !mPlayer) return 0;
		AdvancePlaylistIfEnded();
		if (!CopyLatestFrame()) return mTexture;
		if (!mGlFunctionsLoaded && !LoadGlFunctions()) return 0;
		if (!mTexture)
		{
			mGlGenTextures(1, &mTexture);
			if (!mTexture) return 0;
			mGlBindTexture(0x0DE1, mTexture);
			mGlTexParameteri(0x0DE1, 0x2801, 0x2601);
			mGlTexParameteri(0x0DE1, 0x2800, 0x2601);
			mGlTexParameteri(0x0DE1, 0x2802, 0x812F);
			mGlTexParameteri(0x0DE1, 0x2803, 0x812F);
		}
		mGlBindTexture(0x0DE1, mTexture);
		mGlPixelStorei(0x0CF5, 1);
		if (mTextureWidth != mFrameWidth || mTextureHeight != mFrameHeight)
		{
			mGlTexImage2D(0x0DE1, 0, 0x8058, (int)mFrameWidth, (int)mFrameHeight,
				0, 0x80E1, 0x1401, mUploadBuffer.data());
			mTextureWidth = mFrameWidth;
			mTextureHeight = mFrameHeight;
		}
		else
		{
			mGlTexSubImage2D(0x0DE1, 0, 0, 0, (int)mFrameWidth, (int)mFrameHeight,
				0x80E1, 0x1401, mUploadBuffer.data());
		}
		mGlPixelStorei(0x0CF5, 4);
		mGlBindTexture(0x0DE1, 0);
		return mTexture;
	}

	bool PlayAction(const wchar_t* fileName)
	{
		if (!fileName || !*fileName) return false;
		if (!mStarted && !Start()) return false;
		const std::wstring actionPath = mActionsDirectory + L"\\" + fileName;
		if (GetFileAttributesW(actionPath.c_str()) == INVALID_FILE_ATTRIBUTES)
		{
			mStatus = "No se encontró el vídeo de acción del Program Manager.";
			return false;
		}
		mActionPath = actionPath;
		mActionMode = true;
		return PlayClip(mTransitionPath, true);
	}

	void ReturnToRest()
	{
		if (!mStarted || !mActionMode) return;
		mActionMode = false;
		mActionPath.clear();
		PlayClip(mTransitionPath, true);
	}

	void SetVolume(int volume)
	{
		mVolume = (std::max)(0, (std::min)(100, volume));
		if (mPlayer && mAudioSetVolume) mAudioSetVolume(mPlayer, mVolume);
	}
	int GetVolume() const { return mVolume; }

	void SetPaused(bool paused)
	{
		if (!mPlayer || !mStarted || !mPlayerSetPause || mPaused == paused) return;
		mPlayerSetPause(mPlayer, paused ? 1 : 0);
		mPaused = paused;
		mStatus = paused ? "En pausa." : "Reproduciendo vídeo.";
	}

	bool IsPaused() const { return mPaused; }

	unsigned int GetWidth() const { return mFrameWidth; }
	unsigned int GetHeight() const { return mFrameHeight; }
	const char* GetStatus() const { return mStatus.c_str(); }
	bool IsActive() const { return mAttempted || mStarted || mPlayer || mInstance || mDll || mTexture; }

	void Stop(bool releaseGlTexture = true)
	{
		if (mPlayer && mPlayerStop) mPlayerStop(mPlayer);
		if (mPlayer && mPlayerRelease) mPlayerRelease(mPlayer);
		mPlayer = NULL;
		mStarted = false;
		mPaused = false;
		mCurrentClip.clear();
		mRestVideos.clear();
		mTransitionPath.clear();
		mActionsDirectory.clear();
		mActionPath.clear();
		mActionMode = false;
		mRestVideoIndex = 0;
		mPlayingTransition = true;
		if (mInstance && mInstanceRelease) mInstanceRelease(mInstance);
		mInstance = NULL;
		if (mDll) FreeLibrary(mDll);
		mDll = NULL;
		if (releaseGlTexture) ReleaseTexture();
		else { mTexture = 0; mTextureWidth = 0; mTextureHeight = 0; }
		ClearFrameBuffers();
		mUploadBuffer.clear();
		mAttempted = false;
		mStatus = "Detenido.";
	}
};
