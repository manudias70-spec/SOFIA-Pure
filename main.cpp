/*
 *  Copyright (C) 2020-2026 Bernhard Schelling
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, write to the Free Software Foundation, Inc.,
 *  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

#include <ZL_Application.h>
#include <ZL_Display.h>
#include <ZL_Surface.h>
#include <ZL_Audio.h>
#include <ZL_Font.h>
#include <ZL_Data.h>
#include <ZL_Input.h>
#include <ZL_Thread.h>
#include <ZL_Math3D.h>
#include <ZL_Network.h>

#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
#include <windows.h>
#include <commdlg.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#include "xaudio2redist.h"
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#endif

#include <cfloat>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <vector>

#include <libretro-common/include/libretro.h>
#include <include/cross.h>
#include "vfs_implementation.h"
#include "xbrz_shader.h"
#include "sofia_splash.h"
#include "sofi_win3x_splash.h"
#include "neon_blue.h"
#include "sofia_game_profile.h"
#include "imgui.h"
#include "sofi_solitaire.h"
#include "sofi_minesweeper_ui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_opengl3.h"
#include <algorithm>
#include <string>
#include <map>
#include <cmath>
#include "sofi_sound_manager.h"
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "sofia_chibi_libvlc_player.h"

static SofiChibiLibVlcPlayer SofiWin3xChibiVideo;

#include <dosbox_pure_sta.h>
int DBPS_SaveSlotIndex;
std::string DBPS_BrowsePath;

void DBPS_QuitApplication() { ZL_Application::Quit(); }

enum EHotkeyFKeys
{
	HOTKEY_F_PAUSE       =  1,
	HOTKEY_F_SLOWMOTION  =  2,
	HOTKEY_F_FASTFORWARD =  3,
	HOTKEY_F_QUICKSAVE   =  5,
	HOTKEY_F_FULLSCREEN  =  7,
	HOTKEY_F_QUICKLOAD   =  9
};
static unsigned short HotkeyMod;
static unsigned char ThrottleMode, LastAudioThrottleMode;
static bool ThrottlePaused, SpeedModHold, DisableSystemALT, UseMiddleMouseMenu, PointerLock, DrawStretched, VariablesUpdated;
static bool IntroActive = false, IntroDismissRequested;
static bool DrawCoreShader, DoApplyInterfaceOptions, DoApplyGeometry, DoSave, DoLoad, AudioSkip, DefaultPointerLock;
static char Scaling;
static int CRTFilter, AudioLatency;
static float FastRate = 5.0f, SlowRate = 0.3f;
static std::string PathSaves, PathSystem;
static ZL_Vector PointerLockPos;
static ZL_Json ConfigCache, ConfigOverrides;
static ZL_String SofiConfigFilePath;
static int SofiConfigResetDialog = 0; // 0=closed, 1=first confirmation, 2=final confirmation, 3=success, 4=cancelled, 5=error
static const retro_core_option_v2_definition* SofiCoreOptionDefinitions = NULL;

enum { FAST_FPS_LIMIT = 200 };

static ZL_Surface srfCore, srfOSD;
static ZL_Color colOSDBG;
static ZL_Mutex mtxCoreOptions;
static ZL_Font fntOSD;
static ZL_Shader shdrCore, shdrOSD;
static bool ImGuiReady = false;
static ImGuiContext* SofiLegacyImGuiContext = NULL;
static ImGuiContext* SofiWin3xImGuiContext = NULL;
static ImGuiContext* SofiOS2ImGuiContext = NULL;
static bool SofiImGuiKeyboardCaptured = false;
static int SofiPendingSkinSelection = -1;
static std::string SofiWin3xIniPath;
static std::string SofiOS2IniPath;
static ImFont* SofiNavigationFont = NULL;
static ImFont* SofiOS2DesktopFont = NULL;
static bool SofiWin3xFontAtlasRebuildPending = false;
static bool SofiOS2FontAtlasRebuildPending = false;
static bool SofiWin3xSplashActive = false;
static bool SofiWin3xSplashConfirmPending = false;
static double SofiWin3xSplashStartTime = -1.0;

static void SofiBeginWin3xSplash()
{
	SofiWin3xSplashActive = true;
	SofiWin3xSplashConfirmPending = true;
	SofiWin3xSplashStartTime = -1.0;
}

// Win3x typography is owned by its private ImGui context and font atlas.
// The legacy skins never read or write this state.
enum SofiWin3xFontFamily { SOFI_WIN3X_FONT_IBM_PLEX = 0, SOFI_WIN3X_FONT_WORK_SANS, SOFI_WIN3X_FONT_VT323, SOFI_WIN3X_FONT_CUSTOM, SOFI_WIN3X_FONT_FAMILY_COUNT };
enum SofiWinOS2FontFamily { SOFI_WINOS2_FONT_WORKPLACE_GOTHIC = 0, SOFI_WINOS2_FONT_WORKPLACE_SANS, SOFI_WINOS2_FONT_FAMILY_COUNT };
enum SofiWin3xFontStyle { SOFI_WIN3X_FONT_REGULAR = 0, SOFI_WIN3X_FONT_BOLD, SOFI_WIN3X_FONT_ITALIC, SOFI_WIN3X_FONT_BOLD_ITALIC, SOFI_WIN3X_FONT_STYLE_COUNT };
enum SofiWin3xFontRole { SOFI_WIN3X_FONT_TITLE = 0, SOFI_WIN3X_FONT_ICON, SOFI_WIN3X_FONT_MENU, SOFI_WIN3X_FONT_GROUP, SOFI_WIN3X_FONT_TEXT, SOFI_WIN3X_FONT_ROLE_COUNT };

struct SofiWin3xFontRoleSettings
{
	int family, style;
	float size;
	bool uppercase;
};

struct SofiWin3xTypographyState
{
	SofiWin3xFontRoleSettings roles[SOFI_WIN3X_FONT_ROLE_COUNT];
	ImFont* library[SOFI_WIN3X_FONT_FAMILY_COUNT][SOFI_WIN3X_FONT_STYLE_COUNT];
	std::string fontDirectory;
	bool libraryLoaded;
	int selectedFamily;

	SofiWin3xTypographyState() : libraryLoaded(false), selectedFamily(SOFI_WIN3X_FONT_IBM_PLEX)
	{
		const float defaultSizes[SOFI_WIN3X_FONT_ROLE_COUNT] = { 24.0f, 18.0f, 17.0f, 18.0f, 16.0f };
		for (int i = 0; i < SOFI_WIN3X_FONT_ROLE_COUNT; ++i)
		{
			roles[i].family = SOFI_WIN3X_FONT_IBM_PLEX;
			roles[i].style = SOFI_WIN3X_FONT_REGULAR;
			roles[i].size = defaultSizes[i];
			roles[i].uppercase = false;
		}
		for (int family = 0; family < SOFI_WIN3X_FONT_FAMILY_COUNT; ++family)
			for (int style = 0; style < SOFI_WIN3X_FONT_STYLE_COUNT; ++style)
				library[family][style] = NULL;
	}
};
static SofiWin3xTypographyState SofiWin3xTypography;
static SofiWin3xTypographyState SofiWinOS2Typography;
static const float SOFI_UI_REFERENCE_WIDTH = 1920.0f;
static const float SOFI_UI_REFERENCE_HEIGHT = 1080.0f;
static int SofiSkinSelection = 0; // 0 = Neon Blue, 1 = None, 2 = Neon Blue ENG, 3 = SOFI Win3x
static int SofiWin3xLanguage = 0; // 0 = Spanish, 1 = English. Isolated from the other skins.
static bool SofiIsNeonSkin(int skin) { return skin == 0 || skin == 2; }
static bool SofiIsWin3xSkin(int skin) { return skin == 3 || skin == 4; }
static bool SofiIsOS2Skin(int skin) { return skin == 5; }
static SofiWin3xTypographyState& SofiCurrentWin3xTypography()
{
	return SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Typography : SofiWin3xTypography;
}
static float SofiWin3xZoom = 1.0f;
static const float SOFI_OS2_WORKSPACE_ZOOM = 1.30f;
static float SofiOS2WorkAreaTop(const ImVec2& display) { return 50.0f * (display.x / SOFI_UI_REFERENCE_WIDTH); }
static float SofiWin3xIconDisplaySize = 36.0f;
static float SofiWinOS2IconDisplaySize = 36.0f;
static float& SofiCurrentWin3xIconDisplaySize()
{
	return SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2IconDisplaySize : SofiWin3xIconDisplaySize;
}
static float SofiUIScale = 1.0f;
static int SofiUIOffsetX = 0;
static int SofiUIOffsetY = 0;

// Keep every ImGui skin in one 1920x1080 logical space. Only the OpenGL
// renderer is scaled; the game frame and DOSBox rendering remain untouched.
static void SofiUpdateUIScaling(ImGuiIO& io)
{
	const int displayWidth = (int)ZLWIDTH;
	const int displayHeight = (int)ZLHEIGHT;
	if (displayWidth <= 0 || displayHeight <= 0) return;

	const float scaleX = (float)displayWidth / SOFI_UI_REFERENCE_WIDTH;
	const float scaleY = (float)displayHeight / SOFI_UI_REFERENCE_HEIGHT;
	SofiUIScale = (scaleX < scaleY ? scaleX : scaleY);
	if (SofiUIScale <= 0.0f) SofiUIScale = 1.0f;
	// Win3x keeps its own zoom. OS/2 enlarges the workspace through a smaller
	// logical canvas; its toolbar compensates with its existing reference-width factor.
	if (SofiIsWin3xSkin(SofiSkinSelection)) SofiUIScale *= SofiWin3xZoom;
	const float os2WorkspaceZoom = SofiIsOS2Skin(SofiSkinSelection) ? SOFI_OS2_WORKSPACE_ZOOM : 1.0f;
	if (SofiIsOS2Skin(SofiSkinSelection)) SofiUIScale *= os2WorkspaceZoom;

	io.DisplaySize = ImVec2(SOFI_UI_REFERENCE_WIDTH / os2WorkspaceZoom,
		SOFI_UI_REFERENCE_HEIGHT / os2WorkspaceZoom);
	const int scaledWidth = (int)(io.DisplaySize.x * SofiUIScale);
	const int scaledHeight = (int)(io.DisplaySize.y * SofiUIScale);
	SofiUIOffsetX = (displayWidth - scaledWidth) / 2;
	SofiUIOffsetY = (displayHeight - scaledHeight) / 2;

	io.DisplayFramebufferScale = ImVec2(SofiUIScale, SofiUIScale);
	ImGui_ImplOpenGL3_SetViewportOffset(SofiUIOffsetX, SofiUIOffsetY);
}


// Small Win3x drop-down motion: move each popup down 12 px over 140 ms.
// This is isolated to the Win3x ImGui context and does not alter popup contents.
static float SofiWin3xPopupSlideOffset(const char* popupId, bool isOpen)
{
	struct PopupSlideState { float progress; bool wasOpen; PopupSlideState() : progress(0.0f), wasOpen(false) {} };
	static std::map<std::string, PopupSlideState> states;
	PopupSlideState& state = states[popupId];
	if (!isOpen) { state.wasOpen = false; state.progress = 0.0f; return 0.0f; }
	if (!state.wasOpen) { state.progress = 0.0f; state.wasOpen = true; }
	state.progress = ImMin(1.0f, state.progress + ImGui::GetIO().DeltaTime / 0.14f);
	return 12.0f * (1.0f - state.progress);
}

// Win3x child windows use a compact, opaque classic-window transition.
// The panel itself remains unchanged; this foreground frame expands from the
// launching Main icon on open and contracts back to it on close.
static ImVec2 SofiWin3xMainLaunchPos(24.0f, 24.0f);
static bool SofiWin3xMainLaunchPending = false;
static void SofiWin3xMarkMainIconLaunch(const ImVec2& pos)
{
	SofiWin3xMainLaunchPos = pos;
	SofiWin3xMainLaunchPending = true;
}
static void SofiWin3xDrawMainChildWindowTransitions(bool coreOpen, bool audioOpen, bool videoOpen, bool inputOpen, bool osdOpen, bool commanderOpen, bool fontsOpen, bool themeOpen, bool iconsOpen, bool soundSelectorOpen, bool backgroundsOpen)
{
	struct ChildWindowTransition
	{
		bool wasOpen;
		int mode;
		float time;
		ImVec2 startPos, startSize, targetPos, targetSize, lastPos, lastSize, launchPos;
		ChildWindowTransition() : wasOpen(false), mode(0), time(0.0f), startPos(0,0), startSize(44,44),
			targetPos(0,0), targetSize(440,300), lastPos(0,0), lastSize(440,300), launchPos(0,0) {}
	};
	static std::map<std::string, ChildWindowTransition> states;
	static int lastSkin = -1;
	if (lastSkin != SofiSkinSelection)
	{
		for (std::map<std::string, ChildWindowTransition>::iterator it = states.begin(); it != states.end(); ++it)
		{
			it->second.wasOpen = false;
			it->second.mode = 0;
			it->second.time = 0.0f;
		}
		lastSkin = SofiSkinSelection;
		SofiWin3xMainLaunchPending = false;
	}
	if (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
	{
		for (std::map<std::string, ChildWindowTransition>::iterator it = states.begin(); it != states.end(); ++it)
		{
			it->second.wasOpen = false;
			it->second.mode = 0;
			it->second.time = 0.0f;
		}
		SofiWin3xMainLaunchPending = false;
		return;
	}

	struct Entry { const char* id; const char* title; bool open; };
	Entry entries[] = {
		{ "##Win3xCorePanelOld", SofiSkinSelection == 4 ? "CONTROL PANEL" : "PANEL DE CONTROL", coreOpen },
		{ "##Win3xAudioPanel", "AUDIO", audioOpen },
		{ "##Win3xVideoPanel", "VIDEO", videoOpen },
		{ "##Win3xInputPanel", SofiSkinSelection == 4 ? "INPUT" : "ENTRADA", inputOpen },
		{ "##Win3xOSDPanel", "OSD", osdOpen },
		{ "SOFI Commander", "MS-DOS COMMANDER", commanderOpen },
		{ SofiIsOS2Skin(SofiSkinSelection) ? "##WinOS2FontsPanel" : "##Win3xFontsPanel", SofiSkinSelection == 4 ? "FONTS" : "FUENTES", fontsOpen },
		{ "##Win3xThemePanel", SofiSkinSelection == 4 ? "THEME" : "TEMA", themeOpen },
		{ "##Win3xIconsPanel", SofiSkinSelection == 4 ? "ICONS" : "ICONOS", iconsOpen },
		{ "##Win3xSoundSelector", SofiSkinSelection == 4 ? "SYSTEM SOUNDS" : "SONIDOS DEL SISTEMA", soundSelectorOpen },
		{ "##Win3xBackgroundsPanel", SofiSkinSelection == 4 ? "BACKGROUNDS" : "FONDOS", backgroundsOpen }
	};
	const float duration = 0.24f;
	const float dt = ImGui::GetIO().DeltaTime;
	const ImVec2 fallback(ImGui::GetIO().DisplaySize.x * 0.5f - 22.0f,
		ImGui::GetIO().DisplaySize.y * 0.5f - 22.0f);
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	bool waitingForWindow = false;
	for (size_t i = 0; i < sizeof(entries) / sizeof(entries[0]); ++i)
	{
		Entry& entry = entries[i];
		ChildWindowTransition& state = states[entry.id];
		ImGuiWindow* window = ImGui::FindWindowByName(entry.id);
		if (entry.open && !state.wasOpen && !window)
		{
			// Some panels (notably the sound selector) are submitted earlier in
			// the frame than Main. Wait until ImGui has created their window so
			// the animation ends at the real saved geometry.
			waitingForWindow = true;
			continue;
		}
		if (entry.open && !state.wasOpen)
		{
			state.mode = 1;
			state.time = 0.0f;
			state.startPos = SofiWin3xMainLaunchPending ? SofiWin3xMainLaunchPos : fallback;
			state.startSize = ImVec2(44.0f, 44.0f);
			state.launchPos = state.startPos;
			state.targetPos = window ? window->Pos : fallback;
			state.targetSize = window && window->Size.x > 32.0f && window->Size.y > 32.0f ? window->Size : ImVec2(440.0f, 300.0f);
			if (window) { state.lastPos = window->Pos; state.lastSize = window->Size; }
			if (SofiWin3xMainLaunchPending) SofiWin3xMainLaunchPending = false;
		}
		else if (!entry.open && state.wasOpen)
		{
			state.mode = 2;
			state.time = 0.0f;
			state.startPos = state.lastPos;
			state.startSize = state.lastSize;
			state.targetPos = state.launchPos;
			state.targetSize = ImVec2(44.0f, 44.0f);
		}
		if (entry.open && window)
		{
			state.lastPos = window->Pos;
			state.lastSize = window->Size;
		}
		if (state.mode != 0)
		{
			state.time += dt;
			const float linear = ImMin(state.time / duration, 1.0f);
			const float eased = linear * linear * (3.0f - 2.0f * linear);
			const ImVec2 pos(state.startPos.x + (state.targetPos.x - state.startPos.x) * eased,
				state.startPos.y + (state.targetPos.y - state.startPos.y) * eased);
			const ImVec2 size(state.startSize.x + (state.targetSize.x - state.startSize.x) * eased,
				state.startSize.y + (state.targetSize.y - state.startSize.y) * eased);
			const ImVec2 end(pos.x + size.x, pos.y + size.y);
			const ImU32 gray = IM_COL32(192,192,192,255);
			const ImU32 dark = IM_COL32(64,64,64,255);
			const ImU32 white = IM_COL32(255,255,255,255);
			const ImU32 blue = IM_COL32(0,0,128,255);
			draw->AddRectFilled(pos, end, gray);
			draw->AddRect(pos, end, dark, 0.0f, 0, 1.0f);
			if (size.x > 8.0f && size.y > 8.0f)
			{
				const float titleHeight = ImMin(20.0f, size.y - 3.0f);
				draw->AddRectFilled(ImVec2(pos.x + 1.0f, pos.y + 1.0f), ImVec2(end.x - 1.0f, pos.y + titleHeight), blue);
				draw->AddLine(ImVec2(pos.x + 1.0f, pos.y + 1.0f), ImVec2(end.x - 1.0f, pos.y + 1.0f), white);
				draw->AddLine(ImVec2(pos.x + 1.0f, pos.y + 1.0f), ImVec2(pos.x + 1.0f, end.y - 1.0f), white);
				if (size.x > 110.0f && size.y > 24.0f)
					draw->AddText(ImVec2(pos.x + 8.0f, pos.y + 4.0f), white, entry.title);
			}
			if (linear >= 1.0f) { state.mode = 0; state.time = 0.0f; }
		}
		state.wasOpen = entry.open;
	}
	// Keep the source only while waiting for a window submitted earlier in
	// the frame; otherwise it belongs to no active panel and is discarded.
	if (!waitingForWindow) SofiWin3xMainLaunchPending = false;
}

static ImVec2 SofiMapPointerToLogical(float x, float y)
{
	if (SofiUIScale <= 0.0f) return ImVec2(x, y);
	return ImVec2((x - (float)SofiUIOffsetX) / SofiUIScale,
		(y - (float)SofiUIOffsetY) / SofiUIScale);
}

// Each skin family owns a separate ImGui context and font atlas. Switch only
// between frames, and release pending input in the context being left.
static void SofiActivateImGuiContextForCurrentSkin()
{
	if (!ImGuiReady) return;
	ImGuiContext* target = SofiIsOS2Skin(SofiSkinSelection) ? SofiOS2ImGuiContext :
		(SofiIsWin3xSkin(SofiSkinSelection) ? SofiWin3xImGuiContext : SofiLegacyImGuiContext);
	if (!target || ImGui::GetCurrentContext() == target) return;

	if (ImGuiContext* previous = ImGui::GetCurrentContext())
	{
		ImGui::SetCurrentContext(previous);
		ImGuiIO& previousIO = ImGui::GetIO();
		previousIO.ClearInputKeys();
		previousIO.ClearInputMouse();
	}

	ImGui::SetCurrentContext(target);
	SofiImGuiKeyboardCaptured = false;
	ImGuiIO& io = ImGui::GetIO();
	SofiUpdateUIScaling(io);
	const ZL_Vector pointer = ZL_Input::Pointer();
	const ImVec2 logicalPos = SofiMapPointerToLogical((float)pointer.x, (float)(ZLHEIGHT - pointer.y));
	io.AddMousePosEvent(logicalPos.x, logicalPos.y);
}
static bool SofiLauncherOpen = false;
static bool SofiLauncherPropertiesOpen = false;
static bool SofiLauncherCardSelected = false;
static bool SofiLauncherCreateProfileOpen = false;
static bool SofiLauncherCreateProfileRequested = false;
static bool SofiLauncherDeleteProfileOpen = false;
static bool SofiAboutOpen = false;
static std::string SofiLauncherDeleteProfileId;
static char SofiLauncherNewProfileName[128] = {};
static unsigned int SofiLauncherNextProfileId = 1;
static std::vector<SofiGameProfileTemplate> SofiLauncherProfiles;
static std::string SofiLauncherSelectedProfileId;
static bool SofiLauncherWaitingForGameExit = false, SofiLauncherGameWasRunning = false;
static std::string SofiLauncherExePath, SofiLauncherSetupPath;
static bool SofiLauncherProfileFilterActive = false;
static int SofiLauncherProfileFilter = 0;
static bool SofiLauncherProfileCyclesMaxActive = false;
static std::string SofiLauncherProfileCyclesMax;
static bool SofiLauncherCyclesMaxPreviousOverrideCaptured = false;
static bool SofiLauncherCyclesMaxHadPreviousOverride = false;
static std::string SofiLauncherCyclesMaxPreviousOverride;
static bool SofiWin3xTestPanelOpen = false;
static bool SofiWin3xTestPanel2OldOpen = false;
static bool SofiWin3xTestPanelVOpen = false;
static bool SofiWin3xMaquetaOldOpen = false;
static bool SofiWin3xMaquetaOSDOpen = false;
static bool SofiLegacyVideoPanelOpen = false, SofiLegacyAudioPanelOpen = false, SofiLegacyOSDPanelOpen = false, SofiLegacyInputPanelOpen = false, SofiLegacyCorePanelOpen = false;
static bool SofiWin3xFontsPanelOpen = false;
static bool SofiWin3xThemePanelOpen = false;
static bool SofiWin3xThemeVideoActive = false;
static bool SofiWin3xOSDVideoActive = false;
static bool SofiWin3xAudioVideoActive = false;
static bool SofiWin3xVideoVideoActive = false;
static bool SofiWin3xCommanderVideoActive = false;
static bool SofiWin3xInputVideoActive = false;
static bool SofiWin3xFontsVideoActive = false;
static bool SofiWin3xControlPanelVideoActive = false;
static bool SofiWin3xProgramInfoVideoActive = false;
static bool SofiWin3xGamesVideoActive = false;
static bool SofiWin3xIconsVideoActive = false;
static bool SofiWin3xIconsPanelOpen = false;
static bool SofiWin3xBackgroundsPanelOpen = false;
static int SofiWin3xSelectedCustomIcon = 0;
static unsigned int SofiLoadBackgroundFileTexture(const std::string& path, int skin);

static unsigned int SofiWin3xLoadCustomIconTexture(int icon);
static bool SofiWin3xSelectCustomIcon(int icon);
static int SofiWin3xThemePendingSkin = 0;
static bool SofiWin3xFontsSnapshotValid = false;
static int SofiWin3xFontsSnapshotFamily = SOFI_WIN3X_FONT_IBM_PLEX;
static SofiWin3xFontRoleSettings SofiWin3xFontsSnapshotRoles[SOFI_WIN3X_FONT_ROLE_COUNT];
 
// All mutable Win3x desktop state lives in one skin-owned session object.
// The aliases below preserve existing drawing code while preventing state from
// being scattered among unrelated skin globals.
struct SofiWin3xSessionState
{
	bool corePanelOpen, audioPanelOpen, videoPanelOpen, inputPanelOpen, osdPanelOpen;
	bool fontsPanelOpen, themePanelOpen, iconsPanelOpen, backgroundsPanelOpen, soundSelectorOpen;
	int selectedCustomIcon, themePendingSkin;
	bool fontsSnapshotValid;
	int fontsSnapshotFamily;
	SofiWin3xFontRoleSettings fontsSnapshotRoles[SOFI_WIN3X_FONT_ROLE_COUNT];
	bool groupOpen[3], groupMinimized[3], groupMaximized[3], groupGeometryInitialized[3];
	bool groupApplyPosition[3], groupApplyGeometry[3];
	int groupAnimationMode[3]; // 0=idle, 1=open/restore, 2=minimize, 3=close, 4=maximize/restore geometry
	float groupAnimationTime[3];
	bool groupAnimationWasOpen[3], groupAnimationWasMinimized[3];
	ImVec2 groupAnimationStartPos[3], groupAnimationStartSize[3];
	ImVec2 groupAnimationTargetPos[3], groupAnimationTargetSize[3];
	ImVec2 groupRestoredPos[3], groupRestoredSize[3];
	bool coreMaximized, coreApplyGeometry, coreGeometryInitialized;
	ImVec2 coreRestorePos, coreRestoreSize;
	bool audioMaximized, audioApplyGeometry, audioGeometryInitialized;
	ImVec2 audioRestorePos, audioRestoreSize;
	bool osdMaximized, osdApplyGeometry, osdGeometryInitialized;
	ImVec2 osdRestorePos, osdRestoreSize;
	bool inputMaximized, inputApplyGeometry, inputGeometryInitialized;
	ImVec2 inputRestorePos, inputRestoreSize;
	bool videoMaximized, videoApplyGeometry, videoGeometryInitialized;
	ImVec2 videoRestorePos, videoRestoreSize;
	bool mainIconPositionsLoaded, mainIconDragged[11];
	ImVec2 mainIconOffsets[11];
	int mainIconSelected;
	bool commanderMaximized;
	ImVec2 commanderRestorePos, commanderRestoreSize;
	bool pmMinimized, pmMaximized, pmApplyWindowSize, pmGeometryLoaded;
	int pmAnimationMode;
	float pmAnimationTime;
	ImVec2 pmAnimationStartPos, pmAnimationStartSize, pmAnimationTargetPos, pmAnimationTargetSize;
	ImVec2 pmRestoredSize, pmWindowPos, pmRestoredPos, pmLastSavedPos, pmLastSavedSize;
	int pmLastSavedMaximized;

	SofiWin3xSessionState()
		: corePanelOpen(false), audioPanelOpen(false), videoPanelOpen(false), inputPanelOpen(false), osdPanelOpen(false),
		  coreMaximized(false), coreApplyGeometry(false), coreGeometryInitialized(false),
		  coreRestorePos(0.0f,0.0f), coreRestoreSize(560.0f,680.0f),
		  audioMaximized(false), audioApplyGeometry(false), audioGeometryInitialized(false),
		  audioRestorePos(0.0f,0.0f), audioRestoreSize(560.0f,680.0f),
		  osdMaximized(false), osdApplyGeometry(false), osdGeometryInitialized(false),
		  osdRestorePos(0.0f,0.0f), osdRestoreSize(560.0f,680.0f),
		  inputMaximized(false), inputApplyGeometry(false), inputGeometryInitialized(false),
		  inputRestorePos(0.0f,0.0f), inputRestoreSize(560.0f,680.0f),
		  videoMaximized(false), videoApplyGeometry(false), videoGeometryInitialized(false),
		  videoRestorePos(0.0f,0.0f), videoRestoreSize(560.0f,680.0f),
		  mainIconPositionsLoaded(false), mainIconSelected(-1),
		  pmMinimized(false), pmMaximized(false), pmApplyWindowSize(false), pmGeometryLoaded(false),
		  pmAnimationMode(0), pmAnimationTime(0.0f),
		  pmAnimationStartPos(0.0f,0.0f), pmAnimationStartSize(245.0f,30.0f),
		  pmAnimationTargetPos(0.0f,0.0f), pmAnimationTargetSize(245.0f,30.0f),
		  pmRestoredSize(0.0f,0.0f), pmWindowPos(14.0f,58.0f), pmRestoredPos(14.0f,58.0f),
		  pmLastSavedPos(-1.0f,-1.0f), pmLastSavedSize(-1.0f,-1.0f), pmLastSavedMaximized(-1)
	{
		fontsPanelOpen = themePanelOpen = iconsPanelOpen = backgroundsPanelOpen = soundSelectorOpen = false;
		selectedCustomIcon = 0;
		themePendingSkin = 0;
		fontsSnapshotValid = false;
		fontsSnapshotFamily = SOFI_WIN3X_FONT_IBM_PLEX;
		commanderMaximized = false;
		commanderRestorePos = ImVec2(0.0f, 0.0f);
		commanderRestoreSize = ImVec2(0.0f, 0.0f);
		for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role)
			fontsSnapshotRoles[role] = SofiWin3xFontsSnapshotRoles[role];
		for (int i=0;i<3;++i)
		{
			groupOpen[i]=groupMinimized[i]=groupMaximized[i]=groupGeometryInitialized[i]=false;
			groupApplyPosition[i]=groupApplyGeometry[i]=false;
			groupAnimationMode[i]=0;
			groupAnimationTime[i]=0.0f;
			groupAnimationWasOpen[i]=groupAnimationWasMinimized[i]=false;
			groupAnimationStartPos[i]=groupAnimationTargetPos[i]=ImVec2(0.0f,0.0f);
			groupAnimationStartSize[i]=groupAnimationTargetSize[i]=ImVec2(520.0f,360.0f);
			groupRestoredPos[i]=ImVec2(0.0f,0.0f);
			groupRestoredSize[i]=ImVec2(520.0f,360.0f);
		}
		for (int i=0;i<11;++i)
		{
			mainIconDragged[i]=false;
			if (i==10) mainIconOffsets[i]=ImVec2(0.0f,224.0f);
			else if (i==6) mainIconOffsets[i]=ImVec2(312.0f,0.0f);
			else if (i==7) mainIconOffsets[i]=ImVec2(312.0f,112.0f);
			else if (i==8) mainIconOffsets[i]=ImVec2(416.0f,0.0f);
			else if (i==9) mainIconOffsets[i]=ImVec2(416.0f,112.0f);
			else mainIconOffsets[i]=ImVec2((float)(i%3)*104.0f,(float)(i/3)*112.0f);
		}
	}
};
static SofiWin3xSessionState SofiWin3xSession;
static SofiWin3xSessionState SofiWinOS2Session;

#define SofiActiveFontsPanelOpen (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.fontsPanelOpen : SofiWin3xFontsPanelOpen)
#define SofiActiveThemePanelOpen (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.themePanelOpen : SofiWin3xThemePanelOpen)
#define SofiActiveIconsPanelOpen (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.iconsPanelOpen : SofiWin3xIconsPanelOpen)
#define SofiActiveBackgroundsPanelOpen (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.backgroundsPanelOpen : SofiWin3xBackgroundsPanelOpen)
#define SofiActiveSoundSelectorOpen (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.soundSelectorOpen : SofiWin3xSoundSelectorOpen)
#define SofiActiveSelectedCustomIcon (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.selectedCustomIcon : SofiWin3xSelectedCustomIcon)
#define SofiActiveThemePendingSkin (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.themePendingSkin : SofiWin3xThemePendingSkin)
#define SofiActiveFontsSnapshotValid (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.fontsSnapshotValid : SofiWin3xFontsSnapshotValid)
#define SofiActiveFontsSnapshotFamily (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.fontsSnapshotFamily : SofiWin3xFontsSnapshotFamily)
#define SofiActiveFontsSnapshotRoles (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.fontsSnapshotRoles : SofiWin3xFontsSnapshotRoles)

static SofiWin3xSessionState& SofiCurrentWin3xSession()
{
	return SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session : SofiWin3xSession;
}

// Independent OS/2 Program Manager state and window primitives.
struct SofiWinOS2ProgramManagerState {
 bool groupOpen[3], groupMinimized[3], groupMaximized[3], groupApplyPosition[3], groupApplyGeometry[3];
 ImVec2 groupRestoredPos[3], groupRestoredSize[3];
 int selectedGroup; bool minimizeOnUse, minimizeOnUseLoaded, maximized;
 ImVec2 restoredPos, restoredSize;
 SofiWinOS2ProgramManagerState():selectedGroup(0),minimizeOnUse(false),minimizeOnUseLoaded(false),maximized(false),restoredPos(84,86),restoredSize(640,460) {
  for(int i=0;i<3;++i){groupOpen[i]=groupMinimized[i]=groupMaximized[i]=groupApplyPosition[i]=groupApplyGeometry[i]=false;groupRestoredPos[i]=ImVec2(36+i*36,52+i*36);groupRestoredSize[i]=ImVec2(520,360);}
 }
};
static SofiWinOS2ProgramManagerState SofiWinOS2ProgramManager;
static float SofiWinOS2PopupSlideOffset(const char* id,bool open) {
 struct S{float p;bool was;S():p(0),was(false){}}; static std::map<std::string,S> m; S& s=m[id];
 if(!open){s.was=false;s.p=0;return 0;} if(!s.was){s.was=true;s.p=0;} s.p=ImMin(1.0f,s.p+ImGui::GetIO().DeltaTime/0.14f);return 12.0f*(1.0f-s.p);
}


static unsigned int SofiWinOS2LoadApplicationIconTexture(int icon);
static ImFont* SofiWinOS2GetRoleFont(int role);

static ImVec2 SofiWinOS2RoleTextSize(int role,const char* text);
static void SofiWinOS2DrawRoleText(ImDrawList* drawList,int role,const ImVec2& pos,ImU32 color,const char* text);
static unsigned int SofiLoadOS2DesktopTexture(int index);
static unsigned int SofiLoadOS2TitleControlTexture(int index);
static void SofiWinOS2DrawWindowChrome(const char* title,const char* id,int applicationIcon,bool& maximized,bool& minimize,bool& maximize,bool& close) {
 ImVec2 p=ImGui::GetWindowPos(),z=ImGui::GetWindowSize(); ImDrawList*d=ImGui::GetWindowDrawList(); ImVec2 e(p.x+z.x,p.y+z.y);
 const ImU32 g=IM_COL32(206,206,206,255),dk=IM_COL32(64,64,64,255),w=IM_COL32(255,255,255,255),b=IM_COL32(0,0,128,255);
 const ImU32 frameHi=IM_COL32(255,255,255,255),frameMid=IM_COL32(160,160,160,255),frameLo=IM_COL32(96,96,96,255);
 const bool isMasterPanelFrame = id && strcmp(id,"OS2MasterPanel")==0;
 d->AddRectFilled(p,e,g);
 if(isMasterPanelFrame)
 {
  // Marco externo OS/2: bisel elevado, iluminado desde arriba/izquierda.
  // Las luces superior e izquierda se desplazan al interior del marco.
  // Las sombras inferior y derecha conservan su posición para mantener relieve elevado.
  d->AddLine(ImVec2(p.x+1.0f,p.y+1.0f),ImVec2(e.x-2.0f,p.y+1.0f),frameHi,1.0f);
  d->AddLine(ImVec2(p.x+1.0f,p.y+1.0f),ImVec2(p.x+1.0f,e.y-2.0f),frameHi,1.0f);
  d->AddLine(ImVec2(p.x+2.0f,p.y+2.0f),ImVec2(e.x-3.0f,p.y+2.0f),frameMid,1.0f);
  d->AddLine(ImVec2(p.x+2.0f,p.y+2.0f),ImVec2(p.x+2.0f,e.y-3.0f),frameMid,1.0f);
  d->AddLine(ImVec2(p.x+1.0f,e.y-2.0f),ImVec2(e.x-1.0f,e.y-2.0f),frameLo,1.0f);
  d->AddLine(ImVec2(e.x-2.0f,p.y+1.0f),ImVec2(e.x-2.0f,e.y-1.0f),frameLo,1.0f);
  d->AddLine(ImVec2(p.x,e.y-1.0f),ImVec2(e.x,e.y-1.0f),dk,1.0f);
  d->AddLine(ImVec2(e.x-1.0f,p.y),ImVec2(e.x-1.0f,e.y),dk,1.0f);
 }
 else d->AddRect(p,e,dk);
 d->AddRectFilled(ImVec2(p.x+1,p.y+1),ImVec2(e.x-1,p.y+2),w);d->AddRectFilled(ImVec2(p.x+7,p.y+31),ImVec2(e.x-7,e.y-7),w);d->AddRectFilled(ImVec2(p.x+7,p.y+31),ImVec2(e.x-7,p.y+55),g);d->AddRectFilled(ImVec2(p.x+35,p.y+7),ImVec2(e.x-7,p.y+31),b);
 const char* os2CaptionSuffix = (id && strcmp(id, "WinOS2System") == 0) ? " - Vista de iconos" : " - Propiedades";
 const std::string os2Caption = std::string(title ? title : "") + os2CaptionSuffix;
 const ImVec2 os2TitleSize=SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_TITLE,os2Caption.c_str());
 SofiWinOS2DrawRoleText(d,SOFI_WIN3X_FONT_TITLE,ImVec2(p.x+40.0f,p.y+7.0f+(24.0f-os2TitleSize.y)*0.5f),w,os2Caption.c_str());
 ImGui::PushID(id);float x=e.x-67;
 // One uninterrupted OS/2 gray title-control field: no top/bottom strokes,
 // no side outline, and absolutely no separators between the three controls.
 d->AddRectFilled(ImVec2(x-4,p.y+7),ImVec2(e.x-7,p.y+31),g);
 // OS/2 Warp 4 order: Close | Minimize/Restore | Maximize.
 // Original cropped resources retain their authentic gray relief and highlights.
 const unsigned int closeTex=SofiLoadOS2TitleControlTexture(0);
 const unsigned int minRestoreTex=SofiLoadOS2TitleControlTexture(1);
 const unsigned int maximizeTex=SofiLoadOS2TitleControlTexture(2);
 ImGui::SetCursorScreenPos(ImVec2(x,p.y+9));if(ImGui::InvisibleButton("##OS2Close",ImVec2(18,18)))close=true;
 if(closeTex)d->AddImage((ImTextureID)(intptr_t)closeTex,ImVec2(x,p.y+9),ImVec2(x+18,p.y+27));
 ImGui::SetCursorScreenPos(ImVec2(x+21,p.y+9));if(ImGui::InvisibleButton("##OS2Min",ImVec2(18,18)))minimize=true;
 if(minRestoreTex)d->AddImage((ImTextureID)(intptr_t)minRestoreTex,ImVec2(x+21,p.y+9),ImVec2(x+39,p.y+27));
 ImGui::SetCursorScreenPos(ImVec2(x+42,p.y+9));if(ImGui::InvisibleButton("##OS2Max",ImVec2(18,18)))maximize=true;
 if(maximizeTex)d->AddImage((ImTextureID)(intptr_t)maximizeTex,ImVec2(x+42,p.y+9),ImVec2(x+60,p.y+27));
 const ImVec2 sysMin(p.x+7,p.y+7),sysMax(p.x+31,p.y+31);
 ImGui::SetCursorScreenPos(sysMin);const bool sysClicked=ImGui::InvisibleButton("##OS2Sys",ImVec2(24,24));
 d->AddRectFilled(sysMin,sysMax,g);
 const bool isOS2FontsWindow = id && strcmp(id,"OS2Fonts")==0;
 const unsigned int iconTexture = isOS2FontsWindow
  ? SofiWinOS2LoadApplicationIconTexture(6)
  : SofiLoadOS2DesktopTexture(applicationIcon);
 if(iconTexture)d->AddImage((ImTextureID)(intptr_t)iconTexture,ImVec2(sysMin.x,sysMin.y),ImVec2(sysMax.x,sysMax.y));
 else if(isOS2FontsWindow)
 {
  const ImU32 paper=IM_COL32(255,255,255,255),ink=IM_COL32(0,0,0,255),blue=IM_COL32(0,0,128,255);
  d->AddRectFilled(ImVec2(sysMin.x+1,sysMin.y+1),ImVec2(sysMax.x-1,sysMax.y-1),paper);
  d->AddRect(ImVec2(sysMin.x+1,sysMin.y+1),ImVec2(sysMax.x-1,sysMax.y-1),ink);
  d->AddText(ImVec2(sysMin.x+5,sysMin.y+2),blue,"A");
  d->AddLine(ImVec2(sysMin.x+5,sysMin.y+16),ImVec2(sysMin.x+19,sysMin.y+16),ink);
  d->AddLine(ImVec2(sysMin.x+5,sysMin.y+20),ImVec2(sysMin.x+19,sysMin.y+20),ink);
 }
 else {d->AddRectFilled(ImVec2(sysMin.x+6,sysMin.y+7),ImVec2(sysMin.x+18,sysMin.y+17),b);d->AddLine(ImVec2(sysMin.x+7,sysMin.y+7),ImVec2(sysMin.x+17,sysMin.y+7),w);}
 if(sysClicked)ImGui::OpenPopup("##OS2SysPopup");
 ImGui::SetNextWindowPos(ImVec2(sysMin.x,sysMax.y),ImGuiCond_Appearing);ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,0.0f);ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(6.0f,4.0f));ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1.0f);ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(206,206,206,255));ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(206,206,206,255));ImGui::PushStyleColor(ImGuiCol_Border,IM_COL32(64,64,64,255));ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(0,0,0,255));ImGui::PushStyleColor(ImGuiCol_Header,IM_COL32(0,0,128,255));ImGui::PushStyleColor(ImGuiCol_HeaderHovered,IM_COL32(0,0,128,255));ImGui::PushStyleColor(ImGuiCol_HeaderActive,IM_COL32(0,0,96,255));
 if(ImGui::BeginPopup("##OS2SysPopup")){if(ImGui::MenuItem("Cerrar"))close=true;ImGui::EndPopup();}
 ImGui::PopStyleColor(7);ImGui::PopStyleVar(4);
 ImGui::SetCursorScreenPos(ImVec2(p.x+35,p.y+7));ImGui::InvisibleButton("##OS2Drag",ImVec2(ImMax(1.0f,z.x-110),23));
 if(ImGui::IsItemActive()&&ImGui::IsMouseDragging(ImGuiMouseButton_Left)){
  const ImVec2 delta=ImGui::GetIO().MouseDelta, display=ImGui::GetIO().DisplaySize;
  const float top=SofiOS2WorkAreaTop(display);
  ImGui::SetWindowPos(ImVec2(ImMax(0.0f,ImMin(p.x+delta.x,display.x-z.x)),ImMax(top,ImMin(p.y+delta.y,display.y-z.y))));
 }
 ImGui::PopID();
}

static bool SofiWinOS2MainOpen = false;
static bool SofiWinOS2SystemOpen = false;
static ImVec2 SofiWinOS2SystemWindowPos(14.0f, 58.0f);
static ImVec2 SofiWinOS2SystemWindowSize(0.0f, 0.0f);
static bool SofiWinOS2SystemGeometryInitialized = false;
// System window state is independent from the OS/2 Program Manager/group state.
struct SofiWinOS2SystemWindowState
{
 bool maximized, applyGeometry;
 ImVec2 restoredPos, restoredSize;
 SofiWinOS2SystemWindowState() : maximized(false), applyGeometry(false), restoredPos(14.0f,58.0f), restoredSize(640.0f,560.0f) {}
};

struct SofiWinOS2FontsWindowState
{
 bool geometryLoaded, maximized;
 ImVec2 pos, size, restoredPos, restoredSize;
 SofiWinOS2FontsWindowState() : geometryLoaded(false), maximized(false),
  pos(140.0f,110.0f), size(520.0f,400.0f),
  restoredPos(140.0f,110.0f), restoredSize(520.0f,400.0f) {}
};
static SofiWinOS2FontsWindowState SofiWinOS2FontsWindow;

struct SofiWinOS2ThemeWindowState
{
 bool geometryLoaded, maximized;
 ImVec2 pos, size, restoredPos, restoredSize;
 SofiWinOS2ThemeWindowState() : geometryLoaded(false), maximized(false),
  pos(140.0f,110.0f), size(430.0f,270.0f),
  restoredPos(140.0f,110.0f), restoredSize(430.0f,270.0f) {}
};
static SofiWinOS2ThemeWindowState SofiWinOS2ThemeWindow;

// Panel Maestro: ventana OS/2 independiente. Su tamaño inicial replica CORE
// (560x680), pero su geometría no comparte estado ni preferencias con CORE.
struct SofiWinOS2MasterPanelWindowState
{
 bool geometryLoaded, applyGeometry, maximized;
 ImVec2 pos, size, restoredPos, restoredSize;
 SofiWinOS2MasterPanelWindowState() : geometryLoaded(false), applyGeometry(false), maximized(false),
  pos(0.0f,0.0f), size(560.0f,680.0f),
  restoredPos(0.0f,0.0f), restoredSize(560.0f,680.0f) {}
};
static SofiWinOS2MasterPanelWindowState SofiWinOS2MasterPanelWindow;
static bool SofiWinOS2MasterPanelOpen = false;
static bool SofiWinOS2MasterPanelFocusPending = false;
static SofiWinOS2SystemWindowState SofiWinOS2SystemState;
// WINOS2 owns its own panel open/close flags. Other skins keep their original flags.
#define SofiCorePanelOpen  (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.corePanelOpen  : SofiLegacyCorePanelOpen)
#define SofiAudioPanelOpen (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.audioPanelOpen : SofiLegacyAudioPanelOpen)
#define SofiVideoPanelOpen (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.videoPanelOpen : SofiLegacyVideoPanelOpen)
#define SofiInputPanelOpen (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.inputPanelOpen : SofiLegacyInputPanelOpen)
#define SofiOSDPanelOpen   (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.osdPanelOpen   : SofiLegacyOSDPanelOpen)

// Sofi Chibi is a Win3x-only desktop resident. Its artwork and animation
// player are added in a later, separately testable step.
static bool SofiWin3xChibiVisible = true;
static bool SofiWin3xChibiMinimized = false;
static bool SofiWin3xChibiGeometryLoaded = false;
static ImVec2 SofiWin3xChibiPosition(-1.0f, -1.0f);
static ImVec2 SofiWin3xChibiSize(380.0f, 310.0f);

#define SofiWin3xGroupOpen (SofiCurrentWin3xSession().groupOpen)
#define SofiWin3xGroupMinimized (SofiCurrentWin3xSession().groupMinimized)
#define SofiWin3xGroupMaximized (SofiCurrentWin3xSession().groupMaximized)
#define SofiWin3xGroupGeometryInitialized (SofiCurrentWin3xSession().groupGeometryInitialized)
#define SofiWin3xGroupApplyPosition (SofiCurrentWin3xSession().groupApplyPosition)
#define SofiWin3xGroupRestoredPos (SofiCurrentWin3xSession().groupRestoredPos)
#define SofiWin3xGroupRestoredSize (SofiCurrentWin3xSession().groupRestoredSize)
#define SofiWin3xGroupApplyGeometry (SofiCurrentWin3xSession().groupApplyGeometry)
#define SofiWin3xCoreMaximized (SofiCurrentWin3xSession().coreMaximized)
#define SofiWin3xCoreApplyGeometry (SofiCurrentWin3xSession().coreApplyGeometry)
#define SofiWin3xCoreGeometryInitialized (SofiCurrentWin3xSession().coreGeometryInitialized)
#define SofiWin3xCoreRestorePos (SofiCurrentWin3xSession().coreRestorePos)
#define SofiWin3xCoreRestoreSize (SofiCurrentWin3xSession().coreRestoreSize)
#define SofiWin3xAudioMaximized (SofiCurrentWin3xSession().audioMaximized)
#define SofiWin3xAudioApplyGeometry (SofiCurrentWin3xSession().audioApplyGeometry)
#define SofiWin3xAudioGeometryInitialized (SofiCurrentWin3xSession().audioGeometryInitialized)
#define SofiWin3xAudioRestorePos (SofiCurrentWin3xSession().audioRestorePos)
#define SofiWin3xAudioRestoreSize (SofiCurrentWin3xSession().audioRestoreSize)
#define SofiWin3xOSDMaximized (SofiCurrentWin3xSession().osdMaximized)
#define SofiWin3xOSDApplyGeometry (SofiCurrentWin3xSession().osdApplyGeometry)
#define SofiWin3xOSDGeometryInitialized (SofiCurrentWin3xSession().osdGeometryInitialized)
#define SofiWin3xOSDRestorePos (SofiCurrentWin3xSession().osdRestorePos)
#define SofiWin3xOSDRestoreSize (SofiCurrentWin3xSession().osdRestoreSize)
#define SofiWin3xInputMaximized (SofiCurrentWin3xSession().inputMaximized)
#define SofiWin3xInputApplyGeometry (SofiCurrentWin3xSession().inputApplyGeometry)
#define SofiWin3xInputGeometryInitialized (SofiCurrentWin3xSession().inputGeometryInitialized)
#define SofiWin3xInputRestorePos (SofiCurrentWin3xSession().inputRestorePos)
#define SofiWin3xInputRestoreSize (SofiCurrentWin3xSession().inputRestoreSize)
#define SofiWin3xVideoMaximized (SofiCurrentWin3xSession().videoMaximized)
#define SofiWin3xVideoApplyGeometry (SofiCurrentWin3xSession().videoApplyGeometry)
#define SofiWin3xVideoGeometryInitialized (SofiCurrentWin3xSession().videoGeometryInitialized)
#define SofiWin3xVideoRestorePos (SofiCurrentWin3xSession().videoRestorePos)
#define SofiWin3xVideoRestoreSize (SofiCurrentWin3xSession().videoRestoreSize)
#define SofiWin3xMainIconPositionsLoaded (SofiCurrentWin3xSession().mainIconPositionsLoaded)
#define SofiWin3xMainIconOffsets (SofiCurrentWin3xSession().mainIconOffsets)
#define SofiWin3xMainIconDragged (SofiCurrentWin3xSession().mainIconDragged)
#define SofiWin3xMainIconSelected (SofiCurrentWin3xSession().mainIconSelected)

// Main SOFI panels remain mutually exclusive in legacy skins. Win3x opens
// independent windows and cascades each panel the first time it is opened.
static void SofiToggleMainPanel(bool& panelOpen)
{
	const bool shouldOpen = !panelOpen;
	if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
	{
		panelOpen = shouldOpen;
		if (&panelOpen == &SofiOSDPanelOpen && SofiIsWin3xSkin(SofiSkinSelection))
		{
			if (shouldOpen)
				SofiWin3xOSDVideoActive = SofiWin3xChibiVideo.PlayAction(L"02_osd.mp4");
			else if (SofiWin3xOSDVideoActive)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xOSDVideoActive = false;
			}
		}
		if (&panelOpen == &SofiAudioPanelOpen && SofiIsWin3xSkin(SofiSkinSelection))
		{
			if (shouldOpen)
				SofiWin3xAudioVideoActive = SofiWin3xChibiVideo.PlayAction(L"06_audio.mp4");
			else if (SofiWin3xAudioVideoActive)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xAudioVideoActive = false;
			}
		}
		if (&panelOpen == &SofiVideoPanelOpen && SofiIsWin3xSkin(SofiSkinSelection))
		{
			if (shouldOpen)
				SofiWin3xVideoVideoActive = SofiWin3xChibiVideo.PlayAction(L"07_video.mp4");
			else if (SofiWin3xVideoVideoActive)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xVideoVideoActive = false;
			}
		}
		if (!shouldOpen) return;

		const int openCount = (SofiVideoPanelOpen ? 1 : 0) + (SofiAudioPanelOpen ? 1 : 0) +
			(SofiOSDPanelOpen ? 1 : 0) + (SofiInputPanelOpen ? 1 : 0) + (SofiCorePanelOpen ? 1 : 0);
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		const float offset = (float)(openCount - 1) * 32.0f;
		const ImVec2 cascadePos((display.x - 560.0f) * 0.5f + offset,
			(display.y - 680.0f) * 0.5f + offset);

		if (&panelOpen == &SofiVideoPanelOpen && !SofiWin3xVideoGeometryInitialized)
		{
			SofiWin3xVideoRestorePos = cascadePos;
			SofiWin3xVideoRestoreSize = ImVec2(560.0f, 680.0f);
			SofiWin3xVideoGeometryInitialized = true;
			SofiWin3xVideoApplyGeometry = true;
		}
		else if (&panelOpen == &SofiAudioPanelOpen && !SofiWin3xAudioGeometryInitialized)
		{
			SofiWin3xAudioRestorePos = cascadePos;
			SofiWin3xAudioRestoreSize = ImVec2(560.0f, 680.0f);
			SofiWin3xAudioGeometryInitialized = true;
			SofiWin3xAudioApplyGeometry = true;
		}
		else if (&panelOpen == &SofiOSDPanelOpen && !SofiWin3xOSDGeometryInitialized)
		{
			SofiWin3xOSDRestorePos = cascadePos;
			SofiWin3xOSDRestoreSize = ImVec2(560.0f, 680.0f);
			SofiWin3xOSDGeometryInitialized = true;
			SofiWin3xOSDApplyGeometry = true;
		}
		else if (&panelOpen == &SofiInputPanelOpen && !SofiWin3xInputGeometryInitialized)
		{
			SofiWin3xInputRestorePos = cascadePos;
			SofiWin3xInputRestoreSize = ImVec2(560.0f, 680.0f);
			SofiWin3xInputGeometryInitialized = true;
			SofiWin3xInputApplyGeometry = true;
		}
		else if (&panelOpen == &SofiCorePanelOpen && !SofiWin3xCoreGeometryInitialized)
		{
			SofiWin3xCoreRestorePos = cascadePos;
			SofiWin3xCoreRestoreSize = ImVec2(560.0f, 680.0f);
			SofiWin3xCoreGeometryInitialized = true;
			SofiWin3xCoreApplyGeometry = true;
		}
		return;
	}

	SofiVideoPanelOpen = false;
	SofiWin3xTestPanelOpen = false;
	SofiWin3xTestPanel2OldOpen = false;
	SofiWin3xTestPanelVOpen = false;
	SofiAudioPanelOpen = false;
	SofiOSDPanelOpen = false;
	SofiInputPanelOpen = false;
	SofiCorePanelOpen = false;
	SofiLauncherOpen = false;
	panelOpen = shouldOpen;
}
static void SofiDrawNavigationIcon(ImDrawList* drawList, int icon, const ImVec2& center, ImU32 color)
{
	const float t = 2.0f;
	switch (icon)
	{
		case 0: // Home
			drawList->AddLine(ImVec2(center.x - 11.0f, center.y - 1.0f), ImVec2(center.x, center.y - 11.0f), color, t);
			drawList->AddLine(ImVec2(center.x, center.y - 11.0f), ImVec2(center.x + 11.0f, center.y - 1.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 8.0f, center.y - 3.0f), ImVec2(center.x - 8.0f, center.y + 10.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 8.0f, center.y - 3.0f), ImVec2(center.x + 8.0f, center.y + 10.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 8.0f, center.y + 10.0f), ImVec2(center.x + 8.0f, center.y + 10.0f), color, t);
			drawList->AddRect(ImVec2(center.x - 2.5f, center.y + 3.0f), ImVec2(center.x + 2.5f, center.y + 10.0f), color, 1.0f, 0, t);
			break;
		case 1: // Explorer folder
			drawList->AddLine(ImVec2(center.x - 11.0f, center.y - 6.0f), ImVec2(center.x - 3.0f, center.y - 6.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 3.0f, center.y - 6.0f), ImVec2(center.x, center.y - 2.0f), color, t);
			drawList->AddLine(ImVec2(center.x, center.y - 2.0f), ImVec2(center.x + 10.0f, center.y - 2.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 10.0f, center.y - 2.0f), ImVec2(center.x + 8.0f, center.y + 9.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 8.0f, center.y + 9.0f), ImVec2(center.x - 10.0f, center.y + 9.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 10.0f, center.y + 9.0f), ImVec2(center.x - 11.0f, center.y - 6.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 11.0f, center.y - 6.0f), ImVec2(center.x - 11.0f, center.y - 9.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 11.0f, center.y - 9.0f), ImVec2(center.x - 3.0f, center.y - 9.0f), color, t);
			break;
		case 2: // Core chip
			drawList->AddRect(ImVec2(center.x - 8.0f, center.y - 8.0f), ImVec2(center.x + 8.0f, center.y + 8.0f), color, 2.0f, 0, t);
			drawList->AddRect(ImVec2(center.x - 4.0f, center.y - 4.0f), ImVec2(center.x + 4.0f, center.y + 4.0f), color, 1.0f, 0, t);
			for (int pin = -1; pin <= 1; ++pin)
			{
				const float offset = (float)pin * 6.0f;
				drawList->AddLine(ImVec2(center.x + offset, center.y - 12.0f), ImVec2(center.x + offset, center.y - 8.0f), color, t);
				drawList->AddLine(ImVec2(center.x + offset, center.y + 8.0f), ImVec2(center.x + offset, center.y + 12.0f), color, t);
				drawList->AddLine(ImVec2(center.x - 12.0f, center.y + offset), ImVec2(center.x - 8.0f, center.y + offset), color, t);
				drawList->AddLine(ImVec2(center.x + 8.0f, center.y + offset), ImVec2(center.x + 12.0f, center.y + offset), color, t);
			}
			break;
		case 3: // Video display
			drawList->AddRect(ImVec2(center.x - 12.0f, center.y - 9.0f), ImVec2(center.x + 12.0f, center.y + 6.0f), color, 2.0f, 0, t);
			drawList->AddLine(ImVec2(center.x, center.y + 6.0f), ImVec2(center.x, center.y + 10.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 6.0f, center.y + 10.0f), ImVec2(center.x + 6.0f, center.y + 10.0f), color, t);
			break;
		case 4: // Audio speaker
			drawList->AddLine(ImVec2(center.x - 11.0f, center.y - 4.0f), ImVec2(center.x - 5.0f, center.y - 4.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 5.0f, center.y - 4.0f), ImVec2(center.x + 3.0f, center.y - 10.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 3.0f, center.y - 10.0f), ImVec2(center.x + 3.0f, center.y + 10.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 3.0f, center.y + 10.0f), ImVec2(center.x - 5.0f, center.y + 4.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 5.0f, center.y + 4.0f), ImVec2(center.x - 11.0f, center.y + 4.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 11.0f, center.y + 4.0f), ImVec2(center.x - 11.0f, center.y - 4.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 7.0f, center.y - 5.0f), ImVec2(center.x + 11.0f, center.y), color, t);
			drawList->AddLine(ImVec2(center.x + 11.0f, center.y), ImVec2(center.x + 7.0f, center.y + 5.0f), color, t);
			break;
		case 5: // Gamepad / OSD
			drawList->AddRect(ImVec2(center.x - 12.0f, center.y - 6.0f), ImVec2(center.x + 12.0f, center.y + 7.0f), color, 6.0f, 0, t);
			drawList->AddLine(ImVec2(center.x - 7.0f, center.y - 2.0f), ImVec2(center.x - 7.0f, center.y + 4.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 10.0f, center.y + 1.0f), ImVec2(center.x - 4.0f, center.y + 1.0f), color, t);
			drawList->AddCircle(ImVec2(center.x + 5.0f, center.y - 1.0f), 1.8f, color, 0, t);
			drawList->AddCircle(ImVec2(center.x + 9.0f, center.y + 3.0f), 1.8f, color, 0, t);
			break;
		case 6: // Restore
			drawList->AddLine(ImVec2(center.x + 8.0f, center.y - 7.0f), ImVec2(center.x + 1.0f, center.y - 10.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 1.0f, center.y - 10.0f), ImVec2(center.x - 7.0f, center.y - 7.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 7.0f, center.y - 7.0f), ImVec2(center.x - 11.0f, center.y), color, t);
			drawList->AddLine(ImVec2(center.x - 11.0f, center.y), ImVec2(center.x - 8.0f, center.y + 7.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 8.0f, center.y + 7.0f), ImVec2(center.x - 1.0f, center.y + 10.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 1.0f, center.y + 10.0f), ImVec2(center.x + 7.0f, center.y + 7.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 7.0f, center.y + 7.0f), ImVec2(center.x + 11.0f, center.y), color, t);
			drawList->AddLine(ImVec2(center.x + 8.0f, center.y - 7.0f), ImVec2(center.x + 8.0f, center.y - 1.0f), color, t);
			drawList->AddLine(ImVec2(center.x + 8.0f, center.y - 1.0f), ImVec2(center.x + 2.0f, center.y - 1.0f), color, t);
			break;

		case 7: // Add game
			drawList->AddLine(ImVec2(center.x - 8.0f, center.y), ImVec2(center.x + 8.0f, center.y), color, t);
			drawList->AddLine(ImVec2(center.x, center.y - 8.0f), ImVec2(center.x, center.y + 8.0f), color, t);
			break;
		case 8: // Play
			drawList->AddLine(ImVec2(center.x - 6.0f, center.y - 10.0f), ImVec2(center.x + 9.0f, center.y), color, t);
			drawList->AddLine(ImVec2(center.x + 9.0f, center.y), ImVec2(center.x - 6.0f, center.y + 10.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 6.0f, center.y + 10.0f), ImVec2(center.x - 6.0f, center.y - 10.0f), color, t);
			break;
		case 9: // Input keyboard
			drawList->AddRect(ImVec2(center.x - 12.0f, center.y - 8.0f), ImVec2(center.x + 12.0f, center.y + 8.0f), color, 2.0f, 0, t);
			for (int key = -7; key <= 7; key += 7)
				drawList->AddLine(ImVec2(center.x + (float)key, center.y - 4.0f), ImVec2(center.x + (float)key, center.y - 1.0f), color, t);
			drawList->AddLine(ImVec2(center.x - 7.0f, center.y + 3.0f), ImVec2(center.x + 7.0f, center.y + 3.0f), color, t);
			break;
		case 10: // About information
			drawList->AddCircle(ImVec2(center.x, center.y), 10.0f, color, 0, t);
			drawList->AddCircleFilled(ImVec2(center.x, center.y - 5.0f), 1.5f, color);
			drawList->AddLine(ImVec2(center.x, center.y - 1.0f), ImVec2(center.x, center.y + 6.0f), color, t);
			break;
	}
}

static float SofiWin3xSystemSoundVolume = 0.65f;
static bool SofiWin3xExitSoundPlayed = false;
static bool SofiWin3xSoundSelectorOpen = false;
static bool SofiWin3xSoundSelectorRequested = false;
static const char* SofiWin3xSoundIds[] = { "select", "enter", "confirm", "error", "notification" };
static const char* SofiWin3xSoundLabels[][2] = { {"Selección", "Selection"}, {"Aceptar / Enter", "Accept / Enter"}, {"Inicio", "Start"}, {"Error", "Error"}, {"Salir de Windows", "Exit Windows"} };
static std::string SofiWin3xSoundPaths[5];
static std::vector<std::string> SofiWin3xAvailableSounds;
static std::string SofiWin3xSoundDirectory;

static bool SofiPlaySystemSound(const char* id);
static void SofiSystemSoundLog(const std::string& message);

static bool SofiPlayWin3xExitSound()
{
#if defined(_WIN32)
	if (!SofiIsWin3xSkin(SofiSkinSelection) || SofiWin3xExitSoundPlayed || !SofiSystemSounds().IsInitialized())
		return false;
	SofiWin3xExitSoundPlayed = true;
	return SofiSystemSounds().PlayAndWait("notification");
#else
	return false;
#endif
}

static bool SofiNavigationButton(const char* id, const char* label, int icon, const ImVec2& size, bool useRajdhani = false)
{
	const bool pressed = ImGui::Button(id, size);
	if (pressed && SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("SELECT");
	const ImVec2 buttonMin = ImGui::GetItemRectMin();
	const ImVec2 buttonMax = ImGui::GetItemRectMax();
	const ImVec2 iconCenter(buttonMin.x + 30.0f, (buttonMin.y + buttonMax.y) * 0.5f);
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	SofiDrawNavigationIcon(drawList, icon, iconCenter, IM_COL32(100, 205, 255, 255));
	ImFont* labelFont = (useRajdhani && SofiNavigationFont) ? SofiNavigationFont : ImGui::GetFont();
	const float labelFontSize = (useRajdhani && SofiNavigationFont) ? 20.0f : ImGui::GetFontSize();
	const ImVec2 textSize = labelFont->CalcTextSizeA(labelFontSize, FLT_MAX, 0.0f, label);
	const ImVec2 textPos(buttonMin.x + 58.0f, buttonMin.y + (size.y - textSize.y) * 0.5f);
	drawList->AddText(labelFont, labelFontSize, textPos,
		ImGui::GetColorU32(ImGuiCol_Text), label);
	return pressed;
}

static void SofiDrawNavigationButtonBorder(ImU32 color)
{
	const ImVec2 buttonMin = ImGui::GetItemRectMin();
	const ImVec2 buttonMax = ImGui::GetItemRectMax();
	ImGui::GetWindowDrawList()->AddRect(buttonMin, buttonMax, color, 10.0f, 0, 1.0f);
}

static void SofiOS2LoadDesktopFont()
{
	SofiOS2DesktopFont = NULL;
#if defined(_WIN32)
	char executablePath[MAX_PATH] = {};
	const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
	if (pathLength == 0 || pathLength >= MAX_PATH) return;
	char* directoryEnd = strrchr(executablePath, '\\');
	char* forwardSlash = strrchr(executablePath, '/');
	if (forwardSlash && (!directoryEnd || forwardSlash > directoryEnd)) directoryEnd = forwardSlash;
	if (!directoryEnd) return;
	*(directoryEnd + 1) = '\0';
	const std::string fontPath = std::string(executablePath) + "SOFI Space\\fonts\\winos2\\wpgothb.ttf";
	FILE* fontFile = fopen(fontPath.c_str(), "rb");
	if (!fontFile) return;
	fclose(fontFile);
	static const ImWchar os2Glyphs[] = { 0x0020, 0x00FF, 0x0100, 0x017F, 0 };
	SofiOS2DesktopFont = ImGui::GetIO().Fonts->AddFontFromFileTTF(fontPath.c_str(), 18.0f, NULL, os2Glyphs);
#endif
}

static void SofiLoadNavigationFont()
{
#if defined(_WIN32)
	char executablePath[MAX_PATH] = {};
	const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
	if (pathLength == 0 || pathLength >= MAX_PATH) return;
	char* directoryEnd = strrchr(executablePath, '\\');
	char* forwardSlash = strrchr(executablePath, '/');
	if (forwardSlash && (!directoryEnd || forwardSlash > directoryEnd)) directoryEnd = forwardSlash;
	if (!directoryEnd) return;
	*(directoryEnd + 1) = '\0';
	const std::string fontPath = std::string(executablePath) + "Rajdhani-SemiBold.ttf";
	SofiNavigationFont = ImGui::GetIO().Fonts->AddFontFromFileTTF(fontPath.c_str(), 20.0f);
#endif
}

static const char* SofiWin3xFontFamilyPrefix(int family)
{
	switch (family)
	{
		case SOFI_WIN3X_FONT_IBM_PLEX: return "IBMPlexSans-";
		case SOFI_WIN3X_FONT_WORK_SANS: return "WorkSans-";
		case SOFI_WIN3X_FONT_VT323: return "VT323-";
		default: return NULL;
	}
}

static const char* SofiWin3xFontStyleSuffix(int style)
{
	switch (style)
	{
		case SOFI_WIN3X_FONT_REGULAR: return "Regular.ttf";
		case SOFI_WIN3X_FONT_BOLD: return "Bold.ttf";
		case SOFI_WIN3X_FONT_ITALIC: return "Italic.ttf";
		case SOFI_WIN3X_FONT_BOLD_ITALIC: return "BoldItalic.ttf";
		default: return NULL;
	}
}

static bool SofiWin3xFontFileExists(const std::string& path)
{
	FILE* file = fopen(path.c_str(), "rb");
	if (!file) return false;
	fclose(file);
	return true;
}

static const ImWchar* SofiWin3xGetGlyphRanges()
{
	// Keep Spanish and Western European characters available in every Win3x font.
	static const ImWchar ranges[] = { 0x0020, 0x00FF, 0x0100, 0x017F, 0 };
	return ranges;
}

static const char* SofiCurrentSkinSettingsPrefix()
{
	return SofiIsOS2Skin(SofiSkinSelection) ? "winos2_" : "win3x_";
}

static void SofiWin3xLoadFontLibrary()
{
	// This loader owns only the Win3x atlas and Win3x font directory.
	// OS/2 has a separate loader and must never be marked loaded by this function.
	SofiWin3xTypographyState& typography = SofiWin3xTypography;
	if (typography.libraryLoaded) return;

#if defined(_WIN32)
	char executablePath[MAX_PATH] = {};
	const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
	if (pathLength == 0 || pathLength >= MAX_PATH) return;
	char* directoryEnd = strrchr(executablePath, '\\');
	char* forwardSlash = strrchr(executablePath, '/');
	if (forwardSlash && (!directoryEnd || forwardSlash > directoryEnd)) directoryEnd = forwardSlash;
	if (!directoryEnd) return;
	*(directoryEnd + 1) = '\0';
	typography.fontDirectory = std::string(executablePath) + "SOFI Space\\fonts\\";
#else
	typography.fontDirectory = "SOFI Space/fonts/";
#endif

	ImFontAtlas* atlas = ImGui::GetIO().Fonts;
	for (int family = 0; family < SOFI_WIN3X_FONT_FAMILY_COUNT; ++family)
	{
		const char* prefix = SofiWin3xFontFamilyPrefix(family);
		if (!prefix) continue;
		for (int style = 0; style < SOFI_WIN3X_FONT_STYLE_COUNT; ++style)
		{
			// VT323 is intentionally regular-only; unsupported styles stay unavailable.
			if (family == SOFI_WIN3X_FONT_VT323 && style != SOFI_WIN3X_FONT_REGULAR) continue;
			const char* suffix = SofiWin3xFontStyleSuffix(style);
			const std::string path = typography.fontDirectory + prefix + suffix;
			if (SofiWin3xFontFileExists(path))
				typography.library[family][style] = atlas->AddFontFromFileTTF(path.c_str(), 18.0f, NULL, SofiWin3xGetGlyphRanges());
		}
	}
	const std::string customFontPathKey = "win3x_custom_font_path";
	ZL_String customFontPathValue = ZL_Application::SettingsGet(customFontPathKey.c_str());
	const std::string customFontPath = customFontPathValue.c_str();
	if (!customFontPath.empty() && SofiWin3xFontFileExists(customFontPath))
		typography.library[SOFI_WIN3X_FONT_CUSTOM][SOFI_WIN3X_FONT_REGULAR] =
			atlas->AddFontFromFileTTF(customFontPath.c_str(), 18.0f, NULL, SofiWin3xGetGlyphRanges());
	typography.libraryLoaded = true;
}


static const ImWchar* SofiWinOS2GetGlyphRanges()
{
 static const ImWchar ranges[]={0x0020,0x00FF,0x0100,0x017F,0};
 return ranges;
}

static void SofiWinOS2LoadFontLibrary()
{
 SofiWin3xTypographyState& typography=SofiWinOS2Typography;
 if(typography.libraryLoaded) return;
#if defined(_WIN32)
 char executablePath[MAX_PATH]={};
 const DWORD pathLength=GetModuleFileNameA(NULL,executablePath,MAX_PATH);
 if(pathLength==0 || pathLength>=MAX_PATH) return;
 char* directoryEnd=strrchr(executablePath,'\\');
 char* forwardSlash=strrchr(executablePath,'/');
 if(forwardSlash && (!directoryEnd || forwardSlash>directoryEnd)) directoryEnd=forwardSlash;
 if(!directoryEnd) return;
 *(directoryEnd+1)='\0';
 typography.fontDirectory=std::string(executablePath)+"SOFI Space\\fonts\\winos2\\";
#else
 typography.fontDirectory="SOFI Space/fonts/winos2/";
#endif
 // OS/2 uses only its two approved Workplace families. Never scan or reuse Win3x fonts.
 static const char* os2FontFiles[SOFI_WINOS2_FONT_FAMILY_COUNT][2] = {
  {"wpgoth.ttf","wpgothb.ttf"},
  {"wpsu.ttf","wpsub.ttf"}
 };
 ImFontAtlas* atlas=ImGui::GetIO().Fonts;
 for(int family=0;family<SOFI_WINOS2_FONT_FAMILY_COUNT;++family)
 {
  for(int style=0;style<2;++style)
  {
   const std::string path=typography.fontDirectory+os2FontFiles[family][style];
   FILE* f=fopen(path.c_str(),"rb");
   if(!f) continue;
   fclose(f);
   typography.library[family][style]=atlas->AddFontFromFileTTF(path.c_str(),18.0f,NULL,SofiWinOS2GetGlyphRanges());
  }
 }
 // An explicitly loaded user TTF remains a separate OS/2-only custom choice.
 ZL_String customPathValue=ZL_Application::SettingsGet("winos2_custom_font_path");
 const std::string customPath=customPathValue.c_str();
 if(!customPath.empty())
 {
  FILE* f=fopen(customPath.c_str(),"rb");
  if(f)
  {
   fclose(f);
   typography.library[SOFI_WIN3X_FONT_CUSTOM][SOFI_WIN3X_FONT_REGULAR]=
    atlas->AddFontFromFileTTF(customPath.c_str(),18.0f,NULL,SofiWinOS2GetGlyphRanges());
  }
 }
 typography.libraryLoaded=true;
 SofiOS2FontAtlasRebuildPending=true;
}

static ImFont* SofiWin3xGetRoleFont(int role)
{
	if (role < 0 || role >= SOFI_WIN3X_FONT_ROLE_COUNT)
		return SofiIsOS2Skin(SofiSkinSelection) ? SofiOS2DesktopFont : NULL;
	const SofiWin3xFontRoleSettings& settings = SofiCurrentWin3xTypography().roles[role];
	if (settings.family < 0 || settings.family >= SOFI_WIN3X_FONT_FAMILY_COUNT) return NULL;
	if (settings.style < 0 || settings.style >= SOFI_WIN3X_FONT_STYLE_COUNT) return NULL;
	ImFont* selected = SofiCurrentWin3xTypography().library[settings.family][settings.style];
	if (!selected && settings.style != SOFI_WIN3X_FONT_REGULAR)
		selected = SofiCurrentWin3xTypography().library[settings.family][SOFI_WIN3X_FONT_REGULAR];
	if (!selected && SofiIsOS2Skin(SofiSkinSelection)) return SofiOS2DesktopFont;
	return selected;
}

static std::string SofiWin3xUppercaseUtf8(const char* text)
{
	std::string result;
	if (!text) return result;
	const unsigned char* p = (const unsigned char*)text;
	while (*p)
	{
		unsigned int cp = *p++;
		if (cp >= 0xC0 && cp < 0xE0 && *p) cp = ((cp & 0x1F) << 6) | (*p++ & 0x3F);
		else if (cp >= 0xE0 && cp < 0xF0 && p[0] && p[1]) { cp = ((cp & 0x0F) << 12) | ((p[0] & 0x3F) << 6) | (p[1] & 0x3F); p += 2; }
		else if (cp >= 0xF0 && cp < 0xF8 && p[0] && p[1] && p[2]) { cp = ((cp & 0x07) << 18) | ((p[0] & 0x3F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3; }
		if (cp >= 'a' && cp <= 'z') cp -= 32;
		else if ((cp >= 0x00E0 && cp <= 0x00F6) || (cp >= 0x00F8 && cp <= 0x00FE)) cp -= 32;
		else if (cp == 0x00FF) cp = 0x0178;
		else if (cp == 0x00DF) cp = 0x1E9E;
		if (cp < 0x80) result.push_back((char)cp);
		else if (cp < 0x800) { result.push_back((char)(0xC0 | (cp >> 6))); result.push_back((char)(0x80 | (cp & 0x3F))); }
		else if (cp < 0x10000) { result.push_back((char)(0xE0 | (cp >> 12))); result.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); result.push_back((char)(0x80 | (cp & 0x3F))); }
		else { result.push_back((char)(0xF0 | (cp >> 18))); result.push_back((char)(0x80 | ((cp >> 12) & 0x3F))); result.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); result.push_back((char)(0x80 | (cp & 0x3F))); }
	}
	return result;
}

static const char* SofiWin3xMaybeUppercaseText(const char* text)
{
	if (!text || (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection)) || !SofiCurrentWin3xTypography().roles[SOFI_WIN3X_FONT_TEXT].uppercase) return text;
	static std::string buffers[16]; static unsigned int nextBuffer = 0;
	std::string& buffer = buffers[nextBuffer++ % 16]; buffer = SofiWin3xUppercaseUtf8(text);
	return buffer.c_str();
}

static std::string SofiWin3xFormatRoleText(int role, const char* text)
{
	if (!text) return std::string();
	return (role >= 0 && role < SOFI_WIN3X_FONT_ROLE_COUNT && SofiCurrentWin3xTypography().roles[role].uppercase)
		? SofiWin3xUppercaseUtf8(text) : std::string(text);
}

static ImVec2 SofiWin3xRoleTextSize(int role, const char* text)
{
	const std::string formatted = SofiWin3xFormatRoleText(role, text);
	ImFont* font = SofiWin3xGetRoleFont(role);
	const float textCompensation = SofiIsOS2Skin(SofiSkinSelection) ? SOFI_OS2_WORKSPACE_ZOOM : 1.0f;
	const float size = ((role >= 0 && role < SOFI_WIN3X_FONT_ROLE_COUNT) ? SofiCurrentWin3xTypography().roles[role].size : ImGui::GetFontSize()) / textCompensation;
	return font ? font->CalcTextSizeA(size, FLT_MAX, 0.0f, formatted.c_str()) : ImGui::CalcTextSize(formatted.c_str());
}

static void SofiWin3xDrawRoleText(ImDrawList* drawList, int role, const ImVec2& pos, ImU32 color, const char* text)
{
	if (!drawList || !text) return;
	const std::string formatted = SofiWin3xFormatRoleText(role, text);
	ImFont* font = SofiWin3xGetRoleFont(role);
	const float textCompensation = SofiIsOS2Skin(SofiSkinSelection) ? SOFI_OS2_WORKSPACE_ZOOM : 1.0f;
	const float size = ((role >= 0 && role < SOFI_WIN3X_FONT_ROLE_COUNT) ? SofiCurrentWin3xTypography().roles[role].size : ImGui::GetFontSize()) / textCompensation;
	drawList->AddText(font ? font : ImGui::GetFont(), size, pos, color, formatted.c_str());
}


static std::string SofiWinOS2FormatRoleText(int role,const char* text)
{
 if(!text) return std::string();
 if(role<0 || role>=SOFI_WIN3X_FONT_ROLE_COUNT) return std::string(text);
 return SofiWinOS2Typography.roles[role].uppercase?SofiWin3xUppercaseUtf8(text):std::string(text);
}

static ImFont* SofiWinOS2GetRoleFont(int role)
{
 if(role<0 || role>=SOFI_WIN3X_FONT_ROLE_COUNT) return SofiOS2DesktopFont;
 const SofiWin3xFontRoleSettings& settings=SofiWinOS2Typography.roles[role];
 const bool isOS2Family=settings.family>=SOFI_WINOS2_FONT_WORKPLACE_GOTHIC &&
                       settings.family<SOFI_WINOS2_FONT_FAMILY_COUNT;
 const bool isCustomFamily=settings.family==SOFI_WIN3X_FONT_CUSTOM;
 if((!isOS2Family && !isCustomFamily) ||
    settings.style<SOFI_WIN3X_FONT_REGULAR || settings.style>SOFI_WIN3X_FONT_BOLD)
  return SofiOS2DesktopFont;
 ImFont* selected=SofiWinOS2Typography.library[settings.family][settings.style];
 if(!selected && settings.style!=SOFI_WIN3X_FONT_REGULAR)
  selected=SofiWinOS2Typography.library[settings.family][SOFI_WIN3X_FONT_REGULAR];
 return selected?selected:SofiOS2DesktopFont;
}

static ImVec2 SofiWinOS2RoleTextSize(int role,const char* text)
{
 const std::string formatted=SofiWinOS2FormatRoleText(role,text);
 ImFont* font=SofiWinOS2GetRoleFont(role);
 const float size=((role>=0 && role<SOFI_WIN3X_FONT_ROLE_COUNT)?SofiWinOS2Typography.roles[role].size:ImGui::GetFontSize())/SOFI_OS2_WORKSPACE_ZOOM;
 return font?font->CalcTextSizeA(size,FLT_MAX,0.0f,formatted.c_str()):ImGui::CalcTextSize(formatted.c_str());
}

static void SofiWinOS2DrawRoleText(ImDrawList* drawList,int role,const ImVec2& pos,ImU32 color,const char* text)
{
 if(!drawList || !text) return;
 const std::string formatted=SofiWinOS2FormatRoleText(role,text);
 ImFont* font=SofiWinOS2GetRoleFont(role);
 const float size=((role>=0 && role<SOFI_WIN3X_FONT_ROLE_COUNT)?SofiWinOS2Typography.roles[role].size:ImGui::GetFontSize())/SOFI_OS2_WORKSPACE_ZOOM;
 drawList->AddText(font?font:ImGui::GetFont(),size,pos,color,formatted.c_str());
}

// SofiSkinSelection is declared with the UI scaling state above.

// CORE's Win3x title bar and frame are isolated from the shared skin window wrapper.
static void SofiToggleCorePanel()
{
	if (SofiIsWin3xSkin(SofiSkinSelection))
	{
		const bool wasOpen = SofiWin3xTestPanelOpen;
		SofiToggleMainPanel(SofiWin3xTestPanelOpen);
		if (!wasOpen && SofiWin3xTestPanelOpen)
			SofiWin3xControlPanelVideoActive = SofiWin3xChibiVideo.PlayAction(L"04_panel_de_control.mp4");
		else if (wasOpen && !SofiWin3xTestPanelOpen && SofiWin3xControlPanelVideoActive)
		{
			SofiWin3xChibiVideo.ReturnToRest();
			SofiWin3xControlPanelVideoActive = false;
		}
		return;
	}

	SofiToggleMainPanel(SofiCorePanelOpen);
}
static int SofiBackgroundSelection = 0; // Legacy: 0 = Neon Blue, 1 = Retro 90s, 2 = Custom; Win3x: 3 = Sofi Chibi, 4 = Modern, 5 = Classic
static std::string SofiCustomBackgroundPath;
static std::map<std::string, unsigned int> SofiNeonBackgroundTextures;
static std::map<std::string, unsigned int> SofiNoneBackgroundTextures;
static std::map<std::string, unsigned int> SofiWin3xBackgroundTextures;
static std::map<std::string, unsigned int> SofiOS2BackgroundTextures;

static std::map<std::string, unsigned int>& SofiGetBackgroundTextureCache(int skin)
{
	if (SofiIsOS2Skin(skin)) return SofiOS2BackgroundTextures;
	if (skin == 1) return SofiNoneBackgroundTextures;
	if (SofiIsWin3xSkin(skin)) return SofiWin3xBackgroundTextures;
	return SofiNeonBackgroundTextures;
}

static void SofiSaveBackgroundForSkin(int skin)
{
	const std::string backgroundKey = "space_background_skin_" + std::to_string(skin);
	const std::string customKey = "space_background_custom_skin_" + std::to_string(skin);
	const char* backgroundValue = "neon_blue";
	if (SofiIsOS2Skin(skin))
	{
		backgroundValue = SofiBackgroundSelection == 2 ? "custom" : "os2_warp4";
	}
	else if (SofiIsWin3xSkin(skin))
	{
		backgroundValue = SofiBackgroundSelection == 3 ? "sofi_chibi" :
			(SofiBackgroundSelection == 4 ? "win3x_modern" :
			(SofiBackgroundSelection == 5 ? "win3x_classic" : "custom"));
	}
	else
	{
		backgroundValue = SofiBackgroundSelection == 1 ? "retro_90s" :
			(SofiBackgroundSelection == 2 ? "custom" : "neon_blue");
	}
	ZL_Application::SettingsSet(backgroundKey.c_str(), backgroundValue);
	ZL_Application::SettingsSet(customKey.c_str(), SofiCustomBackgroundPath.c_str());
}

static void SofiLoadBackgroundForSkin(int skin, bool allowLegacyFallback = false)
{
	const std::string backgroundKey = "space_background_skin_" + std::to_string(skin);
	const std::string customKey = "space_background_custom_skin_" + std::to_string(skin);
	ZL_String savedBackground = ZL_Application::SettingsGet(backgroundKey.c_str());
	ZL_String savedCustomPath = ZL_Application::SettingsGet(customKey.c_str());
	if (!savedBackground.c_str()[0] && allowLegacyFallback && skin == 1)
	{
		savedBackground = ZL_Application::SettingsGet("space_background");
		savedCustomPath = ZL_Application::SettingsGet("space_background_custom");
	}
	if (SofiIsOS2Skin(skin))
	{
		SofiBackgroundSelection = !strcmp(savedBackground.c_str(), "custom") ? 2 : 6;
	}
	else if (SofiIsWin3xSkin(skin))
	{
		SofiBackgroundSelection = !strcmp(savedBackground.c_str(), "sofi_chibi") ? 3 :
			(!strcmp(savedBackground.c_str(), "win3x_modern") ? 4 :
			(!strcmp(savedBackground.c_str(), "win3x_classic") ? 5 :
			(!strcmp(savedBackground.c_str(), "custom") ? 2 : 5)));
	}
	else
	{
		SofiBackgroundSelection = !strcmp(savedBackground.c_str(), "retro_90s") ? 1 :
			(!strcmp(savedBackground.c_str(), "custom") ? 2 : 0);
		if (!savedBackground.c_str()[0] && !allowLegacyFallback)
			SofiBackgroundSelection = 0;
	}
	SofiCustomBackgroundPath.assign(savedCustomPath.c_str());
	if (!savedBackground.c_str()[0] && !allowLegacyFallback && !SofiIsWin3xSkin(skin))
		SofiCustomBackgroundPath.clear();
	SofiSaveBackgroundForSkin(skin);
}

// Shared classic Windows 3.1 chrome for every SOFI Win3x window.
// The caller owns each window's geometry and state; this helper only draws chrome and reports actions.
static void SofiWin3xDrawWindowChrome(const char* title, const char* id, bool maximized,
	bool& minimizeRequested, bool& maximizeRequested, bool& closeRequested, bool drawFrame = true, bool drawWindowControls = false)
{
	const ImVec2 p = ImGui::GetWindowPos();
	const ImVec2 z = ImGui::GetWindowSize();
	const ImVec2 end(p.x + z.x, p.y + z.y);
	ImDrawList* d = ImGui::GetWindowDrawList();
	const ImU32 gray = IM_COL32(192,192,192,255);
	const ImU32 dark = IM_COL32(64,64,64,255);
	const ImU32 white = IM_COL32(255,255,255,255);
	const ImU32 blue = IM_COL32(0,0,128,255);

	if (drawFrame)
	{
		// One 7.2 px gray frame with the same integrated bevel as Program Manager.
		d->AddRectFilled(p, end, gray);
		d->AddRect(p, end, dark, 0.0f, 0, 1.0f);
		d->AddRectFilled(ImVec2(p.x+1,p.y+1), ImVec2(end.x-1,p.y+2.2f), white);
		d->AddRectFilled(ImVec2(p.x+1,p.y+1), ImVec2(p.x+2.2f,end.y-1), white);
		d->AddRectFilled(ImVec2(p.x+1,end.y-2.2f), ImVec2(end.x-1,end.y-1), dark);
		d->AddRectFilled(ImVec2(end.x-2.2f,p.y+1), ImVec2(end.x-1,end.y-1), dark);
		d->AddRectFilled(ImVec2(p.x+2.4f,p.y+2.4f), ImVec2(end.x-2.4f,p.y+3.0f), IM_COL32(128,128,128,255));
		d->AddRectFilled(ImVec2(p.x+2.4f,end.y-3.0f), ImVec2(end.x-2.4f,end.y-2.4f), IM_COL32(128,128,128,255));
		d->AddRectFilled(ImVec2(p.x+7.2f,p.y+31.2f), ImVec2(end.x-7.2f,end.y-7.2f), white);



	}

	d->AddRectFilled(ImVec2(p.x+7.2f,p.y+7.2f), ImVec2(end.x-7.2f,p.y+31.2f), blue);
	std::string os2WindowCaption;
	const char* displayedTitle = title;
	if (SofiIsOS2Skin(SofiSkinSelection))
	{
		const char* os2CaptionSuffix = (id && strcmp(id, "WinOS2System") == 0) ? " - Vista de iconos" : " - Propiedades";
		os2WindowCaption = std::string(title ? title : "") + os2CaptionSuffix;
		displayedTitle = os2WindowCaption.c_str();
	}
	const ImVec2 titleSize = SofiWin3xRoleTextSize(SOFI_WIN3X_FONT_TITLE, displayedTitle);
	SofiWin3xDrawRoleText(d, SOFI_WIN3X_FONT_TITLE, ImVec2(p.x+(z.x-titleSize.x)*0.5f,p.y+9.2f), white, displayedTitle);

	ImGui::PushID(id);
	const ImVec2 sysMin(p.x+8.0f,p.y+7.2f), sysMax(p.x+28.0f,p.y+27.2f);
	ImGui::SetCursorScreenPos(sysMin);
	ImGui::InvisibleButton("##Win3xSystemMenuButton", ImVec2(20.0f,20.0f));
	const bool systemMenuClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
	const bool systemMenuActivated = ImGui::IsItemActivated();
	if (systemMenuActivated && SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("SELECT");
	d->AddRectFilled(sysMin,sysMax,gray);
	d->AddLine(sysMin,ImVec2(sysMax.x,sysMin.y),white);
	d->AddLine(sysMin,ImVec2(sysMin.x,sysMax.y),white);
	d->AddLine(ImVec2(sysMin.x,sysMax.y),sysMax,dark);
	d->AddLine(ImVec2(sysMax.x,sysMin.y),sysMax,dark);
	d->AddRectFilled(ImVec2(p.x+13.0f,p.y+14.25f),ImVec2(p.x+23.0f,p.y+18.75f),blue);
	d->AddLine(ImVec2(p.x+14.0f,p.y+14.0f),ImVec2(p.x+22.0f,p.y+14.0f),white);
	if (systemMenuClicked) ImGui::OpenPopup("##Win3xWindowSystemMenu");
	ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 4.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
	ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64,64,64,255));
	ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
	ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224,224,224,255));
	ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192,192,192,255));
	ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(160,160,160,255));
	ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128,128,128,255));
	if (ImGui::BeginPopup("##Win3xWindowSystemMenu"))
	{
		if (ImGui::MenuItem(SofiSkinSelection == 4 ? "Minimize" : "Minimizar")) { minimizeRequested = true; if (SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("ENTER"); }
		if (ImGui::MenuItem(maximized ? (SofiSkinSelection == 4 ? "Restore" : "Restaurar") : (SofiSkinSelection == 4 ? "Maximize" : "Maximizar"))) { maximizeRequested = true; if (SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("ENTER"); }
		ImGui::Separator();
		if (ImGui::MenuItem(SofiSkinSelection == 4 ? "Close" : "Cerrar")) { closeRequested = true; if (SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("ENTER"); }
		ImGui::EndPopup();
	}
	ImGui::PopStyleColor(7);
	ImGui::PopStyleVar(3);

	// Group windows intentionally have no menu strip; only Program Manager keeps one.

	// Optional upper-right controls share the Program Manager bevel and glyph treatment.
	float dragRight = end.x - 7.2f;
	if (drawWindowControls)
	{
		const ImVec2 minMin(end.x-58.0f,p.y+7.0f), maxMin(end.x-31.0f,p.y+7.0f);
		ImGui::SetCursorScreenPos(minMin);
		ImGui::InvisibleButton("##Win3xMin",ImVec2(24.0f,20.0f));
		const bool doMin = ImGui::IsItemClicked(ImGuiMouseButton_Left);
		const bool minActivated = ImGui::IsItemActivated();
		const bool minDown = ImGui::IsItemActive();
		ImGui::SetCursorScreenPos(maxMin);
		ImGui::InvisibleButton("##Win3xMax",ImVec2(24.0f,20.0f));
		const bool doMax = ImGui::IsItemClicked(ImGuiMouseButton_Left);
		const bool maxActivated = ImGui::IsItemActivated();
		const bool maxDown = ImGui::IsItemActive();
		auto drawControl = [&](ImVec2 a, bool restore, bool down, bool minimize)
		{
			const ImVec2 b(a.x+24.0f,a.y+20.0f);
			if (!down) d->AddRectFilled(ImVec2(a.x+2.0f,a.y+2.0f),ImVec2(b.x+2.0f,b.y+2.0f),dark);
			d->AddRectFilled(a,b,gray);
			if (down)
			{
				d->AddLine(a,ImVec2(b.x,a.y),dark); d->AddLine(a,ImVec2(a.x,b.y),dark);
				d->AddLine(ImVec2(a.x,b.y),b,white); d->AddLine(ImVec2(b.x,a.y),b,white);
			}
			else
			{
				d->AddLine(a,ImVec2(b.x,a.y),white); d->AddLine(a,ImVec2(a.x,b.y),white);
				d->AddLine(ImVec2(a.x,b.y),b,dark); d->AddLine(ImVec2(b.x,a.y),b,dark);
			}
			if (restore)
			{
				d->AddTriangleFilled(ImVec2(a.x+6.0f,a.y+6.0f),ImVec2(a.x+18.0f,a.y+6.0f),ImVec2(a.x+12.0f,a.y+2.0f),dark);
				d->AddTriangleFilled(ImVec2(a.x+6.0f,a.y+14.0f),ImVec2(a.x+18.0f,a.y+14.0f),ImVec2(a.x+12.0f,a.y+18.0f),dark);
			}
			else if (minimize)
				d->AddTriangleFilled(ImVec2(a.x+6.0f,a.y+7.0f),ImVec2(a.x+18.0f,a.y+7.0f),ImVec2(a.x+12.0f,a.y+15.0f),dark);
			else
				d->AddTriangleFilled(ImVec2(a.x+6.0f,a.y+13.0f),ImVec2(a.x+18.0f,a.y+13.0f),ImVec2(a.x+12.0f,a.y+5.0f),dark);
		};
		drawControl(minMin,false,minDown,true);
		drawControl(maxMin,maximized,maxDown,false);
		if (minActivated && SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("SELECT");
		if (maxActivated && SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("SELECT");
		if (doMin) minimizeRequested = true;
		if (doMax) maximizeRequested = true;
		dragRight = end.x - 61.0f;
	}
	// Keep title dragging between the system menu and the right-side controls.
	const ImVec2 dragMin(p.x+32.0f,p.y+6.0f), dragMax(dragRight,p.y+29.0f);
	ImGui::SetCursorScreenPos(dragMin);
	ImGui::InvisibleButton("##Win3xTitleDrag",ImVec2(dragMax.x-dragMin.x,dragMax.y-dragMin.y));
	if (!maximized && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
	{
		const ImVec2 delta = ImGui::GetIO().MouseDelta;
		if (SofiIsOS2Skin(SofiSkinSelection))
		{
			const ImVec2 display = ImGui::GetIO().DisplaySize;
			const float top = SofiOS2WorkAreaTop(display);
			ImGui::SetWindowPos(ImVec2(ImMax(0.0f,ImMin(p.x+delta.x,display.x-z.x)),ImMax(top,ImMin(p.y+delta.y,display.y-z.y))));
		}
		else ImGui::SetWindowPos(ImVec2(p.x+delta.x,p.y+delta.y));
	}
	ImGui::PopID();
}

static bool SofiWin3xDrawMainWindowButtons()
{
	const ImVec2 p = ImGui::GetWindowPos();
	const ImVec2 z = ImGui::GetWindowSize();
	const float buttonY = p.y + z.y - 34.0f;
	const float buttonX = p.x + z.x - 186.0f;
	ImGui::SetCursorScreenPos(ImVec2(buttonX, buttonY));
	ImGui::PushID("Win3xMainWindowFooter");

	auto drawButton = [](const char* label) -> bool
	{
		const ImVec2 size(82.0f, 24.0f);
		const ImVec2 a = ImGui::GetCursorScreenPos();
		const bool clicked = ImGui::InvisibleButton(label, size);
		const bool activated = ImGui::IsItemActivated();
		if (activated && SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("SELECT");
		const bool pressed = ImGui::IsItemActive();
		ImDrawList* draw = ImGui::GetWindowDrawList();
		const ImVec2 b(a.x + size.x, a.y + size.y);
		const ImU32 black = IM_COL32(0,0,0,255);
		const ImU32 dark = IM_COL32(64,64,64,255);
		const ImU32 shadow = IM_COL32(128,128,128,255);
		const ImU32 face = IM_COL32(192,192,192,255);
		const ImU32 white = IM_COL32(255,255,255,255);

		draw->AddRectFilled(a, b, face);
		draw->AddRect(a, b, black, 0.0f, 0, 1.0f);
		if (pressed)
		{
			draw->AddLine(ImVec2(a.x+1.0f,a.y+1.0f),ImVec2(b.x-2.0f,a.y+1.0f),dark);
			draw->AddLine(ImVec2(a.x+1.0f,a.y+1.0f),ImVec2(a.x+1.0f,b.y-2.0f),dark);
			draw->AddLine(ImVec2(a.x+1.0f,b.y-2.0f),ImVec2(b.x-2.0f,b.y-2.0f),white);
			draw->AddLine(ImVec2(b.x-2.0f,a.y+1.0f),ImVec2(b.x-2.0f,b.y-2.0f),white);
			draw->AddLine(ImVec2(a.x+2.0f,a.y+2.0f),ImVec2(b.x-3.0f,a.y+2.0f),shadow);
			draw->AddLine(ImVec2(a.x+2.0f,a.y+2.0f),ImVec2(a.x+2.0f,b.y-3.0f),shadow);
		}
		else
		{
			draw->AddLine(ImVec2(a.x+1.0f,a.y+1.0f),ImVec2(b.x-2.0f,a.y+1.0f),white);
			draw->AddLine(ImVec2(a.x+1.0f,a.y+1.0f),ImVec2(a.x+1.0f,b.y-2.0f),white);
			draw->AddLine(ImVec2(a.x+1.0f,b.y-2.0f),ImVec2(b.x-2.0f,b.y-2.0f),dark);
			draw->AddLine(ImVec2(b.x-2.0f,a.y+1.0f),ImVec2(b.x-2.0f,b.y-2.0f),dark);
			draw->AddLine(ImVec2(a.x+2.0f,b.y-3.0f),ImVec2(b.x-3.0f,b.y-3.0f),shadow);
			draw->AddLine(ImVec2(b.x-3.0f,a.y+2.0f),ImVec2(b.x-3.0f,b.y-3.0f),shadow);
		}

		const ImVec2 textSize = ImGui::CalcTextSize(label);
		const ImVec2 textPos(a.x + (size.x-textSize.x)*0.5f + (pressed ? 1.0f : 0.0f),
			a.y + (size.y-textSize.y)*0.5f + (pressed ? 1.0f : 0.0f));
		draw->AddText(textPos, black, label);
		return clicked;
	};

	const bool accept = drawButton(SofiSkinSelection == 4 ? "OK" : "ACEPTAR");
	ImGui::SameLine(0.0f, 8.0f);
	const bool cancel = drawButton(SofiSkinSelection == 4 ? "CANCEL" : "CANCELAR");
	ImGui::PopID();
	return accept || cancel;
}


static bool SofiWinOS2DrawBeveledButton(const char* id,const char* label,const ImVec2& size)
{
 const ImVec2 a=ImGui::GetCursorScreenPos();
 const bool clicked=ImGui::InvisibleButton(id,size);
 if(ImGui::IsItemActivated()) SofiPlaySystemSound("SELECT");
 const bool pressed=ImGui::IsItemActive();
 ImDrawList* draw=ImGui::GetWindowDrawList();
 const ImVec2 b(a.x+size.x,a.y+size.y);
 const ImU32 black=IM_COL32(0,0,0,255),dark=IM_COL32(64,64,64,255);
 const ImU32 shadow=IM_COL32(128,128,128,255),face=IM_COL32(206,206,206,255),white=IM_COL32(255,255,255,255);
 draw->AddRectFilled(a,b,face); draw->AddRect(a,b,black,0.0f,0,1.0f);
 if(pressed)
 {
  draw->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(b.x-2,a.y+1),dark);
  draw->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(a.x+1,b.y-2),dark);
  draw->AddLine(ImVec2(a.x+1,b.y-2),ImVec2(b.x-2,b.y-2),white);
  draw->AddLine(ImVec2(b.x-2,a.y+1),ImVec2(b.x-2,b.y-2),white);
  draw->AddLine(ImVec2(a.x+2,a.y+2),ImVec2(b.x-3,a.y+2),shadow);
  draw->AddLine(ImVec2(a.x+2,a.y+2),ImVec2(a.x+2,b.y-3),shadow);
 }
 else
 {
  draw->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(b.x-2,a.y+1),white);
  draw->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(a.x+1,b.y-2),white);
  draw->AddLine(ImVec2(a.x+1,b.y-2),ImVec2(b.x-2,b.y-2),dark);
  draw->AddLine(ImVec2(b.x-2,a.y+1),ImVec2(b.x-2,b.y-2),dark);
  draw->AddLine(ImVec2(a.x+2,b.y-3),ImVec2(b.x-3,b.y-3),shadow);
  draw->AddLine(ImVec2(b.x-3,a.y+2),ImVec2(b.x-3,b.y-3),shadow);
 }
 const ImVec2 textSize=SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_TEXT,label);
 const ImVec2 textPos(a.x+(size.x-textSize.x)*0.5f+(pressed?1.0f:0.0f),
                      a.y+(size.y-textSize.y)*0.5f+(pressed?1.0f:0.0f));
 SofiWinOS2DrawRoleText(draw,SOFI_WIN3X_FONT_TEXT,textPos,black,label);
 return clicked;
}

static bool SofiWin3xDrawBeveledButton(const char* id, const char* label, const ImVec2& size)
{
	const ImVec2 a = ImGui::GetCursorScreenPos();
	const bool clicked = ImGui::InvisibleButton(id, size);
	const bool activated = ImGui::IsItemActivated();
	if (activated && SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("SELECT");
	const bool pressed = ImGui::IsItemActive();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImVec2 b(a.x + size.x, a.y + size.y);
	const ImU32 black = IM_COL32(0,0,0,255);
	const ImU32 dark = IM_COL32(64,64,64,255);
	const ImU32 shadow = IM_COL32(128,128,128,255);
	const ImU32 face = IM_COL32(192,192,192,255);
	const ImU32 white = IM_COL32(255,255,255,255);

	draw->AddRectFilled(a, b, face);
	draw->AddRect(a, b, black, 0.0f, 0, 1.0f);
	if (pressed)
	{
		draw->AddLine(ImVec2(a.x+1.0f,a.y+1.0f),ImVec2(b.x-2.0f,a.y+1.0f),dark);
		draw->AddLine(ImVec2(a.x+1.0f,a.y+1.0f),ImVec2(a.x+1.0f,b.y-2.0f),dark);
		draw->AddLine(ImVec2(a.x+1.0f,b.y-2.0f),ImVec2(b.x-2.0f,b.y-2.0f),white);
		draw->AddLine(ImVec2(b.x-2.0f,a.y+1.0f),ImVec2(b.x-2.0f,b.y-2.0f),white);
		draw->AddLine(ImVec2(a.x+2.0f,a.y+2.0f),ImVec2(b.x-3.0f,a.y+2.0f),shadow);
		draw->AddLine(ImVec2(a.x+2.0f,a.y+2.0f),ImVec2(a.x+2.0f,b.y-3.0f),shadow);
	}
	else
	{
		draw->AddLine(ImVec2(a.x+1.0f,a.y+1.0f),ImVec2(b.x-2.0f,a.y+1.0f),white);
		draw->AddLine(ImVec2(a.x+1.0f,a.y+1.0f),ImVec2(a.x+1.0f,b.y-2.0f),white);
		draw->AddLine(ImVec2(a.x+1.0f,b.y-2.0f),ImVec2(b.x-2.0f,b.y-2.0f),dark);
		draw->AddLine(ImVec2(b.x-2.0f,a.y+1.0f),ImVec2(b.x-2.0f,b.y-2.0f),dark);
		draw->AddLine(ImVec2(a.x+2.0f,b.y-3.0f),ImVec2(b.x-3.0f,b.y-3.0f),shadow);
		draw->AddLine(ImVec2(b.x-3.0f,a.y+2.0f),ImVec2(b.x-3.0f,b.y-3.0f),shadow);
	}

	const ImVec2 textSize = ImGui::CalcTextSize(label);
	const ImVec2 textPos(a.x + (size.x-textSize.x)*0.5f + (pressed ? 1.0f : 0.0f),
		a.y + (size.y-textSize.y)*0.5f + (pressed ? 1.0f : 0.0f));
	draw->AddText(textPos, black, label);
	return clicked;
}

static void SofiWin3xDrawMainProgramIcon(ImDrawList* d, int icon, const ImVec2& p)
{
	const unsigned int customTexture = ((icon == 11 || icon == 12) ? 0 : SofiWin3xLoadCustomIconTexture(icon));
	if (customTexture)
	{
		d->AddImage((ImTextureID)(intptr_t)customTexture, p, ImVec2(p.x+SofiCurrentWin3xIconDisplaySize(),p.y+SofiCurrentWin3xIconDisplaySize()));
		return;
	}
	// Colorful, beveled 16-bit pixel-art shortcuts, scoped only to the MAIN group.
	const ImU32 black = IM_COL32(0,0,0,255), shadow = IM_COL32(64,64,64,255);
	const ImU32 white = IM_COL32(255,255,255,255), silver = IM_COL32(192,192,192,255);
	const ImU32 light = IM_COL32(223,223,223,255), navy = IM_COL32(0,0,128,255);
	const ImU32 blue = IM_COL32(0,0,192,255), cyan = IM_COL32(0,192,192,255);
	const ImU32 red = IM_COL32(192,0,0,255), darkRed = IM_COL32(128,0,0,255);
	const ImU32 yellow = IM_COL32(255,255,0,255), green = IM_COL32(0,128,0,255);
	const ImU32 darkGreen = IM_COL32(0,64,0,255);
	auto r = [&](float x,float y,float w,float h,ImU32 c) {
		d->AddRectFilled(ImVec2(p.x+x,p.y+y),ImVec2(p.x+x+w,p.y+y+h),c);
	};
	auto edge = [&](float x,float y,float w,float h) {
		d->AddRect(ImVec2(p.x+x,p.y+y),ImVec2(p.x+x+w,p.y+y+h),black,0.0f,0,1.0f);
	};
	auto bevel = [&](float x,float y,float w,float h) {
		r(x,y,w,1,white); r(x,y,1,h,white);
		r(x+1,y+h-1,w-1,1,shadow); r(x+w-1,y+1,1,h-1,shadow);
	};
	switch (icon)
	{
		case 0: // CONTROL PANEL: classic control-panel window with colorful controls.
			r(4,5,27,25,shadow); r(2,3,27,25,silver); edge(2,3,27,25); bevel(3,4,25,23);
			r(4,5,23,5,navy); r(6,7,3,1,white); r(10,7,3,1,white);
			r(6,13,19,3,white); r(6,18,19,3,white); r(6,23,19,3,white);
			r(8,13,4,3,red); r(17,18,5,3,cyan); r(11,23,5,3,green);
			break;
		case 1: // AUDIO: shaded loudspeaker with colored sound waves.
			r(3,12,7,11,shadow); r(4,11,6,11,silver); edge(4,11,6,11);
			d->AddTriangleFilled(ImVec2(p.x+9,p.y+11),ImVec2(p.x+23,p.y+3),ImVec2(p.x+23,p.y+28),navy);
			d->AddTriangleFilled(ImVec2(p.x+11,p.y+12),ImVec2(p.x+21,p.y+6),ImVec2(p.x+21,p.y+25),blue);
			r(12,13,3,2,cyan); r(15,10,3,2,cyan);
			d->AddLine(ImVec2(p.x+24,p.y+10),ImVec2(p.x+29,p.y+16),yellow,2.0f);
			d->AddLine(ImVec2(p.x+29,p.y+16),ImVec2(p.x+24,p.y+22),yellow,2.0f);
			d->AddLine(ImVec2(p.x+27,p.y+6),ImVec2(p.x+31,p.y+16),red,1.5f);
			d->AddLine(ImVec2(p.x+31,p.y+16),ImVec2(p.x+27,p.y+26),red,1.5f);
			break;
		case 10: // SYSTEM SOUNDS: its own icon, independent from AUDIO.
			r(5,13,5,10,shadow); r(6,12,5,10,silver); edge(6,12,5,10);
			d->AddLine(ImVec2(p.x+14,p.y+16),ImVec2(p.x+19,p.y+10),navy,2.0f);
			d->AddLine(ImVec2(p.x+19,p.y+10),ImVec2(p.x+24,p.y+16),navy,2.0f);
			d->AddLine(ImVec2(p.x+24,p.y+16),ImVec2(p.x+29,p.y+8),blue,2.0f);
			d->AddLine(ImVec2(p.x+14,p.y+23),ImVec2(p.x+29,p.y+23),cyan,2.0f);
			break;
		case 11: // MAQUETA: independent design-template shortcut.
			r(3,3,28,25,shadow); r(1,1,28,25,silver); edge(1,1,28,25); bevel(2,2,26,23);
			r(4,4,22,5,navy); r(6,6,6,1,white); r(4,12,22,12,white); edge(4,12,22,12);
			r(7,15,4,3,blue); r(14,15,4,3,cyan); r(21,15,2,3,red);
			break;
		case 12: // Independent second test panel shortcut.
			r(3,3,28,25,shadow); r(1,1,28,25,silver); edge(1,1,28,25); bevel(2,2,26,23);
			r(4,4,22,5,navy); r(6,6,6,1,white); r(4,12,22,12,white); edge(4,12,22,12);
			r(7,15,4,3,blue); r(14,15,4,3,cyan); r(21,15,2,3,red);
			break;
		case 2: // VIDEO: classic CRT monitor with a bright phosphor screen.
			r(4,4,27,21,shadow); r(2,2,27,21,silver); edge(2,2,27,21); bevel(3,3,25,19);
			r(5,5,21,14,navy); r(7,7,7,2,cyan); r(7,10,12,2,green);
			r(7,13,16,2,yellow); r(7,16,5,1,white);
			r(13,23,6,4,shadow); r(9,27,14,2,silver); edge(9,27,14,2);
			break;
		case 3: // INPUT: compact keyboard with individually highlighted keys.
			r(2,9,30,18,shadow); r(1,7,30,18,silver); edge(1,7,30,18); bevel(2,8,28,16);
			for(int row=0;row<2;++row) for(int col=0;col<7;++col)
			{
				const float x=4.0f+col*3.7f, y=10.0f+row*5.0f;
				r(x,y,3,3,(row==0 && col==1)?yellow:((row==1 && col==5)?cyan:white));
				d->AddRect(ImVec2(p.x+x,p.y+y),ImVec2(p.x+x+3,p.y+y+3),shadow,0.0f,0,1.0f);
			}
			r(8,21,16,2,navy); r(10,22,12,1,blue);
			break;
		case 4: // OSD: small display with a classic on-screen status overlay.
			r(3,4,28,22,shadow); r(1,2,28,22,silver); edge(1,2,28,22); bevel(2,3,26,20);
			r(4,5,22,14,navy); r(6,7,18,3,cyan); r(6,12,7,2,green);
			r(15,12,9,2,yellow); r(6,16,18,2,white);
			r(11,24,8,3,shadow); r(8,27,14,2,silver); edge(8,27,14,2);
			break;
		case 5: // MS-DOS: original Windows 3.1 logo used by the MS-DOS Prompt shortcut.
		{
			static const char* glyphM[7] = { "10001","11011","10101","10101","10101","10101","10101" };
			static const char* glyphS[7] = { "01111","11000","10000","01110","00011","00011","11110" };
			static const char* glyphD[7] = { "11110","10011","10001","10001","10001","10011","11110" };
			static const char* glyphO[7] = { "01110","11011","10001","10001","10001","11011","01110" };
			auto drawLogoGlyph = [&](float gx, float gy, const char* rows[7], int palette)
			{
				for (int row = 0; row < 7; ++row)
					for (int col = 0; col < 5; ++col)
						if (rows[row][col] == '1')
							r(gx + col * 2.0f + 1.0f, gy + row * 2.0f + 1.0f, 2.0f, 2.0f, shadow);
				for (int row = 0; row < 7; ++row)
					for (int col = 0; col < 5; ++col)
					{
						if (rows[row][col] != '1') continue;
						const float x = gx + col * 2.0f, y = gy + row * 2.0f;
						ImU32 face = silver, highlight = white, shade = shadow;
						if (palette == 1) { face = IM_COL32(255,0,0,255); highlight = IM_COL32(255,96,96,255); shade = IM_COL32(128,0,0,255); }
						else if (palette == 2) {
							face = ((row + col) & 1) ? IM_COL32(192,0,192,255) : IM_COL32(64,0,128,255);
							highlight = IM_COL32(255,96,255,255); shade = IM_COL32(32,0,64,255);
						}
						else if (palette == 3) { face = IM_COL32(255,224,0,255); highlight = IM_COL32(255,255,128,255); shade = IM_COL32(160,128,0,255); }
						r(x, y, 2.0f, 2.0f, black);
						r(x + 0.25f, y + 0.25f, 1.5f, 1.5f, face);
						r(x + 0.25f, y + 0.25f, 1.5f, 0.45f, highlight);
						r(x + 1.3f, y + 0.25f, 0.45f, 1.5f, shade);
					}
			};
			// Silver MS above the overlapping red, purple-checkered and yellow DOS letters.
			drawLogoGlyph(5.0f, 0.0f, glyphM, 0);
			drawLogoGlyph(17.0f, 0.0f, glyphS, 0);
			drawLogoGlyph(1.0f, 13.0f, glyphD, 1);
			drawLogoGlyph(11.0f, 13.0f, glyphO, 2);
			drawLogoGlyph(21.0f, 13.0f, glyphS, 3);
			break;
		}
		case 6: // FUENTES: a classic font sheet with a blue letter A.
		{
			r(6,3,24,27,shadow); r(4,1,24,27,white); edge(4,1,24,27); bevel(5,2,22,25);
			r(22,2,5,5,silver); d->AddLine(ImVec2(p.x+22,p.y+2),ImVec2(p.x+27,p.y+7),shadow,1.0f);
			d->AddLine(ImVec2(p.x+10,p.y+23),ImVec2(p.x+16,p.y+8),navy,2.5f);
			d->AddLine(ImVec2(p.x+16,p.y+8),ImVec2(p.x+23,p.y+23),navy,2.5f);
			d->AddLine(ImVec2(p.x+12,p.y+18),ImVec2(p.x+20,p.y+18),blue,2.0f);
			break;
		}
		case 7: // THEME: classic palette window.
			r(3,4,29,25,shadow); r(1,2,29,25,silver); edge(1,2,29,25); bevel(2,3,27,23);
			r(4,5,23,5,navy); r(6,7,8,1,white); r(6,13,8,3,blue); r(17,13,8,3,cyan);
			r(6,19,8,3,green); r(17,19,8,3,yellow);
			break;
		case 8: // FONDOS: Windows image/file selector.
			r(2,3,29,24,shadow); r(1,2,29,24,silver); edge(1,2,29,24); bevel(2,3,27,22);
			r(4,5,23,5,navy); r(6,7,8,1,white);
			r(5,13,21,10,white); edge(5,13,21,10);
			r(7,19,5,2,yellow); r(13,15,5,3,cyan); r(19,14,5,4,green);
			break;
		case 9: // ICONOS: classic Windows icon sheet with a selected colorful tile.
			r(3,3,29,26,shadow); r(1,1,29,26,silver); edge(1,1,29,26); bevel(2,2,27,24);
			r(4,4,23,5,navy); r(6,6,9,1,white);
			r(5,12,8,7,white); edge(5,12,8,7); r(7,14,4,3,blue);
			r(16,12,8,7,white); edge(16,12,8,7); r(18,14,4,3,red);
			r(5,21,8,3,white); edge(5,21,8,3); r(7,22,4,1,green);
			r(16,21,8,3,white); edge(16,21,8,3); r(18,22,4,1,yellow);
			break;
	}
}

static bool SofiBeginNeonWindow(const char* name, bool* open, ImGuiWindowFlags flags = 0)
{
	if (!SofiIsNeonSkin(SofiSkinSelection)) return ImGui::Begin(name, open, flags);

	// Shared Windows 11 Neon treatment for SOFI Space windows only.
	// Frame padding is enlarged only while Begin computes the title bar.
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 8.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 7.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 7.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 10.0f));

	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(7, 22, 40, 238));
	ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(5, 15, 30, 205));
	ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(7, 22, 40, 250));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(65, 190, 245, 205));
	ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(5, 20, 38, 235));
	ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(8, 42, 68, 250));
	ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, IM_COL32(4, 15, 28, 220));
	ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(10, 28, 48, 230));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(15, 100, 150, 245));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(20, 135, 190, 255));
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(10, 28, 48, 225));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
	ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(10, 60, 92, 220));
	ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(15, 100, 150, 245));
	ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(20, 135, 190, 255));
	ImGui::PushStyleColor(ImGuiCol_Tab, IM_COL32(8, 35, 58, 230));
	ImGui::PushStyleColor(ImGuiCol_TabHovered, IM_COL32(15, 100, 150, 245));
	ImGui::PushStyleColor(ImGuiCol_TabActive, IM_COL32(12, 65, 98, 255));
	ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(65, 190, 245, 150));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(4, 14, 26, 180));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(35, 105, 145, 220));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(65, 190, 245, 230));
	ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, IM_COL32(100, 210, 255, 255));
	ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(100, 210, 255, 255));
	ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(65, 190, 245, 230));
	ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(130, 220, 255, 255));
	ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(220, 240, 255, 255));
	ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(125, 165, 190, 255));

	const bool visible = ImGui::Begin(name, open, flags);
	ImGui::PopStyleColor(29);
	ImGui::PopStyleVar(9);
	return visible;
}


static bool SofiBeginNeonCommanderWindow(const char* name, ImGuiWindowFlags flags = 0)
{
	if (SofiSkinSelection == 1) return ImGui::Begin(name, NULL, flags);

	// SOFI Win3x: classic square outer frame and navy title bar.
	// The style is popped immediately so Commander's original interior remains untouched.
	if (SofiIsWin3xSkin(SofiSkinSelection))
	{
		flags |= ImGuiWindowFlags_NoTitleBar;
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255, 255, 255, 255));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64, 64, 64, 255));
		ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(0, 0, 128, 255));
		ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(0, 0, 128, 255));
		ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, IM_COL32(128, 128, 128, 255));
		const bool visible = ImGui::Begin(name, NULL, flags);
		ImGui::PopStyleColor(5);
		ImGui::PopStyleVar(3);
		return visible;
	}

	// Existing Neon treatment for the other skins.
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 5.0f));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(7, 22, 40, 238));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(65, 190, 245, 205));
	ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(5, 20, 38, 235));
	ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(8, 42, 68, 250));
	ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, IM_COL32(4, 15, 28, 220));

	const bool visible = ImGui::Begin(name, NULL, flags);
	ImGui::PopStyleColor(5);
	ImGui::PopStyleVar(3);
	return visible;
}


static void SofiCenterWindowIfAtLegacyDefault(const ImVec2& legacyPosition)
{
	if (SofiSkinSelection == 1) return;

	ImGuiStorage* state = ImGui::GetStateStorage();
	const ImGuiID migrationKey = ImGui::GetID("##SofiCenterWindowMigration");
	if (state->GetBool(migrationKey, false)) return;
	state->SetBool(migrationKey, true);

	const ImVec2 currentPosition = ImGui::GetWindowPos();
	if (currentPosition.x > legacyPosition.x - 1.0f &&
		currentPosition.x < legacyPosition.x + 1.0f &&
		currentPosition.y > legacyPosition.y - 1.0f &&
		currentPosition.y < legacyPosition.y + 1.0f)
	{
		const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
		const ImVec2 windowSize = ImGui::GetWindowSize();
		ImGui::SetWindowPos(ImVec2((displaySize.x - windowSize.x) * 0.5f,
			(displaySize.y - windowSize.y) * 0.5f), ImGuiCond_Always);
	}
}


#ifndef SOFIA_SPACE_BUILD
#define SOFIA_SPACE_BUILD 0
#endif
#define SOFI_STRINGIZE_DETAIL(value) #value
#define SOFI_STRINGIZE(value) SOFI_STRINGIZE_DETAIL(value)

#if defined(_WIN32)
static void SofiGetCpuBrand(char* output, size_t outputSize)
{
	if (!output || outputSize == 0) return;
	lstrcpynA(output, "Unknown CPU", (int)outputSize);
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
	int registers[4] = {};
	__cpuid(registers, (int)0x80000000);
	const unsigned int maxExtendedLeaf = (unsigned int)registers[0];
	if (maxExtendedLeaf >= 0x80000004)
	{
		char brand[49] = {};
		for (int leaf = 0; leaf < 3; ++leaf)
		{
			__cpuid(registers, (int)(0x80000002 + leaf));
			memcpy(brand + leaf * 16, registers, 16);
		}
		brand[48] = '\0';
		if (brand[0]) lstrcpynA(output, brand, (int)outputSize);
	}
#endif
}

static unsigned int SofiGetPhysicalCoreCount()
{
	DWORD requiredBytes = 0;
	GetLogicalProcessorInformation(NULL, &requiredBytes);
	if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || requiredBytes == 0) return 0;
	std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> processorInfo(
		requiredBytes / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION));
	if (!GetLogicalProcessorInformation(processorInfo.data(), &requiredBytes)) return 0;
	unsigned int cores = 0;
	for (size_t i = 0; i < processorInfo.size(); ++i)
		if (processorInfo[i].Relationship == RelationProcessorCore) ++cores;
	return cores;
}

static void SofiGetGpuName(char* output, size_t outputSize)
{
	if (!output || outputSize == 0) return;
	lstrcpynA(output, "N/D", (int)outputSize);
	for (DWORD index = 0; ; ++index)
	{
		DISPLAY_DEVICEA device = {};
		device.cb = sizeof(device);
		if (!EnumDisplayDevicesA(NULL, index, &device, 0)) break;
		if (device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)
		{
			lstrcpynA(output, device.DeviceString, (int)outputSize);
			return;
		}
	}
}
#endif
static unsigned int SofiNeonBlueTexture = 0;
static bool SofiNeonBlueTextureAttempted = false;
extern "C" { void* SDL_GL_GetProcAddress(const char *proc); }

static unsigned int SofiLoadNeonBlueTexture()
{
	if (SofiNeonBlueTexture) return SofiNeonBlueTexture;
	if (SofiNeonBlueTextureAttempted) return 0;
	int width = 0, height = 0, channels = 0;
	// Use the same RGB JPEG path already proven by the Game Launcher.
	unsigned char* pixels = stbi_load_from_memory(neon_blue_jpg, (int)sizeof(neon_blue_jpg), &width, &height, &channels, 3);
	if (!pixels || width <= 0 || height <= 0)
	{
		if (pixels) stbi_image_free(pixels);
		SofiNeonBlueTextureAttempted = true;
		return 0;
	}
	typedef void (APIENTRY *GenFn)(int, unsigned int*);
	typedef void (APIENTRY *BindFn)(unsigned int, unsigned int);
	typedef void (APIENTRY *ParamFn)(unsigned int, unsigned int, int);
	typedef void (APIENTRY *ImageFn)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
	typedef void (APIENTRY *PixelStoreFn)(unsigned int, int);
	GenFn gen = (GenFn)SDL_GL_GetProcAddress("glGenTextures");
	BindFn bind = (BindFn)SDL_GL_GetProcAddress("glBindTexture");
	ParamFn param = (ParamFn)SDL_GL_GetProcAddress("glTexParameteri");
	ImageFn image = (ImageFn)SDL_GL_GetProcAddress("glTexImage2D");
	PixelStoreFn pixelStore = (PixelStoreFn)SDL_GL_GetProcAddress("glPixelStorei");
	if (!gen || !bind || !param || !image || !pixelStore)
	{
		stbi_image_free(pixels);
		return 0; // Retry on the next frame in case the GL context is not ready yet.
	}
	unsigned int texture = 0;
	gen(1, &texture);
	if (!texture)
	{
		stbi_image_free(pixels);
		return 0;
	}
	bind(0x0DE1, texture);
	param(0x0DE1, 0x2801, 0x2601);
	param(0x0DE1, 0x2800, 0x2601);
	param(0x0DE1, 0x2802, 0x812F);
	param(0x0DE1, 0x2803, 0x812F);
	pixelStore(0x0CF5, 1);
	image(0x0DE1, 0, 0x1907, width, height, 0, 0x1907, 0x1401, pixels);
	pixelStore(0x0CF5, 4);
	bind(0x0DE1, 0);
	stbi_image_free(pixels);
	SofiNeonBlueTexture = texture;
	SofiNeonBlueTextureAttempted = true;
	return SofiNeonBlueTexture;
}

static void SofiReleaseNeonBlueTexture()
{
	if (!SofiNeonBlueTexture) return;
	typedef void (APIENTRY *DeleteFn)(int, const unsigned int*);
	DeleteFn remove = (DeleteFn)SDL_GL_GetProcAddress("glDeleteTextures");
	if (remove) remove(1, &SofiNeonBlueTexture);
	SofiNeonBlueTexture = 0;
}

static unsigned int SofiMinesweeperChibiTvTexture = 0;
static bool SofiMinesweeperChibiTvTextureAttempted = false;

static unsigned int SofiLoadMinesweeperChibiTvTexture()
{
    if (SofiMinesweeperChibiTvTexture || SofiMinesweeperChibiTvTextureAttempted) return SofiMinesweeperChibiTvTexture;
#if defined(_WIN32)
    char executablePath[MAX_PATH] = {};
    const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
    if (pathLength == 0 || pathLength >= MAX_PATH) return 0;
    char* directoryEnd = strrchr(executablePath, '\\');
    char* forwardSlash = strrchr(executablePath, '/');
    if (forwardSlash && (!directoryEnd || forwardSlash > directoryEnd)) directoryEnd = forwardSlash;
    if (!directoryEnd) return 0;
    *(directoryEnd + 1) = '\0';
    const std::string root(executablePath);
#else
    const std::string root;
#endif
    const std::string fullPath = root + "assets/minesweeper/chibi/a_clean_crisp_pixel_art_chibi_style_retro_tv_fram.png";
    std::ifstream file(fullPath.c_str(), std::ios::binary | std::ios::ate);
    if (!file) { SofiMinesweeperChibiTvTextureAttempted = true; return 0; }
    const std::streamsize fileSize = file.tellg();
    if (fileSize <= 0 || fileSize > 16 * 1024 * 1024) { SofiMinesweeperChibiTvTextureAttempted = true; return 0; }
    std::vector<unsigned char> bytes((size_t)fileSize);
    file.seekg(0, std::ios::beg);
    if (!file.read((char*)bytes.data(), fileSize)) { SofiMinesweeperChibiTvTextureAttempted = true; return 0; }
    int width = 0, height = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &width, &height, &channels, 4);
    if (!pixels || width <= 0 || height <= 0) { if (pixels) stbi_image_free(pixels); SofiMinesweeperChibiTvTextureAttempted = true; return 0; }
    typedef void (APIENTRY *GenFn)(int, unsigned int*);
    typedef void (APIENTRY *BindFn)(unsigned int, unsigned int);
    typedef void (APIENTRY *ParamFn)(unsigned int, unsigned int, int);
    typedef void (APIENTRY *ImageFn)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
    typedef void (APIENTRY *PixelStoreFn)(unsigned int, int);
    GenFn gen = (GenFn)SDL_GL_GetProcAddress("glGenTextures");
    BindFn bind = (BindFn)SDL_GL_GetProcAddress("glBindTexture");
    ParamFn param = (ParamFn)SDL_GL_GetProcAddress("glTexParameteri");
    ImageFn image = (ImageFn)SDL_GL_GetProcAddress("glTexImage2D");
    PixelStoreFn pixelStore = (PixelStoreFn)SDL_GL_GetProcAddress("glPixelStorei");
    if (!gen || !bind || !param || !image || !pixelStore) { stbi_image_free(pixels); return 0; }
    unsigned int texture = 0;
    gen(1, &texture);
    if (texture) {
        bind(0x0DE1, texture);
        param(0x0DE1, 0x2801, 0x2601);
        param(0x0DE1, 0x2800, 0x2601);
        param(0x0DE1, 0x2802, 0x812F);
        param(0x0DE1, 0x2803, 0x812F);
        pixelStore(0x0CF5, 1);
        image(0x0DE1, 0, 0x1908, width, height, 0, 0x1908, 0x1401, pixels);
        pixelStore(0x0CF5, 4);
        SofiMinesweeperChibiTvTexture = texture;
        SofiMinesweeperChibiTvTextureAttempted = true;
    }
    bind(0x0DE1, 0);
    stbi_image_free(pixels);
    return SofiMinesweeperChibiTvTexture;
}


static unsigned int SofiMinesweeperChibiAnimationTextures[6][4] = {};
static bool SofiMinesweeperChibiAnimationsAttempted = false;
static ULONG_PTR SofiMinesweeperGdiPlusToken = 0;

static std::wstring SofiMinesweeperUtf8ToWide(const std::string& value)
{
    if (value.empty()) return std::wstring();
    const int length = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, NULL, 0);
    if (length <= 1) return std::wstring();
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, &result[0], length);
    result.resize(static_cast<size_t>(length - 1));
    return result;
}

static unsigned int SofiCreateMinesweeperAnimationTexture(const unsigned char* rgba, int width, int height)
{
    typedef void (APIENTRY *GenFn)(int, unsigned int*);
    typedef void (APIENTRY *BindFn)(unsigned int, unsigned int);
    typedef void (APIENTRY *ParamFn)(unsigned int, unsigned int, int);
    typedef void (APIENTRY *ImageFn)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
    typedef void (APIENTRY *PixelStoreFn)(unsigned int, int);
    GenFn gen = (GenFn)SDL_GL_GetProcAddress("glGenTextures");
    BindFn bind = (BindFn)SDL_GL_GetProcAddress("glBindTexture");
    ParamFn param = (ParamFn)SDL_GL_GetProcAddress("glTexParameteri");
    ImageFn image = (ImageFn)SDL_GL_GetProcAddress("glTexImage2D");
    PixelStoreFn pixelStore = (PixelStoreFn)SDL_GL_GetProcAddress("glPixelStorei");
    if (!gen || !bind || !param || !image || !pixelStore) return 0;
    unsigned int texture = 0;
    gen(1, &texture);
    if (!texture) return 0;
    bind(0x0DE1, texture);
    param(0x0DE1, 0x2801, 0x2601);
    param(0x0DE1, 0x2800, 0x2601);
    param(0x0DE1, 0x2802, 0x812F);
    param(0x0DE1, 0x2803, 0x812F);
    pixelStore(0x0CF5, 1);
    image(0x0DE1, 0, 0x1908, width, height, 0, 0x1908, 0x1401, rgba);
    pixelStore(0x0CF5, 4);
    bind(0x0DE1, 0);
    return texture;
}

static void SofiLoadMinesweeperChibiAnimations()
{
    if (SofiMinesweeperChibiAnimationsAttempted) return;
    SofiMinesweeperChibiAnimationsAttempted = true;
#if defined(_WIN32)
    if (!SofiMinesweeperGdiPlusToken)
    {
        Gdiplus::GdiplusStartupInput startupInput;
        if (Gdiplus::GdiplusStartup(&SofiMinesweeperGdiPlusToken, &startupInput, NULL) != Gdiplus::Ok)
            return;
    }
    char executablePath[MAX_PATH] = {};
    const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
    if (pathLength == 0 || pathLength >= MAX_PATH) return;
    char* directoryEnd = strrchr(executablePath, '\\');
    char* forwardSlash = strrchr(executablePath, '/');
    if (forwardSlash && (!directoryEnd || forwardSlash > directoryEnd)) directoryEnd = forwardSlash;
    if (!directoryEnd) return;
    *(directoryEnd + 1) = '\0';
    const std::string root(executablePath);
    static const char* names[6] = {
        "01_gatito_bombardero_inicio.gif",
        "02_sofi_bienvenida_kawaii.gif",
        "03_sofi_excava_seccion_grande.gif",
        "04_sofi_derrota_chamuscada.gif",
        "05_sofi_victoria_gatito_desmayado.gif",
        "06_sofi_cavando_normal.gif"
    };
    for (int animation = 0; animation < 6; ++animation)
    {
        const std::wstring path = SofiMinesweeperUtf8ToWide(root + "assets/minesweeper/chibi/animations/" + names[animation]);
        if (path.empty()) continue;
        Gdiplus::Image gif(path.c_str());
        if (gif.GetLastStatus() != Gdiplus::Ok) continue;
        GUID dimension = {};
        if (gif.GetFrameDimensionsCount() < 1 || gif.GetFrameDimensionsList(&dimension, 1) != Gdiplus::Ok) continue;
        const UINT frameCount = gif.GetFrameCount(&dimension);
        const UINT framesToLoad = frameCount < 4 ? frameCount : 4;
        const UINT width = gif.GetWidth(), height = gif.GetHeight();
        if (!width || !height || width > 2048 || height > 2048) continue;
        for (UINT frame = 0; frame < framesToLoad; ++frame)
        {
            if (gif.SelectActiveFrame(&dimension, frame) != Gdiplus::Ok) break;
            Gdiplus::Bitmap bitmap(width, height, PixelFormat32bppARGB);
            Gdiplus::Graphics graphics(&bitmap);
            graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
            graphics.DrawImage(&gif, 0, 0, width, height);
            Gdiplus::Rect rect(0, 0, static_cast<INT>(width), static_cast<INT>(height));
            Gdiplus::BitmapData data = {};
            if (bitmap.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) continue;
            std::vector<unsigned char> rgba(static_cast<size_t>(width) * height * 4);
            for (UINT y = 0; y < height; ++y)
            {
                const unsigned char* source = static_cast<const unsigned char*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride;
                unsigned char* destination = rgba.data() + static_cast<size_t>(y) * width * 4;
                for (UINT x = 0; x < width; ++x)
                {
                    destination[x * 4 + 0] = source[x * 4 + 2];
                    destination[x * 4 + 1] = source[x * 4 + 1];
                    destination[x * 4 + 2] = source[x * 4 + 0];
                    destination[x * 4 + 3] = source[x * 4 + 3];
                }
            }
            bitmap.UnlockBits(&data);
            SofiMinesweeperChibiAnimationTextures[animation][frame] =
                SofiCreateMinesweeperAnimationTexture(rgba.data(), static_cast<int>(width), static_cast<int>(height));
        }
    }
#endif
}

static unsigned int SofiGetMinesweeperChibiAnimationTexture(int animation, int frame)
{
    SofiLoadMinesweeperChibiAnimations();
    if (animation < 0 || animation >= 6 || frame < 0 || frame >= 4) return 0;
    return SofiMinesweeperChibiAnimationTextures[animation][frame];
}

static unsigned int SofiSolitaireCardTextures[2][4][13] = {};
static unsigned int SofiSolitaireCardBackTextures[2] = {};
static unsigned int SofiSolitaireChibiBoardTexture = 0;
static bool SofiSolitaireChibiBoardTextureAttempted = false;
static bool SofiSolitaireCardTextureAttempts[2][4][13] = {};
static bool SofiSolitaireCardBackTextureAttempts[2] = {};

static unsigned int SofiLoadSolitaireCardTexture(bool chibi, int suit, int rank, bool back)
{
	const int deck = chibi ? 1 : 0;
	const bool boardBackground = chibi && back && suit == -1;
	if (!boardBackground && !back && (suit < 0 || suit >= 4 || rank < 1 || rank > 13)) return 0;
	unsigned int& cached = boardBackground ? SofiSolitaireChibiBoardTexture : (back ? SofiSolitaireCardBackTextures[deck] : SofiSolitaireCardTextures[deck][suit][rank - 1]);
	bool& attempted = boardBackground ? SofiSolitaireChibiBoardTextureAttempted : (back ? SofiSolitaireCardBackTextureAttempts[deck] : SofiSolitaireCardTextureAttempts[deck][suit][rank - 1]);
	// Cache missing/invalid files; retry OpenGL texture creation until the context is ready.
	if (cached || attempted) return cached;
#if defined(_WIN32)
	char executablePath[MAX_PATH] = {};
	const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
	if (pathLength == 0 || pathLength >= MAX_PATH) return 0;
	char* directoryEnd = strrchr(executablePath, '\\');
	char* forwardSlash = strrchr(executablePath, '/');
	if (forwardSlash && (!directoryEnd || forwardSlash > directoryEnd)) directoryEnd = forwardSlash;
	if (!directoryEnd) return 0;
	*(directoryEnd + 1) = '\0';
	const std::string root(executablePath);
#else
	const std::string root;
#endif
	static const char* classicSuits[4] = { "Picas", "Corazones", "Diamantes", "Treboles" };
	static const char* chibiSuits[4] = { "picas", "corazones", "diamantes", "treboles" };
	std::string assetPath;
	if (boardBackground) {
		assetPath = "solitaire/chibi/sofi_solitaire_chibi_fondo_lavanda.jpg";
	} else if (back) {
		assetPath = chibi ? "solitaire/chibi/PNG_transparente/Reverso.png" : "solitaire/classic/Reverso/Reverso.png";
	} else if (chibi) {
		char rankName[8] = {};
		if (rank == 1) strcpy_s(rankName, "A");
		else if (rank == 11) strcpy_s(rankName, "J");
		else if (rank == 12) strcpy_s(rankName, "Q");
		else if (rank == 13) strcpy_s(rankName, "K");
		else sprintf_s(rankName, sizeof(rankName), "%02d", rank);
		assetPath = std::string("solitaire/chibi/PNG_transparente/") + classicSuits[suit] + "/" + chibiSuits[suit] + "_" + rankName + ".png";
	} else {
		char rankName[8] = {};
		if (rank == 1) strcpy_s(rankName, "A");
		else if (rank == 11) strcpy_s(rankName, "J");
		else if (rank == 12) strcpy_s(rankName, "Q");
		else if (rank == 13) strcpy_s(rankName, "K");
		else sprintf_s(rankName, sizeof(rankName), "%d", rank);
		assetPath = std::string("solitaire/classic/") + classicSuits[suit] + "/" + rankName + "_" + classicSuits[suit] + ".png";
	}
	const std::string fullPath = root + assetPath;
	std::ifstream file(fullPath.c_str(), std::ios::binary | std::ios::ate);
	if (!file) { attempted = true; return 0; }
	const std::streamsize fileSize = file.tellg();
	if (fileSize <= 0 || fileSize > 16 * 1024 * 1024) { attempted = true; return 0; }
	std::vector<unsigned char> bytes((size_t)fileSize);
	file.seekg(0, std::ios::beg);
	if (!file.read((char*)bytes.data(), fileSize)) { attempted = true; return 0; }
	int width = 0, height = 0, channels = 0;
	unsigned char* pixels = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &width, &height, &channels, 4);
	if (!pixels || width <= 0 || height <= 0) { if (pixels) stbi_image_free(pixels); attempted = true; return 0; }
	typedef void (APIENTRY *GenFn)(int, unsigned int*);
	typedef void (APIENTRY *BindFn)(unsigned int, unsigned int);
	typedef void (APIENTRY *ParamFn)(unsigned int, unsigned int, int);
	typedef void (APIENTRY *ImageFn)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
	typedef void (APIENTRY *PixelStoreFn)(unsigned int, int);
	GenFn gen = (GenFn)SDL_GL_GetProcAddress("glGenTextures");
	BindFn bind = (BindFn)SDL_GL_GetProcAddress("glBindTexture");
	ParamFn param = (ParamFn)SDL_GL_GetProcAddress("glTexParameteri");
	ImageFn image = (ImageFn)SDL_GL_GetProcAddress("glTexImage2D");
	PixelStoreFn pixelStore = (PixelStoreFn)SDL_GL_GetProcAddress("glPixelStorei");
	if (!gen || !bind || !param || !image || !pixelStore) { stbi_image_free(pixels); return 0; }
	unsigned int texture = 0;
	gen(1, &texture);
	if (texture) {
		bind(0x0DE1, texture);
		param(0x0DE1, 0x2801, 0x2601);
		param(0x0DE1, 0x2800, 0x2601);
		param(0x0DE1, 0x2802, 0x812F);
		param(0x0DE1, 0x2803, 0x812F);
		pixelStore(0x0CF5, 1);
		image(0x0DE1, 0, 0x1908, width, height, 0, 0x1908, 0x1401, pixels);
		pixelStore(0x0CF5, 4);
		cached = texture;
		attempted = true;
	}
	bind(0x0DE1, 0);
	stbi_image_free(pixels);
	return cached;
}

static bool SofiUIVisible = true;
static bool sofiAudioPanelWasOpen = false;
static bool SofiCommanderCaptured = false, SofiSuppressMiddleMenu = false, SofiSuppressMiddleRelease = false;
static bool SofiCommanderHovered = false;
static bool SofiCommanderOpen = false, SofiCommanderFocused = false, SofiCommanderFocusRequested = false;
static bool SofiCommanderMinimized = false, SofiCommanderApplyMinimized = false;
static bool SofiCommanderMaximized = false, SofiCommanderApplyGeometry = false;
static ImVec2 SofiCommanderRestoreSize(0.0f, 0.0f);
static ImVec2 SofiCommanderRestorePos(0.0f, 0.0f);
// Commander keeps its normal geometry separately so maximizing never overwrites it in ImGui's ini.
static std::string SofiCommanderIniPath, SofiCommanderGeometryPath;
#define SofiActiveCommanderMaximized (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.commanderMaximized : (SofiIsWin3xSkin(SofiSkinSelection) ? SofiWin3xSession.commanderMaximized : SofiCommanderMaximized))
#define SofiActiveCommanderRestoreSize (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.commanderRestoreSize : (SofiIsWin3xSkin(SofiSkinSelection) ? SofiWin3xSession.commanderRestoreSize : SofiCommanderRestoreSize))
#define SofiActiveCommanderRestorePos (SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2Session.commanderRestorePos : (SofiIsWin3xSkin(SofiSkinSelection) ? SofiWin3xSession.commanderRestorePos : SofiCommanderRestorePos))

static void SofiWin3xSaveSession();
static void SofiCommanderSetGeometryPathForSkin();
static void SofiCommanderLoadGeometry();
static void SofiCommanderSaveGeometry();

static void SofiCloseSkinWindows()
{
	if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection)) SofiWin3xSaveSession();
	SofiActiveIconsPanelOpen = false;
	SofiActiveBackgroundsPanelOpen = false;
	SofiActiveFontsPanelOpen = false;
	SofiActiveSoundSelectorOpen = false;
	// Close every skin-owned window without changing saved window geometry or emulator settings.
	SofiActiveThemePanelOpen = false;
	SofiVideoPanelOpen = false;
	SofiAudioPanelOpen = false;
	SofiOSDPanelOpen = false;
	SofiInputPanelOpen = false;
	SofiCorePanelOpen = false;
	SofiLauncherOpen = false;
	SofiLauncherPropertiesOpen = false;
	SofiLauncherCardSelected = false;
	SofiLauncherCreateProfileOpen = false;
	SofiLauncherCreateProfileRequested = false;
	SofiLauncherDeleteProfileOpen = false;
	SofiLauncherDeleteProfileId.clear();
	SofiAboutOpen = false;
	SofiConfigResetDialog = 0;

	SofiCommanderOpen = false;
	SofiCommanderFocused = false;
	SofiCommanderFocusRequested = false;
	SofiCommanderMinimized = false;
	SofiCommanderApplyMinimized = false;
	SofiCommanderApplyGeometry = false;
	SofiCommanderCaptured = false;
	SofiCommanderHovered = false;

	for (int group = 0; group < 3; ++group)
	{
		SofiWin3xGroupOpen[group] = false;
		SofiWin3xGroupMinimized[group] = false;
		SofiWin3xGroupMaximized[group] = false;
		SofiWin3xGroupApplyGeometry[group] = false;
	}
	SofiWin3xCoreMaximized = false;
	SofiWin3xCoreApplyGeometry = false;
	SofiWin3xCoreGeometryInitialized = false;
	SofiWin3xMainIconSelected = -1;
	for (int icon = 0; icon < 11; ++icon)
		SofiWin3xMainIconDragged[icon] = false;
}


static inline void DirtySettings();
static const char* SofiCurrentSkinSettingsPrefix();

static bool SofiWin3xReadBoolSetting(const std::string& key, bool fallback)
{
	ZL_String value = ZL_Application::SettingsGet(key.c_str());
	return value.c_str()[0] ? value.c_str()[0] == '1' : fallback;
}

static void SofiWin3xSaveTypographySettings()
{
	const std::string familyKey = std::string(SofiCurrentSkinSettingsPrefix()) + "font_family";
	ZL_Application::SettingsSet(familyKey.c_str(), std::to_string(SofiCurrentWin3xTypography().selectedFamily).c_str());
	for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role)
	{
		const std::string prefix = std::string(SofiCurrentSkinSettingsPrefix()) + "font_role_" + std::to_string(role) + "_";
		ZL_Application::SettingsSet((prefix + "size").c_str(), std::to_string(SofiCurrentWin3xTypography().roles[role].size).c_str());
		ZL_Application::SettingsSet((prefix + "bold").c_str(), SofiCurrentWin3xTypography().roles[role].style == SOFI_WIN3X_FONT_BOLD ? "1" : "0");
		ZL_Application::SettingsSet((prefix + "uppercase").c_str(), SofiCurrentWin3xTypography().roles[role].uppercase ? "1" : "0");
	}
}

static void SofiWin3xBeginTypographyEdit()
{
	if (SofiActiveFontsSnapshotValid) return;
	SofiActiveFontsSnapshotFamily = SofiCurrentWin3xTypography().selectedFamily;
	for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role)
		SofiActiveFontsSnapshotRoles[role] = SofiCurrentWin3xTypography().roles[role];
	SofiActiveFontsSnapshotValid = true;
}

static void SofiWin3xCancelTypographyEdit()
{
	if (!SofiActiveFontsSnapshotValid) return;
	SofiCurrentWin3xTypography().selectedFamily = SofiActiveFontsSnapshotFamily;
	for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role)
		SofiCurrentWin3xTypography().roles[role] = SofiActiveFontsSnapshotRoles[role];
	SofiActiveFontsSnapshotValid = false;
}

static void SofiWin3xCommitTypographyEdit()
{
	if (!SofiActiveFontsSnapshotValid) return;
	SofiWin3xSaveTypographySettings();
	DirtySettings();
	SofiActiveFontsSnapshotValid = false;
}


static void SofiWinOS2BeginTypographyEdit()
{
 if(SofiWinOS2Session.fontsSnapshotValid) return;
 SofiWinOS2Session.fontsSnapshotFamily=SofiWinOS2Typography.selectedFamily;
 for(int role=0;role<SOFI_WIN3X_FONT_ROLE_COUNT;++role)
  SofiWinOS2Session.fontsSnapshotRoles[role]=SofiWinOS2Typography.roles[role];
 SofiWinOS2Session.fontsSnapshotValid=true;
}
static void SofiWinOS2CancelTypographyEdit()
{
 if(!SofiWinOS2Session.fontsSnapshotValid) return;
 SofiWinOS2Typography.selectedFamily=SofiWinOS2Session.fontsSnapshotFamily;
 for(int role=0;role<SOFI_WIN3X_FONT_ROLE_COUNT;++role)
  SofiWinOS2Typography.roles[role]=SofiWinOS2Session.fontsSnapshotRoles[role];
 SofiWinOS2Session.fontsSnapshotValid=false;
}
static void SofiWinOS2SaveTypographySettings()
{
 ZL_Application::SettingsSet("winos2_font_family",std::to_string(SofiWinOS2Typography.selectedFamily).c_str());
 for(int role=0;role<SOFI_WIN3X_FONT_ROLE_COUNT;++role)
 {
  const std::string prefix="winos2_font_role_"+std::to_string(role)+"_";
  ZL_Application::SettingsSet((prefix+"size").c_str(),std::to_string(SofiWinOS2Typography.roles[role].size).c_str());
  ZL_Application::SettingsSet((prefix+"bold").c_str(),SofiWinOS2Typography.roles[role].style==SOFI_WIN3X_FONT_BOLD?"1":"0");
  ZL_Application::SettingsSet((prefix+"uppercase").c_str(),SofiWinOS2Typography.roles[role].uppercase?"1":"0");
 }
}
static void SofiWinOS2CommitTypographyEdit()
{
 if(!SofiWinOS2Session.fontsSnapshotValid) return;
 SofiWinOS2SaveTypographySettings();
 DirtySettings();
 SofiWinOS2Session.fontsSnapshotValid=false;
}

static void SofiWin3xSaveSession()
{
	if (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection)) return;

	if (SofiIsWin3xSkin(SofiSkinSelection))
	{
		ZL_Application::SettingsSet("win3x_chibi_visible", SofiWin3xChibiVisible ? "1" : "0");
		ZL_Application::SettingsSet("win3x_chibi_minimized", SofiWin3xChibiMinimized ? "1" : "0");
		ZL_Application::SettingsSet("win3x_chibi_x", std::to_string(SofiWin3xChibiPosition.x).c_str());
		ZL_Application::SettingsSet("win3x_chibi_y", std::to_string(SofiWin3xChibiPosition.y).c_str());
		ZL_Application::SettingsSet("win3x_chibi_width", std::to_string(SofiWin3xChibiSize.x).c_str());
		ZL_Application::SettingsSet("win3x_chibi_height", std::to_string(SofiWin3xChibiSize.y).c_str());
	}

	for (int group = 0; group < 3; ++group)
	{
		const std::string prefix = std::string(SofiCurrentSkinSettingsPrefix()) + "group_" + std::to_string(group) + "_";
		if (SofiWin3xGroupGeometryInitialized[group])
		{
			ZL_Application::SettingsSet((prefix + "x").c_str(), std::to_string(SofiWin3xGroupRestoredPos[group].x).c_str());
			ZL_Application::SettingsSet((prefix + "y").c_str(), std::to_string(SofiWin3xGroupRestoredPos[group].y).c_str());
			ZL_Application::SettingsSet((prefix + "width").c_str(), std::to_string(SofiWin3xGroupRestoredSize[group].x).c_str());
			ZL_Application::SettingsSet((prefix + "height").c_str(), std::to_string(SofiWin3xGroupRestoredSize[group].y).c_str());
		}
		ZL_Application::SettingsSet((prefix + "open").c_str(), SofiWin3xGroupOpen[group] ? "1" : "0");
		ZL_Application::SettingsSet((prefix + "minimized").c_str(), SofiWin3xGroupMinimized[group] ? "1" : "0");
		ZL_Application::SettingsSet((prefix + "maximized").c_str(), SofiWin3xGroupMaximized[group] ? "1" : "0");
	}

	const char* panelNames[5] = { "audio", "video", "osd", "input", "core" };
	bool* panelOpen[5] = { &SofiAudioPanelOpen, &SofiVideoPanelOpen, &SofiOSDPanelOpen, &SofiInputPanelOpen, &SofiCorePanelOpen };
	bool* panelMaximized[5] = { &SofiWin3xAudioMaximized, &SofiWin3xVideoMaximized, &SofiWin3xOSDMaximized, &SofiWin3xInputMaximized, &SofiWin3xCoreMaximized };
	ImVec2* panelPos[5] = { &SofiWin3xAudioRestorePos, &SofiWin3xVideoRestorePos, &SofiWin3xOSDRestorePos, &SofiWin3xInputRestorePos, &SofiWin3xCoreRestorePos };
	ImVec2* panelSize[5] = { &SofiWin3xAudioRestoreSize, &SofiWin3xVideoRestoreSize, &SofiWin3xOSDRestoreSize, &SofiWin3xInputRestoreSize, &SofiWin3xCoreRestoreSize };
	for (int panel = 0; panel < 5; ++panel)
	{
		const std::string prefix = std::string(SofiCurrentSkinSettingsPrefix()) + "panel_" + panelNames[panel] + "_";
		const bool panelGeometryInitialized = panel == 0 ? SofiWin3xAudioGeometryInitialized :
			(panel == 1 ? SofiWin3xVideoGeometryInitialized : (panel == 2 ? SofiWin3xOSDGeometryInitialized :
			(panel == 3 ? SofiWin3xInputGeometryInitialized : SofiWin3xCoreGeometryInitialized)));
		if (panelGeometryInitialized)
		{
			ZL_Application::SettingsSet((prefix + "x").c_str(), std::to_string(panelPos[panel]->x).c_str());
			ZL_Application::SettingsSet((prefix + "y").c_str(), std::to_string(panelPos[panel]->y).c_str());
			ZL_Application::SettingsSet((prefix + "width").c_str(), std::to_string(panelSize[panel]->x).c_str());
			ZL_Application::SettingsSet((prefix + "height").c_str(), std::to_string(panelSize[panel]->y).c_str());
		}
		ZL_Application::SettingsSet((prefix + "open").c_str(), *panelOpen[panel] ? "1" : "0");
		ZL_Application::SettingsSet((prefix + "maximized").c_str(), *panelMaximized[panel] ? "1" : "0");
	}

	ZL_Application::SettingsSet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_minimized" : "win3x_pm_minimized", SofiCurrentWin3xSession().pmMinimized ? "1" : "0");
	ZL_Application::SettingsSet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_maximized" : "win3x_pm_maximized", SofiCurrentWin3xSession().pmMaximized ? "1" : "0");
	if (SofiIsOS2Skin(SofiSkinSelection))
	{
		if (!SofiWinOS2Session.fontsSnapshotValid) SofiWinOS2SaveTypographySettings();
	}
	else if (!SofiActiveFontsSnapshotValid) SofiWin3xSaveTypographySettings();
	DirtySettings();
}

static void SofiWin3xLoadSession()
{
	const std::string fontFamilyKey = std::string(SofiCurrentSkinSettingsPrefix()) + "font_family";
	const std::string savedFontFamily = ZL_Application::SettingsGet(fontFamilyKey.c_str()).c_str();
	const int savedFamily = savedFontFamily.empty() ? SOFI_WIN3X_FONT_IBM_PLEX : atoi(savedFontFamily.c_str());
	const bool validSavedFamily = SofiIsOS2Skin(SofiSkinSelection)
		? ((savedFamily >= SOFI_WINOS2_FONT_WORKPLACE_GOTHIC && savedFamily < SOFI_WINOS2_FONT_FAMILY_COUNT) ||
		   savedFamily == SOFI_WIN3X_FONT_CUSTOM)
		: (savedFamily >= 0 && savedFamily < SOFI_WIN3X_FONT_FAMILY_COUNT);
	SofiCurrentWin3xTypography().selectedFamily = validSavedFamily ? savedFamily :
		(SofiIsOS2Skin(SofiSkinSelection) ? SOFI_WINOS2_FONT_WORKPLACE_GOTHIC : SOFI_WIN3X_FONT_IBM_PLEX);
	for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role)
	{
		const std::string prefix = std::string(SofiCurrentSkinSettingsPrefix()) + "font_role_" + std::to_string(role) + "_";
		const std::string savedSize = ZL_Application::SettingsGet((prefix + "size").c_str()).c_str();
		if (!savedSize.empty())
		{
			const float size=(float)atof(savedSize.c_str());
			const float minSize=SofiIsOS2Skin(SofiSkinSelection)?8.0f:10.0f;
			const float maxSize=SofiIsOS2Skin(SofiSkinSelection)?72.0f:36.0f;
			if(size>=minSize && size<=maxSize) SofiCurrentWin3xTypography().roles[role].size=size;
		}
		SofiCurrentWin3xTypography().roles[role].family = SofiCurrentWin3xTypography().selectedFamily;
		SofiCurrentWin3xTypography().roles[role].style = SofiWin3xReadBoolSetting(prefix + "bold", false) ? SOFI_WIN3X_FONT_BOLD : SOFI_WIN3X_FONT_REGULAR;
		SofiCurrentWin3xTypography().roles[role].uppercase = SofiWin3xReadBoolSetting(prefix + "uppercase", false);
	}
	for (int group = 0; group < 3; ++group)
	{
		const std::string prefix = std::string(SofiCurrentSkinSettingsPrefix()) + "group_" + std::to_string(group) + "_";
		const std::string keyX = prefix + "x", keyY = prefix + "y";
		const std::string keyW = prefix + "width", keyH = prefix + "height";
		ZL_String savedX = ZL_Application::SettingsGet(keyX.c_str());
		ZL_String savedY = ZL_Application::SettingsGet(keyY.c_str());
		ZL_String savedW = ZL_Application::SettingsGet(keyW.c_str());
		ZL_String savedH = ZL_Application::SettingsGet(keyH.c_str());
		if (savedX.c_str()[0] && savedY.c_str()[0] && savedW.c_str()[0] && savedH.c_str()[0])
		{
			SofiWin3xGroupRestoredPos[group] = ImVec2((float)atof(savedX.c_str()), (float)atof(savedY.c_str()));
			SofiWin3xGroupRestoredSize[group] = ImVec2((float)atof(savedW.c_str()), (float)atof(savedH.c_str()));
			SofiWin3xGroupGeometryInitialized[group] = true;
			SofiWin3xGroupApplyGeometry[group] = true;
		}
		SofiWin3xGroupOpen[group] = SofiWin3xReadBoolSetting(prefix + "open", false);
		SofiWin3xGroupMinimized[group] = SofiWin3xReadBoolSetting(prefix + "minimized", false);
		SofiWin3xGroupMaximized[group] = SofiWin3xReadBoolSetting(prefix + "maximized", false);
	}

	const char* panelNames[5] = { "audio", "video", "osd", "input", "core" };
	bool* panelOpen[5] = { &SofiAudioPanelOpen, &SofiVideoPanelOpen, &SofiOSDPanelOpen, &SofiInputPanelOpen, &SofiCorePanelOpen };
	bool* panelMaximized[5] = { &SofiWin3xAudioMaximized, &SofiWin3xVideoMaximized, &SofiWin3xOSDMaximized, &SofiWin3xInputMaximized, &SofiWin3xCoreMaximized };
	bool* panelInitialized[5] = { &SofiWin3xAudioGeometryInitialized, &SofiWin3xVideoGeometryInitialized, &SofiWin3xOSDGeometryInitialized, &SofiWin3xInputGeometryInitialized, &SofiWin3xCoreGeometryInitialized };
	bool* panelApply[5] = { &SofiWin3xAudioApplyGeometry, &SofiWin3xVideoApplyGeometry, &SofiWin3xOSDApplyGeometry, &SofiWin3xInputApplyGeometry, &SofiWin3xCoreApplyGeometry };
	ImVec2* panelPos[5] = { &SofiWin3xAudioRestorePos, &SofiWin3xVideoRestorePos, &SofiWin3xOSDRestorePos, &SofiWin3xInputRestorePos, &SofiWin3xCoreRestorePos };
	ImVec2* panelSize[5] = { &SofiWin3xAudioRestoreSize, &SofiWin3xVideoRestoreSize, &SofiWin3xOSDRestoreSize, &SofiWin3xInputRestoreSize, &SofiWin3xCoreRestoreSize };
	for (int panel = 0; panel < 5; ++panel)
	{
		const std::string prefix = std::string(SofiCurrentSkinSettingsPrefix()) + "panel_" + panelNames[panel] + "_";
		ZL_String savedX = ZL_Application::SettingsGet((prefix + "x").c_str());
		ZL_String savedY = ZL_Application::SettingsGet((prefix + "y").c_str());
		ZL_String savedW = ZL_Application::SettingsGet((prefix + "width").c_str());
		ZL_String savedH = ZL_Application::SettingsGet((prefix + "height").c_str());
		if (savedX.c_str()[0] && savedY.c_str()[0] && savedW.c_str()[0] && savedH.c_str()[0])
		{
			*panelPos[panel] = ImVec2((float)atof(savedX.c_str()), (float)atof(savedY.c_str()));
			*panelSize[panel] = ImVec2((float)atof(savedW.c_str()), (float)atof(savedH.c_str()));
			*panelInitialized[panel] = true;
			*panelApply[panel] = true;
		}
		*panelOpen[panel] = SofiWin3xReadBoolSetting(prefix + "open", false);
		*panelMaximized[panel] = SofiWin3xReadBoolSetting(prefix + "maximized", false);
	}

	SofiCurrentWin3xSession().pmMinimized = SofiWin3xReadBoolSetting(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_minimized" : "win3x_pm_minimized", false);
	SofiCurrentWin3xSession().pmMaximized = SofiWin3xReadBoolSetting(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_maximized" : "win3x_pm_maximized", SofiCurrentWin3xSession().pmMaximized);
	SofiCurrentWin3xSession().pmGeometryLoaded = false;
}

static void SofiSystemSoundLog(const std::string& message)
{
#if defined(_WIN32)
	char executablePath[MAX_PATH] = { 0 };
	const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
	if (!pathLength || pathLength >= MAX_PATH) return;
	char* lastSeparator = strrchr(executablePath, '\\\\');
	if (!lastSeparator) lastSeparator = strrchr(executablePath, '/');
	if (!lastSeparator) return;
	*(lastSeparator + 1) = '\\0';
	std::ofstream log((std::string(executablePath) + "sofi_system_sounds.log").c_str(), std::ios::out | std::ios::app);
	if (log) log << message << std::endl;
#else
	(void)message;
#endif
}

static bool SofiLoadSystemSound(SofiSoundManager& sounds, const char* id, const std::string& path)
{
#if defined(_WIN32)
	const DWORD attributes = GetFileAttributesA(path.c_str());
	const bool exists = attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
	const bool loaded = sounds.LoadWav(id, path);
	SofiSystemSoundLog(std::string("LOAD id=") + id + " exists=" + (exists ? "1" : "0") +
		" result=" + (loaded ? "1" : "0") + " path=" + path);
	return loaded;
#else
	(void)sounds; (void)id; (void)path;
	return false;
#endif
}

static bool SofiPlaySystemSound(const char* id)
{
#if defined(_WIN32)
	std::string normalizedId = id ? id : "";
	for (char& ch : normalizedId)
		if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
	bool played = SofiSystemSounds().Play(normalizedId.c_str());
	if (!played && normalizedId.compare(0, 10, "solitaire_") == 0 && SofiSystemSounds().IsInitialized())
	{
		char executablePath[MAX_PATH] = {};
		const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
		if (pathLength > 0 && pathLength < MAX_PATH)
		{
			char* lastSeparator = strrchr(executablePath, '\\');
			if (!lastSeparator) lastSeparator = strrchr(executablePath, '/');
			if (lastSeparator)
			{
				*(lastSeparator + 1) = '\0';
				const std::string wavPath = std::string(executablePath) + "audio\\solitaire\\" + normalizedId.substr(10) + ".wav";
				if (SofiSystemSounds().LoadWav(normalizedId, wavPath))
					played = SofiSystemSounds().Play(normalizedId.c_str());
			}
		}
	}
	SofiSystemSoundLog(std::string("PLAY id=") + normalizedId + " result=" + (played ? "1" : "0"));
	return played;
#else
	(void)id;
	return false;
#endif
}

#if defined(_WIN32)
static bool SofiBrowseWin3xSoundFile(std::string& selectedPath, bool& cancelled)
{
	cancelled = false;
	wchar_t selected[32768] = {};
	static const wchar_t* filter = (SofiSkinSelection == 4 ? L"WAV files (*.wav)\0*.wav\0All files (*.*)\0*.*\0\0" : L"Archivos WAV (*.wav)\0*.wav\0Todos los archivos (*.*)\0*.*\0\0");
	HWND owner = GetActiveWindow();
	if (!owner) owner = GetForegroundWindow();
	OPENFILENAMEW dialog = {};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = owner;
	dialog.lpstrFilter = filter;
	dialog.lpstrFile = selected;
	dialog.nMaxFile = (DWORD)(sizeof(selected) / sizeof(selected[0]));
	dialog.lpstrTitle = SofiSkinSelection == 4 ? L"Select system sound" : L"Seleccionar sonido del sistema";
	dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	HMODULE commonDialogs = LoadLibraryW(L"comdlg32.dll");
	if (!commonDialogs) return false;
	typedef BOOL (WINAPI *SofiGetOpenFileNameW)(LPOPENFILENAMEW);
	SofiGetOpenFileNameW showOpenDialog = (SofiGetOpenFileNameW)GetProcAddress(commonDialogs, "GetOpenFileNameW");
	const bool accepted = showOpenDialog && showOpenDialog(&dialog);
	const DWORD dialogError = accepted ? 0 : CommDlgExtendedError();
	FreeLibrary(commonDialogs);

	// The native picker can leave SOFIA Station minimized or behind other windows.
	// Restore the original owner on both accept and cancel before returning to the UI.
	if (owner)
	{
		ShowWindow(owner, SW_RESTORE);
		BringWindowToTop(owner);
		SetForegroundWindow(owner);
		SetActiveWindow(owner);
		SetFocus(owner);
	}

	if (!accepted)
	{
		cancelled = (dialogError == 0);
		return false;
	}
	const int length = WideCharToMultiByte(CP_UTF8, 0, selected, -1, NULL, 0, NULL, NULL);
	if (length <= 1) return false;
	std::vector<char> utf8((size_t)length);
	if (!WideCharToMultiByte(CP_UTF8, 0, selected, -1, utf8.data(), length, NULL, NULL)) return false;
	selectedPath.assign(utf8.data());
	return true;
}

static bool SofiAssignWin3xSound(int index, bool& cancelled)
{
	cancelled = false;
	if (index < 0 || index >= 5) return false;
	std::string selectedPath;
	if (!SofiBrowseWin3xSoundFile(selectedPath, cancelled)) return false;
	const char* id = SofiWin3xSoundIds[index];
	const size_t slash = selectedPath.find_last_of("\\/");
	const std::string fileName = slash == std::string::npos ? selectedPath : selectedPath.substr(slash + 1);
	const std::string destination = SofiWin3xSoundDirectory + fileName;
	if (_stricmp(selectedPath.c_str(), destination.c_str()) != 0 &&
		!CopyFileA(selectedPath.c_str(), destination.c_str(), TRUE))
	{
		// Never replace a user-owned WAV already present in the library.
		SofiSystemSoundLog(std::string("SELECT FILE copy refused or failed id=") + id + " source=" + selectedPath + " destination=" + destination);
		return false;
	}
	if (!SofiSystemSounds().LoadWav(id, destination))
	{
		SofiSystemSoundLog(std::string("SELECT FILE rejected id=") + id + " path=" + destination);
		return false;
	}
	SofiWin3xSoundPaths[index] = destination;
	const std::string settingKey = std::string(SofiCurrentSkinSettingsPrefix()) + "system_sound_" + id;
	ZL_Application::SettingsSet(settingKey.c_str(), fileName.c_str());
	DirtySettings();
	SofiSystemSoundLog(std::string("SELECT FILE loaded id=") + id + " path=" + destination);
	SofiPlaySystemSound(id);
	return true;
}
#endif


static void SofiWinOS2ComboOpened()
{
 SofiPlaySystemSound("SELECT");
}

static bool SofiWinOS2SoundSelectable(const char* label,bool selected)
{
 const bool activated=ImGui::Selectable(label,selected);
 if(activated) SofiPlaySystemSound("ENTER");
 return activated;
}

static void SofiWin3xComboOpened()
{
	if (SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("SELECT");
}

static void SofiWin3xSoundItemFeedback(bool activated)
{
	if (!SofiIsWin3xSkin(SofiSkinSelection) || !activated) return;
	SofiPlaySystemSound("ENTER");
}

static bool SofiWin3xSoundSelectable(const char* label, bool selected)
{
	const bool activated = ImGui::Selectable(label, selected);
	if ((SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection)) && activated)
		SofiPlaySystemSound("ENTER");
	return activated;
}

static void SofiConfigureSystemSoundsForSkin(int skin)
{
#if defined(_WIN32)
	SofiSoundManager& sounds = SofiSystemSounds();
	SofiSystemSoundLog(std::string("CONFIG skin=") + std::to_string(skin));
	if (!SofiIsWin3xSkin(skin) && !SofiIsOS2Skin(skin))
	{
		sounds.SetEnabled(false);
		sounds.Shutdown();
		SofiSystemSoundLog("SOUND_ENGINE disabled for skin without system-sound support");
		return;
	}

	const bool initialized = sounds.Initialize();
	SofiSystemSoundLog(std::string("ENGINE initialize=") + (initialized ? "1" : "0"));
	if (!initialized) return;
	sounds.SetEnabled(true);
	const std::string volumeKey = std::string(skin == 5 ? "winos2_" : "win3x_") + "system_sound_volume";
	ZL_String savedSystemSoundVolume = ZL_Application::SettingsGet(volumeKey.c_str());
	if (savedSystemSoundVolume.c_str()[0])
		SofiWin3xSystemSoundVolume = (float)atof(savedSystemSoundVolume.c_str());
	SofiWin3xSystemSoundVolume = (std::max)(0.0f, (std::min)(1.0f, SofiWin3xSystemSoundVolume));
	sounds.SetVolume(SofiWin3xSystemSoundVolume);

	char executablePath[MAX_PATH] = { 0 };
	const DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
	if (!pathLength || pathLength >= MAX_PATH) return;
	char* lastSeparator = strrchr(executablePath, '\\');
	if (!lastSeparator) lastSeparator = strrchr(executablePath, '/');
	if (!lastSeparator) return;
	*(lastSeparator + 1) = '\0';

	// Each classic skin owns a separate WAV library and assignment namespace.
	const std::string soundSubdirectory = skin == 5 ? "winos2" : "win3x";
	SofiWin3xSoundDirectory = std::string(executablePath) + "audio\\" + soundSubdirectory + "\\";
	CreateDirectoryA((std::string(executablePath) + "audio").c_str(), NULL);
	CreateDirectoryA(SofiWin3xSoundDirectory.c_str(), NULL);
	sounds.UnloadAll();
	SofiWin3xAvailableSounds.clear();
	WIN32_FIND_DATAA findData = {};
	HANDLE search = FindFirstFileA((SofiWin3xSoundDirectory + "*.wav").c_str(), &findData);
	if (search != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				SofiWin3xAvailableSounds.push_back(findData.cFileName);
		} while (FindNextFileA(search, &findData));
		FindClose(search);
	}
	for (int i = 0; i < 5; ++i)
	{
		const char* id = SofiWin3xSoundIds[i];
		const std::string settingKey = std::string(SofiCurrentSkinSettingsPrefix()) + "system_sound_" + id;
		ZL_String savedPath = ZL_Application::SettingsGet(settingKey.c_str());
		std::string savedValue = savedPath.c_str()[0] ? savedPath.c_str() : "";
		// First-run defaults: use the WAV files shipped with the Win3x package.
		// Existing user assignments always take precedence.
		if (savedValue.empty() && (i == 0 || i == 1))
		{
			const char* defaultFile = (i == 0) ? "SELECT.WAV" : "ENTER.WAV";
			const std::string defaultCandidate = SofiWin3xSoundDirectory + defaultFile;
			if (GetFileAttributesA(defaultCandidate.c_str()) != INVALID_FILE_ATTRIBUTES)
			{
				savedValue = defaultFile;
				ZL_Application::SettingsSet(settingKey.c_str(), savedValue.c_str());
				DirtySettings();
			}
		}
		std::string soundPath;
		if (!savedValue.empty())
		{
			// Migrate older absolute-path preferences into the active skin's WAV library,
			// without replacing an existing user file.
			const size_t oldSlash = savedValue.find_last_of("\\/");
			const bool wasAbsolute = oldSlash != std::string::npos;
			const std::string fileName = wasAbsolute ? savedValue.substr(oldSlash + 1) : savedValue;
			const std::string libraryPath = SofiWin3xSoundDirectory + fileName;
			if (wasAbsolute && _stricmp(savedValue.c_str(), libraryPath.c_str()) != 0)
			{
				const DWORD oldAttributes = GetFileAttributesA(savedValue.c_str());
				const DWORD newAttributes = GetFileAttributesA(libraryPath.c_str());
				if (oldAttributes != INVALID_FILE_ATTRIBUTES && newAttributes == INVALID_FILE_ATTRIBUTES)
					CopyFileA(savedValue.c_str(), libraryPath.c_str(), TRUE);
				ZL_Application::SettingsSet(settingKey.c_str(), fileName.c_str());
				DirtySettings();
			}
			soundPath = libraryPath;
		}
		SofiWin3xSoundPaths[i] = soundPath;
		if (!soundPath.empty()) SofiLoadSystemSound(sounds, id, soundPath);
	}
	SofiSystemSoundLog("CONFIG complete");
	SofiWin3xExitSoundPlayed = false;
#else
	(void)skin;
#endif
}

static const char* SofiText(const char* spanish, const char* english);

static void SofiDrawWin3xSystemVolumeControl()
{
#if defined(_WIN32)
	if (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection)) return;

	if (SofiSystemSounds().IsInitialized())
	{
	const float scale = SofiUIScale > 0.0f ? SofiUIScale : 1.0f;
	const float anchorX = ((float)ZLWIDTH - 16.0f - (float)SofiUIOffsetX) / scale;
	const float anchorY = ((float)ZLHEIGHT - 14.0f - (float)SofiUIOffsetY) / scale;
	ImGui::SetNextWindowPos(ImVec2(anchorX, anchorY), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
	ImGui::SetNextWindowSize(ImVec2(46.0f, 36.0f), ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(1.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(5.0f, 4.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(192, 192, 192, 255));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64, 64, 64, 255));
	const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNavFocus;
	if (ImGui::Begin("##Win3xSystemVolumeDock", NULL, flags))
	{
		const ImVec2 buttonPos = ImGui::GetCursorScreenPos();
		ImGui::InvisibleButton("##Win3xSystemVolumeButton", ImVec2(34.0f, 27.0f));
		const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
		ImDrawList* draw = ImGui::GetWindowDrawList();
		const ImVec2 c(buttonPos.x + 16.0f, buttonPos.y + 13.5f);
		const ImU32 ink = IM_COL32(0, 0, 0, 255);
		draw->AddRectFilled(ImVec2(c.x - 10.0f, c.y - 4.0f), ImVec2(c.x - 5.0f, c.y + 4.0f), ink);
		draw->AddLine(ImVec2(c.x - 5.0f, c.y - 4.0f), ImVec2(c.x + 1.0f, c.y - 9.0f), ink, 2.0f);
		draw->AddLine(ImVec2(c.x + 1.0f, c.y - 9.0f), ImVec2(c.x + 1.0f, c.y + 9.0f), ink, 2.0f);
		draw->AddLine(ImVec2(c.x + 1.0f, c.y + 9.0f), ImVec2(c.x - 5.0f, c.y + 4.0f), ink, 2.0f);
		if (SofiWin3xSystemSoundVolume > 0.001f)
		{
			draw->AddLine(ImVec2(c.x + 5.0f, c.y - 5.0f), ImVec2(c.x + 8.0f, c.y - 2.0f), ink, 1.5f);
			draw->AddLine(ImVec2(c.x + 8.0f, c.y - 2.0f), ImVec2(c.x + 8.0f, c.y + 2.0f), ink, 1.5f);
			draw->AddLine(ImVec2(c.x + 8.0f, c.y + 2.0f), ImVec2(c.x + 5.0f, c.y + 5.0f), ink, 1.5f);
		}
		else
		{
			draw->AddLine(ImVec2(c.x + 5.0f, c.y - 4.0f), ImVec2(c.x + 10.0f, c.y + 4.0f), IM_COL32(128, 0, 0, 255), 2.0f);
			draw->AddLine(ImVec2(c.x + 10.0f, c.y - 4.0f), ImVec2(c.x + 5.0f, c.y + 4.0f), IM_COL32(128, 0, 0, 255), 2.0f);
		}
		if (clicked)
		{
			SofiPlaySystemSound("SELECT");
			ImGui::OpenPopup("##Win3xSystemVolumePopup");
		}
		if (ImGui::BeginPopup("##Win3xSystemVolumePopup"))
		{
			ImGui::TextUnformatted(SofiText("VOLUMEN DE SONIDOS DEL SISTEMA", "SYSTEM SOUND VOLUME"));
			ImGui::SetNextItemWidth(190.0f);
			int systemSoundVolumePercent = (int)(SofiWin3xSystemSoundVolume * 100.0f + 0.5f);
			if (ImGui::SliderInt("##Win3xSystemSoundVolume", &systemSoundVolumePercent, 0, 100, "%d%%"))
			{
				SofiWin3xSystemSoundVolume = (float)systemSoundVolumePercent / 100.0f;
				SofiSystemSounds().SetVolume(SofiWin3xSystemSoundVolume);
				char volumeValue[16];
				snprintf(volumeValue, sizeof(volumeValue), "%.3f", (double)SofiWin3xSystemSoundVolume);
				ZL_Application::SettingsSet((std::string(SofiCurrentSkinSettingsPrefix()) + "system_sound_volume").c_str(), volumeValue);
				DirtySettings();
			}
			ImGui::Separator();
			if (ImGui::MenuItem(SofiText("Configurar sonidos...", "Configure sounds...")))
				SofiWin3xSoundSelectorRequested = true;
			ImGui::EndPopup();
		}
		if (SofiWin3xSoundSelectorRequested)
		{
			SofiWin3xSoundSelectorRequested = false;
			SofiActiveSoundSelectorOpen = true;
		}
	}
	ImGui::End();
	ImGui::PopStyleColor(2);
	ImGui::PopStyleVar(3);
	}

	// Keep the configuration window independent from the tiny volume dock and its popup stack.
	if (SofiActiveSoundSelectorOpen)
	{
		// The custom Win3x chrome places invisible title-bar hit targets. Keep this
		// window at a fixed initial size so ImGui cannot include those targets in
		// an AlwaysAutoResize calculation and stretch the right edge indefinitely.
		ImGui::SetNextWindowSize(ImVec2(646.0f, 390.0f), ImGuiCond_Always);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 4.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 8.0f));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
		ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(128,128,128,255));
		ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(0,0,128,255));
		ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, IM_COL32(128,128,128,255));
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
		ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(240,240,240,255));
		ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(224,224,224,255));
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(208,208,208,255));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
		ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
		ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224,224,224,255));
		ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192,192,192,255));
		ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224,224,224,255));
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192,192,192,255));
		ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,128,255));
		ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,128,255));
		ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(192,192,192,255));
		ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(128,128,128,255));
		ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(160,160,160,255));
		ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, IM_COL32(96,96,96,255));
		if (ImGui::Begin("##Win3xSoundSelector", &SofiActiveSoundSelectorOpen, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize))
		{
			const ImVec2 soundWindowPos = ImGui::GetWindowPos();
			bool soundMinimizeRequested = false, soundMaximizeRequested = false, soundCloseRequested = false;
			SofiWin3xDrawWindowChrome(SofiText("SONIDOS DEL SISTEMA", "SYSTEM SOUNDS"), "SYSTEM SOUNDS", false, soundMinimizeRequested, soundMaximizeRequested, soundCloseRequested, true, false);
			if (soundMinimizeRequested || soundCloseRequested) SofiActiveSoundSelectorOpen = false;
			ImGui::SetCursorScreenPos(ImVec2(soundWindowPos.x + 24.0f, soundWindowPos.y + 39.0f));
			ImGui::TextWrapped(SofiIsOS2Skin(SofiSkinSelection)
				? SofiText("La biblioteca está en audio/winos2. Agregá tus WAV allí;\nlas asignaciones son independientes de Win3x.", "The library is in audio/winos2. Add your WAV files there;\nassignments are independent from Win3x.")
				: SofiText("La biblioteca está en audio/win3x. Agregá tus WAV allí;\nlas asignaciones se conservan al actualizar SOFIA Space.", "The library is in audio/win3x. Add your WAV files there;\nassignments are preserved when SOFIA Space is updated."));
			ImDrawList* soundDraw = ImGui::GetWindowDrawList();
			const ImU32 soundGroupBorder = IM_COL32(96,96,96,255);
			const ImU32 soundGroupText = IM_COL32(0,0,0,255);
			const char* soundGroupTitle = SofiText("Sonidos", "Sounds");
			const ImVec2 soundGroupMin(soundWindowPos.x + 24.0f, soundWindowPos.y + 96.0f);
			const ImVec2 soundGroupMax(soundWindowPos.x + 622.0f, soundWindowPos.y + 310.0f);
			soundDraw->AddRect(soundGroupMin, soundGroupMax, soundGroupBorder, 0.0f, 0, 1.0f);
			soundDraw->AddRectFilled(ImVec2(soundGroupMin.x + 8.0f, soundGroupMin.y - 7.0f),
				ImVec2(soundGroupMin.x + ImGui::CalcTextSize(soundGroupTitle).x + 16.0f, soundGroupMin.y + 7.0f), IM_COL32(255,255,255,255));
			soundDraw->AddText(ImVec2(soundGroupMin.x + 11.0f, soundGroupMin.y - 7.0f), soundGroupText, soundGroupTitle);
			for (int i = 0; i < 5; ++i)
			{
				ImGui::PushID(i);
				const float soundRowY = soundWindowPos.y + 122.0f + (float)i * 36.0f;
				ImGui::SetCursorScreenPos(ImVec2(soundWindowPos.x + 42.0f, soundRowY + 4.0f));
				ImGui::TextUnformatted(SofiWin3xSoundLabels[i][SofiSkinSelection == 4 ? 1 : 0]);
				ImGui::SetCursorScreenPos(ImVec2(soundWindowPos.x + 174.0f, soundRowY));
				const size_t currentSlash = SofiWin3xSoundPaths[i].find_last_of("\\/");
				const std::string currentName = SofiWin3xSoundPaths[i].empty() ? "" : SofiWin3xSoundPaths[i].substr(currentSlash == std::string::npos ? 0 : currentSlash + 1);
				ImGui::SetNextItemWidth(220.0f);
				std::vector<const char*> soundOptions;
				soundOptions.push_back(SofiText("(Sin asignar)", "(Unassigned)"));
				int selectedSound = 0;
				for (size_t sound = 0; sound < SofiWin3xAvailableSounds.size(); ++sound)
				{
					soundOptions.push_back(SofiWin3xAvailableSounds[sound].c_str());
					if (!currentName.empty() && _stricmp(currentName.c_str(), SofiWin3xAvailableSounds[sound].c_str()) == 0)
						selectedSound = (int)sound + 1;
				}
				if (ImGui::Combo("##AssignedSound", &selectedSound, soundOptions.data(), (int)soundOptions.size()))
				{
					const char* id = SofiWin3xSoundIds[i];
					const std::string settingKey = std::string(SofiCurrentSkinSettingsPrefix()) + "system_sound_" + id;
					SofiSystemSounds().Stop(id);
					if (selectedSound == 0)
					{
						SofiWin3xSoundPaths[i].clear();
						ZL_Application::SettingsSet(settingKey.c_str(), "");
						SofiSystemSounds().UnloadAll();
						for (int reload = 0; reload < 5; ++reload)
							if (!SofiWin3xSoundPaths[reload].empty()) SofiSystemSounds().LoadWav(SofiWin3xSoundIds[reload], SofiWin3xSoundPaths[reload]);
					}
					else
					{
						const std::string chosen = SofiWin3xAvailableSounds[selectedSound - 1];
						const std::string chosenPath = SofiWin3xSoundDirectory + chosen;
						if (SofiSystemSounds().LoadWav(id, chosenPath))
						{
							SofiWin3xSoundPaths[i] = chosenPath;
							ZL_Application::SettingsSet(settingKey.c_str(), chosen.c_str());
						}
					}
					DirtySettings();
				}
				ImGui::SetCursorScreenPos(ImVec2(soundWindowPos.x + 404.0f, soundRowY));
				if (ImGui::Button(SofiText("Agregar WAV...", "Add WAV..."), ImVec2(112.0f, 0.0f)))
				{
					bool fileDialogCancelled = false;
					const bool assigned = SofiAssignWin3xSound(i, fileDialogCancelled);
					if (assigned)
					{
						SofiWin3xAvailableSounds.clear();
						WIN32_FIND_DATAA findData = {};
						HANDLE search = FindFirstFileA((SofiWin3xSoundDirectory + "*.wav").c_str(), &findData);
						if (search != INVALID_HANDLE_VALUE)
						{
							do { if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) SofiWin3xAvailableSounds.push_back(findData.cFileName); } while (FindNextFileA(search, &findData));
							FindClose(search);
						}
						SofiActiveSoundSelectorOpen = false;
					}
					else if (fileDialogCancelled)
						SofiActiveSoundSelectorOpen = false;
					else
					{
						// Keep the selector available after a real loading/copy error,
						// but restore Sofi Station after the native picker relinquishes focus.
						if (SofiIsWin3xSkin(SofiSkinSelection)) SofiWin3xChibiVideo.ReturnToRest();
						SofiSystemSoundLog(std::string("SELECT FILE failed id=") + SofiWin3xSoundIds[i]);
					}
				}
				ImGui::SetCursorScreenPos(ImVec2(soundWindowPos.x + 526.0f, soundRowY));
				if (ImGui::Button(SofiText("Probar", "Test"), ImVec2(78.0f, 0.0f)))
					SofiPlaySystemSound(SofiWin3xSoundIds[i]);
				ImGui::PopID();
			}
			const ImVec2 soundWindowSize = ImGui::GetWindowSize();
			ImGui::SetCursorPos(ImVec2(soundWindowSize.x - 128.0f, soundWindowSize.y - 42.0f));
			if (SofiWin3xDrawBeveledButton("##Win3xSoundSelectorClose",
				SofiText("CERRAR", "CLOSE"), ImVec2(110.0f, 26.0f)))
				SofiActiveSoundSelectorOpen = false;
		}
		ImGui::End();
		if (!SofiActiveSoundSelectorOpen && SofiIsWin3xSkin(SofiSkinSelection))
			SofiWin3xChibiVideo.ReturnToRest();
		ImGui::PopStyleColor(23);
		ImGui::PopStyleVar(7);
	}
#endif
}

static void SofiCommanderSetGeometryPathForSkin();
static void SofiCommanderLoadGeometry();
static void SofiCommanderSaveGeometry();

static void SofiRequestSkinSelection(int skin)
{
	SofiPendingSkinSelection = skin;
}

static void SofiApplyPendingSkinSelection()
{
	if (SofiPendingSkinSelection < 0) return;
	const int nextSkin = SofiPendingSkinSelection;
	SofiPendingSkinSelection = -1;
	if (nextSkin == SofiSkinSelection) return;

	if (SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsWin3xSkin(nextSkin))
		SofiPlayWin3xExitSound();
	SofiCommanderSaveGeometry();
	SofiCloseSkinWindows();
	SofiSaveBackgroundForSkin(SofiSkinSelection);
	SofiSkinSelection = nextSkin;
	SofiCommanderSetGeometryPathForSkin();
	SofiCommanderLoadGeometry();
	SofiConfigureSystemSoundsForSkin(SofiSkinSelection);
	if (SofiIsWin3xSkin(SofiSkinSelection))
	{
		SofiWin3xLoadSession();
		SofiBeginWin3xSplash();
	}
	else if (SofiIsOS2Skin(SofiSkinSelection))
	{
		SofiWin3xLoadSession();
	}
	SofiLoadBackgroundForSkin(SofiSkinSelection);

	const char* skinSetting = (SofiSkinSelection == 0) ? "neon_blue" :
		((SofiSkinSelection == 2) ? "neon_blue_eng" :
		((SofiSkinSelection == 4) ? "sofi_win3x_eng" : ((SofiSkinSelection == 3) ? "sofi_win3x" : ((SofiSkinSelection == 5) ? "os2_warp4" : "none"))));
	ZL_Application::SettingsSet("interface_skin", skinSetting);
	DirtySettings();
}

static void SofiCommanderSetGeometryPathForSkin()
{
	const std::string* iniPath = &SofiCommanderIniPath;
	if (SofiIsOS2Skin(SofiSkinSelection)) iniPath = &SofiOS2IniPath;
	else if (SofiIsWin3xSkin(SofiSkinSelection)) iniPath = &SofiWin3xIniPath;
	SofiCommanderGeometryPath.assign(*iniPath).append(".commander.geometry");
}

static void SofiCommanderLoadGeometry()
{
	if (SofiCommanderGeometryPath.empty()) return;
	FILE* f = fopen_wrap(SofiCommanderGeometryPath.c_str(), "rb");
	if (!f) return;
	int maximized = 0;
	float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
	if (fscanf(f, "%d %f %f %f %f", &maximized, &x, &y, &w, &h) == 5)
	{
		SofiActiveCommanderMaximized = (maximized != 0);
		SofiActiveCommanderRestorePos = ImVec2(x, y);
		SofiActiveCommanderRestoreSize = ImVec2(w, h);
	}
	fclose(f);
}

static void SofiCommanderSaveGeometry()
{
	if (SofiCommanderGeometryPath.empty() ||
		SofiActiveCommanderRestoreSize.x <= 0.0f || SofiActiveCommanderRestoreSize.y <= 0.0f) return;
	FILE* f = fopen_wrap(SofiCommanderGeometryPath.c_str(), "wb");
	if (!f) return;
	fprintf(f, "%d %.3f %.3f %.3f %.3f\n", SofiActiveCommanderMaximized ? 1 : 0,
		SofiActiveCommanderRestorePos.x, SofiActiveCommanderRestorePos.y,
		SofiActiveCommanderRestoreSize.x, SofiActiveCommanderRestoreSize.y);
	fclose(f);
}

static const retro_key ZLKtoRETROKEY[] =
{
	RETROK_UNKNOWN, //ZLK_UNKNOWN = 0,
	RETROK_UNKNOWN, //1
	RETROK_UNKNOWN, //2
	RETROK_UNKNOWN, //3
	RETROK_a, //ZLK_A = 4,
	RETROK_b, //ZLK_B = 5,
	RETROK_c, //ZLK_C = 6,
	RETROK_d, //ZLK_D = 7,
	RETROK_e, //ZLK_E = 8,
	RETROK_f, //ZLK_F = 9,
	RETROK_g, //ZLK_G = 10,
	RETROK_h, //ZLK_H = 11,
	RETROK_i, //ZLK_I = 12,
	RETROK_j, //ZLK_J = 13,
	RETROK_k, //ZLK_K = 14,
	RETROK_l, //ZLK_L = 15,
	RETROK_m, //ZLK_M = 16,
	RETROK_n, //ZLK_N = 17,
	RETROK_o, //ZLK_O = 18,
	RETROK_p, //ZLK_P = 19,
	RETROK_q, //ZLK_Q = 20,
	RETROK_r, //ZLK_R = 21,
	RETROK_s, //ZLK_S = 22,
	RETROK_t, //ZLK_T = 23,
	RETROK_u, //ZLK_U = 24,
	RETROK_v, //ZLK_V = 25,
	RETROK_w, //ZLK_W = 26,
	RETROK_x, //ZLK_X = 27,
	RETROK_y, //ZLK_Y = 28,
	RETROK_z, //ZLK_Z = 29,
	RETROK_1, //ZLK_1 = 30,
	RETROK_2, //ZLK_2 = 31,
	RETROK_3, //ZLK_3 = 32,
	RETROK_4, //ZLK_4 = 33,
	RETROK_5, //ZLK_5 = 34,
	RETROK_6, //ZLK_6 = 35,
	RETROK_7, //ZLK_7 = 36,
	RETROK_8, //ZLK_8 = 37,
	RETROK_9, //ZLK_9 = 38,
	RETROK_0, //ZLK_0 = 39,
	RETROK_RETURN, //ZLK_RETURN = 40,
	RETROK_ESCAPE, //ZLK_ESCAPE = 41,
	RETROK_BACKSPACE, //ZLK_BACKSPACE = 42,
	RETROK_TAB, //ZLK_TAB = 43,
	RETROK_SPACE, //ZLK_SPACE = 44,
	RETROK_MINUS, //ZLK_MINUS = 45,
	RETROK_EQUALS, //ZLK_EQUALS = 46,
	RETROK_LEFTBRACKET, //ZLK_LEFTBRACKET = 47,
	RETROK_RIGHTBRACKET, //ZLK_RIGHTBRACKET = 48,
	RETROK_BACKSLASH, //ZLK_BACKSLASH = 49,
	RETROK_BACKSLASH, //ZLK_SHARP = 50,
	RETROK_SEMICOLON, //ZLK_SEMICOLON = 51,
	RETROK_QUOTE, //ZLK_APOSTROPHE = 52,
	RETROK_BACKQUOTE, //ZLK_GRAVE = 53,
	RETROK_COMMA, //ZLK_COMMA = 54,
	RETROK_PERIOD, //ZLK_PERIOD = 55,
	RETROK_SLASH, //ZLK_SLASH = 56,
	RETROK_CAPSLOCK, //ZLK_CAPSLOCK = 57,
	RETROK_F1, //ZLK_F1 = 58,
	RETROK_F2, //ZLK_F2 = 59,
	RETROK_F3, //ZLK_F3 = 60,
	RETROK_F4, //ZLK_F4 = 61,
	RETROK_F5, //ZLK_F5 = 62,
	RETROK_F6, //ZLK_F6 = 63,
	RETROK_F7, //ZLK_F7 = 64,
	RETROK_F8, //ZLK_F8 = 65,
	RETROK_F9, //ZLK_F9 = 66,
	RETROK_F10, //ZLK_F10 = 67,
	RETROK_F11, //ZLK_F11 = 68,
	RETROK_F12, //ZLK_F12 = 69,
	RETROK_PRINT, //ZLK_PRINTSCREEN = 70,
	RETROK_SCROLLOCK, //ZLK_SCROLLLOCK = 71,
	RETROK_PAUSE, //ZLK_PAUSE = 72,
	RETROK_INSERT, //ZLK_INSERT = 73,
	RETROK_HOME, //ZLK_HOME = 74,
	RETROK_PAGEUP, //ZLK_PAGEUP = 75,
	RETROK_DELETE, //ZLK_DELETE = 76,
	RETROK_END, //ZLK_END = 77,
	RETROK_PAGEDOWN, //ZLK_PAGEDOWN = 78,
	RETROK_RIGHT, //ZLK_RIGHT = 79,
	RETROK_LEFT, //ZLK_LEFT = 80,
	RETROK_DOWN, //ZLK_DOWN = 81,
	RETROK_UP, //ZLK_UP = 82,
	RETROK_NUMLOCK, //ZLK_NUMLOCKCLEAR = 83,
	RETROK_KP_DIVIDE, //ZLK_KP_DIVIDE = 84,
	RETROK_KP_MULTIPLY, //ZLK_KP_MULTIPLY = 85,
	RETROK_KP_MINUS, //ZLK_KP_MINUS = 86,
	RETROK_KP_PLUS, //ZLK_KP_PLUS = 87,
	RETROK_KP_ENTER, //ZLK_KP_ENTER = 88,
	RETROK_KP1, //ZLK_KP_1 = 89,
	RETROK_KP2, //ZLK_KP_2 = 90,
	RETROK_KP3, //ZLK_KP_3 = 91,
	RETROK_KP4, //ZLK_KP_4 = 92,
	RETROK_KP5, //ZLK_KP_5 = 93,
	RETROK_KP6, //ZLK_KP_6 = 94,
	RETROK_KP7, //ZLK_KP_7 = 95,
	RETROK_KP8, //ZLK_KP_8 = 96,
	RETROK_KP9, //ZLK_KP_9 = 97,
	RETROK_KP0, //ZLK_KP_0 = 98,
	RETROK_KP_PERIOD, //ZLK_KP_PERIOD = 99,
	RETROK_OEM_102, //ZLK_NONUSBACKSLASH = 100,
	RETROK_MENU, //ZLK_APPLICATION = 101,
	RETROK_POWER, //ZLK_POWER = 102,
	RETROK_KP_EQUALS, //ZLK_KP_EQUALS = 103,
	RETROK_F13, //ZLK_F13 = 104,
	RETROK_F14, //ZLK_F14 = 105,
	RETROK_F15, //ZLK_F15 = 106,
	RETROK_UNKNOWN, //ZLK_F16 = 107,
	RETROK_UNKNOWN, //ZLK_F17 = 108,
	RETROK_UNKNOWN, //ZLK_F18 = 109,
	RETROK_UNKNOWN, //ZLK_F19 = 110,
	RETROK_UNKNOWN, //ZLK_F20 = 111,
	RETROK_UNKNOWN, //ZLK_F21 = 112,
	RETROK_UNKNOWN, //ZLK_F22 = 113,
	RETROK_UNKNOWN, //ZLK_F23 = 114,
	RETROK_UNKNOWN, //ZLK_F24 = 115,
	RETROK_UNKNOWN, //ZLK_EXECUTE = 116,
	RETROK_HELP, //ZLK_HELP = 117,
	RETROK_MENU, //ZLK_MENU = 118,
	RETROK_UNKNOWN, //ZLK_SELECT = 119,
	RETROK_UNKNOWN, //ZLK_STOP = 120,
	RETROK_UNKNOWN, //ZLK_AGAIN = 121,   // redo
	RETROK_UNKNOWN, //ZLK_UNDO = 122,
	RETROK_UNKNOWN, //ZLK_CUT = 123,
	RETROK_UNKNOWN, //ZLK_COPY = 124,
	RETROK_UNKNOWN, //ZLK_PASTE = 125,
	RETROK_UNKNOWN, //ZLK_FIND = 126,
	RETROK_UNKNOWN, //ZLK_MUTE = 127,
	RETROK_UNKNOWN, //ZLK_VOLUMEUP = 128,
	RETROK_UNKNOWN, //ZLK_VOLUMEDOWN = 129,
	RETROK_UNKNOWN, //130
	RETROK_UNKNOWN, //131
	RETROK_UNKNOWN, //132
	RETROK_COMMA, //ZLK_KP_COMMA = 133,
	RETROK_KP_EQUALS, //ZLK_KP_EQUALSAS400 = 134,
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL1 = 135,
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL2 = 136,
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL3 = 137, // Yen
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL4 = 138,
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL5 = 139,
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL6 = 140,
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL7 = 141,
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL8 = 142,
	RETROK_UNKNOWN, //ZLK_INTERNATIONAL9 = 143,
	RETROK_UNKNOWN, //ZLK_LANG1 = 144, // IME/Alphabet toggle
	RETROK_UNKNOWN, //ZLK_LANG2 = 145, // IME conversion
	RETROK_UNKNOWN, //ZLK_LANG3 = 146, // Katakana
	RETROK_UNKNOWN, //ZLK_LANG4 = 147, // Hiragana
	RETROK_UNKNOWN, //ZLK_LANG5 = 148, // Zenkaku/Hankaku
	RETROK_UNKNOWN, //ZLK_LANG6 = 149, // reserved
	RETROK_UNKNOWN, //ZLK_LANG7 = 150, // reserved
	RETROK_UNKNOWN, //ZLK_LANG8 = 151, // reserved
	RETROK_UNKNOWN, //ZLK_LANG9 = 152, // reserved
	RETROK_UNKNOWN, //ZLK_ALTERASE = 153, // Erase-Eaze
	RETROK_SYSREQ, //ZLK_SYSREQ = 154,
	RETROK_UNKNOWN, //ZLK_CANCEL = 155,
	RETROK_UNKNOWN, //ZLK_CLEAR = 156,
	RETROK_UNKNOWN, //ZLK_PRIOR = 157,
	RETROK_UNKNOWN, //ZLK_RETURN2 = 158,
	RETROK_UNKNOWN, //ZLK_SEPARATOR = 159,
	RETROK_UNKNOWN, //ZLK_OUT = 160,
	RETROK_UNKNOWN, //ZLK_OPER = 161,
	RETROK_UNKNOWN, //ZLK_CLEARAGAIN = 162,
	RETROK_UNKNOWN, //ZLK_CRSEL = 163,
	RETROK_UNKNOWN, //ZLK_EXSEL = 164,
	RETROK_UNKNOWN, //165
	RETROK_UNKNOWN, //166
	RETROK_UNKNOWN, //167
	RETROK_UNKNOWN, //168
	RETROK_UNKNOWN, //169
	RETROK_UNKNOWN, //170
	RETROK_UNKNOWN, //171
	RETROK_UNKNOWN, //172
	RETROK_UNKNOWN, //173
	RETROK_UNKNOWN, //174
	RETROK_UNKNOWN, //175
	RETROK_UNKNOWN, //ZLK_KP_00 = 176,
	RETROK_UNKNOWN, //ZLK_KP_000 = 177,
	RETROK_UNKNOWN, //ZLK_THOUSANDSSEPARATOR = 178,
	RETROK_UNKNOWN, //ZLK_DECIMALSEPARATOR = 179,
	RETROK_UNKNOWN, //ZLK_CURRENCYUNIT = 180,
	RETROK_UNKNOWN, //ZLK_CURRENCYSUBUNIT = 181,
	RETROK_UNKNOWN, //ZLK_KP_LEFTPAREN = 182,
	RETROK_UNKNOWN, //ZLK_KP_RIGHTPAREN = 183,
	RETROK_LEFTBRACE, //ZLK_KP_LEFTBRACE = 184,
	RETROK_RIGHTBRACE, //ZLK_KP_RIGHTBRACE = 185,
	RETROK_TAB, //ZLK_KP_TAB = 186,
	RETROK_BACKSPACE, //ZLK_KP_BACKSPACE = 187,
	RETROK_UNKNOWN, //ZLK_KP_A = 188,
	RETROK_UNKNOWN, //ZLK_KP_B = 189,
	RETROK_UNKNOWN, //ZLK_KP_C = 190,
	RETROK_UNKNOWN, //ZLK_KP_D = 191,
	RETROK_UNKNOWN, //ZLK_KP_E = 192,
	RETROK_UNKNOWN, //ZLK_KP_F = 193,
	RETROK_UNKNOWN, //ZLK_KP_XOR = 194,
	RETROK_UNKNOWN, //ZLK_KP_POWER = 195,
	RETROK_UNKNOWN, //ZLK_KP_PERCENT = 196,
	RETROK_UNKNOWN, //ZLK_KP_LESS = 197,
	RETROK_UNKNOWN, //ZLK_KP_GREATER = 198,
	RETROK_UNKNOWN, //ZLK_KP_AMPERSAND = 199,
	RETROK_UNKNOWN, //ZLK_KP_DBLAMPERSAND = 200,
	RETROK_UNKNOWN, //ZLK_KP_VERTICALBAR = 201,
	RETROK_UNKNOWN, //ZLK_KP_DBLVERTICALBAR = 202,
	RETROK_UNKNOWN, //ZLK_KP_COLON = 203,
	RETROK_UNKNOWN, //ZLK_KP_HASH = 204,
	RETROK_SPACE, //ZLK_KP_SPACE = 205,
	RETROK_UNKNOWN, //ZLK_KP_AT = 206,
	RETROK_EXCLAIM, //ZLK_KP_EXCLAM = 207,
	RETROK_UNKNOWN, //ZLK_KP_MEMSTORE = 208,
	RETROK_UNKNOWN, //ZLK_KP_MEMRECALL = 209,
	RETROK_CLEAR, //ZLK_KP_MEMCLEAR = 210,
	RETROK_UNKNOWN, //ZLK_KP_MEMADD = 211,
	RETROK_UNKNOWN, //ZLK_KP_MEMSUBTRACT = 212,
	RETROK_UNKNOWN, //ZLK_KP_MEMMULTIPLY = 213,
	RETROK_UNKNOWN, //ZLK_KP_MEMDIVIDE = 214,
	RETROK_UNKNOWN, //ZLK_KP_PLUSMINUS = 215,
	RETROK_CLEAR, //ZLK_KP_CLEAR = 216,
	RETROK_CLEAR, //ZLK_KP_CLEARENTRY = 217,
	RETROK_UNKNOWN, //ZLK_KP_BINARY = 218,
	RETROK_UNKNOWN, //ZLK_KP_OCTAL = 219,
	RETROK_UNKNOWN, //ZLK_KP_DECIMAL = 220,
	RETROK_UNKNOWN, //ZLK_KP_HEXADECIMAL = 221,
	RETROK_UNKNOWN, //222
	RETROK_UNKNOWN, //223
	RETROK_LCTRL, //ZLK_LCTRL = 224,
	RETROK_LSHIFT, //ZLK_LSHIFT = 225,
	RETROK_LALT, //ZLK_LALT = 226, // alt, option
	RETROK_LMETA, //ZLK_LGUI = 227, // windows, command (apple), meta
	RETROK_RCTRL, //ZLK_RCTRL = 228,
	RETROK_RSHIFT, //ZLK_RSHIFT = 229,
	RETROK_RALT, //ZLK_RALT = 230, // alt gr, option
	RETROK_RMETA, //ZLK_RGUI = 231, // windows, command (apple), meta
	RETROK_UNKNOWN, //232
	RETROK_UNKNOWN, //233
	RETROK_UNKNOWN, //234
	RETROK_UNKNOWN, //235
	RETROK_UNKNOWN, //236
	RETROK_UNKNOWN, //237
	RETROK_UNKNOWN, //238
	RETROK_UNKNOWN, //239
	RETROK_UNKNOWN, //240
	RETROK_UNKNOWN, //241
	RETROK_UNKNOWN, //242
	RETROK_UNKNOWN, //243
	RETROK_UNKNOWN, //244
	RETROK_UNKNOWN, //245
	RETROK_UNKNOWN, //246
	RETROK_UNKNOWN, //247
	RETROK_UNKNOWN, //248
	RETROK_UNKNOWN, //249
	RETROK_UNKNOWN, //250
	RETROK_UNKNOWN, //251
	RETROK_UNKNOWN, //252
	RETROK_UNKNOWN, //253
	RETROK_UNKNOWN, //254
	RETROK_UNKNOWN, //255
	RETROK_UNKNOWN, //256
	RETROK_MODE, //ZLK_MODE = 257,
	RETROK_UNKNOWN, //ZLK_AUDIONEXT = 258,
	RETROK_UNKNOWN, //ZLK_AUDIOPREV = 259,
	RETROK_UNKNOWN, //ZLK_AUDIOSTOP = 260,
	RETROK_UNKNOWN, //ZLK_AUDIOPLAY = 261,
	RETROK_UNKNOWN, //ZLK_AUDIOMUTE = 262,
	RETROK_UNKNOWN, //ZLK_MEDIASELECT = 263,
	RETROK_COMPOSE, //ZLK_WWW = 264,
	RETROK_COMPOSE, //ZLK_MAIL = 265,
	RETROK_UNKNOWN, //ZLK_CALCULATOR = 266,
	RETROK_UNKNOWN, //ZLK_COMPUTER = 267,
	RETROK_UNKNOWN, //ZLK_AC_SEARCH = 268,
	RETROK_UNKNOWN, //ZLK_AC_HOME = 269,
	RETROK_UNKNOWN, //ZLK_AC_BACK = 270,
	RETROK_UNKNOWN, //ZLK_AC_FORWARD = 271,
	RETROK_UNKNOWN, //ZLK_AC_STOP = 272,
	RETROK_UNKNOWN, //ZLK_AC_REFRESH = 273,
	RETROK_UNKNOWN, //ZLK_AC_BOOKMARKS = 274,
	RETROK_UNKNOWN, //ZLK_BRIGHTNESSDOWN = 275,
	RETROK_UNKNOWN, //ZLK_BRIGHTNESSUP = 276,
	RETROK_UNKNOWN, //ZLK_DISPLAYSWITCH = 277,
	RETROK_UNKNOWN, //ZLK_KBDILLUMTOGGLE = 278,
	RETROK_UNKNOWN, //ZLK_KBDILLUMDOWN = 279,
	RETROK_UNKNOWN, //ZLK_KBDILLUMUP = 280,
	RETROK_UNKNOWN, //ZLK_EJECT = 281,
	RETROK_UNKNOWN, //ZLK_SLEEP = 282,
	RETROK_UNKNOWN, //ZLK_LAST
};
static bool RETROKDown[RETROK_LAST];
static retro_system_av_info av { { 1024, 1024, 1024, 1024, 1 }, { 70.0f, 44100.0f } };
static retro_keyboard_event_t retro_keyboard_event_cb;
static scalar ui_last_audio_stretch = 1.0f;
static ZL_Rectf core_rec, osd_rec;
static ZL_TextBuffer txtOSD;
static ticks_t txtOSDTick, dirtySettingsTick;
struct SNotify { ZL_TextBuffer txt; unsigned duration; retro_log_level level; ticks_t ticks; float y; };
static std::vector<SNotify> vecNotify;
static std::vector<ZL_JoystickData*> vecJoys;

// Network
static ZL_Server server;
static ZL_PeerHandle peers[32];
static ZL_Client client;
static retro_netpacket_callback* npcb;
static Bit16u net_port, my_client_id;
static std::vector<Bit8u> pktmem;

extern "C" { unsigned int SDL_GetTicks(void); }
extern "C" { int SDL_ShowCursor(int toggle); }
extern "C" { struct SDL_Window* SDL_GetMouseFocus(void); }
extern "C" { struct SDL_Window* SDL_GetKeyboardFocus(void); }
extern "C" { void SDL_MinimizeWindow(struct SDL_Window* window); }
extern "C" { void SDL_MaximizeWindow(struct SDL_Window* window); }
extern "C" { void SDL_RestoreWindow(struct SDL_Window* window); }
extern "C" { unsigned int SDL_GetWindowFlags(struct SDL_Window* window); }
static const unsigned int SOFI_SDL_WINDOW_MAXIMIZED = 0x00000080u;
extern "C" { void SDL_WarpMouseInWindow(struct SDL_Window* window, int x, int y); }
extern "C" { void* SDL_GL_GetProcAddress(const char *proc); } 
extern "C" { unsigned long SDL_GetThreadID(struct SDL_Thread* = NULL); }
extern "C" { extern int SDL_GetLockModStates(void); }
#if defined(ZILLALOG)
static unsigned long MainThreadID = SDL_GetThreadID();
#endif

struct SJoyBind
{
	ZL_JoystickData* Joy;
	enum EFrom : unsigned char { FROM_NONE, FROM_AXIS, FROM_HAT, FROM_BALL, FROM_BUTTON } From;
	unsigned char Num;
	signed char Dir;
	short GetVal(bool forAnalog)
	{
		if (forAnalog)
			switch (From)
			{
				case FROM_AXIS:   return (short)ZL_Math::Clamp(Joy->axes[Num] * Dir, 0, 0x7fff);
				case FROM_HAT:    return ((Joy->hats[Num] & Dir) ? (short)0x7fff : (short)0);
				case FROM_BALL:   return (short)ZL_Math::Clamp((ZL_Math::Abs(Dir) == 1 ? Joy->balls[Num].dx : Joy->balls[Num].dy) * ZL_Math::Sign(Dir) * 10, 0, 0x7fff);
				case FROM_BUTTON: return (Joy->buttons[Num] ? (short)0x7fff : (short)0);
				default:break;
			}
		else
			switch (From)
			{
				case FROM_AXIS:   return (short)((Joy->axes[Num] * Dir) >= 12000);
				case FROM_HAT:    return (short)((Joy->hats[Num] & Dir) ? 1 : 0);
				case FROM_BALL:   return (short)(((ZL_Math::Abs(Dir) == 1 ? Joy->balls[Num].dx : Joy->balls[Num].dy) * ZL_Math::Sign(Dir) * 10) > 10);
				case FROM_BUTTON: return (short)(Joy->buttons[Num] ? 1 : 0);
				default:break;
			}
		return 0;
	}
	void Describe(std::string& outJoyName, std::string& outBind, const char* prefix, const char* bindname = NULL) const
	{
		outJoyName.assign(prefix).append(Joy ? Joy->name : "<Disconnected Controller>");
		if (bindname) { ZL_String::format((ZL_String&)outBind, "%s%s", prefix, bindname); return; }
		switch (From)
		{
			case FROM_AXIS:   ZL_String::format((ZL_String&)outBind, "%sAxis %d %stive",    prefix, (Num + 1), (Dir == 1 ? "Posi" : "Nega")); break;
			case FROM_HAT:    ZL_String::format((ZL_String&)outBind, "%sHat %d %s",         prefix, (Num + 1), (Dir == ZL_HAT_UP ? "Up" : Dir == ZL_HAT_RIGHT ? "Right" : Dir == ZL_HAT_DOWN ? "Down" : "Left")); break;
			case FROM_BALL:   ZL_String::format((ZL_String&)outBind, "%sBall %d %c %stive", prefix, (Num + 1), (ZL_Math::Abs(Dir) == 1 ? 'X' : 'Y'), (Dir > 0 ? "Posi" : "Nega")); break;
			case FROM_BUTTON: ZL_String::format((ZL_String&)outBind, "%sButton %d",         prefix, (Num + 1), (Dir == 1 ? "Posi" : "Nega")); break;
			default:break;
		}
	}
	ZL_String ToConfig() const
	{
		std::string joyName, bind;
		Describe(joyName, bind, "");
		return (((ZL_String&)joyName) += '|').append(((ZL_String&)bind).str_replace(" ", "|"));
	}
	static SJoyBind FromConfig(const ZL_String& cfg)
	{
		SJoyBind res = { NULL }; // zero bytes including padding
		std::vector<ZL_String> parts = cfg.split("|");
		int n = (parts.size() >= 3 ? (int)parts[2] : 0);
		if (n)
		{
			switch (parts[1].length() > 2 ? (parts[1].c_str()[3]|0x20) : '\0')
			{
				case 's': res.From = FROM_AXIS;   res.Dir = ((parts.size() >= 4 && (parts[3].c_str()[0]|0x20) == 'n') ? -1 : 1); break;
				case ' ': res.From = FROM_HAT;    { char c = (parts.size() >= 4 ? (parts[3].c_str()[0]|0x20) : '\0'); res.Dir = (c == 'u' ? ZL_HAT_UP : c == 'r' ? ZL_HAT_RIGHT : c == 'd' ? ZL_HAT_DOWN : ZL_HAT_LEFT); } break;
				case 'l': res.From = FROM_BALL;   res.Dir = ((parts.size() >= 4 && (parts[3].c_str()[0]|0x20) == 'x') ? 1 : 2) * ((parts.size() >= 5 && (parts[4].c_str()[0]|0x20) == 'n') ? -1 : 1); break;
				case 't': res.From = FROM_BUTTON; break;
				default: res.From = FROM_NONE; res.Dir = 0; n = 1; break;
			}
			res.Num = (unsigned char)(n - 1);
			for (ZL_JoystickData* j : vecJoys)
			{
				if (parts[0] != j->name) continue;
				res.Joy = j;
				if (res.Num >= (res.From == FROM_AXIS ? j->naxes : res.From == FROM_HAT ? j->nhats : res.From == FROM_BALL ? j->nballs : res.From == FROM_BUTTON ? j->nbuttons : 0))
					res = { NULL };
				break;
			}
		}
		return res;
	}
};

enum { BIND_PORT0 = 0, _BIND_PORTS = 4 };
enum EBindId { BIND_ID_UP, BIND_ID_DOWN, BIND_ID_LEFT, BIND_ID_RIGHT, BIND_ID_B, BIND_ID_A, BIND_ID_Y, BIND_ID_X, BIND_ID_SELECT, BIND_ID_START, BIND_ID_L, BIND_ID_R, BIND_ID_L2, BIND_ID_R2, BIND_ID_L3, BIND_ID_R3, BIND_ID_LSTICK_UP, BIND_ID_LSTICK_DOWN, BIND_ID_LSTICK_LEFT, BIND_ID_LSTICK_RIGHT, BIND_ID_RSTICK_UP, BIND_ID_RSTICK_DOWN, BIND_ID_RSTICK_LEFT, BIND_ID_RSTICK_RIGHT, _BIND_ID_COUNT, _BIND_ID_FIRST_AXIS = BIND_ID_LSTICK_UP };
static const char* BindName[] = { "up", "down", "left", "right", "b", "a", "y", "x", "select", "start", "l", "r", "l2", "r2", "l3", "r3", "lstickup", "lstickdown", "lstickleft", "lstickright", "rstickup", "rstickdown", "rstickleft", "rstickright" };
static SJoyBind JoyBinds[_BIND_PORTS][_BIND_ID_COUNT], *CaptureJoyBind;
static bool SofiL3WasDown[_BIND_PORTS] = {};
static std::vector<unsigned char> CaptureJoyState;
static const char** JoyBindTemplateNames;

static SJoyBind JoyBindTemplateXInput[_BIND_ID_COUNT] = {
	{ NULL, SJoyBind::FROM_BUTTON,    0 }, { NULL, SJoyBind::FROM_BUTTON,    1 }, { NULL, SJoyBind::FROM_BUTTON,    2 }, { NULL, SJoyBind::FROM_BUTTON,    3 }, // DPAD
	{ NULL, SJoyBind::FROM_BUTTON,   10 }, { NULL, SJoyBind::FROM_BUTTON,   11 }, { NULL, SJoyBind::FROM_BUTTON,   12 }, { NULL, SJoyBind::FROM_BUTTON,   13 }, // BAYX
	{ NULL, SJoyBind::FROM_BUTTON,    5 }, { NULL, SJoyBind::FROM_BUTTON,    4 }, { NULL, SJoyBind::FROM_BUTTON,    8 }, { NULL, SJoyBind::FROM_BUTTON,    9 }, // SEL,START,L,R
	{ NULL, SJoyBind::FROM_AXIS,  4,  1 }, { NULL, SJoyBind::FROM_AXIS,  5,  1 }, { NULL, SJoyBind::FROM_BUTTON,    6 }, { NULL, SJoyBind::FROM_BUTTON,    7 }, // L2,R2,L3,R3
	{ NULL, SJoyBind::FROM_AXIS,  1, -1 }, { NULL, SJoyBind::FROM_AXIS,  1,  1 }, { NULL, SJoyBind::FROM_AXIS,  0, -1 }, { NULL, SJoyBind::FROM_AXIS,  0,  1 }, // LSTICK
	{ NULL, SJoyBind::FROM_AXIS,  3, -1 }, { NULL, SJoyBind::FROM_AXIS,  3,  1 }, { NULL, SJoyBind::FROM_AXIS,  2, -1 }, { NULL, SJoyBind::FROM_AXIS,  2,  1 }, // RSTICK
};
static const char* JoyBindTemplateXInputNames[] = {
	"D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right", "A Button (Down)", "B Button (Right)", "X Button (Left)", "Y Button (Up)", // DPAD,BAYX
	"Select / View", "Start / Menu", "Left Bumper", "Right Bumper", "Left Trigger", "Right Trigger", "Left Stick Press", "Right Stick Press", // SEL,START,L,R,L2,R2;L3,R3
	"Left Stick Up", "Left Stick Down", "Left Stick Left", "Left Stick Right", "Right Stick Up", "Right Stick Down", "Right Stick Left", "Right Stick Right", // LSTICK,RSTICK
};

static SJoyBind JoyBindTemplatePS4[_BIND_ID_COUNT] = {
	{ NULL, SJoyBind::FROM_HAT, 0, ZL_HAT_UP   }, { NULL, SJoyBind::FROM_HAT, 0, ZL_HAT_DOWN }, { NULL, SJoyBind::FROM_HAT, 0, ZL_HAT_LEFT }, { NULL, SJoyBind::FROM_HAT, 0, ZL_HAT_RIGHT }, // DPAD
	{ NULL, SJoyBind::FROM_BUTTON,           1 }, { NULL, SJoyBind::FROM_BUTTON,           2 }, { NULL, SJoyBind::FROM_BUTTON,           0 }, { NULL, SJoyBind::FROM_BUTTON,            3 }, // BAYX
	{ NULL, SJoyBind::FROM_BUTTON,           8 }, { NULL, SJoyBind::FROM_BUTTON,           9 }, { NULL, SJoyBind::FROM_BUTTON,           4 }, { NULL, SJoyBind::FROM_BUTTON,            5 }, // SEL,START,L,R
	{ NULL, SJoyBind::FROM_BUTTON,           6 }, { NULL, SJoyBind::FROM_BUTTON,           7 }, { NULL, SJoyBind::FROM_BUTTON,          10 }, { NULL, SJoyBind::FROM_BUTTON,           11 }, // L2,R2,L3,R3
	{ NULL, SJoyBind::FROM_AXIS,         2, -1 }, { NULL, SJoyBind::FROM_AXIS,         2,  1 }, { NULL, SJoyBind::FROM_AXIS,         3, -1 }, { NULL, SJoyBind::FROM_AXIS,          3,  1 }, // LSTICK
	{ NULL, SJoyBind::FROM_AXIS,         0, -1 }, { NULL, SJoyBind::FROM_AXIS,         0,  1 }, { NULL, SJoyBind::FROM_AXIS,         1, -1 }, { NULL, SJoyBind::FROM_AXIS,          1,  1 }, // RSTICK
};
static const char* JoyBindTemplatePS4Names[] = {
	"D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right", "Cross Button (Down)", "Circle Button (Right)", "Square Button (Left)", "Triangle Button (Up)", // DPAD,BAYX
	"Select / Create", "Start / Options", "L1", "R1", "L2", "R2", "Left Stick Press", "Right Stick Press", // SEL,START,L,R,L2,R2;L3,R3
	"Left Stick Up", "Left Stick Down", "Left Stick Left", "Left Stick Right", "Right Stick Up", "Right Stick Down", "Right Stick Left", "Right Stick Right", // LSTICK,RSTICK
};

static inline void DirtySettings() { dirtySettingsTick = ZLTICKS + 10000; }
static inline void SynchronizeSettings(bool force) { if (dirtySettingsTick && (force || ZLPASSED(dirtySettingsTick))) { ZL_Application::SettingsSynchronize(); dirtySettingsTick = 0; } }
static inline bool IsInterfaceConfigKey(const char* key) { return (key[0] == 'i' || !strcmp(key, "dosbox_pure_aspect_correction")); }

static const char* GetSetting(const char* key, const char* defaultval = NULL)
{
	// Use cache so returned values have stable pointers
	if (ZL_Json cv = ConfigCache.GetByKey(key))
		return cv.GetString();
	if (ZL_Json ov = ConfigOverrides.GetByKey(key))
	{
		if (ov.GetType() != ZL_Json::TYPE_STRING) return defaultval;
		ZL_Json it = ConfigCache[key];
		it.SetString(ov.GetString());
		return it.GetString();
	}
	if (ZL_Application::SettingsHas(key))
	{
		ZL_String val = ZL_Application::SettingsGet(key);
		if (val.empty()) return defaultval;
		ZL_Json it = ConfigCache[key];
		it.SetString(val.empty() ? NULL : val.c_str());
		return it.GetString();
	}
	return defaultval;
}

static void SofiVideoSetSetting(const char* key, const char* value)
{
	mtxCoreOptions.Lock();
	if (!strcmp(key, "dosbox_pure_midi"))
	{
		ConfigOverrides.Erase(key);
		ZL_Application::SettingsSet(key, value);
	}
	else if (ConfigOverrides.HasKey(key))
		ConfigOverrides[key].SetString(value);
	else
		ZL_Application::SettingsSet(key, value);
	ConfigCache.Erase(key);
	DirtySettings();
	VariablesUpdated = true;
	if (IsInterfaceConfigKey(key)) DoApplyInterfaceOptions = true;
	if (!strcmp(key, "dosbox_pure_aspect_correction")) DoApplyGeometry = true;
	mtxCoreOptions.Unlock();
}

static bool SofiIsEnglish()
{
	// Win3x owns an independent language preference; the other skins retain their original language behavior.
	return SofiSkinSelection == 4 || (SofiSkinSelection == 3 ? SofiWin3xLanguage == 1 : SofiSkinSelection == 2);
}

static const char* SofiText(const char* spanish, const char* english)
{
	const char* source = SofiIsEnglish() ? english : spanish;
	return SofiWin3xMaybeUppercaseText(source);
}

static const char* SofiTranslate(const char* text)
{
	struct SofiTranslation { const char* spanish; const char* english; };
	static const SofiTranslation translations[] = {
		{"CONFIGURACIÓN ACTIVA  //  CAMBIOS EN EL EMULADOR", "ACTIVE CONFIGURATION  //  CHANGES IN THE EMULATOR"},
		{"CONFIGURACIÓN DE ATAJOS", "HOTKEYS"}, {"ASIGNACIÓN DE CONTROLES", "INPUT MAPPING"},
		{"no disponible", "unavailable"}, {"Opciones MIDI no disponibles.", "MIDI options unavailable."},
		{"Puerto del control", "Controller Port"},
		{"AUDIO", "AUDIO"}, {"VIDEO", "VIDEO"}, {"ENTRADA", "INPUT"}, {"NÚCLEO", "CORE"},
		{"Versión independiente: la frecuencia de muestreo queda fijada por la compilación; la latencia se puede configurar.", "Standalone build: sample rate is fixed by the build; latency is configurable."},
		{SofiText("Requiere awe32.raw junto a DOSBoxPure.exe.","Place awe32.raw next to DOSBoxPure.exe."), "Place awe32.raw next to DOSBoxPure.exe."},
		{"Conectá un control para configurar sus entradas.", "Connect a controller to configure its inputs."},
		{"Seleccioná Asignar y luego presioná una entrada del control. El clic derecho cancela.", "Select Assign, then press a controller input. Right-click cancels."},
		
		{"CONFIGURACIÓN ACTIVA  //  CAMBIOS APLICADOS AL EMULADOR", "ACTIVE CONFIGURATION  //  CHANGES APPLIED TO THE EMULATOR"},
		{"ADAPTADORES DE VIDEO", "VIDEO ADAPTERS"}, {"PRESENTACIÓN DE IMAGEN", "IMAGE PRESENTATION"},
		{"AVANZADO", "ADVANCED"}, {"VOLUMEN", "VOLUME"}, {"ATAJOS", "SHORTCUTS"},
		{"GENERAL  //  CONFIGURACIÓN", "GENERAL  //  SETTINGS"},
		{"INPUT  //  CONFIGURACIÓN DEL TECLADO, MOUSE Y CONTROLES", "INPUT  //  KEYBOARD, MOUSE AND CONTROLLER SETTINGS"},
		{"CORE  //  HARDWARE, OTROS SO Y ESTADÍSTICAS", "CORE  //  HARDWARE, OTHER OS AND STATISTICS"},
		{"GENERAL INPUT", "ENTRADA GENERAL"}, {"MOUSE", "MOUSE"}, {"HARDWARE", "HARDWARE"},
		{"OTROS SO", "OTHER OS"}, {"ESTADÍSTICAS", "STATISTICS"}, {"SOUNDBLASTER", "SOUNDBLASTER"},
		{"SALIDA MIDI", "MIDI OUTPUT"}, {"Salida MIDI", "MIDI Output"},
		{"Latencia de audio", "Audio Latency"}, {"Configuración de Sound Blaster", "SoundBlaster Settings"},
		{"Sound Blaster", "Sound Blaster"}, {"Sintetizador MIDI", "MIDI Synthesizer"},
		{"Adlib", "AdLib"}, {"Altavoz de PC", "PC-Speaker"}, {"Audio de CD-ROM", "CD-ROM Audio"},
		{"Otros dispositivos", "Other Devices"}, {"Tipo de Sound Blaster (requiere reinicio)", "SoundBlaster Type (restart required)"},
		{"Modo AdLib/FM de Sound Blaster", "SoundBlaster Adlib/FM Mode"},
		{"Proveedor AdLib de Sound Blaster", "SoundBlaster Adlib Provider"},
		{"Activar Gravis Ultrasound (requiere reinicio)", "Enable Gravis Ultrasound (restart required)"},
		{"Activar sonido Tandy (requiere reinicio)", "Enable Tandy Sound Device (restart required)"},
		{"Intercambiar canales estéreo", "Swap Stereo Channels"},
		{"Chip gráfico emulado (requiere reinicio)", "Emulated Graphics Chip (restart required)"},
		{"Modo SVGA (requiere reinicio)", "SVGA Mode (restart required)"},
		{"Memoria SVGA (requiere reinicio)", "SVGA Memory (restart required)"},
		{"Modo CGA", "CGA Mode"}, {"Modo de color Hercules", "Hercules Color Mode"},
		{"Emulación 3dfx Voodoo", "3dfx Voodoo Emulation"}, {"Rendimiento 3dfx Voodoo", "3dfx Voodoo Performance"},
		{"Escalado OpenGL de 3dfx Voodoo", "3dfx Voodoo OpenGL Scaling"},
		{"Corrección gamma de 3dfx Voodoo", "3dfx Voodoo Gamma Correction"},
		{"Escalado", "Scaling"}, {SofiText("Filtro CRT", "CRT Filter"), "CRT Filter"},
		{"Intensidad de líneas de barrido CRT", "CRT Filter Scanline Intensity"},
		{"Desenfoque/nitidez del filtro CRT", "CRT Filter Blur/Sharpness"},
		{"Intensidad de máscara de fósforo CRT", "CRT Filter Phosphor Mask Strength"},
		{"Curvatura del filtro CRT", "CRT Filter Curvature"},
		{"Esquinas redondeadas del filtro CRT", "CRT Filter Rounded Corner"},
		{"Corrección de relación de aspecto", "Aspect Ratio Correction"},
		{"Tamaño del borde overscan", "Overscan Border Size"},
		{"Modo de entrada del mouse", "Mouse Input Mode"}, {"Sensibilidad del mouse", "Mouse Sensitivity"},
		{"Ratón", "Mouse"}, {"Automático", "Auto"}, {"Virtual", "Virtual"}, {"Directo", "Direct"}, {"Touchpad", "Touchpad"},
		{"Desactivar X", "Disable X"}, {"Desactivar Y", "Disable Y"},
		{"Sensibilidad horizontal del mouse", "Horizontal Mouse Sensitivity"},
		{"Asignaciones automáticas del control", "Automatic Game Pad Mappings"},
		{"Distribución del teclado", "Keyboard Layout"},
		{"Zona muerta analógica del joystick", "Joystick Analog Deadzone"},
		{"Activar intervalos temporizados del joystick", "Enable Joystick Timed Intervals"},
		{"Rendimiento emulado", "Emulated Performance"},
		{"Rendimiento emulado máximo", "Maximum Emulated Performance"},
		{"Escala de rendimiento", "Performance Scale"}, {"Limitar uso de CPU", "Limit CPU Usage"},
		{"Tamaño de memoria (requiere reinicio)", "Memory Size (restart required)"},
		{"Tipo de CPU (requiere reinicio)", "CPU Type (restart required)"},
		{"Núcleo de CPU", "CPU Core"}, {"Tipo de módem", "Modem Type"},
		{"Modificaciones del disco del SO (requiere reinicio)", "OS Disk Modifications (restart required)"},
		{"Espacio libre en D: del SO (requiere reinicio)", "Free Space on D: in OS (restart required)"},
		{"Forzar núcleo normal en el SO", "Force Normal Core in OS"},
		{"Mostrar estadísticas de rendimiento", "Show Performance Statistics"},
		{"Conectá un control para configurar sus entradas.", "Connect a controller to configure its inputs."},
		{"Seleccioná Asignar y luego presioná un botón del control. El clic derecho cancela.", "Select Assign, then press a controller input. Right-click cancels."},
		{"Sin asignar", "Unassigned"}, {"Asignar", "Assign"},
		{"Cruceta arriba", "D-Pad Up"}, {"Cruceta abajo", "D-Pad Down"},
		{"Cruceta izquierda", "D-Pad Left"}, {"Cruceta derecha", "D-Pad Right"},
		{"Seleccionar", "Select"}, {"Inicio", "Start"},
		{"Stick izquierdo arriba", "Left Stick Up"}, {"Stick izquierdo abajo", "Left Stick Down"},
		{"Stick izquierdo izquierda", "Left Stick Left"}, {"Stick izquierdo derecha", "Left Stick Right"},
		{"Stick derecho arriba", "Right Stick Up"}, {"Stick derecho abajo", "Right Stick Down"},
		{"Stick derecho izquierda", "Right Stick Left"}, {"Stick derecho derecha", "Right Stick Right"},
		{"Velocidad máxima", "Maximum speed"}, {"Ninguno", "None"},
		{"Automático", "Auto"}, {"Predeterminado", "Default"}, {"Desactivado", "Disabled"},
		{"Activado", "Enabled"}, {"Desactivado", "Off"}, {"Activado", "On"},
		{"Solo líneas de barrido", "Only Scanlines"}, {"Fósforo estilo televisor", "TV style phosphors"},
		{"Fósforo de rejilla de apertura", "Aperture-grille phosphors"},
		{"Fósforo VGA estirado", "Stretched VGA style phosphors"}, {"Fósforo estilo VGA", "VGA style phosphors"},
		{"Sin espacios entre líneas", "No scanline gaps"}, {"Espacios muy tenues", "Weaker gaps"},
		{"Espacios tenues", "Weak gaps"}, {"Espacios normales", "Normal gaps"},
		{"Espacios marcados", "Strong gaps"}, {"Espacios más marcados", "Stronger gaps"},
		{"Espacios máximos", "Strongest gaps"}, {"Desenfocado", "Blurry"},
		{"Suave", "Smooth"}, {"Pixelado", "Pixely"}, {"Más nítido", "Sharper"},
		{"Máxima nitidez", "Sharpest"}, {"Débil", "Weak"}, {"Fuerte", "Strong"},
		{"Muy fuerte", "Very Strong"}, {"Pequeño", "Small"}, {"Mediano", "Medium"},
		{"Grande", "Large"}, {"Blanco y negro", "Black & white"},
		{"Negro y ámbar", "Black & amber"}, {"Negro y verde", "Black & green"},
		{"Modelo temprano, modo compuesto automático", "Early model, composite mode auto"},
		{"Modelo temprano, modo compuesto activado", "Early model, composite mode on"},
		{"Modelo temprano, modo compuesto desactivado", "Early model, composite mode off"},
		{"Modelo tardío, modo compuesto automático", "Late model, composite mode auto"},
		{"Modelo tardío, modo compuesto activado", "Late model, composite mode on"},
		{"Modelo tardío, modo compuesto desactivado", "Late model, composite mode off"},
		{"Activado - 8 MB de memoria", "Enabled - 8MB memory"},
		{"Activado - 12 MB de memoria, textura dual", "Enabled - 12MB memory, Dual Texture"},
		{"Activado - 4 MB de memoria, solo baja resolución", "Enabled - 4MB memory, Low Resolution Only"},
		{"OpenGL por hardware", "Hardware OpenGL"}, {"Software multinúcleo", "Software Multi Threaded"},
		{"Software multinúcleo, baja calidad", "Software Multi Threaded, low quality"},
		{"Software mononúcleo, baja calidad", "Software Single Threaded, low quality"},
		{"Software mononúcleo", "Software Single Threaded"},
		{"Escalado nítido (predeterminado)", "Sharp Scaling (default)"},
		{"Escalado simple (vecino más cercano)", "Simple Scaling (nearest neighbor)"},
		{"Escalado bilineal", "Bilinear Scaling"}, {"Escalado entero", "Integer Scaling"},
		{"Desactivado (predeterminado)", "Off (default)"}, {"Activado", "On"},
		{"F12 sin modificador se envía al programa DOS.", "F12 without a modifier is sent to the DOS program."},
		{"Activar Gravis Ultrasound (requiere reinicio)", "Enable Gravis Ultrasound (restart required)"},
		{"Automático (según el tipo de Sound Blaster)", "Auto (based on SoundBlaster type)"},
		{"CMS (Creative Music System / GameBlaster)", "CMS (Creative Music System / GameBlaster)"},
		{"Alta calidad: Nuked OPL3", "High quality Nuked OPL3"},
		{"ninguno", "none"}, {"Alternar", "Toggle"}, {"Mantener", "Hold"},
		{"SVGA (Matriz de gráficos de súper video)", "SVGA (Super Video Graphics Array)"},
		{"VGA (Matriz de gráficos de video)", "VGA (Video Graphics Array)"},
		{"EGA (Adaptador gráfico mejorado)", "EGA (Enhanced Graphics Adapter)"},
		{"CGA (Adaptador gráfico en color)", "CGA (Color Graphics Adapter)"},
		{"Tandy (Adaptador gráfico Tandy)", "Tandy (Tandy Graphics Adapter)"},
		{"Hercules (Tarjeta gráfica Hercules)", "Hercules (Hercules Graphics Card)"},
		{"S3 Trio64 sin truco de búfer de línea", "S3 Trio64 no-line buffer hack"},
		{"Desactivar corrección gamma", "Disable Gamma Correction"},
		{"Activado (barrido simple)", "On (single-scan)"},
		{"Activado (barrido doble cuando corresponda)", "On (double-scan when applicable)"},
		{"Ajustado a 4:3 (barrido simple)", "Padded to 4:3 (single-scan)"},
		{"Ajustado a 4:3 (barrido doble cuando corresponda)", "Padded to 4:3 (double-scan when applicable)"},
		{"Estirar la imagen para llenar la ventana", "Stretch the display to fill the window"},
		{"Automático (según el tipo de Sound Blaster)", "Auto (based on the SoundBlaster type)"},
		{"Puerto", "Port"}, {"Interrupción", "IRQ"}, {"DMA de 8 bits", "8-Bit DMA"}, {"DMA de 16 bits", "16-bit DMA"},
		{"VOLVER A SOFI UI", "BACK TO SOFI UI"},
		{"Entrada", "Input"},
		{"Rendimiento", "Performance"},
		{"Sistema", "System"},
		{"Ajustes generales (estados guardados, menú inicial y FPS fijos).", "General settings (save states, start menu, fixed FPS)."},
		{"Ajustes generales (atajos, menú inicial y FPS fijos).", "General settings (hotkeys, start menu, fixed FPS)."},
		{"Ajustes de teclado, ratón y joystick.", "Keyboard, mouse and joystick settings."},
		{"Ajusta el rendimiento de la CPU emulada.", "Adjust the performance of the emulated CPU."},
		{"Ajustes de la tarjeta gráfica emulada y la relación de aspecto.", "Settings for the emulated graphics card and aspect ratio."},
		{"Otros ajustes de emulación de hardware: memoria RAM, CPU y sistema operativo.", "Other hardware emulation settings for RAM, CPU and OS."},
		{"Ajustes de MIDI, Sound Blaster y otros dispositivos de audio.", "MIDI, SoundBlaster and other audio settings."},
		{"Modificador de atajos", "Hotkey Modifier"},
		{"Define qué teclas modificadoras hay que mantener pulsadas para usar los atajos.", "Set which modifier keys need to be held to use hotkeys."},
		{"Modo de avance rápido/cámara lenta", "Fast Forward/Slow Motion Mode"},
		{"Define si el avance rápido y la cámara lenta se activan conmutando o manteniendo una tecla.", "Set if fast forward and slow motion is a toggle or hold."},
		{"Mantener pulsado", "Hold"},
		{"Límite de avance rápido", "Fast Forward Limit"},
		{"Define el límite de velocidad del avance rápido.", "Set the limit of fast forwarding."},
		{"Lo más rápido posible", "As fast as possible"},
		{"Velocidad de cámara lenta", "Slow Motion Rate"},
		{"Define la velocidad mientras la cámara lenta está activa.", "Set the speed while slow motion is active."},
		{"Activar siempre los atajos del sistema", "Always Enable System Hotkeys"},
		{"Agregar ejecutable...", "Add executable..."}, {"Agregar SETUP...", "Add SETUP..."},
		{"Ejecutar SETUP", "Run SETUP"}, {"Eliminar perfil...", "Delete profile..."},
		{"No se pudieron guardar los cambios de esta tarjeta.", "Could not save changes for this card."},
		{"Valores predeterminados restaurados. Presioná GUARDAR para conservarlos.", "Defaults restored. Press SAVE to keep them."},
		{"No se pudo leer el archivo seleccionado.", "Could not read the selected file."},
		{"El archivo no es una imagen válida o no se pudo decodificar.", "The file is not a valid image or could not be decoded."},
		{"No se pudo optimizar la imagen por debajo de 300 KB.", "Could not optimize the image to under 300 KB."},
		{"No se pudo convertir la ruta de la imagen.", "Could not convert the image path."},
		{"No se pudo abrir la copia guardada de la imagen.", "Could not open the saved image copy."},
		{"No se pudo decodificar la copia optimizada.", "Could not decode the optimized copy."},
		{"No se pudieron inicializar las funciones gráficas para mostrar la imagen.", "Could not initialize graphics functions to display the image."},
		{"No se pudo crear la textura de la imagen.", "Could not create the image texture."},
		{"Imagen cargada correctamente.", "Image loaded successfully."},
		{"Primero seleccioná una tarjeta.", "Select a card first."},
		{"No se pudo abrir el selector de archivos de Windows.", "Could not open the Windows file picker."},
		{"No se seleccionó ningún archivo.", "No file was selected."},
		{"No se pudo convertir la carpeta de datos del programa.", "Could not convert the application data folder."},
		{"No se pudo eliminar el perfil de la biblioteca.", "Could not delete the profile from the library."},
		{"Perfil eliminado de SOFIA-Pure.", "Profile deleted from SOFIA-Pure."},
		{"No se pudo guardar el nuevo orden de las tarjetas.", "Could not save the new card order."},
		{"Perfil creado y guardado en la biblioteca.", "Profile created and saved to the library."},
		{"No se pudo guardar el perfil. Revisá la carpeta DOSBoxPure.", "Could not save the profile. Check the DOSBoxPure folder."},
		{"No hay juegos con ejecutable disponibles para JUGAR YA.", "No games with an executable are available for PLAY NOW."},
		{"Perfil completo guardado para este juego.", "Complete profile saved for this game."},
		{"No se pudo guardar el perfil del juego.", "Could not save the game profile."},
		{"IMAGEN", "IMAGE"}, {"PROPIEDADES DEL JUEGO", "GAME PROPERTIES"},
		{"CAMBIOS SIN GUARDAR", "UNSAVED CHANGES"}, {"GUARDAR", "SAVE"},
		{"RESTABLECER", "RESET"}, {"CANCELAR", "CANCEL"},

		{"Define si ALT+F4 (Salir) y ALT+Enter (Pantalla completa) funcionan incluso durante un juego.", "Set if ALT+F4 (Quit) and ALT+Enter (Full Screen) are handled even while a game is running."},
		{"Abrir menú con el botón central del ratón", "Middle Mouse Button Open Menu"},
		{"Si está activado, el botón central del ratón abre o cierra el menú en pantalla.", "If enabled the middle mouse button will open/close the On-Screen Menu."},
		{"Estado inicial del bloqueo del ratón", "Mouse Lock Default Status"},
		{"Sensibilidad del ratón", "Mouse Sensitivity"},
		{"Ajusta la velocidad general del cursor del ratón.", "Sets the overall mouse cursor movement speed."},
		{"Forzar FPS de salida", "Force Output FPS"},
		{"Activa esta opción para fijar la frecuencia de salida. Prueba 60 FPS si aparecen cortes de imagen o problemas de sincronización vertical.", "Enable this to force output at a fixed rate. Try 60 FPS if you encounter screen tearing or vsync issues."},
		{"A frecuencias menores se omitirán fotogramas y a frecuencias mayores se duplicarán.", "Output will have frames skipped at lower rates and frames duplicated at higher rates."},
		{"Compatibilidad con estados guardados", "Save States Support"},
		{"Pruébala en cada juego antes de usarla. Algunos juegos complejos de la última época de DOS pueden presentar problemas.", "Make sure to test it in each game before using it. Complex late era DOS games might have problems."},
		{"Los estados guardados con otros ajustes de vídeo, CPU o memoria no se podrán cargar.", "Be aware that states saved with different video, CPU or memory settings are not loadable."},
		{"Activar estados guardados", "Enable save states"},
		{"Activar estados guardados con rebobinado", "Enable save states with rewind"},
		{"Avanzado > Usar modo estricto", "Advanced > Use Strict Mode"},
		{"Desactiva la línea de comandos, la ejecución de sistemas operativos instalados y el uso de archivos .BAT/.COM/.EXE/DOS.YML desde la partida guardada.", "Disable the command line, running installed operating systems and using .BAT/.COM/.EXE/DOS.YML files from the save game."},
		{"Avanzado > Carga de dosbox.conf", "Advanced > Loading of dosbox.conf"},
		{"DOSBox Pure está pensado para configurarse mediante las opciones del núcleo, pero también permite cargar archivos .conf antiguos.", "DOSBox Pure is meant to be configured via core options but optionally supports loading of legacy .conf files."},
		{"Compatibilidad con .conf desactivada (predeterminado)", "Disabled conf support (default)"},
		{"Buscar 'dosbox.conf' en el contenido cargado (ZIP o carpeta)", "Try 'dosbox.conf' in the loaded content (ZIP or folder)"},
		{"Buscar un archivo .conf con el mismo nombre que el contenido cargado (junto al ZIP o la carpeta)", "Try '.conf' with same name as loaded content (next to ZIP or folder)"},
		{"Avanzado > Menú inicial", "Advanced > Start Menu"},
		{"Define el comportamiento del menú inicial antes y después de ejecutar un juego.", "Set the behavior of the start menu before and after launching a game."},
		{"También puedes forzar su apertura manteniendo SHIFT o L2/R2 al seleccionar «Reiniciar».", "You can also force it to open by holding shift or L2/R2 when selecting 'Restart'."},
		{"Mostrar al iniciar y al terminar el juego (predeterminado)", "Show at start, show again after game ends (default)"},
		{"Mostrar al iniciar y salir del emulador 5 segundos después de terminar el juego iniciado automáticamente", "Show at start, exit emulator 5 seconds after auto started game ends"},
		{"Mostrar al iniciar y salir del emulador 3 segundos después de terminar el juego iniciado automáticamente", "Show at start, exit emulator 3 seconds after auto started game ends"},
		{"Mostrar al iniciar y salir del emulador inmediatamente después de terminar el juego iniciado automáticamente", "Show at start, exit emulator immediately after auto started game ends"},
		{"Ignorar el inicio automático y mostrar siempre el menú al iniciar y al terminar el juego", "Ignore auto start setting, always show menu on startup and after game ends"},
		{"Avanzado > Transparencia del menú", "Advanced > Menu Transparency"},
		{"Ajusta la transparencia del menú y del teclado en pantalla.", "Set the transparency level of the Menu and the On-Screen Keyboard."},
		{"Usar L3 para mostrar el menú", "Use L3 Button to Show Menu"},
		{"Asigna siempre el botón L3 del control para mostrar el menú, cambiar CD/discos y usar el teclado en pantalla.", "Always bind the L3 controller button to show the menu to swap CDs/Disks and use the On-Screen Keyboard."},
		{"Activado (mostrar menú por defecto)", "On (Default to Menu)"},
		{"Activado (mostrar teclado en pantalla por defecto)", "On (Default to On-Screen Keyboard)"},
		{"Activado (solo teclado en pantalla durante el juego)", "On (Only On-Screen Keyboard While in Game)"},
		{"Modo de entrada del ratón", "Mouse Input Mode"},
		{"Puedes desactivar la entrada del ratón o la pantalla táctil (el ratón emulado mediante el control seguirá funcionando).", "You can disable input handling from a mouse or a touchscreen (emulated mouse through joypad will still work)."},
		{"En modo panel táctil, arrastra para mover, toca para hacer clic, toca con dos dedos para hacer clic derecho y mantén pulsado para arrastrar.", "In touchpad mode use drag to move, tap to click, two finger tap to right-click and press-and-hold to drag"},
		{"Modo panel táctil (predeterminado; consulta la descripción, ideal para pantallas táctiles)", "Touchpad mode (default, see description, best for touch screens)"},
		{"Automático (virtual o directo)", "Auto (virtual or direct)"},
		{"Movimiento virtual del ratón", "Virtual mouse movement"},
		{"Control directo del ratón (no compatible con todos los juegos)", "Direct controlled mouse (not supported by all games)"},
		{"Desactivado (ignorar entradas del ratón)", "Off (ignore mouse inputs)"},
		{"Asignar la rueda del ratón a teclas", "Bind Mouse Wheel To Key"},
		{"Asigna el movimiento arriba y abajo de la rueda del ratón a dos teclas para usarlo en juegos de DOS.", "Bind mouse wheel up and down to two keyboard keys to be able to use it in DOS games."},
		{"Desactivar", "Disable"},
		{"Avanzado > Sensibilidad horizontal del ratón", "Advanced > Horizontal Mouse Sensitivity"},
		{"Prueba este valor si el ratón se mueve demasiado rápido o lento hacia los lados. También permite desactivar un eje.", "Experiment with this value if the mouse is too fast/slow moving left/right. Also allows disabling one axis."},
		{"Desactivar movimiento horizontal", "Disable Horizontal Movement"},
		{"Desactivar movimiento vertical", "Disable Vertical Movement"},
		{"Avanzado > Entradas de la rueda de acciones", "Advanced > Action Wheel Inputs"},
		{"Define qué entradas controlan la rueda de acciones.", "Sets which inputs control the action wheel."},
		{"Palanca derecha, cruceta y ratón (predeterminado)", "Right Stick, D-Pad, Mouse (Default)"},
		{"Palanca derecha y cruceta", "Right Stick, D-Pad"},
		{"Palanca derecha y ratón", "Right Stick, Mouse"},
		{"Palanca derecha", "Right Stick"},
		{"Ambas palancas, cruceta y ratón", "Both Sticks, D-Pad, Mouse"},
		{"Ambas palancas y cruceta", "Both Sticks, D-Pad"},
		{"Ambas palancas y ratón", "Both Sticks, Mouse"},
		{"Ambas palancas", "Both Sticks"},
		{"Palanca izquierda, cruceta y ratón", "Left Stick, D-Pad, Mouse"},
		{"Palanca izquierda y cruceta", "Left Stick, D-Pad"},
		{"Palanca izquierda y ratón", "Left Stick, Mouse"},
		{"Palanca izquierda", "Left Stick"},
		{"Cruceta y ratón", "D-Pad, Mouse"},
		{"Cruceta", "D-Pad"},
		{"Ratón", "Mouse"},
		{"Avanzado > Asignaciones automáticas del control", "Advanced > Automatic Game Pad Mappings"},
		{"DOSBox Pure puede aplicar automáticamente una configuración de controles cuando detecta un juego.", "DOSBox Pure can automatically apply a gamepad control mapping scheme when it detects a game."},
		{"Estas asignaciones de botones son proporcionadas por el proyecto Keyb2Joypad (de Jemy Murphy y bigjim).", "These button mappings are provided by the Keyb2Joypad Project (by Jemy Murphy and bigjim)."},
		{"Activado (predeterminado)", "On (default)"},
		{"Activar con aviso al detectar un juego", "Enable with notification on game detection"},
		{"Avanzado > Distribución del teclado", "Advanced > Keyboard Layout"},
		{"Selecciona la distribución del teclado (no modifica el teclado en pantalla).", "Select the keyboard layout (will not change the On-Screen Keyboard)."},
		{"Estados Unidos (predeterminado)", "US (default)"},
		{"Bélgica", "Belgium"},
		{"Brasil", "Brazil"},
		{"Croacia", "Croatia"},
		{"República Checa", "Czech Republic"},
		{"Dinamarca", "Denmark"},
		{"Finlandia", "Finland"},
		{"Francia", "France"},
		{"Alemania", "Germany"},
		{"Grecia", "Greece"},
		{"Hungría", "Hungary"},
		{"Islandia", "Iceland"},
		{"Italia", "Italy"},
		{"Países Bajos", "Netherlands"},
		{"Noruega", "Norway"},
		{"Polonia", "Poland"},
		{"Rusia", "Russia"},
		{"Eslovaquia", "Slovakia"},
		{"Eslovenia", "Slovenia"},
		{"España", "Spain"},
		{"Suecia", "Sweden"},
		{"Suiza (alemán)", "Switzerland (German)"},
		{"Suiza (francés)", "Switzerland (French)"},
		{"Turquía", "Turkey"},
		{"Avanzado > Zona muerta analógica del joystick", "Advanced > Joystick Analog Deadzone"},
		{"Define la zona muerta de las palancas analógicas del joystick. Puede eliminar movimientos involuntarios causados por una calibración incorrecta.", "Set the deadzone of the joystick analog sticks. May be used to eliminate drift caused by poorly calibrated joystick hardware."},
		{"Avanzado > Activar intervalos temporizados del joystick", "Advanced > Enable Joystick Timed Intervals"},
		{"Activa intervalos temporizados para los ejes del joystick. Prueba esta opción si el joystick presenta deriva.", "Enable timed intervals for joystick axes. Experiment with this option if your joystick drifts."},
		{"Rendimiento bruto que DOSBox intentará emular.", "The raw performance that DOSBox will try to emulate."},
		{"AUTO: DOSBox intentará detectar las necesidades de rendimiento (predeterminado)", "AUTO - DOSBox will try to detect performance needs (default)"},
		{"MAX: emular tantas instrucciones como sea posible", "MAX - Emulate as many instructions as possible"},
		{"Sin límite", "Unlimited"},
		{"Detallado > Rendimiento máximo emulado", "Detailed > Maximum Emulated Performance"},
		{"Con la velocidad dinámica de CPU (AUTO o MAX), define el nivel máximo de rendimiento emulado.", "With dynamic CPU speed (AUTO or MAX above), the maximum emulated performance level."},
		{"Detallado > Escala de rendimiento", "Detailed > Performance Scale"},
		{"Ajusta con precisión el rendimiento emulado según tus necesidades.", "Fine tune the emulated performance for specific needs."},
		{"Detallado > Limitar uso de CPU", "Detailed > Limit CPU Usage"},
		{"Al emular DOS a la máxima velocidad posible, define cuánto tiempo por fotograma puede utilizar la emulación.", "When emulating DOS as fast as possible, how much time per frame should be used by the emulation."},
		{"Reduce este valor si el dispositivo se calienta durante el uso.", "Lower this if your device becomes hot while using it."},
		{"Avanzado > Mostrar estadísticas de rendimiento", "Advanced > Show Performance Statistics"},
		{"Activa esta opción para mostrar estadísticas de rendimiento y fotogramas por segundo, y comprobar si la emulación funciona a velocidad completa.", "Enable this to show statistics about performance and framerate and check if emulation is running at full speed."},
		{"Sencillo", "Simple"},
		{"Información detallada", "Detailed information"},
		{"Tipo de chip gráfico que emulará DOSBox.", "The type of graphics chip that DOSBox will emulate."},
		{"SVGA (Super Video Graphics Array, predeterminado)", "SVGA (Super Video Graphics Array) (default)"},
		{"Hercules (tarjeta gráfica Hercules)", "Hercules (Hercules Graphics Card)"},
		{"Variante CGA que se emulará.", "The CGA variation that is being emulated."},
		{"Modelo temprano, modo compuesto automático (predeterminado)", "Early model, composite mode auto (default)"},
		{"Esquema de color para la emulación Hercules.", "The color scheme for Hercules emulation."},
		{"Blanco y negro (predeterminado)", "Black & white (default)"},
		{"Variante SVGA que se emulará. Prueba a cambiarla si aparecen errores gráficos.", "The SVGA variation that is being emulated. Try changing this if you encounter graphical glitches."},
		{"S3 Trio64 (predeterminado)", "S3 Trio64 (default)"},
		{"S3 Trio64 sin búfer de líneas (reduce el parpadeo en algunos juegos)", "S3 Trio64 no-line buffer hack (reduces flickering in some games)"},
		{"Cantidad de memoria disponible para la tarjeta SVGA emulada.", "The amount of memory available to the emulated SVGA card."},
		{"2 MB (predeterminado)", "2MB (default)"},
		{"8 MB (no siempre reconocidos)", "8MB (not always recognized)"},
		{"Activa la compatibilidad con juegos que utilizan la aceleradora 3D Voodoo.", "Enables certain games with support for the Voodoo 3D accelerator."},
		{"Activada: 8 MB de memoria (predeterminado)", "Enabled - 8MB memory (default)"},
		{"Activada: 12 MB de memoria, textura dual", "Enabled - 12MB memory, Dual Texture"},
		{"Activada: 4 MB de memoria, solo baja resolución", "Enabled - 4MB memory, Low Resolution Only"},
		{"Opciones para ajustar el comportamiento de la emulación 3dfx.", "Options to tweak the behavior of the 3dfx emulation."},
		{"Cambiar a OpenGL requiere reiniciar.", "Switching to OpenGL requires a restart."},
		{"Si OpenGL está disponible, se utilizará la aceleración 3D del equipo anfitrión, lo que puede acelerar mucho el renderizado 3D.", "If OpenGL is available, host-side 3D acceleration is used which can make 3D rendering much faster."},
		{"El modo automático utilizará OpenGL si es el controlador de vídeo activo en la interfaz.", "Auto will use OpenGL if it is the active video driver in the frontend."},
		{"Automático (predeterminado)", "Auto (default)"},
		{"Aumenta la resolución nativa de la imagen renderizada.", "Increase the native resolution of the rendered image."},
		{"Cambia el brillo de la imagen 3dfx.", "Change brightness of rendered 3dfx output."},
		{"Elige cómo adaptar la imagen del juego a la ventana o pantalla completa. El escalado entero mantiene todos los píxeles del mismo tamaño, pero puede añadir bordes.", "Choose how to scale the game display to the window/fullscreen resolution. Integer scaling will enforce all pixels to be the same size but may add a border."},
		{"Activa el efecto de filtro CRT en la pantalla (funciona mejor con resoluciones altas y sin escalado entero).", "Enable CRT filter effect on displayed screen (works best on high resolution displays and without integer scaling)."},
		{"Solo líneas de escaneo", "Only Scanlines"},
		{"Intensidad de líneas de escaneo CRT", "CRT Filter Scanline Intensity"},
		{"Espacios más suaves", "Weaker gaps"},
		{"Espacios débiles", "Weak gaps"},
		{"Muy intensa", "Very Strong"},
		{"Intensa", "Strong"},
		{"Ajusta la relación de aspecto para aproximar la imagen de un monitor CRT (funciona mejor con resoluciones altas y sin escalado entero).", "Adjust the aspect ratio to approximate what a CRT monitor would display (works best on high resolution displays and without integer scaling)."},
		{"Activado (doble barrido cuando corresponda)", "On (double-scan when applicable)"},
		{"Ajustar a 4:3 (barrido simple)", "Padded to 4:3 (single-scan)"},
		{"Ajustar a 4:3 (doble barrido cuando corresponda)", "Padded to 4:3 (double-scan when applicable)"},
		{"Estirar la imagen para llenar la ventana, ignorando su relación de aspecto", "Stretch the display to fill the window, ignoring any content aspect ratio"},
		{"Tamaño del borde de overscan", "Overscan Border Size"},
		{"Muestra un borde alrededor de la imagen. Algunos juegos utilizan su color para transmitir información.", "When enabled, show a border around the display. Some games use the color of the border to convey information."},
		{"Cantidad de memoria (alta) disponible en la máquina emulada. También puedes desactivar la memoria extendida (EMS/XMS).", "The amount of (high) memory that the emulated machine has. You can also disable extended memory (EMS/XMS)."},
		{"No se recomienda superar el valor predeterminado debido a incompatibilidades con algunos juegos y aplicaciones.", "Using more than the default is not recommended, due to incompatibility with certain games and applications."},
		{"Desactivar memoria extendida (sin EMS/XMS)", "Disable extended memory (no EMS/XMS)"},
		{"Tipo de módem emulado en COM1 para juego en red. Con el módem telefónico, uno de los equipos debe marcar cualquier número para conectarse.", "Type of emulated modem on COM1 for netplay. With the dial-up modem, one side needs to dial any number to connect."},
		{"Módem nulo (serie directa)", "Null Modem (Direct Serial)"},
		{"Módem telefónico (estándar Hayes)", "Dial-Up Modem (Hayes Standard)"},
		{"Tipo de CPU emulada. Automático es la opción más rápida.", "Emulated CPU type. Auto is the fastest choice."},
		{"Juegos que requieren seleccionar un tipo de CPU específico:", "Games that require specific CPU type selection:"},
		{"Automático: conjunto mixto de instrucciones con máximo rendimiento y compatibilidad", "Auto - Mixed feature set with maximum performance and compatibility"},
		{"386: instrucciones 386 con acceso rápido a memoria", "386 - 386 instruction with fast memory access"},
		{"386 (lento): conjunto de instrucciones 386 con comprobaciones de privilegios de memoria", "386 (slow) - 386 instruction set with memory privilege checks"},
		{"386 (precarga): conjunto de instrucciones 386 con emulación de cola de precarga", "386 (prefetch) - 386 instruction set with prefetch queue emulation"},
		{"486 (lento): conjunto de instrucciones 486 con comprobaciones de privilegios de memoria", "486 (slow) - 486 instruction set with memory privilege checks"},
		{"Pentium (lento): conjunto de instrucciones 586 con comprobaciones de privilegios de memoria", "Pentium (slow) - 586 instruction set with memory privilege checks"},
		{"Pentium MMX (lento): conjunto de instrucciones 586 con extensión MMX", "Pentium MMX (slow) - 586 instruction set with MMX extension"},
		{"Avanzado > Núcleo de CPU", "Advanced > CPU Core"},
		{"Método de emulación utilizado por el núcleo de CPU de DOSBox.", "Emulation method (DOSBox CPU core) used."},
		{"Automático: los juegos en modo real usan normal y los de modo protegido usan dinámico", "Auto - Real-mode games use normal, protected-mode games use dynamic"},
		{"Dinámico: recompilación dinámica (rápido, implementación dynamic_x86)", "Dynamic - Dynamic recompilation (fast, using dynamic_x86 implementation)"},
		{"Dinámico: recompilación dinámica (rápido, implementación dynrec)", "Dynamic - Dynamic recompilation (fast, using dynrec implementation)"},
		{"Normal (intérprete)", "Normal (interpreter)"},
		{"Simple (intérprete optimizado para juegos antiguos en modo real)", "Simple (interpreter optimized for old real-mode games)"},
		{"Avanzado > Modificaciones del disco del sistema (requiere reinicio)", "Advanced > OS Disk Modifications (restart required)"},
		{"Al ejecutar un sistema operativo instalado, los cambios en la unidad C: se aplican por defecto a la imagen de disco.", "When running an installed operating system, modifications to the C: drive will be made on the disk image by default."},
		{"La opción «Descartar» permite cerrar el contenido en cualquier momento sin riesgo de dañar el sistema de archivos o el registro.", "Setting it to 'Discard' allows the content to be closed any time without worry of file system or registry corruption."},
		{"Al usar «Guardar diferencias por contenido», la imagen de disco no debe modificarse de nuevo; de lo contrario, las diferencias guardadas dejarán de ser utilizables.", "When using 'Save Difference Per Content' the disk image must never be modified again, otherwise existing differences become unusable."},
		{"Conservar (predeterminado)", "Keep (default)"},
		{"Descartar", "Discard"},
		{"Guardar diferencias por contenido", "Save Difference Per Content"},
		{"Avanzado > Espacio libre en D: del sistema (requiere reinicio)", "Advanced > Free Space on D: in OS (restart required)"},
		{"Controla la cantidad de espacio libre disponible en la unidad D: al ejecutar un sistema operativo instalado.", "Controls the amount of free space available on the D: drive when running an installed operating system."},
		{"Si el tamaño total de la unidad D: (datos + espacio libre) supera los 2 GB, no podrá utilizarse en versiones anteriores de Windows 95.", "If the total size of the D: drive (data + free space) exceeds 2 GB, it can't be used in earlier versions of Windows 95."},
		{"ADVERTENCIA: los archivos de guardado dependen de este ajuste. Si lo cambias, todos los cambios existentes en la unidad D: dejarán de estar visibles.", "WARNING: Created save files are tied to this setting, so changing this will hide all existing D: drive changes."},
		{"Desactivar disco duro D: (usar solo CD-ROM)", "Disable D: Hard Disk (use only CD-ROM)"},
		{"Avanzado > Forzar núcleo normal en el sistema operativo", "Advanced > Force Normal Core in OS"},
		{"El núcleo normal puede ser más estable al ejecutar un sistema operativo instalado.", "The normal core can be more stable when running an installed operating system."},
		{"Puedes activar o desactivar esta opción para evitar bloqueos.", "This can be toggled on and off to navigate around crashes."},
		{"Frecuencia de muestreo de audio (requiere reinicio)", "Audio Sample Rate (restart required)"},
		{"Debe coincidir con la frecuencia de salida de audio (Hz) configurada en la interfaz.", "This should match the frontend audio output rate (Hz) setting."},
		{"Si se configura demasiado baja, pueden producirse cortes de audio. Este valor corresponde al procesamiento interno; la latencia percibida será mayor.", "If set too low, audio dropouts can occur. Value is for internal processing and the actually perceived latency will be higher."},
		{"Ajustes de Sound Blaster", "SoundBlaster Settings"},
		{"Define la dirección, la interrupción y los canales DMA de 8 y 16 bits.", "Set the address, interrupt, low 8-bit and high 16-bit DMA."},
		{"Selecciona el archivo SoundFont .SF2, el archivo .ROM o la interfaz utilizada para la salida MIDI.", "Select the .SF2 SoundFont file, .ROM file or interface used for MIDI output."},
		{"Para añadir SoundFonts o archivos ROM, cópialos en la carpeta 'system' de la interfaz.", "To add SoundFonts or ROM files, copy them into the 'system' directory of the frontend."},
		{"Para utilizar el controlador MIDI de la interfaz, asegúrate de que esté configurado correctamente.", "To use the frontend MIDI driver, make sure it's set up correctly."},
		{"Volumen > Sound Blaster", "Volume > Sound Blaster"},
		{"Ajusta el volumen de salida de Sound Blaster (incluidos Creative Music System y GameBlaster).", "Sets the volume of Sound Blaster output (including Creative Music System / GameBlaster)."},
		{"Volumen > Sintetizador MIDI", "Volume > MIDI Synthesizer"},
		{"Ajusta el volumen de la salida MIDI (SoundFont o MT-32).", "Sets the volume of MIDI output (SoundFont or MT-32)."},
		{"Volumen > AdLib", "Volume > Adlib"},
		{"Ajusta el volumen de la música AdLib (FM/OPL).", "Sets the volume of Adlib music (FM/OPL)."},
		{"Volumen > Altavoz del PC", "Volume > PC-Speaker"},
		{"Ajusta el volumen del altavoz del PC.", "Sets the volume of the PC-Speaker."},
		{"Volumen > Audio de CD-ROM", "Volume > CD-ROM Audio"},
		{"Ajusta el volumen de audio del CD-ROM.", "Sets the volume of CD-ROM Audio output."},
		{"Volumen > Otros dispositivos", "Volume > Other Devices"},
		{"Ajusta el volumen de Tandy Sound System, Gravis Ultrasound y Disney Sound Source.", "Sets the volume of Tandy Sound System, Gravis Ultra Sound output and Disney Sound Source."},
		{"Avanzado > Tipo de Sound Blaster", "Advanced > SoundBlaster Type"},
		{"Tipo de tarjeta Sound Blaster emulada.", "Type of emulated SoundBlaster card."},
		{"Sound Blaster 16 (predeterminado)", "SoundBlaster 16 (default)"},
		{"Sound Blaster Pro 2", "SoundBlaster Pro 2"},
		{"Sound Blaster Pro", "SoundBlaster Pro"},
		{"Sound Blaster 2.0", "SoundBlaster 2.0"},
		{"Sound Blaster 1.0", "SoundBlaster 1.0"},
		{"Game Blaster", "GameBlaster"},
		{"Avanzado > Modo AdLib/FM de Sound Blaster", "Advanced > SoundBlaster Adlib/FM Mode"},
		{"Modo de síntesis FM emulado de Sound Blaster. Todos los modos son compatibles con AdLib, excepto CMS.", "The SoundBlaster emulated FM synth mode. All modes are Adlib compatible except CMS."},
		{"Automático (según el tipo de Sound Blaster, predeterminado)", "Auto (select based on the SoundBlaster type) (default)"},
		{"CMS (Creative Music System / Game Blaster)", "CMS (Creative Music System / GameBlaster)"},
		{"Doble OPL-2 (utilizado por Sound Blaster Pro 1.0 para sonido estéreo)", "Dual OPL-2 (Dual OPL-2 used by SoundBlaster Pro 1.0 for stereo sound)"},
		{"Avanzado > Proveedor AdLib de Sound Blaster", "Advanced > SoundBlaster Adlib Provider"},
		{"Proveedor de la emulación AdLib. El predeterminado ofrece buena calidad y requiere pocos recursos.", "Provider for the Adlib emulation. Default has good quality and low performance requirements."},
		{"Nuked OPL3 de alta calidad", "High quality Nuked OPL3"},
		{"Avanzado > Activar Gravis Ultrasound (requiere reinicio)", "Advanced > Enable Gravis Ultrasound (restart required)"},
		{"Activa la emulación Gravis Ultrasound. Los ajustes están fijados en puerto 0x240, IRQ 5 y DMA 3.", "Enable Gravis Ultrasound emulation. Settings are fixed at port 0x240, IRQ 5, DMA 3."},
		{"Avanzado > Activar dispositivo de sonido Tandy (requiere reinicio)", "Advanced > Enable Tandy Sound Device (restart required)"},
		{"Activa la emulación del dispositivo de sonido Tandy incluso si no se emula el adaptador gráfico Tandy.", "Enable Tandy Sound Device emulation even when running without Tandy Graphics Adapter emulation."},
		{"Avanzado > Intercambiar canales estéreo", "Advanced > Swap Stereo Channels"},
		{"Intercambia los canales de audio izquierdo y derecho.", "Swap the left and the right audio channel."},
		{"F1  Pausa  |  F2  Cámara lenta  |  F3  Avance rápido", "F1  Pause  |  F2  Slow Motion  |  F3  Fast Forward"},
		{"F5  Guardado rápido  |  F7  Pantalla completa  |  F9  Carga rápida", "F5  Quick Save  |  F7  Fullscreen  |  F9  Quick Load"},
		{"MIDI SIGUIENTE: Scroll Lock  |  Modificador de atajo + F12", "MIDI NEXT: Scroll Lock  |  Hotkey Modifier + F12"},
		{"SOFI Win3x Language", "SOFI Win3x Language"},
		{"Tipo de mouse", "Mouse Type"},
		{"SoundBlaster 16 (predeterminado)", "SoundBlaster 16 (default)"},
		{"SoundBlaster AWE32 / EMU8000", "SoundBlaster AWE32 / EMU8000"},
		{"Auto (based on SoundBlaster type)", "Automático (según el tipo de Sound Blaster)"},
		{"CMS (Creative Music System / GameBlaster)", "CMS (Creative Music System / GameBlaster)"},
		{"High quality Nuked OPL3", "Nuked OPL3 de alta calidad"},
		{"Off (default)", "Desactivado (predeterminado)"},
		{"On", "Activado"},
		{"Default", "Predeterminado"},
		{"Disabled", "Desactivado"},
		{"Maximum speed", "Velocidad máxima"},
		{"Toggle", "Alternar"},
		{"Hold", "Mantener"},
		{"None", "Ninguno"},
	};
	if (!text) return "";
	for (int i = 0; i < IM_ARRAYSIZE(translations); ++i)
	{
		if (!strcmp(text, translations[i].spanish)) return SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? translations[i].english : translations[i].spanish);
		if (!strcmp(text, translations[i].english)) return SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? translations[i].english : translations[i].spanish);
	}
	return SofiWin3xMaybeUppercaseText(text);
}

static void SofiVideoCombo(const char* label, const char* key,
	const char* const* items, const char* const* values, int count, const char* defaultValue,
	bool labelLeft = false)
{
	int selected = 0;
	{
		mtxCoreOptions.Lock();
		const char* active = GetSetting(key, defaultValue);
		for (int i = 0; i < count; ++i)
			if (!strcmp(active ? active : defaultValue, values[i])) { selected = i; break; }
		mtxCoreOptions.Unlock();
	}
	std::vector<const char*> translatedItems;
	translatedItems.reserve(count);
	for (int i = 0; i < count; ++i) translatedItems.push_back(SofiTranslate(items[i]));

	if (labelLeft && SofiIsWin3xSkin(SofiSkinSelection))
	{
		ImGui::PushID(key);
		if (ImGui::BeginTable("##Win3xOSDOption", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
		{
			ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch, 1.15f);
			ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.85f);
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
			ImGui::TextWrapped("%s", SofiTranslate(label));
			ImGui::PopStyleColor();
			ImGui::TableSetColumnIndex(1);
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
			ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::BeginCombo("##Value", translatedItems[selected]))
			{
				SofiWin3xComboOpened();
				for (int i = 0; i < count; ++i)
				{
					const bool isSelected = (i == selected);
					if (SofiWin3xSoundSelectable(translatedItems[i], isSelected))
						SofiVideoSetSetting(key, values[i]);
					if (isSelected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}
			ImGui::PopStyleVar();
			ImGui::PopStyleColor(3);
			ImGui::EndTable();
		}
		ImGui::PopID();
		return;
	}

	ImGui::SetNextItemWidth(260.0f);
	if (ImGui::Combo(SofiTranslate(label), &selected, translatedItems.data(), count))
		SofiVideoSetSetting(key, values[selected]);
}



struct SofiVideoOptionDef
{
	int group;
	const char* label;
	const char* key;
	const char* const* items;
	const char* const* values;
	int count;
	const char* defaultValue;
};

static const std::vector<SofiVideoOptionDef>& SofiGetVideoOptionDefs()
{
	static const char* machineItems[] = { "SVGA (Super Video Graphics Array)", "VGA (Video Graphics Array)", "EGA (Enhanced Graphics Adapter)", "CGA (Color Graphics Adapter)", "Tandy (Tandy Graphics Adapter)", "Hercules (Hercules Graphics Card)", "PCjr" };
	static const char* machineValues[] = { "svga", "vga", "ega", "cga", "tandy", "hercules", "pcjr" };
	static const char* svgaItems[] = { "S3 Trio64", "S3 Trio64 no-line buffer hack", "S3 Trio64 VESA 1.3", "Tseng Labs ET3000", "Tseng Labs ET4000", "Paradise PVGA1A" };
	static const char* svgaValues[] = { "svga_s3", "vesa_nolfb", "vesa_oldvbe", "svga_et3000", "svga_et4000", "svga_paradise" };
	static const char* svgaMemItems[] = { "512KB", "1MB", "2MB", "3MB", "4MB", "8MB" };
	static const char* svgaMemValues[] = { "0", "1", "2", "3", "4", "8" };
	static const char* cgaItems[] = { "Early model, composite mode auto", "Early model, composite mode on", "Early model, composite mode off", "Late model, composite mode auto", "Late model, composite mode on", "Late model, composite mode off" };
	static const char* cgaValues[] = { "early_auto", "early_on", "early_off", "late_auto", "late_on", "late_off" };
	static const char* herculesItems[] = { "Black & white", "Black & amber", "Black & green" };
	static const char* herculesValues[] = { "white", "amber", "green" };
	static const char* voodooItems[] = { "Enabled - 8MB memory", "Enabled - 12MB memory, Dual Texture", "Enabled - 4MB memory, Low Resolution Only", "Disabled" };
	static const char* voodooValues[] = { "8mb", "12mb", "4mb", "off" };
	static const char* voodooPerfItems[] = { "Auto", "Hardware OpenGL", "Software Multi Threaded", "Software Multi Threaded, low quality", "Software Single Threaded, low quality", "Software Single Threaded" };
	static const char* voodooPerfValues[] = { "auto", "4", "1", "3", "2", "0" };
	static const char* voodooScaleItems[] = { "1x", "2x", "3x", "4x", "5x", "6x", "7x", "8x" };
	static const char* voodooScaleValues[] = { "1", "2", "3", "4", "5", "6", "7", "8" };
	static const char* gammaItems[] = { "-10", "-9", "-8", "-7", "-6", "-5", "-4", "-3", "-2", "-1", "None", "+1", "+2", "+3", "+4", "+5", "+6", "+7", "+8", "+9", "+10", "Disable Gamma Correction" };
	static const char* gammaValues[] = { "-10", "-9", "-8", "-7", "-6", "-5", "-4", "-3", "-2", "-1", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "999" };
	static const char* scalingItems[] = { "Sharp Scaling (default)", "Simple Scaling (nearest neighbor)", "Bilinear Scaling", "Integer Scaling", "xBRZ 4x" };
	static const char* scalingValues[] = { "default", "nearest", "bilinear", "integer", "xbrz" };
	static const char* crtItems[] = { "Off", "Only Scanlines", "TV style phosphors", "Aperture-grille phosphors", "Stretched VGA style phosphors", "VGA style phosphors" };
	static const char* crtValues[] = { "false", "1", "2", "3", "4", "5" };
	static const char* scanlineItems[] = { "No scanline gaps", "Weaker gaps", "Weak gaps", "Normal gaps", "Strong gaps", "Stronger gaps", "Strongest gaps" };
	static const char* scanlineValues[] = { "0", "1", "2", "3", "4", "5", "8" };
	static const char* blurItems[] = { "Blurry", "Smooth", "Default", "Pixely", "Sharper", "Sharpest" };
	static const char* blurValues[] = { "0", "1", "2", "3", "4", "7" };
	static const char* maskItems[] = { "Disabled", "Weak", "Default", "Strong", "Very Strong" };
	static const char* maskValues[] = { "0", "1", "2", "3", "4" };
	static const char* curveItems[] = { "Disabled", "Weak", "Default", "Strong", "Very Strong" };
	static const char* curveValues[] = { "0", "1", "2", "3", "4" };
	static const char* cornerItems[] = { "Disabled", "Weak", "Default", "Strong", "Very Strong" };
	static const char* cornerValues[] = { "0", "1", "2", "3", "4" };
	static const char* aspectItems[] = { "Off", "On (single-scan)", "On (double-scan when applicable)", "Padded to 4:3 (single-scan)", "Padded to 4:3 (double-scan when applicable)", "Stretch the display to fill the window" };
	static const char* aspectValues[] = { "false", "true", "doublescan", "padded", "padded-doublescan", "fill" };
	static const char* overscanItems[] = { "Off", "Small", "Medium", "Large" };
	static const char* overscanValues[] = { "0", "1", "2", "3" };
	static const std::vector<SofiVideoOptionDef> defs = {
		{0,"Emulated Graphics Chip (restart required)","dosbox_pure_machine",machineItems,machineValues,IM_ARRAYSIZE(machineItems),"svga"},
		{0,"SVGA Mode (restart required)","dosbox_pure_svga",svgaItems,svgaValues,IM_ARRAYSIZE(svgaItems),"svga_s3"},
		{0,"SVGA Memory (restart required)","dosbox_pure_svgamem",svgaMemItems,svgaMemValues,IM_ARRAYSIZE(svgaMemItems),"2"},
		{0,"CGA Mode","dosbox_pure_cga",cgaItems,cgaValues,IM_ARRAYSIZE(cgaItems),"early_auto"},
		{0,"Hercules Color Mode","dosbox_pure_hercules",herculesItems,herculesValues,IM_ARRAYSIZE(herculesItems),"white"},
		{1,"3dfx Voodoo Emulation","dosbox_pure_voodoo",voodooItems,voodooValues,IM_ARRAYSIZE(voodooItems),"8mb"},
		{1,"3dfx Voodoo Performance","dosbox_pure_voodoo_perf",voodooPerfItems,voodooPerfValues,IM_ARRAYSIZE(voodooPerfItems),"auto"},
		{1,"3dfx Voodoo OpenGL Scaling","dosbox_pure_voodoo_scale",voodooScaleItems,voodooScaleValues,IM_ARRAYSIZE(voodooScaleItems),"1"},
		{1,"3dfx Voodoo Gamma Correction","dosbox_pure_voodoo_gamma",gammaItems,gammaValues,IM_ARRAYSIZE(gammaItems),"-2"},
		{2,"Scaling","interface_scaling",scalingItems,scalingValues,IM_ARRAYSIZE(scalingItems),"default"},
		{2,"CRT Filter","interface_crtfilter",crtItems,crtValues,IM_ARRAYSIZE(crtItems),"false"},
		{2,"CRT Filter Scanline Intensity","interface_crtscanline",scanlineItems,scanlineValues,IM_ARRAYSIZE(scanlineItems),"2"},
		{2,"CRT Filter Blur/Sharpness","interface_crtblur",blurItems,blurValues,IM_ARRAYSIZE(blurItems),"2"},
		{2,"CRT Filter Phosphor Mask Strength","interface_crtmask",maskItems,maskValues,IM_ARRAYSIZE(maskItems),"2"},
		{2,"CRT Filter Curvature","interface_crtcurvature",curveItems,curveValues,IM_ARRAYSIZE(curveItems),"2"},
		{2,"CRT Filter Rounded Corner","interface_crtcorner",cornerItems,cornerValues,IM_ARRAYSIZE(cornerItems),"2"},
		{2,"Aspect Ratio Correction","dosbox_pure_aspect_correction",aspectItems,aspectValues,IM_ARRAYSIZE(aspectItems),"false"},
		{2,"Overscan Border Size","dosbox_pure_overscan",overscanItems,overscanValues,IM_ARRAYSIZE(overscanItems),"0"}
	};
	return defs;
}

struct SofiAudioOptionDef { int group; const char* label; const char* key; const char* const* items; const char* const* values; int count; const char* defaultValue; };
static const std::vector<SofiAudioOptionDef>& SofiGetAudioOptionDefs()
{
 static const char* latencyI[]={"10 ms","15 ms","20 ms","25 ms","30 ms","35 ms","40 ms","45 ms","50 ms","55 ms","60 ms","65 ms","70 ms","75 ms","80 ms","85 ms","90 ms","95 ms","100 ms"};
 static const char* latencyV[]={"10","15","20","25","30","35","40","45","50","55","60","65","70","75","80","85","90","95","100"};
 static const char* sbI[]={"Port 0x220, IRQ 7, 8-Bit DMA 1, 16-bit DMA 5","Port 0x220, IRQ 5, 8-Bit DMA 1, 16-bit DMA 5","Port 0x240, IRQ 7, 8-Bit DMA 1, 16-bit DMA 5","Port 0x240, IRQ 7, 8-Bit DMA 3, 16-bit DMA 7","Port 0x240, IRQ 2, 8-Bit DMA 3, 16-bit DMA 7","Port 0x240, IRQ 5, 8-Bit DMA 3, 16-bit DMA 5","Port 0x240, IRQ 5, 8-Bit DMA 1, 16-bit DMA 5","Port 0x240, IRQ 10, 8-Bit DMA 3, 16-bit DMA 7","Port 0x280, IRQ 10, 8-Bit DMA 0, 16-bit DMA 6","Port 0x280, IRQ 5, 8-Bit DMA 1, 16-bit DMA 5"};
 static const char* sbV[]={"A220 I7 D1 H5","A220 I5 D1 H5","A240 I7 D1 H5","A240 I7 D3 H7","A240 I2 D3 H7","A240 I5 D3 H5","A240 I5 D1 H5","A240 I10 D3 H7","A280 I10 D0 H6","A280 I5 D1 H5"};
 static const char* volI[]={"5%","10%","15%","20%","25%","30%","35%","40%","45%","50%","55%","60%","65%","70%","75%","80%","85%","90%","95%","100%","110%","120%","130%","140%","150%","160%","170%","180%","190%","200%","225%","250%","275%","300%","325%","350%","375%","400%","425%","450%","475%","500%"};
 static const char* volV[]={"0.05","0.1","0.15","0.2","0.25","0.3","0.35","0.4","0.45","0.5","0.55","0.6","0.65","0.7","0.75","0.8","0.85","0.9","0.95","1.0","1.1","1.2","1.3","1.4","1.5","1.6","1.7","1.8","1.9","2.0","2.25","2.5","2.75","3.0","3.25","3.5","3.75","4.0","4.25","4.5","4.75","5.0"};
 static const char* typeI[]={"SoundBlaster 16 (default)","SoundBlaster AWE32 / EMU8000","SoundBlaster Pro 2","SoundBlaster Pro","SoundBlaster 2.0","SoundBlaster 1.0","GameBlaster","none"};
 static const char* typeV[]={"sb16","awe32","sbpro2","sbpro1","sb2","sb1","gb","none"};
 static const char* fmI[]={"Auto (based on SoundBlaster type)","CMS (Creative Music System / GameBlaster)","OPL-2","Dual OPL-2","OPL-3","OPL-3 Gold","Disabled"};
 static const char* fmV[]={"auto","cms","opl2","dualopl2","opl3","opl3gold","none"};
 static const char* providerI[]={"Default","High quality Nuked OPL3"}; static const char* providerV[]={"default","nuked"};
 static const char* offOnI[]={"Off (default)","On"}; static const char* boolV[]={"false","true"};
 static const char* tandyV[]={"auto","on"};
 static const std::vector<SofiAudioOptionDef> defs={
 {0,"Audio Latency","interface_audiolatency",latencyI,latencyV,IM_ARRAYSIZE(latencyI),"25"},
 {1,"SoundBlaster Settings","dosbox_pure_sblaster_conf",sbI,sbV,IM_ARRAYSIZE(sbI),"A220 I7 D1 H5"},
 {2,"Sound Blaster","dosbox_pure_volume_sb",volI,volV,IM_ARRAYSIZE(volI),"1.0"},
 {2,"MIDI Synthesizer","dosbox_pure_volume_midi",volI,volV,IM_ARRAYSIZE(volI),"1.0"},
 {2,"Adlib","dosbox_pure_volume_adlib",volI,volV,IM_ARRAYSIZE(volI),"1.0"},
 {2,"PC-Speaker","dosbox_pure_volume_speaker",volI,volV,IM_ARRAYSIZE(volI),"1.0"},
 {2,"CD-ROM Audio","dosbox_pure_volume_cdrom",volI,volV,IM_ARRAYSIZE(volI),"1.0"},
 {2,"Other Devices","dosbox_pure_volume_other",volI,volV,IM_ARRAYSIZE(volI),"1.0"},
 {3,"SoundBlaster Type (restart required)","dosbox_pure_sblaster_type",typeI,typeV,IM_ARRAYSIZE(typeI),"sb16"},
 {3,"SoundBlaster Adlib/FM Mode","dosbox_pure_sblaster_adlib_mode",fmI,fmV,IM_ARRAYSIZE(fmI),"auto"},
 {3,"SoundBlaster Adlib Provider","dosbox_pure_sblaster_adlib_emu",providerI,providerV,IM_ARRAYSIZE(providerI),"default"},
 {3,"Enable Gravis Ultrasound (restart required)","dosbox_pure_gus",offOnI,boolV,IM_ARRAYSIZE(offOnI),"false"},
 {3,"Enable Tandy Sound Device (restart required)","dosbox_pure_tandysound",offOnI,tandyV,IM_ARRAYSIZE(offOnI),"auto"},
 {3,"Swap Stereo Channels","dosbox_pure_swapstereo",offOnI,boolV,IM_ARRAYSIZE(offOnI),"false"}};
 return defs;
}

static void SofiDrawGlobalVideoGroup(int group)
{
	const char* headings[] = { "ADAPTADORES DE VIDEO", "3DFX VOODOO", "PRESENTACIÓN DE IMAGEN" };
	ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate(headings[group]));
	for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs())
		if (def.group == group)
			SofiVideoCombo(def.label, def.key, def.items, def.values, def.count, def.defaultValue);
}

static const char* SofiWin3xVideoDescription(const char* key)
{
	const bool en = SofiIsEnglish();
	if (!strcmp(key, "dosbox_pure_machine")) return en ? "The type of graphics chip that DOSBox will emulate." : "Tipo de chip gráfico que emulará DOSBox.";
	if (!strcmp(key, "dosbox_pure_svga")) return en ? "The SVGA variation being emulated. Try changing it if you encounter graphical glitches." : "Variante SVGA que se emulará. Prueba a cambiarla si aparecen errores gráficos.";
	if (!strcmp(key, "dosbox_pure_svgamem")) return en ? "The amount of memory available to the emulated SVGA card." : "Cantidad de memoria disponible para la tarjeta SVGA emulada.";
	if (!strcmp(key, "dosbox_pure_cga")) return en ? "The CGA variation being emulated." : "Variante CGA que se emulará.";
	if (!strcmp(key, "dosbox_pure_hercules")) return en ? "The color scheme for Hercules emulation." : "Esquema de color para la emulación Hercules.";
	if (!strcmp(key, "dosbox_pure_voodoo")) return en ? "Enables games that support the 3Dfx Voodoo accelerator." : "Activa la compatibilidad con juegos que utilizan la aceleradora 3D Voodoo.";
	if (!strcmp(key, "dosbox_pure_voodoo_perf")) return en ? "Options to adjust the behavior of 3Dfx emulation." : "Opciones para ajustar el comportamiento de la emulación 3dfx.";
	if (!strcmp(key, "dosbox_pure_voodoo_scale")) return en ? "Increases the native resolution of the rendered image." : "Aumenta la resolución nativa de la imagen renderizada.";
	if (!strcmp(key, "dosbox_pure_voodoo_gamma")) return en ? "Changes the brightness of rendered 3Dfx output." : "Cambia el brillo de la imagen 3dfx.";
	if (!strcmp(key, "interface_scaling")) return en ? "Choose how to scale the game image to the window or fullscreen display." : "Elige cómo adaptar la imagen del juego a la ventana o pantalla completa.";
	if (!strcmp(key, "interface_crtfilter")) return en ? "Enables the CRT filter effect on the displayed image." : "Activa el efecto de filtro CRT en la pantalla.";
	if (!strcmp(key, "interface_crtscanline")) return en ? "Adjusts the intensity of CRT scanlines." : "Ajusta la intensidad de las líneas de escaneo CRT.";
	if (!strcmp(key, "interface_crtblur")) return en ? "Adjusts blur and sharpness in the CRT filter." : "Ajusta el desenfoque y la nitidez del filtro CRT.";
	if (!strcmp(key, "interface_crtmask")) return en ? "Adjusts the strength of the CRT phosphor mask." : "Ajusta la intensidad de la máscara de fósforo del filtro CRT.";
	if (!strcmp(key, "interface_crtcurvature")) return en ? "Adjusts the curvature of the CRT image." : "Ajusta la curvatura de la imagen CRT.";
	if (!strcmp(key, "interface_crtcorner")) return en ? "Adjusts the rounded corners of the CRT image." : "Ajusta el redondeo de las esquinas de la imagen CRT.";
	if (!strcmp(key, "dosbox_pure_aspect_correction")) return en ? "Adjusts the aspect ratio to approximate a CRT display." : "Ajusta la relación de aspecto para aproximar la imagen de un monitor CRT.";
	if (!strcmp(key, "dosbox_pure_overscan")) return en ? "Shows a border around the image. Some games use its color to convey information." : "Muestra un borde alrededor de la imagen. Algunos juegos utilizan su color para transmitir información.";
	return "";
}

static void SofiDrawWin3xVideoCombo(const SofiVideoOptionDef& def, bool disabled = false)
{
	int selected = 0;
	mtxCoreOptions.Lock();
	const char* active = GetSetting(def.key, def.defaultValue);
	for (int i = 0; i < def.count; ++i)
		if (!strcmp(active ? active : def.defaultValue, def.values[i])) { selected = i; break; }
	mtxCoreOptions.Unlock();

	std::vector<const char*> translatedItems;
	translatedItems.reserve(def.count);
	for (int i = 0; i < def.count; ++i) translatedItems.push_back(SofiTranslate(def.items[i]));

	ImGui::BeginDisabled(disabled);
	const ImVec4 textColor = disabled ? ImVec4(0.45f, 0.45f, 0.45f, 1.0f) : ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
	const ImVec4 frameColor = disabled ? ImVec4(0.82f, 0.82f, 0.82f, 1.0f) : ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
	ImGui::PushStyleColor(ImGuiCol_Text, textColor);
	ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, disabled ? 0.45f : 1.0f));
	ImGui::PushStyleColor(ImGuiCol_FrameBg, frameColor);
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, disabled ? frameColor : ImVec4(0.91f, 0.94f, 0.98f, 1.0f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, disabled ? frameColor : ImVec4(0.86f, 0.90f, 0.96f, 1.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
	ImGui::PushID(def.key);
	if (ImGui::BeginCombo("##Win3xVideoValue", translatedItems[selected]))
	{
		SofiWin3xComboOpened();
		for (int i = 0; i < def.count; ++i)
		{
			const bool isSelected = (i == selected);
			if (SofiWin3xSoundSelectable(translatedItems[i], isSelected))
				SofiVideoSetSetting(def.key, def.values[i]);
			if (isSelected) ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
	ImGui::PopID();
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(5);
	ImGui::EndDisabled();
}

static void SofiDrawWin3xVideoGroup(int group)
{
	const char* headings[] = { "ADAPTADORES DE VIDEO", "3DFX VOODOO", "PRESENTACIÓN DE IMAGEN" };
	bool voodooEnabled = true;
	if (group == 1)
	{
		mtxCoreOptions.Lock();
		const char* voodooSetting = GetSetting("dosbox_pure_voodoo", "8mb");
		const char* voodooValue = voodooSetting ? voodooSetting : "8mb";
		voodooEnabled = strcmp(voodooValue, "off") != 0 &&
			strcmp(voodooValue, "false") != 0 && strcmp(voodooValue, "0") != 0 &&
			strcmp(voodooValue, "disabled") != 0;
		mtxCoreOptions.Unlock();
	}
	ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
	ImGui::Text("%s", SofiTranslate(headings[group]));
	ImGui::PopStyleColor();
	ImGui::PushID(group);
	if (ImGui::BeginTable("##Win3xVideoOptions", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
	{
		ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch, 1.15f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.85f);
		for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs())
		{
			if (def.group != group) continue;
			const bool disableVoodooOption = (group == 1 && strcmp(def.key, "dosbox_pure_voodoo") != 0 && !voodooEnabled);
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::PushStyleColor(ImGuiCol_Text, disableVoodooOption ? ImVec4(0.50f, 0.50f, 0.50f, 1.0f) : ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
			ImGui::TextWrapped("%s", SofiWin3xVideoDescription(def.key));
			ImGui::PopStyleColor();
			ImGui::TableSetColumnIndex(1);
			SofiDrawWin3xVideoCombo(def, disableVoodooOption);
		}
		ImGui::EndTable();
	}
	ImGui::PopID();
}

static void SofiWin3xAudioCombo(const char* label, const char* key,
	const char* const* items, const char* const* values, int count, const char* defaultValue)
{
	int selected = 0;
	mtxCoreOptions.Lock();
	const char* active = GetSetting(key, defaultValue);
	for (int i = 0; i < count; ++i)
		if (!strcmp(active ? active : defaultValue, values[i])) { selected = i; break; }
	mtxCoreOptions.Unlock();

	std::vector<const char*> translatedItems;
	translatedItems.reserve(count);
	for (int i = 0; i < count; ++i) translatedItems.push_back(SofiTranslate(items[i]));

	ImGui::PushID(label);
	if (ImGui::BeginTable("##Win3xAudioOption", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
	{
		ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch, 1.15f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.85f);
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::TextWrapped("%s", SofiTranslate(label));
		ImGui::PopStyleColor();
		ImGui::TableSetColumnIndex(1);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::BeginCombo("##Value", translatedItems[selected], ImGuiComboFlags_HeightLarge))
		{
				SofiWin3xComboOpened();
			for (int i = 0; i < count; ++i)
			{
				const bool isSelected = (i == selected);
				if (SofiWin3xSoundSelectable(translatedItems[i], isSelected)) SofiVideoSetSetting(key, values[i]);
				if (isSelected) ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(3);
		ImGui::EndTable();
	}
	ImGui::PopID();
}

static void SofiWin3xMidiCombo()
{
	const retro_core_option_v2_definition* option = NULL;
	int selected = 0;
	const char* preview = "MIDI options unavailable";
	mtxCoreOptions.Lock();
	for (const retro_core_option_v2_definition* it = SofiCoreOptionDefinitions; it && it->key; ++it)
		if (!strcmp(it->key, "dosbox_pure_midi")) { option = it; break; }
	if (option && option->values && option->values[0].value)
	{
		const char* active = GetSetting("dosbox_pure_midi", option->default_value);
		for (int i = 0; option->values[i].value; ++i)
			if (!strcmp(active ? active : option->default_value, option->values[i].value)) { selected = i; break; }
		preview = SofiTranslate(option->values[selected].label ? option->values[selected].label : option->values[selected].value);
	}
	mtxCoreOptions.Unlock();

	ImGui::PushID("MIDI Output");
	if (ImGui::BeginTable("##Win3xAudioOption", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
	{
		ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch, 1.15f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.85f);
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::TextWrapped("%s", SofiTranslate("MIDI Output"));
		ImGui::PopStyleColor();
		ImGui::TableSetColumnIndex(1);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (option && option->values && option->values[0].value)
		{
			if (ImGui::BeginCombo("##Value", preview))
			{
				SofiWin3xComboOpened();
				for (int i = 0; option->values[i].value; ++i)
				{
					const char* itemLabel = SofiTranslate(option->values[i].label ? option->values[i].label : option->values[i].value);
					const bool isSelected = (i == selected);
					if (SofiWin3xSoundSelectable(itemLabel, isSelected)) SofiVideoSetSetting("dosbox_pure_midi", option->values[i].value);
					if (isSelected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}
		}
		else ImGui::TextDisabled("%s", SofiTranslate("MIDI options unavailable."));
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(3);
		ImGui::EndTable();
	}
	ImGui::PopID();
}

static void SofiWin3xCoreOptionCombo(const char* label, const char* key)
{
	const retro_core_option_v2_definition* option = NULL;
	int selected = 0;
	const char* preview = "Options unavailable";
	mtxCoreOptions.Lock();
	for (const retro_core_option_v2_definition* it = SofiCoreOptionDefinitions; it && it->key; ++it)
		if (!strcmp(it->key, key)) { option = it; break; }
	if (option && option->values && option->values[0].value)
	{
		const char* active = GetSetting(key, option->default_value);
		for (int i = 0; option->values[i].value; ++i)
			if (!strcmp(active ? active : option->default_value, option->values[i].value)) { selected = i; break; }
		preview = SofiTranslate(option->values[selected].label ? option->values[selected].label : option->values[selected].value);
	}
	mtxCoreOptions.Unlock();

	ImGui::PushID(key);
	if (ImGui::BeginTable("##Win3xInputOption", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
	{
		ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch, 1.15f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.85f);
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::TextWrapped("%s", SofiTranslate(label));
		ImGui::PopStyleColor();
		ImGui::TableSetColumnIndex(1);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (option && option->values && option->values[0].value)
		{
			if (ImGui::BeginCombo("##Value", preview))
			{
				SofiWin3xComboOpened();
				for (int i = 0; option->values[i].value; ++i)
				{
					const char* itemLabel = SofiTranslate(option->values[i].label ? option->values[i].label : option->values[i].value);
					const bool isSelected = (i == selected);
					if (SofiWin3xSoundSelectable(itemLabel, isSelected)) SofiVideoSetSetting(key, option->values[i].value);
					if (isSelected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}
		}
		else ImGui::TextDisabled("%s", SofiTranslate("unavailable"));
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(3);
		ImGui::EndTable();
	}
	ImGui::PopID();
}

static void SofiCoreOptionCombo(const char* label, const char* key)
{
	const retro_core_option_v2_definition* option = NULL;
	int selected = 0;
	const char* preview = "Options unavailable";
	mtxCoreOptions.Lock();
	for (const retro_core_option_v2_definition* it = SofiCoreOptionDefinitions; it && it->key; ++it)
		if (!strcmp(it->key, key)) { option = it; break; }
	if (option && option->values && option->values[0].value)
	{
		const char* active = GetSetting(key, option->default_value);
		for (int i = 0; option->values[i].value; ++i)
			if (!strcmp(active ? active : option->default_value, option->values[i].value)) { selected = i; break; }
		preview = SofiTranslate(option->values[selected].label ? option->values[selected].label : option->values[selected].value);
	}
	mtxCoreOptions.Unlock();
	if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
	{
		ImGui::PushID(key);
		if (ImGui::BeginTable("##Win3xControlPanelOption", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings))
		{
			ImGui::TableSetupColumn("Description", ImGuiTableColumnFlags_WidthStretch, 1.15f);
			ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.85f);
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
			ImGui::TextWrapped("%s", SofiTranslate(label));
			ImGui::PopStyleColor();
			ImGui::TableSetColumnIndex(1);
			if (!option || !option->values || !option->values[0].value)
				ImGui::TextDisabled("%s", SofiTranslate("unavailable"));
			else
			{
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
				ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
				ImGui::SetNextItemWidth(-FLT_MIN);
				if (ImGui::BeginCombo("##Value", preview))
				{
				SofiWin3xComboOpened();
					for (int i = 0; option->values[i].value; ++i)
					{
						const char* itemLabel = SofiTranslate(option->values[i].label ? option->values[i].label : option->values[i].value);
						const bool isSelected = (i == selected);
						if (SofiWin3xSoundSelectable(itemLabel, isSelected)) SofiVideoSetSetting(key, option->values[i].value);
						if (isSelected) ImGui::SetItemDefaultFocus();
					}
					ImGui::EndCombo();
				}
				ImGui::PopStyleVar();
				ImGui::PopStyleColor(3);
			}
			ImGui::EndTable();
		}
		ImGui::PopID();
		return;
	}
	ImGui::SetNextItemWidth(300.0f);
	if (!option || !option->values || !option->values[0].value)
	{
		ImGui::TextDisabled("%s: %s", SofiTranslate(label), SofiTranslate("unavailable"));
		return;
	}
	if (ImGui::BeginCombo(SofiTranslate(label), preview))
	{
				SofiWin3xComboOpened();
		for (int i = 0; option->values[i].value; ++i)
		{
			const char* itemLabel = SofiTranslate(option->values[i].label ? option->values[i].label : option->values[i].value);
			const bool isSelected = (i == selected);
			if (SofiWin3xSoundSelectable(itemLabel, isSelected)) SofiVideoSetSetting(key, option->values[i].value);
			if (isSelected) ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
}

// AUDIO prototype controls are local-only; the SoundBlaster Type selector is connected to the core.
static void SofiMidiCombo()
{
	const retro_core_option_v2_definition* option = NULL;
	int selected = 0;
	const char* preview = "MIDI options unavailable";
	mtxCoreOptions.Lock();
	for (const retro_core_option_v2_definition* it = SofiCoreOptionDefinitions; it && it->key; ++it)
		if (!strcmp(it->key, "dosbox_pure_midi")) { option = it; break; }
	if (option && option->values && option->values[0].value)
	{
		const char* active = GetSetting("dosbox_pure_midi", option->default_value);
		for (int i = 0; option->values[i].value; ++i)
			if (!strcmp(active ? active : option->default_value, option->values[i].value)) { selected = i; break; }
		preview = option->values[selected].label ? option->values[selected].label : option->values[selected].value;
	}
	mtxCoreOptions.Unlock();
	ImGui::SetNextItemWidth(300.0f);
	if (!option || !option->values || !option->values[0].value) { ImGui::TextDisabled("%s", SofiTranslate("MIDI options unavailable.")); return; }
	if (ImGui::BeginCombo(SofiTranslate("MIDI Output"), preview))
	{
		for (int i = 0; option->values[i].value; ++i)
		{
			const char* label = SofiTranslate(option->values[i].label ? option->values[i].label : option->values[i].value);
			const bool isSelected = (i == selected);
			if (ImGui::Selectable(label, isSelected)) SofiVideoSetSetting("dosbox_pure_midi", option->values[i].value);
			if (isSelected) ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
}

static bool SofiMidiNext()
{
	std::string nextValue, nextLabel;
	mtxCoreOptions.Lock();
	const retro_core_option_v2_definition* option = NULL;
	for (const retro_core_option_v2_definition* it = SofiCoreOptionDefinitions; it && it->key; ++it)
		if (!strcmp(it->key, "dosbox_pure_midi")) { option = it; break; }
	if (!option || !option->values || !option->values[0].value)
	{
		mtxCoreOptions.Unlock();
		return false;
	}
	int count = 0, selected = -1;
	for (; option->values[count].value; ++count) {}
	const char* active = GetSetting("dosbox_pure_midi", option->default_value);
	for (int i = 0; i < count; ++i)
		if (!strcmp(active ? active : option->default_value, option->values[i].value)) { selected = i; break; }
	const int next = (selected + 1) % count;
	nextValue = option->values[next].value;
	nextLabel = option->values[next].label ? option->values[next].label : option->values[next].value;
	mtxCoreOptions.Unlock();

	SofiVideoSetSetting("dosbox_pure_midi", nextValue.c_str());
	vecNotify.push_back({ ZL_TextBuffer(fntOSD, ZL_String::format("MIDI OUTPUT: %s", nextLabel.c_str())), 2000, RETRO_LOG_INFO, ZLTICKS, 0.0f });
	return true;
}

bool DBPS_IsConfigOverride(const char* key)
{
	return ConfigOverrides.HasKey(key);
}

std::string DBPS_GetConfigOverrideJSON()
{
	return (ConfigOverrides.Size() ? ConfigOverrides.ToString() : ZL_String());
}

void DBPS_ToggleConfigOverride(const char* key, const char* defaultval)
{
	if (ConfigOverrides.HasKey(key))
	{
		mtxCoreOptions.Lock();
		ConfigOverrides.Erase(key);
		ConfigCache.Erase(key);
		VariablesUpdated = true;
		if (IsInterfaceConfigKey(key)) DoApplyInterfaceOptions = true;
		if (!strcmp(key, "dosbox_pure_aspect_correction")) DoApplyGeometry = true;
		mtxCoreOptions.Unlock();
	}
	else
		ConfigOverrides[key].SetString(GetSetting(key, defaultval));
}

bool DBPS_ApplyConfigOverrides(const std::string& json)
{
	for (unsigned int oldcrc = 0, loop = 0;; loop++)
	{
		unsigned int crc = 0;
		bool affect_interface = false;
		for (const ZL_Json& it : ConfigOverrides)
		{
			const char *key = it.GetKey(), *val = it.GetString("");
			crc ^= ZL_Checksum::CRC32(key, strlen(key), ZL_Checksum::CRC32(val, strlen(val), crc)); // XOR to ignore order
			affect_interface = (loop != 0 && (affect_interface || IsInterfaceConfigKey(key)));
		}
		if (loop == 0) { oldcrc = crc; ConfigOverrides = ZL_Json(json); ConfigOverrides.Erase("dosbox_pure_midi"); }
		else if (oldcrc == crc) return false;
		else { ConfigCache.Clear(); DoApplyInterfaceOptions |= affect_interface; return true; }
	}
}

static EBindId GetBindIdFromRetro(unsigned device, unsigned index, unsigned id, bool axispos = false)
{
	switch (device)
	{
		case RETRO_DEVICE_JOYPAD:
			switch (id)
			{
				case RETRO_DEVICE_ID_JOYPAD_UP:     return BIND_ID_UP;
				case RETRO_DEVICE_ID_JOYPAD_DOWN:   return BIND_ID_DOWN;
				case RETRO_DEVICE_ID_JOYPAD_LEFT:   return BIND_ID_LEFT;
				case RETRO_DEVICE_ID_JOYPAD_RIGHT:  return BIND_ID_RIGHT;
				case RETRO_DEVICE_ID_JOYPAD_B:      return BIND_ID_B;
				case RETRO_DEVICE_ID_JOYPAD_A:      return BIND_ID_A;
				case RETRO_DEVICE_ID_JOYPAD_Y:      return BIND_ID_Y;
				case RETRO_DEVICE_ID_JOYPAD_X:      return BIND_ID_X;
				case RETRO_DEVICE_ID_JOYPAD_SELECT: return BIND_ID_SELECT;
				case RETRO_DEVICE_ID_JOYPAD_START:  return BIND_ID_START;
				case RETRO_DEVICE_ID_JOYPAD_L:      return BIND_ID_L;
				case RETRO_DEVICE_ID_JOYPAD_R:      return BIND_ID_R;
				case RETRO_DEVICE_ID_JOYPAD_L2:     return BIND_ID_L2;
				case RETRO_DEVICE_ID_JOYPAD_R2:     return BIND_ID_R2;
				case RETRO_DEVICE_ID_JOYPAD_L3:     return BIND_ID_L3;
				case RETRO_DEVICE_ID_JOYPAD_R3:     return BIND_ID_R3;
			}
			break;
		case RETRO_DEVICE_ANALOG:
			switch (index)
			{
				case RETRO_DEVICE_INDEX_ANALOG_LEFT:  return (id == RETRO_DEVICE_ID_ANALOG_X ? (axispos ? BIND_ID_LSTICK_RIGHT : BIND_ID_LSTICK_LEFT) : (axispos ? BIND_ID_LSTICK_DOWN : BIND_ID_LSTICK_UP));
				case RETRO_DEVICE_INDEX_ANALOG_RIGHT: return (id == RETRO_DEVICE_ID_ANALOG_X ? (axispos ? BIND_ID_RSTICK_RIGHT : BIND_ID_RSTICK_LEFT) : (axispos ? BIND_ID_RSTICK_DOWN : BIND_ID_RSTICK_UP));
				case RETRO_DEVICE_INDEX_ANALOG_BUTTON: return _BIND_ID_COUNT;
			}
			break;
	}
	ZL_ASSERT(false);
	return _BIND_ID_COUNT;
}

static void RefreshJoysticks()
{
	int oldcount = (int)vecJoys.size(), matches = 0;
	for (int devidx = 0; devidx < ZL_Joystick::NumJoysticks(); devidx++)
	{
		ZL_JoystickData* joy = ZL_Joystick::JoystickOpen(devidx);
		if (!joy) continue; // was just disconnected?
		int knownidx = -1;
		for (ZL_JoystickData*& it : vecJoys) { if (it == joy) { knownidx = (int)(&it - &vecJoys[0]); break; } }
		if (knownidx != -1) ZL_Joystick::JoystickClose(joy); // was already open, reduce refcount
		else { knownidx = (int)vecJoys.size(); vecJoys.push_back(joy); } // new joystick
		if (knownidx != matches) { joy = vecJoys[knownidx]; vecJoys[knownidx] = vecJoys[matches]; vecJoys[matches] = joy; } // swap into match pos
		matches++;
	}
	if (oldcount == (int)vecJoys.size() && matches == oldcount) return; // nothing changed

	for (int i = (int)vecJoys.size(); i-- != matches;) // disconnect old
	{
		ZL_JoystickData* oldjoy = vecJoys[i];
		for (int idx = 0; idx != _BIND_PORTS * _BIND_ID_COUNT; idx++)
		{
			int bindPort = (idx / _BIND_ID_COUNT), bindId = (idx % _BIND_ID_COUNT);
			if (JoyBinds[bindPort][bindId].Joy == oldjoy) { JoyBinds[bindPort][bindId].Joy = NULL; JoyBinds[bindPort][bindId].From = SJoyBind::FROM_NONE; }
		}
		ZL_Joystick::JoystickClose(oldjoy);
		vecJoys.resize(i);
	}

	ZL_JoystickData *joyXInput = NULL, *joyPS4 = NULL;
	for (ZL_JoystickData* joy : vecJoys)
	{
		if (!memcmp(joy->name, "XInput Controller #", 19) && (!joyXInput || joy->name[19] < joyXInput->name[19]))
			joyXInput = joy;
		else if (!strcmp(joy->name, "Wireless Controller") && !joyPS4 && joy->naxes == 6 && joy->nhats == 1 && joy->nballs == 0 && joy->nbuttons == 14)
			joyPS4 = joy;
	}

	SJoyBind* bindtemplate = NULL;
	if      (joyXInput) { for (SJoyBind& it : JoyBindTemplateXInput) { it.Joy = joyXInput; } bindtemplate = JoyBindTemplateXInput; JoyBindTemplateNames = JoyBindTemplateXInputNames; }
	else if (joyPS4)    { for (SJoyBind& it : JoyBindTemplatePS4)    { it.Joy = joyPS4;    } bindtemplate = JoyBindTemplatePS4;    JoyBindTemplateNames = JoyBindTemplatePS4Names;    }

	bool useCustomControllerBinding = (((*ZL_Application::SettingsGet("custom_controller_bindings").c_str())|0x20) == 't'); // 't'rue
	if (useCustomControllerBinding)
	{
		char key[100], have_primary = 0, have_secondary = 0;
		for (int idx = 0; idx != _BIND_PORTS * _BIND_ID_COUNT; idx++)
		{
			int bindPort = (idx / _BIND_ID_COUNT), bindId = (idx % _BIND_ID_COUNT);
			sprintf(key, "bind_port_%d_%s", (bindPort + 1), BindName[bindId]);
			if (!ZL_Application::SettingsHas(key)) continue;
			(bindPort ? have_secondary : have_primary) = 1;
			JoyBinds[bindPort][bindId] = SJoyBind::FromConfig(ZL_Application::SettingsGet(key));
		}
		if (have_primary && !have_secondary && bindtemplate && !memcmp(JoyBinds[0], bindtemplate, sizeof(JoyBinds[0])))
		{
			for (int bindId = 0; bindId != _BIND_ID_COUNT; bindId++) { sprintf(key, "bind_port_%d_%s", (0 + 1), BindName[bindId]); ZL_Application::SettingsDel(key); DirtySettings(); }
			have_primary = false;
		}
		if (!have_primary)
		{
			if (!have_secondary && ZL_Application::SettingsHas("custom_controller_bindings")) { ZL_Application::SettingsDel("custom_controller_bindings"); DirtySettings(); }
			useCustomControllerBinding = false; // apply template below if needed
		}
	}

	if (!useCustomControllerBinding && bindtemplate)
		memcpy(JoyBinds[0], bindtemplate, sizeof(JoyBinds[0]));
	else
		JoyBindTemplateNames = NULL;
}

static void SetCaptureJoyBind(const SJoyBind& setbind)
{
	if (!memcmp(CaptureJoyBind, &setbind, sizeof(SJoyBind))) { CaptureJoyBind = NULL; return; }
	int idx = (int)(CaptureJoyBind - JoyBinds[0]), bindPort = (idx / _BIND_ID_COUNT), bindId = (idx % _BIND_ID_COUNT);
	*CaptureJoyBind = setbind;
	CaptureJoyBind = NULL;
	JoyBindTemplateNames = NULL; // disassociate on change

	char key[100];
	sprintf(key, "bind_port_%d_%s", (bindPort + 1), BindName[bindId]);
	mtxCoreOptions.Lock();
	ZL_Application::SettingsSet(key, setbind.ToConfig());
	if (!ZL_Application::SettingsHas("custom_controller_bindings"))
	{
		ZL_Application::SettingsSet("custom_controller_bindings", "true");
		for (int idx = 0; idx != _BIND_PORTS * _BIND_ID_COUNT; idx++)
		{
			int bindPort = (idx / _BIND_ID_COUNT), bindId = (idx % _BIND_ID_COUNT);
			if (!JoyBinds[bindPort][bindId].Joy) continue;
			sprintf(key, "bind_port_%d_%s", (bindPort + 1), BindName[bindId]);
			ZL_Application::SettingsSet(key, JoyBinds[bindPort][bindId].ToConfig());
		}
	}
	DirtySettings();
	mtxCoreOptions.Unlock();
}

static void ApplyFPSLimit(unsigned char newThrottleMode = ThrottleMode, bool unpause = false)
{
	ThrottleMode = newThrottleMode;
	double rate = av.timing.fps;
	if (newThrottleMode == RETRO_THROTTLE_SLOW_MOTION) rate *= SlowRate;
	else if (newThrottleMode == RETRO_THROTTLE_FAST_FORWARD && FastRate && (rate *= FastRate) >= FAST_FPS_LIMIT) rate /= (int)FastRate;
	ZL_Application::SetFpsLimit((float)rate);
	if (unpause) ThrottlePaused = false;
	AudioSkip = true;
}

static std::string GetSavePath()
{
	const std::string& content_name = DBPS_GetContentName();
	return ((std::string(PathSaves) += '/').append(content_name.empty() ? "DOSBox-pure" : content_name.c_str()).append(".state") += (DBPS_SaveSlotIndex ? (char)('0' + DBPS_SaveSlotIndex) : '\0'));
}

static void RunSave()
{
	DoSave = DoLoad = false;
	enum { RZIP_VERSION = 1, RZIP_COMPRESSION_LEVEL = 6, RZIP_DEFAULT_CHUNK_SIZE = 131072 };
	size_t sz = retro_serialize_size(), maxdeflate = ZL_Compression::CompressMaxSize(RZIP_DEFAULT_CHUNK_SIZE), deflate_written;
	unsigned char *buf = (unsigned char*)malloc(16 + sz + 4 + maxdeflate), *mem = buf + 16, *chnk = mem + sz;
	if (!retro_serialize(mem, sz)) { free(buf); return; }

	// Prepend with RASTATE header
	memcpy(buf, "RASTATE\1MEM ", 12);
	buf[12] = (unsigned char)(sz & 0xFF); buf[13] = (unsigned char)((sz >> 8) & 0xFF); buf[14] = (unsigned char)((sz >> 16) & 0xFF); buf[15] = (unsigned char)((sz >> 24) & 0xFF);
	sz += 16;

	FILE* f = fopen_wrap(GetSavePath().c_str(), "wb");
	unsigned char rzip_header[] =
	{
		// > 'Magic numbers' - first 8 bytes
		35, 82, 90, 73, 80, 118, RZIP_VERSION, 35, // #RZIPv*#
		// > Uncompressed chunk size - next 4 bytes
		(RZIP_DEFAULT_CHUNK_SIZE & 0xFF), ((RZIP_DEFAULT_CHUNK_SIZE >> 8) & 0xFF), ((RZIP_DEFAULT_CHUNK_SIZE >> 16) & 0xFF), ((RZIP_DEFAULT_CHUNK_SIZE >> 24) & 0xFF),
		// > Total uncompressed data size - next 8 bytes
		(unsigned char)(sz & 0xFF), (unsigned char)((sz >> 8) & 0xFF), (unsigned char)((sz >> 16) & 0xFF), (unsigned char)((sz >> 24) & 0xFF), (unsigned char)(((Bit64u)sz >> 32) & 0xFF), (unsigned char)(((Bit64u)sz >> 40) & 0xFF), (unsigned char)(((Bit64u)sz >> 48) & 0xFF), (unsigned char)(((Bit64u)sz >> 56) & 0xFF),
	};
	if (!fwrite(rzip_header, sizeof(rzip_header), 1, f)) goto fail;

	for (size_t i = 0; i < sz; i += RZIP_DEFAULT_CHUNK_SIZE)
	{
		// Write compressed chunk to file
		if (!ZL_Compression::Compress(buf + i, ZL_Math::Min(sz - i, (size_t)RZIP_DEFAULT_CHUNK_SIZE), chnk + 4, &(deflate_written = maxdeflate), RZIP_COMPRESSION_LEVEL)) goto fail;
		chnk[0] = (deflate_written & 0xFF); chnk[1] = ((deflate_written >> 8) & 0xFF); chnk[2] = ((deflate_written >> 16) & 0xFF); chnk[3] = ((deflate_written >> 24) & 0xFF);
		if (!fwrite(chnk, 4 + deflate_written, 1, f)) goto fail;
	}
	if (0) { fail: vecNotify.push_back({ ZL_TextBuffer(fntOSD, "Error while saving state"), 5000, RETRO_LOG_ERROR, ZLTICKS, 0.0f }); }
	else vecNotify.push_back({ ZL_TextBuffer(fntOSD, "Saved State"), 1000, RETRO_LOG_WARN, ZLTICKS, 0.0f });
	fclose(f);
}

static void RunLoad()
{
	DoSave = DoLoad = false;
	unsigned char* buf = NULL, rzip_header[20], chunk_header[4], *mem;
	size_t sz;
	FILE* f = fopen_wrap(GetSavePath().c_str(), "rb");
	if (!f) goto fail;
	if (fread(rzip_header, sizeof(rzip_header), 1, f) && !memcmp(rzip_header, "#RZIPv\1#", 8))
	{
		// Get uncompressed chunk size - next 4 bytes
		size_t chunk_size = ((size_t)rzip_header[8]) | ((size_t)rzip_header[9] << 8) | ((size_t)rzip_header[10] << 16) | ((size_t)rzip_header[11] << 24), maxdeflate = ZL_Compression::CompressMaxSize(chunk_size), deflate_read, decomp_size;
		// Get total uncompressed data size - next 8 bytes
		sz = (size_t)(((Bit64u)rzip_header[12]) | ((Bit64u)rzip_header[13] << 8) | ((Bit64u)rzip_header[14] << 16) | ((Bit64u)rzip_header[15] << 24) | ((Bit64u)rzip_header[16] << 32) | ((Bit64u)rzip_header[17] << 40) | ((Bit64u)rzip_header[18] << 48) | ((Bit64u)rzip_header[19] << 56));
		buf = (unsigned char*)malloc(sz + maxdeflate);
		unsigned char* chnk = buf + sz;
		for (size_t i = 0; i != sz; i += chunk_size)
			if (!fread(chunk_header, sizeof(chunk_header), 1, f) || (deflate_read = ((size_t)chunk_header[0]) | ((size_t)chunk_header[1] << 8) | ((size_t)chunk_header[2] << 16) | ((size_t)chunk_header[3] << 24)) == 0
				|| !fread(chnk, deflate_read, 1, f) || !ZL_Compression::Decompress(chnk, deflate_read, buf + i, &(decomp_size = (chunk_size = ZL_Math::Min(sz - i, chunk_size)))) || decomp_size != chunk_size) goto fail;
	}
	else
	{
		fseek(f, 0, SEEK_END);
		sz = (size_t)ftell(f);
		buf = (unsigned char*)malloc(sz);
		fseek(f, 0, SEEK_SET);
		if (!fread(buf, sz, 1, f)) sz = 0;
	}
	mem = buf;
	if (sz > 8 && !memcmp(buf, "RASTATE\1", 8)) // Find mem block in RASTATE
		for (size_t i = 8, block_size; i + 8 < sz; i += 8 + (((block_size) + 7) & ~7)) // Align to 8-byte boundary
		{
			block_size = buf[i+4] | (buf[i+5] << 8) | (buf[i+6] << 16) | (buf[i+7] << 24);
			if (memcmp(buf + i, "MEM ", 4)) continue;
			mem = buf + i + 8;
			sz = block_size;
			break;
		}
	if (!retro_unserialize(mem, sz)) {} // will show error on its own
	else if (0) { fail: vecNotify.push_back({ ZL_TextBuffer(fntOSD, "Error while loading state"), 5000, RETRO_LOG_ERROR, ZLTICKS, 0.0f }); }
	else vecNotify.push_back({ ZL_TextBuffer(fntOSD, "Loaded State"), 1000, RETRO_LOG_INFO, ZLTICKS, 0.0f });
	if (f) fclose(f);
	free(buf);
}

static void RETRO_CALLCONV netpacket_send(int flags, const void* buf, size_t len, uint16_t dst_client_id)
{
	ZL_ASSERT(len && (!my_client_id || my_client_id != dst_client_id));
	if (pktmem.size() < len+2) pktmem.resize(len+2);
	Bit8u* ppktmem = &pktmem[0];
	memcpy(ppktmem+2, buf, len);

	if (dst_client_id && server.IsOpened())
	{
		*(uint16_t*)ppktmem = 0; // server2client needs src_client_id (host is 0)
		if (dst_client_id == RETRO_NETPACKET_BROADCAST)
		{
			for (ZL_PeerHandle h : peers) if (h) server.Send(h, ppktmem, len+2);
		}
		else if (dst_client_id <= COUNT_OF(peers) && peers[dst_client_id-1])
			server.Send(peers[dst_client_id-1], ppktmem, len+2);
	}
	else if (my_client_id)
	{
		*(uint16_t*)ppktmem = dst_client_id; // client2server needs dst_client_id
		client.Send(ppktmem, len+2);
	}
}

static void RETRO_CALLCONV netpacket_poll_receive()
{
	// nothing for now
}

static void Net_OnServerConnect(const ZL_Peer &peer)
{
	ZL_ASSERT(peer.handle); // can't be NULL
	for (uint16_t client_id = 1; client_id <= COUNT_OF(peers); client_id++)
	{
		if (peers[client_id-1]) continue;
		server.SetPeerData(peer, (void*)(size_t)client_id);
		server.Send(peer.handle, &client_id, 2);
		peers[client_id-1] = peer.handle;
		ZL_LOG("NET", "Server: Connect From: %x (client_id = %d)", peer.host, client_id);
		vecNotify.push_back({ ZL_TextBuffer(fntOSD, ZL_String::format("Host: Player joined (IP: %d.%d.%d.%d)", ((peer.host>>24)&0xFF), ((peer.host>>16)&0xFF), ((peer.host>>8)&0xFF), (peer.host&0xFF))), 3000, RETRO_LOG_INFO, ZLTICKS, 0.0f });
		return;
	}
	server.DisconnectPeer(peer.handle, 1); // server full
}

static void Net_OnServerDisconnect(const ZL_Peer &peer, unsigned int msg)
{
	const uint16_t client_id = (uint16_t)(size_t)peer.data;
	ZL_LOG("NET", "Server: Disconnected Client: %x (client_id = %d) (CloseMsg %d)", peer.host, client_id, msg);
	vecNotify.push_back({ ZL_TextBuffer(fntOSD, ZL_String::format("Host: Player left (IP: %d.%d.%d.%d)", ((peer.host>>24)&0xFF), ((peer.host>>16)&0xFF), ((peer.host>>8)&0xFF), (peer.host&0xFF))), 3000, RETRO_LOG_INFO, ZLTICKS, 0.0f });
	if (client_id && client_id <= COUNT_OF(peers) && peers[client_id-1])
		peers[client_id-1] = NULL;
}

static void Net_OnServerReceive(const ZL_Peer &peer, ZL_Packet &d)
{
	ZL_ASSERT(d.length > 2 && peer.data && (uint16_t)(size_t)peer.data != *(uint16_t*)d.data);
	if (d.length <= 2 || !peer.data) return;
	const uint16_t src_client_id = (uint16_t)(size_t)peer.data;
	const uint16_t dst_client_id = *(uint16_t*)d.data; // client2server has dst_client_id

	//ZL_LOG("NET", "Server: Got: [%.*s] From: %x (from_client_id = %d - to_client_id = %d)", d.length, d.data, peer.host, src_client_id, dst_client_id);
	if (dst_client_id == 0)
	{
		if (npcb) npcb->receive(((Bit8u*)d.data) + 2, d.length - 2, src_client_id); // only for me (host)
	}
	else if (dst_client_id == RETRO_NETPACKET_BROADCAST)
	{
		if (npcb) npcb->receive(((Bit8u*)d.data) + 2, d.length - 2, src_client_id); // broadcast includes me (host)
		*(uint16_t*)d.data = src_client_id; // server2client needs src_client_id
		for (ZL_PeerHandle h : peers) if (h && h != peer.handle) server.Send(h, d.data, d.length); // forward to everyone else
		*(uint16_t*)d.data = dst_client_id; // revert in case the caller doesn't want this memory tampered with
	}
	else if (dst_client_id && dst_client_id <= COUNT_OF(peers) && peers[dst_client_id-1])
	{
		*(uint16_t*)d.data = src_client_id; // server2client needs src_client_id
		server.Send(peers[dst_client_id-1], d.data, d.length); // send to specific client
		*(uint16_t*)d.data = dst_client_id; // revert in case the caller doesn't want this memory tampered with
	}
}

static void Net_OnClientConnect()
{
	ZL_LOG("NET", "Client: Connected");
	vecNotify.push_back({ ZL_TextBuffer(fntOSD, "Connected to network host"), 3000, RETRO_LOG_INFO, ZLTICKS, 0.0f });
	my_client_id = 0;
}

static void Net_OnClientDisconnect(unsigned int closemsg)
{
	ZL_LOG("NET", "Client: Disconnected (CloseMsg %d)", closemsg);
	vecNotify.push_back({ ZL_TextBuffer(fntOSD, "Disconnected from network host"), 3000, RETRO_LOG_WARN, ZLTICKS, 0.0f });
	if (npcb) npcb->stop();
	my_client_id = 0;
}

static void Net_OnClientReceive(ZL_Packet &d)
{
	//ZL_LOG("NET", "Client: Got: [%.*s]", d.length, d.data);
	ZL_ASSERT((!my_client_id && d.length == 2 && *(uint16_t*)d.data) || (my_client_id && d.length > 2));
	if (my_client_id && d.length > 2)
	{
		uint16_t src_client_id = *(uint16_t*)d.data; // server2client has src_client_id
		if (npcb) npcb->receive(((Bit8u*)d.data) + 2, d.length - 2, src_client_id);
	}
	else if (d.length == 2)
	{
		my_client_id = *(uint16_t*)d.data;
		if (npcb) npcb->start(my_client_id, netpacket_send, netpacket_poll_receive);
	}
}

bool DBPS_NetworkConnect(bool host, const char* ip = NULL)
{
	ZL_Network::Init();
	if (server.IsOpened() || my_client_id)
	{
		if (npcb) npcb->stop();
		my_client_id = 0;
	}
	const int port = (net_port ? net_port : 5234);
	if (host)
	{
		client = ZL_Client();
		server = ZL_Server(port, (unsigned short)COUNT_OF(peers), ip);
		if (!server.IsOpened())
		{
			server = ZL_Server();
			ZL_LOG("NET", "Server: Unable to start server on port %d listening on %s", port, (ip ? ip : "all interfaces"));
			vecNotify.push_back({ ZL_TextBuffer(fntOSD, ZL_String::format("Host: Unable to start server (port %d, interface %s)", port, (ip ? ip : "all"))), 3000, RETRO_LOG_ERROR, ZLTICKS, 0.0f });
			return false;
		}
		server.sigConnected().connect(Net_OnServerConnect);
		server.sigDisconnected().connect( Net_OnServerDisconnect);
		server.sigReceived().connect(Net_OnServerReceive);
		ZL_LOG("NET", "Server: Started server on port %d listening on %s", port, (ip ? ip : "all interfaces"));
		vecNotify.push_back({ ZL_TextBuffer(fntOSD, "Started network host, waiting for connections"), 3000, RETRO_LOG_INFO, ZLTICKS, 0.0f });
		if (npcb) npcb->start(0, netpacket_send, netpacket_poll_receive);
	}
	else
	{
		ZL_LOG("NET", "Client: Connecting to server %s on port %d ...", (ip ? ip : "localhost"), port);
		vecNotify.push_back({ ZL_TextBuffer(fntOSD, ZL_String::format("Connecting to network host (%s:%d)", (ip ? ip : "localhost"), port)), 3000, RETRO_LOG_INFO, ZLTICKS, 0.0f });
		server = ZL_Server();
		client = ZL_Client((ip ? ip : "localhost"), port);
		client.sigConnected().connect(Net_OnClientConnect);
		client.sigDisconnected().connect(Net_OnClientDisconnect);
		client.sigReceived().connect(Net_OnClientReceive);
	}
	return true;
}

static retro_proc_address_t RETRO_CALLCONV retro_hw_get_proc_address(const char *sym)
{
	return (retro_proc_address_t)SDL_GL_GetProcAddress(sym);
}

static uintptr_t RETRO_CALLCONV retro_hw_get_current_framebuffer(void)
{
	extern unsigned ZL_Surface_GetGLFrameBuffer(ZL_Surface* srf);
	return ZL_Surface_GetGLFrameBuffer(&srfCore);
}

static bool RETRO_CALLCONV retro_environment_cb(unsigned cmd, void *data)
{
	ZL_ASSERT(MainThreadID == SDL_GetThreadID() || cmd == RETRO_ENVIRONMENT_GET_VFS_INTERFACE || cmd == RETRO_ENVIRONMENT_GET_VARIABLE || cmd == RETRO_ENVIRONMENT_SET_VARIABLE || cmd == RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY || cmd == RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY);
	switch (cmd)
	{
		case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
			return true;
		case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
			*((const char **)data) = PathSaves.c_str();
			return true;
		case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
			*((const char **)data) = PathSystem.c_str();
			return true;
		case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
			return false;
		case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK:
			retro_keyboard_event_cb = ((struct retro_keyboard_callback*)data)->callback;
			return true;
		case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
			//static retro_core_options_update_display_callback_t update_display_cb;
			//update_display_cb = ((struct retro_core_options_update_display_callback*)data)->callback;
			//return true;
			return false;
		case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE:
			//static retro_disk_control_ext_callback disk_control_cb;
			//disk_control_cb = *((struct retro_disk_control_ext_callback*)data);
			//return true;
			return false;
		case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
			return false;
		case RETRO_ENVIRONMENT_GET_PERF_INTERFACE:
			//((struct retro_perf_callback*)data)->get_time_usec = retro_perf_get_time_usec;
			return false;
		case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
			*(unsigned*)data = 2;
			return true;
		case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
			mtxCoreOptions.Lock();
			SofiCoreOptionDefinitions = ((retro_core_options_v2*)data)->definitions;
			for (const retro_core_option_v2_definition *it = SofiCoreOptionDefinitions; it->key; it++)
			{
				const char* val = GetSetting(it->key);
				if (!val) continue;
				if (strcmp(val, it->default_value)) { for (const retro_core_option_value *v = it->values; v->value; v++) { if (!strcmp(val, v->value)) goto keyok; } }
				static const char* allowlist[] = { "interface_fastrate", "interface_slowrate", "interface_audiolatency",
					"dosbox_pure_force60fps", "dosbox_pure_menu_transparency", "dosbox_pure_mouse_speed_factor", "dosbox_pure_mouse_speed_factor_x", "dosbox_pure_joystick_analog_deadzone",
					"dosbox_pure_cycles", "dosbox_pure_cycles_max", "dosbox_pure_cycles_scale", "dosbox_pure_cycle_limit" };
				for (const char* p : allowlist) { if (!strcmp(it->key, p)) goto keyok; }
				ZL_Application::SettingsDel(it->key);
				ConfigCache.Erase(it->key);
				keyok:;
			}
			mtxCoreOptions.Unlock();
			return true;
		case RETRO_ENVIRONMENT_GET_VARIABLE:
		{
			mtxCoreOptions.Lock();
			const char* key = ((retro_variable*)data)->key;
			bool res = ((((retro_variable*)data)->value = GetSetting(key)) != NULL);
			mtxCoreOptions.Unlock();
			return res;
		}
		case RETRO_ENVIRONMENT_SET_VARIABLE:
		{
			mtxCoreOptions.Lock();
			const char* key = ((retro_variable*)data)->key;
			if (ConfigOverrides.HasKey(key))
			{
				ConfigOverrides[((retro_variable*)data)->key].SetString(((retro_variable*)data)->value);
			}
			else
			{
				if (!((retro_variable*)data)->value) ZL_Application::SettingsDel(((retro_variable*)data)->key);
				else ZL_Application::SettingsSet(((retro_variable*)data)->key, ((retro_variable*)data)->value); 
				DirtySettings();
			}
			ConfigCache.Erase(key);
			VariablesUpdated = true;
			if (IsInterfaceConfigKey(key)) DoApplyInterfaceOptions = true;
			if (!strcmp(key, "dosbox_pure_aspect_correction")) DoApplyGeometry = true;
			mtxCoreOptions.Unlock();
			return true;
		}
		case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		{
			const bool updated = VariablesUpdated;
			*((bool*)data) = updated;
			VariablesUpdated = false;
			return true;
		}
		case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
			return false;
		case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
			return false;
		case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
			return false;
		case RETRO_ENVIRONMENT_GET_VFS_INTERFACE:
		{
			retro_vfs_interface_info* vfs = (retro_vfs_interface_info*)data;
			static retro_vfs_interface vfs_iface =
			{
				NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
				retro_vfs_mkdir_impl,
				retro_vfs_opendir_impl,
				retro_vfs_readdir_impl,
				retro_vfs_dirent_get_name_impl,
				retro_vfs_dirent_is_dir_impl,
				retro_vfs_closedir_impl
			};
			vfs->iface = &vfs_iface;
			return true;
		}
		case RETRO_ENVIRONMENT_GET_THROTTLE_STATE:
		{
			float corefps = (float)av.timing.fps, vsyncfps = ZL_Application::GetVsyncFps();
			if (vsyncfps && vsyncfps != corefps && ThrottleMode == RETRO_THROTTLE_NONE)
			{
				((retro_throttle_state*)data)->mode = RETRO_THROTTLE_VSYNC;
				((retro_throttle_state*)data)->rate = vsyncfps;
			}
			else
			{
				((retro_throttle_state*)data)->mode = ThrottleMode;
				((retro_throttle_state*)data)->rate = corefps * (ThrottleMode == RETRO_THROTTLE_SLOW_MOTION ? SlowRate : ThrottleMode == RETRO_THROTTLE_FAST_FORWARD ? FastRate : ThrottleMode == RETRO_THROTTLE_FRAME_STEPPING ? 0.0f : 1.0f);
			}
			return true;
		}
		case RETRO_ENVIRONMENT_SET_GEOMETRY:
			ZL_ASSERT(av.geometry.max_width == ((retro_game_geometry*)data)->max_width && av.geometry.max_height == ((retro_game_geometry*)data)->max_height);
			av.geometry = *((retro_game_geometry*)data);
			DoApplyGeometry = true;
			return true;
		case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
			av = *((retro_system_av_info*)data);
			ApplyFPSLimit();
			if (av.geometry.max_width > (unsigned)srfCore.GetWidth() ||av.geometry.max_height > (unsigned)srfCore.GetHeight())
			{
				srfCore = ZL_Surface(av.geometry.max_width, av.geometry.max_height);
				DoApplyInterfaceOptions = true;
			}
			else { srfCore.RenderToBegin(true, false); srfCore.RenderToEnd(); } // clear to black
			DoApplyGeometry = true;
			return true;
		case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
			#ifdef ZL_VIDEO_OPENGL_ES2
			#define DBP_RETRO_HW_CONTEXT RETRO_HW_CONTEXT_OPENGLES2
			#elif defined(ZL_VIDEO_OPENGL_CORE)
			#define DBP_RETRO_HW_CONTEXT RETRO_HW_CONTEXT_OPENGL_CORE
			#else
			#define DBP_RETRO_HW_CONTEXT RETRO_HW_CONTEXT_OPENGL
			#endif
			*(retro_hw_context_type*)data = DBP_RETRO_HW_CONTEXT;
			return true;
		case RETRO_ENVIRONMENT_SET_HW_RENDER:
			ZL_ASSERT(((retro_hw_render_callback*)data)->context_type == DBP_RETRO_HW_CONTEXT);
			((retro_hw_render_callback*)data)->get_proc_address = retro_hw_get_proc_address;
			((retro_hw_render_callback*)data)->get_current_framebuffer = retro_hw_get_current_framebuffer;
			((retro_hw_render_callback*)data)->context_reset();
			return true;
		case RETRO_ENVIRONMENT_SET_NETPACKET_INTERFACE:
			npcb = (retro_netpacket_callback*)data;
			if (server.IsOpened())
				npcb->start(0, netpacket_send, netpacket_poll_receive);
			if (my_client_id)
				npcb->start(my_client_id, netpacket_send, netpacket_poll_receive);
			return true;
		case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
		{
			const retro_message_ext* msg = (const retro_message_ext*)data;
			if (msg->type == RETRO_MESSAGE_TYPE_STATUS)
				{ txtOSD.SetText(msg->msg, ZLWIDTH); txtOSDTick = ZLTICKS; }
			else if (msg->type == RETRO_MESSAGE_TYPE_NOTIFICATION)
				vecNotify.push_back({ ZL_TextBuffer(fntOSD, msg->msg), msg->duration, msg->level, ZLTICKS, 0.0f });
			else { ZL_ASSERT(0); }
			return true;
		}
		case RETRO_ENVIRONMENT_SHUTDOWN:
			ZL_Application::Quit();
			return true;
	}
	ZL_ASSERTMSG1(false, "[retro_environment_cb] UNSUPPORTED CMD: %d", cmd);
	return false;
}

static bool AudioMix(short* buffer, unsigned int samples, bool need_mix)
{
	unsigned char tm = (LastAudioThrottleMode == RETRO_THROTTLE_FAST_FORWARD ? RETRO_THROTTLE_FAST_FORWARD : ThrottleMode);
	LastAudioThrottleMode = ThrottleMode;

	float speed = (
		(tm == RETRO_THROTTLE_FAST_FORWARD   ? (FastRate ? FastRate : 9999999.0f) :
		(tm == RETRO_THROTTLE_SLOW_MOTION    ? SlowRate :
		(tm == RETRO_THROTTLE_FRAME_STEPPING ? 0.0f : 1.0f))));

	extern float DBPS_AudioMix(short* buffer, unsigned int samples, float speed, int max_wait);
	float audio_stretch = DBPS_AudioMix(buffer, samples, speed, AudioLatency);
	if (audio_stretch != 1.0f) ui_last_audio_stretch = audio_stretch;
	return true;
}

static void RETRO_CALLCONV retro_video_refresh_cb(const void *data, unsigned width, unsigned height, size_t pitch)
{
	if (!data) return; // skipped frame
	ZL_ASSERT(width <= (unsigned)srfCore.GetWidth() && height <= (unsigned)srfCore.GetHeight() && data == RETRO_HW_FRAME_BUFFER_VALID); // only accept HWContext drawing with NULL data
	float scaleX = (float)width / srfCore.GetWidth(), scaleY = (float)height / srfCore.GetHeight();
	if (scaleX != srfCore.GetScaleW() || scaleY != srfCore.GetScaleH())
	{
		srfCore.SetScaleTo((float)width, (float)height);
		DoApplyInterfaceOptions = true;
	}
}

void DBPS_SubmitOSDFrame(const void *data, unsigned width, unsigned height)
{
	ZL_ASSERT(width == DBPS_OSD_WIDTH && height == DBPS_OSD_HEIGHT);
	srfOSD.SetScaleTo((float)width, (float)height);
	srfOSD.SetPixelsBGRA((const unsigned char*)data, 0, 0, width, height);
	unsigned p0 = ((unsigned int*)data)[0], p1 = ((unsigned int*)data)[width/2], p2 = ((unsigned int*)data)[width-1], osdbg = ((p0 == p1 || p0 == p2) ? p0 : p1);
	colOSDBG = ZL_Color(s((osdbg>>16)&0xFF)/s(255), s((osdbg>>8)&0xFF)/s(255), s(osdbg&0xFF)/s(255), s((osdbg>>24)&0xFF)/s(255));
}

static void RETRO_CALLCONV retro_input_poll_cb(void)
{
	ZL_ASSERT(MainThreadID == SDL_GetThreadID());
}

static int16_t RETRO_CALLCONV retro_input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id)
{
	ZL_ASSERT(MainThreadID == SDL_GetThreadID());
	if (device == RETRO_DEVICE_KEYBOARD)
	{
		return (id < RETROK_LAST ? (int16_t)RETROKDown[id] : 0);
	}

	if (ImGuiReady && (device == RETRO_DEVICE_MOUSE || device == RETRO_DEVICE_POINTER))
	{
		// Pure receives mouse input only while Commander explicitly owns the pointer.
		if (!SofiCommanderCaptured) return 0;
		// The middle button is the exclusive release gesture, never a game/OSD click.
		if (device == RETRO_DEVICE_MOUSE && id == RETRO_DEVICE_ID_MOUSE_MIDDLE) return 0;
	}

	if (device == RETRO_DEVICE_MOUSE && (!CaptureJoyBind || id != RETRO_DEVICE_ID_MOUSE_RIGHT))
	{
		if (id == RETRO_DEVICE_ID_MOUSE_X)         return (int16_t)ZL_Input::MouseDelta().x;
		if (id == RETRO_DEVICE_ID_MOUSE_Y)         return (int16_t)-ZL_Input::MouseDelta().y;
		if (id == RETRO_DEVICE_ID_MOUSE_LEFT)      return (int16_t)ZL_Input::Held(ZL_BUTTON_LEFT);
		if (id == RETRO_DEVICE_ID_MOUSE_RIGHT)     return (int16_t)ZL_Input::Held(ZL_BUTTON_RIGHT);
		if (id == RETRO_DEVICE_ID_MOUSE_MIDDLE)    return (int16_t)(UseMiddleMouseMenu ? 0 : ZL_Input::Held(ZL_BUTTON_MIDDLE));
		if (id == RETRO_DEVICE_ID_MOUSE_WHEELUP)   return (int16_t)(ZL_Input::MouseWheel() > 0);
		if (id == RETRO_DEVICE_ID_MOUSE_WHEELDOWN) return (int16_t)(ZL_Input::MouseWheel() < 0);
	}

	if (device == RETRO_DEVICE_POINTER)
	{
		if (id == RETRO_DEVICE_ID_POINTER_X)
		{
			scalar x = ((SofiCommanderCaptured || (PointerLock && !DBPS_IsShowingOSD())) ? PointerLockPos.x : (SDL_GetMouseFocus() ? ZL_Input::Pointer().x : ZLHALFW));
			if (x <= core_rec.left) return -0x7fff;
			if (x >= core_rec.right) return 0x7fff;
			return (int16_t)((x - core_rec.left) / core_rec.Width() * 65534.99f - 32767.495f);
		}
		if (id == RETRO_DEVICE_ID_POINTER_Y)
		{
			scalar y = ((SofiCommanderCaptured || (PointerLock && !DBPS_IsShowingOSD())) ? PointerLockPos.y : (SDL_GetMouseFocus() ? ZL_Input::Pointer().y : ZLHALFH));
			if (y <= core_rec.low) return 0x7fff;
			if (y >= core_rec.high) return -0x7fff;
			return (int16_t)((y - core_rec.low) / core_rec.Height() * -65534.99f - 32767.495f);
		}
		if (id == RETRO_DEVICE_ID_POINTER_PRESSED) return (int16_t)ZL_Input::Held(ZL_BUTTON_LEFT);
	}

	#ifndef NDEBUG // debug only, for lightgun/screenmouse/screenpointer test code in retro_run
	if (device == RETRO_DEVICE_LIGHTGUN || device == (RETRO_DEVICE_MOUSE | 0x10000) || device == (RETRO_DEVICE_POINTER | 0x10000)) return 0;
	#endif

	if (id == RETRO_DEVICE_ID_JOYPAD_MASK && device == RETRO_DEVICE_JOYPAD) return 0; // only used to detect game focus in other frontends

	if (CaptureJoyBind)
	{
		if (device != RETRO_DEVICE_MOUSE) return 0;
		if (ZL_Input::Held(ZL_BUTTON_RIGHT)) { CaptureJoyBind = NULL; return 1; }
		static const signed char dirsAxis[] = { -1, 1 }, dirsHat[] = { ZL_HAT_UP, ZL_HAT_RIGHT, ZL_HAT_DOWN, ZL_HAT_LEFT }, dirsBall[] = { -2, -1, 1, 2 }, dirsButton[] = { 0 };
		static const signed char *dirs[] = { NULL, dirsAxis, dirsHat, dirsBall, dirsButton };
		static const unsigned char dirsCount[] = { 0, COUNT_OF(dirsAxis), COUNT_OF(dirsHat), COUNT_OF(dirsBall), COUNT_OF(dirsButton) };
		size_t num = 0, have = CaptureJoyState.size();
		SJoyBind tst = { NULL }; // zero bytes including padding
		for (ZL_JoystickData* j : vecJoys)
		{
			tst.Joy = j;
			const unsigned char nums[] = { 0, (unsigned char)j->naxes, (unsigned char)j->nhats, (unsigned char)j->nballs, (unsigned char)j->nbuttons };
			for (tst.From = SJoyBind::FROM_AXIS; tst.From <= SJoyBind::FROM_BUTTON; tst.From = (SJoyBind::EFrom)(tst.From + 1))
				for (tst.Num = nums[tst.From]; tst.Num--;)
					for (int d = dirsCount[tst.From]; d--; num++)
					{
						tst.Dir = dirs[tst.From][d];
						unsigned char v = (unsigned char)tst.GetVal(false), &w = (num >= have ? (CaptureJoyState.push_back(v),CaptureJoyState[num]) : CaptureJoyState[num]);
						if (v != (w & 1)) { if (w < 2 || v) w += 3; else { SetCaptureJoyBind(tst); return 1; } }
					}
		}
		return 0;
	}

	EBindId bid = GetBindIdFromRetro(device, index, id);
	if (bid == BIND_ID_L3)
	{
		if (port >= _BIND_PORTS) return 0;
		SJoyBind& l3 = JoyBinds[port][BIND_ID_L3];
		const bool down = (l3.Joy && l3.GetVal(false));
		const bool pressed = (down && !SofiL3WasDown[port]);
		SofiL3WasDown[port] = down;
		// L3 is reserved for the native Controller Mapper; never pass it to Pure's Start Menu binding.
		if (pressed && !DBPS_IsShowingOSD()) DBPS_OpenControllerMapper();
		return 0;
	}
	bool analog_button = false;
	if (bid == _BIND_ID_COUNT)
	{
		if (device == RETRO_DEVICE_ANALOG && index == RETRO_DEVICE_INDEX_ANALOG_BUTTON && id < 16)
			{ bid = GetBindIdFromRetro(RETRO_DEVICE_JOYPAD, 0, id); analog_button = true; }
		else
			return 0;
	}

	if (bid < _BIND_ID_FIRST_AXIS)
	{
		SJoyBind& bnd = JoyBinds[port][bid];
		return (bnd.Joy ? (int)bnd.GetVal(analog_button) : 0);
	}
	else
	{
		SJoyBind &bndneg = JoyBinds[port][bid], &bndpos = JoyBinds[port][bid+1];
		return 0 - (bndneg.Joy ? bndneg.GetVal(true) : 0) + (bndpos.Joy ? bndpos.GetVal(true) : 0);
	}
}

void DBPS_StartCaptureJoyBind(unsigned port, unsigned device, unsigned index, unsigned id, bool axispos)
{
	ZL_ASSERT(port < _BIND_PORTS);
	EBindId bid = GetBindIdFromRetro(device, index, id, axispos);
	if (bid == _BIND_ID_COUNT) return;
	CaptureJoyState.clear();
	CaptureJoyBind = &JoyBinds[port][bid];
}

bool DBPS_HaveJoy() { return !vecJoys.empty(); }

bool DBPS_GetJoyBind(unsigned port, unsigned device, unsigned index, unsigned id, bool axispos, std::string& outJoyName, std::string& outBind, const char* prefix)
{
	ZL_ASSERT(port < _BIND_PORTS);
	EBindId bid = GetBindIdFromRetro(device, index, id, axispos);
	if (bid == _BIND_ID_COUNT) return false;
	SJoyBind& bnd = JoyBinds[port][bid];
	if (!bnd.From) return false;
	bnd.Describe(outJoyName, outBind, prefix, (JoyBindTemplateNames ? JoyBindTemplateNames[bid] : NULL));
	return true;
}

void DBPS_GetMouse(short& mx, short& my, bool osd)
{
	extern ZL_Vector ZL_SdlQueryMousePos();
	const ZL_Vector p = (SofiCommanderCaptured ? PointerLockPos : (ImGuiReady ? ZL_Vector(-1, -1) : ((PointerLock && !DBPS_IsShowingOSD()) ? PointerLockPos : (SDL_GetMouseFocus() ? ZL_SdlQueryMousePos() : ZLCENTER))));
	const ZL_Rectf& rec = (osd ? osd_rec : core_rec);
	mx = ((p.x <= rec.left) ? (int16_t)-0x7fff : ((p.x >= rec.right) ? (int16_t)0x7fff : (int16_t)((p.x - rec.left) / rec.Width() * 65534.99f - 32767.495f)));
	my = ((p.y <= rec.low)  ? (int16_t)0x7fff : ((p.y >= rec.high)  ? (int16_t)-0x7fff : (int16_t)((p.y - rec.low) / rec.Height() * -65534.99f - 32767.495f)));
}

void DBPS_RequestSaveLoad(bool save, bool load)
{
	DoSave = save;
	DoLoad = load;
}

bool DBPS_HaveSaveSlot()
{
	if (DoSave) return true;
	FILE* f = fopen_wrap(GetSavePath().c_str(), "rb");
	if (f) fclose(f);
	return (f != NULL);
}

void DBPS_OnContentLoad(const char* name, const char* dir, size_t dirlen)
{
	extern void ZL_SdlSetTitle(const char* newtitle);
	ZL_SdlSetTitle(ZL_String("SOFIA Space - ").append(name).c_str());
	if (dirlen)
	{
		ZL_String contentPath(dir, dirlen + (size_t)(dirlen == 2 && dir[1] == ':' && dir[2] == '\\'));
		Cross::NormalizePath(Cross::MakePathAbsolute(contentPath));
		if (ZL_Application::SettingsGet("interface_contentpath") != contentPath)
		{
			ZL_Application::SettingsSet("interface_contentpath", contentPath);
			DirtySettings();
		}
		if (DBPS_BrowsePath != contentPath) // to set the browse path when loading via command line
			DBPS_BrowsePath = contentPath;
	}
	SynchronizeSettings(true);
	AudioSkip = true;
}

void DBPS_OnReset()
{
}

static bool OnKeyUseHotKey(ZL_KeyboardEvent& e)
{
	//static const char* zlknames[] = { "UNKNOWN", NULL, NULL, NULL, "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "RETURN", "ESCAPE", "BACKSPACE", "TAB", "SPACE", "MINUS", "EQUALS", "LEFTBRACKET", "RIGHTBRACKET", "BACKSLASH", "SHARP", "SEMICOLON", "APOSTROPHE", "GRAVE", "COMMA", "PERIOD", "SLASH", "CAPSLOCK", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12", "PRINTSCREEN", "SCROLLLOCK", "PAUSE", "INSERT", "HOME", "PAGEUP", "DELETE", "END", "PAGEDOWN", "RIGHT", "LEFT", "DOWN", "UP", "NUMLOCKCLEAR", "KP_DIVIDE", "KP_MULTIPLY", "KP_MINUS", "KP_PLUS", "KP_ENTER", "KP_1", "KP_2", "KP_3", "KP_4", "KP_5", "KP_6", "KP_7", "KP_8", "KP_9", "KP_0", "KP_PERIOD", "NONUSBACKSLASH", "APPLICATION", "POWER", "KP_EQUALS", "F13", "F14", "F15", "F16", "F17", "F18", "F19", "F20", "F21", "F22", "F23", "F24", "EXECUTE", "HELP", "MENU", "SELECT", "STOP", "AGAIN", "UNDO", "CUT", "COPY", "PASTE", "FIND", "MUTE", "VOLUMEUP", "VOLUMEDOWN", NULL, NULL, NULL, "KP_COMMA", "KP_EQUALSAS400", "INTERNATIONAL1", "INTERNATIONAL2", "INTERNATIONAL3", "INTERNATIONAL4", "INTERNATIONAL5", "INTERNATIONAL6", "INTERNATIONAL7", "INTERNATIONAL8", "INTERNATIONAL9", "LANG1", "LANG2", "LANG3", "LANG4", "LANG5", "LANG6", "LANG7", "LANG8", "LANG9", "ALTERASE", "SYSREQ", "CANCEL", "CLEAR", "PRIOR", "RETURN2", "SEPARATOR", "OUT", "OPER", "CLEARAGAIN", "CRSEL", "EXSEL", NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, "KP_00", "KP_000", "THOUSANDSSEPARATOR", "DECIMALSEPARATOR", "CURRENCYUNIT", "CURRENCYSUBUNIT", "KP_LEFTPAREN", "KP_RIGHTPAREN", "KP_LEFTBRACE", "KP_RIGHTBRACE", "KP_TAB", "KP_BACKSPACE", "KP_A", "KP_B", "KP_C", "KP_D", "KP_E", "KP_F", "KP_XOR", "KP_POWER", "KP_PERCENT", "KP_LESS", "KP_GREATER", "KP_AMPERSAND", "KP_DBLAMPERSAND", "KP_VERTICALBAR", "KP_DBLVERTICALBAR", "KP_COLON", "KP_HASH", "KP_SPACE", "KP_AT", "KP_EXCLAM", "KP_MEMSTORE", "KP_MEMRECALL", "KP_MEMCLEAR", "KP_MEMADD", "KP_MEMSUBTRACT", "KP_MEMMULTIPLY", "KP_MEMDIVIDE", "KP_PLUSMINUS", "KP_CLEAR", "KP_CLEARENTRY", "KP_BINARY", "KP_OCTAL", "KP_DECIMAL", "KP_HEXADECIMAL", NULL, NULL, "LCTRL", "LSHIFT", "LALT", "LGUI", "RCTRL", "RSHIFT", "RALT", "RGUI",  NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, "MODE", "AUDIONEXT", "AUDIOPREV", "AUDIOSTOP", "AUDIOPLAY", "AUDIOMUTE", "MEDIASELECT", "WWW", "MAIL", "CALCULATOR", "COMPUTER", "AC_SEARCH", "AC_HOME", "AC_BACK", "AC_FORWARD", "AC_STOP", "AC_REFRESH", "AC_BOOKMARKS", "BRIGHTNESSDOWN", "BRIGHTNESSUP", "DISPLAYSWITCH", "KBDILLUMTOGGLE", "KBDILLUMDOWN", "KBDILLUMUP", "EJECT", "SLEEP",  }; 
	//ZL_LOG("KEY", "DOWN: %d - %s", (int)e.is_down, zlknames[(int)e.key]);
	static bool pressedFs[12], pressedAltReturn, pressedApplication;
	static bool pressedMidiNext, pressedMidiNextF12;
	const bool midiNextKey = (e.key == ZLK_SCROLLLOCK);
	if (midiNextKey || pressedMidiNext)
	{
		if (e.is_down && !pressedMidiNext)
		{
			pressedMidiNext = true;
			if (!SofiMidiNext())
				vecNotify.push_back({ ZL_TextBuffer(fntOSD, "MIDI options unavailable"), 2000, RETRO_LOG_WARN, ZLTICKS, 0.0f });
		}
		else if (!e.is_down) pressedMidiNext = false;
		return true;
	}
	if ((e.key == ZLK_RETURN || e.key == ZLK_F4) && (!DisableSystemALT || !DBPS_IsGameRunning()))
	{
		bool onlyAlt = ((e.mod & ZLKMOD_ALT) && !(e.mod & (ZLKMOD_CTRL|ZLKMOD_SHIFT|ZLKMOD_META)));
		if (e.key == ZLK_F4 && onlyAlt) { if (e.is_down) ZL_Application::Quit(); return true; }
		if (e.key == ZLK_RETURN)
		{
			if ((e.is_down && !onlyAlt) || pressedAltReturn == e.is_down) return false;
			pressedAltReturn = e.is_down;
			if (e.is_down) ZL_Display::ToggleFullscreen();
			return true;
		}
	}
	if (e.key == ZLK_APPLICATION) pressedApplication = e.is_down;
	const int f = (e.key - ZLK_F1);
	if (f < 0 || f > 11) return false;
	unsigned short mod = ((e.mod & ZLKMOD_CTRL) ? ZLKMOD_CTRL : 0) | ((e.mod & ZLKMOD_SHIFT) ? ZLKMOD_SHIFT : 0) | ((e.mod & ZLKMOD_ALT) ? ZLKMOD_ALT : 0) | ((e.mod & ZLKMOD_META) ? ZLKMOD_META : 0) | (pressedApplication ? ZLKMOD_MODE : 0);
	const bool midiNextF12 = (e.key == ZLK_F12 && HotkeyMod != 0 && (mod & HotkeyMod) == HotkeyMod && !(mod & ((ZLKMOD_CTRL|ZLKMOD_SHIFT|ZLKMOD_ALT|ZLKMOD_META|ZLKMOD_MODE)&~HotkeyMod)));
	if (midiNextF12 || pressedMidiNextF12)
	{
		if (e.is_down && !pressedMidiNextF12)
		{
			pressedMidiNextF12 = true;
			if (!SofiMidiNext())
				vecNotify.push_back({ ZL_TextBuffer(fntOSD, "MIDI options unavailable"), 2000, RETRO_LOG_WARN, ZLTICKS, 0.0f });
		}
		else if (!e.is_down) pressedMidiNextF12 = false;
		return true;
	}
	if ((e.is_down && ((mod & HotkeyMod) != HotkeyMod || (mod & ((ZLKMOD_CTRL|ZLKMOD_SHIFT|ZLKMOD_ALT|ZLKMOD_META|ZLKMOD_MODE)&~HotkeyMod)))) || pressedFs[f] == e.is_down) return false;
	pressedFs[f] = e.is_down;
	switch (f)
	{
		case (HOTKEY_F_QUICKSAVE-1):   if (e.is_down) RunSave(); return true;
		case (HOTKEY_F_QUICKLOAD-1):   if (e.is_down) RunLoad(); return true;
		case (HOTKEY_F_FULLSCREEN-1):  if (e.is_down) ZL_Display::ToggleFullscreen(); return true;
		case (HOTKEY_F_PAUSE-1):
			if (!e.is_down) return true;
			if (ThrottleMode == RETRO_THROTTLE_FRAME_STEPPING) ApplyFPSLimit(RETRO_THROTTLE_NONE, true);
			else ApplyFPSLimit(RETRO_THROTTLE_FRAME_STEPPING);
			return true;
		case (HOTKEY_F_SLOWMOTION-1):
		case (HOTKEY_F_FASTFORWARD-1):
		{
			unsigned char newMode = (f == (HOTKEY_F_SLOWMOTION-1) ? RETRO_THROTTLE_SLOW_MOTION : RETRO_THROTTLE_FAST_FORWARD);
			if (SpeedModHold)
			{
				if (e.is_down) ApplyFPSLimit(newMode);
				else if (ThrottleMode == newMode) ApplyFPSLimit(RETRO_THROTTLE_NONE, true);
			}
			else if (e.is_down)
			{
				ApplyFPSLimit((ThrottleMode == newMode ? RETRO_THROTTLE_NONE : newMode), true);
			}
			return true;
		}
	}
	return false;
}

static ImGuiKey SofiImGuiKeyFromZL(int key)
{
	if (key >= ZLK_A && key <= ZLK_Z) return (ImGuiKey)(ImGuiKey_A + (key - ZLK_A));
	if (key >= ZLK_1 && key <= ZLK_9) return (ImGuiKey)(ImGuiKey_1 + (key - ZLK_1));
	switch (key)
	{
		case ZLK_0: return ImGuiKey_0;
		case ZLK_RETURN: return ImGuiKey_Enter;
		case ZLK_ESCAPE: return ImGuiKey_Escape;
		case ZLK_BACKSPACE: return ImGuiKey_Backspace;
		case ZLK_TAB: return ImGuiKey_Tab;
		case ZLK_SPACE: return ImGuiKey_Space;
		case ZLK_DELETE: return ImGuiKey_Delete;
		case ZLK_INSERT: return ImGuiKey_Insert;
		case ZLK_HOME: return ImGuiKey_Home;
		case ZLK_END: return ImGuiKey_End;
		case ZLK_PAGEUP: return ImGuiKey_PageUp;
		case ZLK_PAGEDOWN: return ImGuiKey_PageDown;
		case ZLK_LEFT: return ImGuiKey_LeftArrow;
		case ZLK_RIGHT: return ImGuiKey_RightArrow;
		case ZLK_UP: return ImGuiKey_UpArrow;
		case ZLK_DOWN: return ImGuiKey_DownArrow;
		case ZLK_LCTRL: case ZLK_RCTRL: return ImGuiKey_LeftCtrl;
		case ZLK_LSHIFT: case ZLK_RSHIFT: return ImGuiKey_LeftShift;
		case ZLK_LALT: case ZLK_RALT: return ImGuiKey_LeftAlt;
		case ZLK_LGUI: case ZLK_RGUI: return ImGuiKey_LeftSuper;
		default: return ImGuiKey_None;
	}
}

static void SofiImGuiAddTextCharacter(const ZL_KeyboardEvent& e)
{
	ImGuiIO& io = ImGui::GetIO();
	const bool shift = (e.mod & ZLKMOD_SHIFT) != 0;
	const bool caps = (e.mod & ZLKMOD_CAPS) != 0;
	unsigned int c = 0;
	if (e.key >= ZLK_A && e.key <= ZLK_Z)
	{
		c = (unsigned int)('a' + (e.key - ZLK_A));
		if (shift != caps) c -= ('a' - 'A');
	}
	else if (e.key >= ZLK_1 && e.key <= ZLK_9)
	{
		static const char shifted[] = "!@#$%^&*(";
		c = (unsigned int)(shift ? shifted[e.key - ZLK_1] : ('1' + (e.key - ZLK_1)));
	}
	else if (e.key == ZLK_0) c = shift ? ')' : '0';
	else
	{
		switch (e.key)
		{
			case ZLK_SPACE: c = ' '; break;
			case ZLK_MINUS: c = shift ? '_' : '-'; break;
			case ZLK_EQUALS: c = shift ? '+' : '='; break;
			case ZLK_LEFTBRACKET: c = shift ? '{' : '['; break;
			case ZLK_RIGHTBRACKET: c = shift ? '}' : ']'; break;
			case ZLK_BACKSLASH: c = shift ? '|' : 92; break;
			case ZLK_SEMICOLON: c = shift ? ':' : ';'; break;
			case ZLK_APOSTROPHE: c = shift ? '"' : 39; break;
			case ZLK_GRAVE: c = shift ? '~' : 96; break;
			case ZLK_COMMA: c = shift ? '<' : ','; break;
			case ZLK_PERIOD: c = shift ? '>' : '.'; break;
			case ZLK_SLASH: c = shift ? '?' : '/'; break;
			case ZLK_SHARP: c = shift ? '~' : '#'; break;
			default: break;
		}
	}
	if (c) io.AddInputCharacter(c);
}

static void OnKeyDown(ZL_KeyboardEvent& e)
{
	if (IntroActive && e.is_down) { IntroDismissRequested = true; return; }
	if (ImGuiReady) SofiActivateImGuiContextForCurrentSkin();
	if (ImGuiReady && SofiUIVisible && !SofiCommanderCaptured && ImGui::GetIO().WantTextInput)
	{
		SofiImGuiKeyboardCaptured = true;
		ImGuiIO& io = ImGui::GetIO();
		const ImGuiKey key = SofiImGuiKeyFromZL(e.key);
		if (key != ImGuiKey_None) io.AddKeyEvent(key, true);
		io.AddKeyEvent(ImGuiKey_ModCtrl, (e.mod & ZLKMOD_CTRL) != 0);
		io.AddKeyEvent(ImGuiKey_ModShift, (e.mod & ZLKMOD_SHIFT) != 0);
		io.AddKeyEvent(ImGuiKey_ModAlt, (e.mod & ZLKMOD_ALT) != 0);
		io.AddKeyEvent(ImGuiKey_ModSuper, (e.mod & ZLKMOD_META) != 0);
		if (!e.is_repeat) SofiImGuiAddTextCharacter(e);
		return;
	}
	if (OnKeyUseHotKey(e)) return;
	unsigned rk = (unsigned)ZLKtoRETROKEY[e.key];
	if (e.is_repeat || rk == RETROK_UNKNOWN) return;
	RETROKDown[rk] = true;
	uint16_t mod =
		((e.mod & (ZLKMOD_SHIFT)) ? RETROKMOD_SHIFT : 0) |
		((e.mod & (ZLKMOD_CTRL)) ? RETROKMOD_CTRL : 0) |
		((e.mod & (ZLKMOD_ALT)) ? RETROKMOD_ALT : 0) |
		((e.mod & (ZLKMOD_META)) ? RETROKMOD_META : 0) |
		((e.mod & (ZLKMOD_NUM)) ? RETROKMOD_NUMLOCK : 0) |
		((e.mod & (ZLKMOD_CAPS)) ? RETROKMOD_CAPSLOCK : 0) |
		((e.mod & (ZLKMOD_RESERVED)) ? RETROKMOD_SCROLLOCK : 0);
	retro_keyboard_event_cb(true, rk, 0, mod);
}

static void OnKeyUp(ZL_KeyboardEvent& e)
{
	if (ImGuiReady) SofiActivateImGuiContextForCurrentSkin();
	if (ImGuiReady && SofiUIVisible && !SofiCommanderCaptured &&
		(SofiImGuiKeyboardCaptured || ImGui::GetIO().WantTextInput))
	{
		ImGuiIO& io = ImGui::GetIO();
		const ImGuiKey key = SofiImGuiKeyFromZL(e.key);
		if (key != ImGuiKey_None) io.AddKeyEvent(key, false);
		io.AddKeyEvent(ImGuiKey_ModCtrl, (e.mod & ZLKMOD_CTRL) != 0);
		io.AddKeyEvent(ImGuiKey_ModShift, (e.mod & ZLKMOD_SHIFT) != 0);
		io.AddKeyEvent(ImGuiKey_ModAlt, (e.mod & ZLKMOD_ALT) != 0);
		io.AddKeyEvent(ImGuiKey_ModSuper, (e.mod & ZLKMOD_META) != 0);
		SofiImGuiKeyboardCaptured = io.WantTextInput;
		return;
	}
	if (OnKeyUseHotKey(e)) return;
	unsigned rk = (unsigned)ZLKtoRETROKEY[e.key];
	if (rk == RETROK_UNKNOWN || !RETROKDown[rk]) return;
	RETROKDown[rk] = false;
	retro_keyboard_event_cb(false, (unsigned)ZLKtoRETROKEY[e.key], 0, 0);
}

static bool SofiLauncherSelectSetup()
{
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	wchar_t selectedPath[32768] = {};
	static const wchar_t* fileFilter = SofiIsEnglish() ? L"MS-DOS executable (*.exe)\0*.exe\0All files (*.*)\0*.*\0\0" : L"Ejecutable MS-DOS (*.exe)\0*.exe\0Todos los archivos (*.*)\0*.*\0\0";
	HWND owner = GetActiveWindow();
	if (!owner) owner = GetForegroundWindow();
	OPENFILENAMEW dialog = {};
	dialog.hwndOwner = owner;
	dialog.lStructSize = sizeof(dialog);
	dialog.lpstrFilter = fileFilter;
	dialog.lpstrFile = selectedPath;
	dialog.nMaxFile = (DWORD)(sizeof(selectedPath) / sizeof(selectedPath[0]));
	dialog.lpstrTitle = SofiIsEnglish() ? L"Select MS-DOS setup executable" : L"Seleccionar ejecutable de configuración MS-DOS";
	dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	HMODULE commonDialogs = LoadLibraryW(L"comdlg32.dll");
	if (!commonDialogs) return false;
	typedef BOOL (WINAPI *SofiGetOpenFileNameW)(LPOPENFILENAMEW);
	SofiGetOpenFileNameW showOpenDialog = (SofiGetOpenFileNameW)GetProcAddress(commonDialogs, "GetOpenFileNameW");
	const bool accepted = showOpenDialog && showOpenDialog(&dialog);
	FreeLibrary(commonDialogs);
	Sleep(500);
	if (owner)
	{
		ShowWindow(owner, SW_RESTORE);
		BringWindowToTop(owner);
		SetForegroundWindow(owner);
	}
	if (!accepted) return false;
	const int length = WideCharToMultiByte(CP_UTF8, 0, selectedPath, -1, NULL, 0, NULL, NULL);
	if (length <= 1) return false;
	std::vector<char> utf8((size_t)length);
	if (!WideCharToMultiByte(CP_UTF8, 0, selectedPath, -1, utf8.data(), length, NULL, NULL)) return false;
	SofiLauncherSetupPath.assign(utf8.data());
	ZL_Application::SettingsSet("interface_launcher_setup", SofiLauncherSetupPath.c_str());
	DirtySettings();
	return true;
#else
	return false;
#endif
}

static bool SofiLauncherSelectExe()
{
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	wchar_t selectedPath[32768] = {};
	static const wchar_t* fileFilter = SofiIsEnglish() ? L"MS-DOS executables (*.exe;*.com;*.bat)\0*.exe;*.com;*.bat\0All files (*.*)\0*.*\0\0" : L"Ejecutables MS-DOS (*.exe;*.com;*.bat)\0*.exe;*.com;*.bat\0Todos los archivos (*.*)\0*.*\0\0";
	HWND owner = GetActiveWindow();
	if (!owner) owner = GetForegroundWindow();
	OPENFILENAMEW dialog = {};
	dialog.hwndOwner = owner;
	dialog.lStructSize = sizeof(dialog);
	dialog.lpstrFilter = fileFilter;
	dialog.lpstrFile = selectedPath;
	dialog.nMaxFile = (DWORD)(sizeof(selectedPath) / sizeof(selectedPath[0]));
	dialog.lpstrTitle = SofiIsEnglish() ? L"Select game executable" : L"Seleccionar ejecutable del juego";
	dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

	// Resolve the common-dialog function dynamically so no extra linker dependency is needed.
	HMODULE commonDialogs = LoadLibraryW(L"comdlg32.dll");
	if (!commonDialogs) return false;
	typedef BOOL (WINAPI *SofiGetOpenFileNameW)(LPOPENFILENAMEW);
	SofiGetOpenFileNameW showOpenDialog = (SofiGetOpenFileNameW)GetProcAddress(commonDialogs, "GetOpenFileNameW");
	const bool accepted = (showOpenDialog && showOpenDialog(&dialog));
	FreeLibrary(commonDialogs);
	Sleep(500);
	if (owner)
	{
		ShowWindow(owner, SW_RESTORE);
		BringWindowToTop(owner);
		SetForegroundWindow(owner);
	}
	if (!accepted) return false;

	const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, selectedPath, -1, NULL, 0, NULL, NULL);
	if (utf8Length <= 1) return false;
	std::vector<char> utf8Path((size_t)utf8Length);
	if (!WideCharToMultiByte(CP_UTF8, 0, selectedPath, -1, utf8Path.data(), utf8Length, NULL, NULL)) return false;
	SofiLauncherExePath.assign(utf8Path.data());
	ZL_Application::SettingsSet("interface_launcher_exe", SofiLauncherExePath.c_str());
	DirtySettings();
	return true;
#else
	return false;
#endif
}


// Per-game launcher artwork: private 153x198 stretched copy, size-limited.
static std::string SofiLauncherDataPath, SofiLauncherImagePath, SofiLauncherImageStatus;
static std::string SofiLauncherProfileStatus;
static std::map<std::string, std::string> SofiLauncherVideoDraft, SofiLauncherAudioDraft, SofiLauncherCoreDraft;
static std::string SofiLauncherVideoDraftExe, SofiLauncherAudioDraftExe, SofiLauncherCoreDraftExe, SofiLauncherVideoDraftCyclesMax;

static bool SofiLauncherVideoDraftDirty = false, SofiLauncherAudioDraftDirty = false, SofiLauncherCoreDraftDirty = false, SofiLauncherPropertiesWasOpen = false;
static std::string SofiLauncherLibraryPath()
{
	if (SofiLauncherDataPath.empty()) return std::string();
	std::string path = SofiLauncherDataPath;
	path.append(1, CROSS_FILESPLIT);
	path += "GLProfiles";
	path.append(1, CROSS_FILESPLIT);
	path += "library.cfg";
	return path;
}
static bool SofiLauncherSaveLibrary()
{
	if (SofiLauncherDataPath.empty()) return false;
	std::string folder = SofiLauncherDataPath;
	folder.append(1, CROSS_FILESPLIT);
	folder += "GLProfiles";
	if (libretro_vfs_implementation_dir* d = retro_vfs_opendir_impl(folder.c_str(), true)) retro_vfs_closedir_impl(d);
	else retro_vfs_mkdir_impl(folder.c_str());
	FILE* f = fopen_wrap(SofiLauncherLibraryPath().c_str(), "wb");
	if (!f) return false;
	bool ok = fprintf(f, "SOFIA_LIBRARY_V2\n%u\n", SofiLauncherNextProfileId) >= 0;
	for (const SofiGameProfileTemplate& profile : SofiLauncherProfiles)
	{
		const char* fields[] = { profile.Id().c_str(), profile.Name().c_str(), profile.exePath.c_str(), profile.setupPath.c_str(), profile.imagePath.c_str() };
		for (int i = 0; i < 5 && ok; ++i)
		{
			if (strchr(fields[i], '\t') || strchr(fields[i], '\r') || strchr(fields[i], '\n')) { ok = false; break; }
			if (fprintf(f, "%s%s", fields[i], i == 4 ? "\n" : "\t") < 0) ok = false;
		}
	}
	if (ferror(f)) ok = false;
	if (fclose(f) != 0) ok = false;
	return ok;
}
static void SofiLauncherLoadLibrary()
{
	SofiLauncherProfiles.clear();
	SofiLauncherNextProfileId = 1;
	const std::string path = SofiLauncherLibraryPath();
	if (path.empty()) return;
	FILE* f = fopen_wrap(path.c_str(), "rb");
	if (!f) return;
	char line[65536] = {};
	if (!fgets(line, sizeof(line), f)) { fclose(f); return; }
	const bool version1 = !strcmp(line, "SOFIA_LIBRARY_V1\n");
	const bool version2 = !strcmp(line, "SOFIA_LIBRARY_V2\n");
	if (!version1 && !version2) { fclose(f); return; }
	if (fgets(line, sizeof(line), f))
	{
		const unsigned long next = strtoul(line, NULL, 10);
		if (next > 0 && next <= 0x7fffffffUL) SofiLauncherNextProfileId = (unsigned int)next;
	}
	while (fgets(line, sizeof(line), f))
	{
		size_t len = strlen(line);
		while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
		char* fields[5] = {};
		fields[0] = line;
		int count = 1;
		for (size_t i = 0; i < len && count < (version2 ? 5 : 2); ++i)
			if (line[i] == '\t') { line[i] = 0; fields[count++] = line + i + 1; }
		if (count < 2 || !fields[0][0] || !fields[1][0]) continue;
		SofiGameProfileTemplate profile(fields[0], fields[1]);
		if (version2)
		{
			if (count > 2) profile.exePath = fields[2];
			if (count > 3) profile.setupPath = fields[3];
			if (count > 4) profile.imagePath = fields[4];
		}
		SofiLauncherProfiles.push_back(profile);
	}
	fclose(f);
}
static bool SofiLauncherCreateProfile(const char* name)
{
	if (!name || !*name || SofiLauncherNextProfileId == 0 || SofiLauncherNextProfileId >= 0x7fffffffU) return false;
	for (const char* p = name; *p; ++p) if (*p == '\n' || *p == '\r' || *p == '\t') return false;
	char id[32];
	snprintf(id, sizeof(id), "game_%08u", SofiLauncherNextProfileId);
	SofiLauncherProfiles.push_back(SofiGameProfileTemplate(id, name));
	++SofiLauncherNextProfileId;
	if (!SofiLauncherSaveLibrary())
	{
		SofiLauncherProfiles.pop_back();
		--SofiLauncherNextProfileId;
		return false;
	}
	SofiLauncherSelectedProfileId = id;
	return true;
}
static SofiGameProfileTemplate* SofiLauncherFindProfile(const std::string& id)
{
	for (SofiGameProfileTemplate& profile : SofiLauncherProfiles)
		if (profile.Id() == id) return &profile;
	return NULL;
}
static bool SofiLauncherSaveProfileLibraryEntry(SofiGameProfileTemplate& profile)
{
	(void)profile;
	if (SofiLauncherSaveLibrary()) return true;
	SofiLauncherProfileStatus = "No se pudieron guardar los cambios de esta tarjeta.";
	return false;
}

static std::string SofiLauncherGameProfilePath(const std::string& exePath)
{
	if (exePath.empty() || SofiLauncherDataPath.empty()) return std::string();
	std::string folder = SofiLauncherDataPath;
	folder.append(1, CROSS_FILESPLIT);
	folder += "GLProfiles";
	char filename[40];
	const unsigned int hash = ZL_Checksum::CRC32(exePath.c_str(), (unsigned int)exePath.size(), 0);
	snprintf(filename, sizeof(filename), "game_%08X.cfg", hash);
	folder.append(1, CROSS_FILESPLIT);
	folder += filename;
	return folder;
}

// Each profile belongs to the full executable path. Store the path too, so a hash collision cannot apply another game's settings.
struct SofiLauncherGameProfile { int filter; std::string cyclesMax; bool hasCyclesMax; std::map<std::string, std::string> videoOptions, audioOptions, coreOptions; };

static const retro_core_option_v2_definition* SofiLauncherFindCoreOption(const char* key)
{
	for (const retro_core_option_v2_definition* it = SofiCoreOptionDefinitions; it && it->key; ++it)
		if (!strcmp(it->key, key)) return it;
	return NULL;
}

struct SofiLauncherCoreOptionDef { int group; const char* label; const char* key; };
static const std::vector<SofiLauncherCoreOptionDef>& SofiLauncherGetCoreOptionDefs()
{
 static const std::vector<SofiLauncherCoreOptionDef> defs = {
  {0,"Emulated Performance","dosbox_pure_cycles"},
  {0,"Maximum Emulated Performance","dosbox_pure_cycles_max"},
  {0,"Performance Scale","dosbox_pure_cycles_scale"},
  {0,"Limit CPU Usage","dosbox_pure_cycle_limit"},
  {0,"Memory Size (restart required)","dosbox_pure_memory_size"},
  {0,"CPU Type (restart required)","dosbox_pure_cpu_type"},
  {0,"CPU Core","dosbox_pure_cpu_core"},
  {0,"Modem Type","dosbox_pure_modem"},
  {2,"Show Performance Statistics","dosbox_pure_perfstats"}
 };
 return defs;
}
static bool SofiLauncherIsValidCoreValue(const std::string& key,const std::string& value)
{
 bool valid=false;
 mtxCoreOptions.Lock();
 const retro_core_option_v2_definition* option=SofiLauncherFindCoreOption(key.c_str());
 if(option&&option->values) for(int i=0;option->values[i].value;++i) if(value==option->values[i].value){valid=true;break;}
 mtxCoreOptions.Unlock();
 return valid;
}
static void SofiLauncherCompleteCoreOptions(std::map<std::string,std::string>& values)
{
 for(const SofiLauncherCoreOptionDef& d:SofiLauncherGetCoreOptionDefs())
 {
  if(values.find(d.key)!=values.end()) continue;
  mtxCoreOptions.Lock();
  const retro_core_option_v2_definition* option=SofiLauncherFindCoreOption(d.key);
  const char* v=option?GetSetting(d.key,option->default_value):NULL;
  values[d.key]=v?v:(option&&option->default_value?option->default_value:"");
  mtxCoreOptions.Unlock();
 }
}
static bool SofiLauncherIsValidAudioValue(const std::string& key,const std::string& value)
{
 for(const SofiAudioOptionDef& d:SofiGetAudioOptionDefs()) if(key==d.key) for(int i=0;i<d.count;++i) if(value==d.values[i]) return true;
 if(key=="dosbox_pure_midi"){bool valid=false;mtxCoreOptions.Lock();const retro_core_option_v2_definition* o=SofiLauncherFindCoreOption(key.c_str());if(o&&o->values)for(int i=0;o->values[i].value;++i)if(value==o->values[i].value){valid=true;break;}mtxCoreOptions.Unlock();return valid;}
 return false;
}
static bool SofiLauncherIsValidCyclesMax(const char* value)
{
	if (!value || !*value) return false;
	mtxCoreOptions.Lock();
	const retro_core_option_v2_definition* option = SofiLauncherFindCoreOption("dosbox_pure_cycles_max");
	bool valid = false;
	if (option && option->values)
		for (int i = 0; option->values[i].value; ++i)
			if (!strcmp(value, option->values[i].value)) { valid = true; break; }
	mtxCoreOptions.Unlock();
	return valid;
}

static bool SofiLauncherLoadGameProfile(const std::string& exePath, SofiLauncherGameProfile& profile)
{
	const std::string path = SofiLauncherGameProfilePath(exePath);
	if (path.empty()) return false;
	FILE* f = fopen_wrap(path.c_str(), "rb");
	if (!f) return false;
	if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
	const long size = ftell(f);
	if (size <= 0 || size > 131072 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return false; }
	std::vector<char> data((size_t)size + 1, 0);
	const size_t read = fread(data.data(), 1, (size_t)size, f);
	fclose(f);
	if (read != (size_t)size) return false;
	const std::string contents(data.data(), read);
	const size_t first = contents.find('\n');
	if (first == std::string::npos) return false;
	const std::string header = contents.substr(0, first);
	if (header != "SOFIA_GAME_PROFILE_V1" && header != "SOFIA_GAME_PROFILE_V2" && header != "SOFIA_GAME_PROFILE_V3") return false;
	const size_t second = contents.find('\n', first + 1);
	if (second == std::string::npos || contents.substr(first + 1, second - first - 1) != exePath) return false;
	const size_t third = contents.find('\n', second + 1);
	const std::string filterText = contents.substr(second + 1, third == std::string::npos ? std::string::npos : third - second - 1);
	char* parseEnd = NULL;
	const long filter = strtol(filterText.c_str(), &parseEnd, 10);
	if (parseEnd == filterText.c_str() || *parseEnd || filter < 0 || filter > 5) return false;
	profile.filter = (int)filter;
	profile.hasCyclesMax = false;
	profile.cyclesMax.clear();
	profile.videoOptions.clear();
	profile.audioOptions.clear();
	profile.coreOptions.clear();
	if ((header == "SOFIA_GAME_PROFILE_V2" || header == "SOFIA_GAME_PROFILE_V3") && third != std::string::npos)
	{
		const size_t fourth = contents.find('\n', third + 1);
		const std::string value = contents.substr(third + 1, fourth == std::string::npos ? std::string::npos : fourth - third - 1);
		if (SofiLauncherIsValidCyclesMax(value.c_str())) { profile.cyclesMax = value; profile.hasCyclesMax = true; profile.coreOptions["dosbox_pure_cycles_max"] = value; }
		if (header == "SOFIA_GAME_PROFILE_V3" && fourth != std::string::npos)
		{
			std::string::size_type pos = fourth + 1;
			while (pos < contents.size())
			{
				const std::string::size_type lineEnd = contents.find('\n', pos);
				const std::string line = contents.substr(pos, lineEnd == std::string::npos ? std::string::npos : lineEnd - pos);
				const std::string::size_type equals = line.find('=');
				if (equals != std::string::npos)
				{
					std::string key = line.substr(0, equals);
					const std::string optionValue = line.substr(equals + 1);
					if (key.compare(0,6,"AUDIO:")==0) { key.erase(0,6); if(SofiLauncherIsValidAudioValue(key,optionValue)) profile.audioOptions[key]=optionValue; }
					else if (key.compare(0,5,"CORE:")==0) { key.erase(0,5); if(key!="dosbox_pure_cycles_max" && SofiLauncherIsValidCoreValue(key,optionValue)) profile.coreOptions[key]=optionValue; }
					else for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs())
						if (key == def.key) for (int i = 0; i < def.count; ++i) if (optionValue == def.values[i]) profile.videoOptions[key] = optionValue;
				}
				if (lineEnd == std::string::npos) break;
				pos = lineEnd + 1;
			}
		}
	}
	return true;
}

static bool SofiLauncherSaveGameProfile(const std::string& exePath, int filter, const std::string& cyclesMax, const std::map<std::string, std::string>& videoOptions, const std::map<std::string, std::string>& audioOptions, const std::map<std::string, std::string>& coreOptions)
{
	const std::string path = SofiLauncherGameProfilePath(exePath);
	if (path.empty() || filter < 0 || filter > 5 || (!cyclesMax.empty() && !SofiLauncherIsValidCyclesMax(cyclesMax.c_str()))) return false;
	for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs())
	{
		std::map<std::string, std::string>::const_iterator it = videoOptions.find(def.key);
		if (it == videoOptions.end()) return false;
		bool valid = false;
		for (int i = 0; i < def.count; ++i) if (it->second == def.values[i]) { valid = true; break; }
		if (!valid) return false;
	}
	for(const SofiAudioOptionDef& d:SofiGetAudioOptionDefs()){auto it=audioOptions.find(d.key);if(it==audioOptions.end()||!SofiLauncherIsValidAudioValue(it->first,it->second))return false;}
	for(const SofiLauncherCoreOptionDef& d:SofiLauncherGetCoreOptionDefs()) { if(!strcmp(d.key,"dosbox_pure_cycles_max")) continue; auto it=coreOptions.find(d.key); if(it==coreOptions.end()||!SofiLauncherIsValidCoreValue(it->first,it->second)) return false; }
	std::map<std::string,std::string>::const_iterator midi=audioOptions.find("dosbox_pure_midi");
	if(midi!=audioOptions.end()&&!SofiLauncherIsValidAudioValue(midi->first,midi->second))return false;
	std::string folder = SofiLauncherDataPath;
	folder.append(1, CROSS_FILESPLIT);
	folder += "GLProfiles";
	if (retro_vfs_mkdir_impl(folder.c_str()) == -1) return false;
	FILE* f = fopen_wrap(path.c_str(), "wb");
	if (!f) return false;
	bool ok = fprintf(f, "SOFIA_GAME_PROFILE_V3\n%s\n%d\n%s\n", exePath.c_str(), filter, cyclesMax.c_str()) > 0 && !ferror(f);
	for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs())
	{
		std::map<std::string, std::string>::const_iterator it = videoOptions.find(def.key);
		if (ok && fprintf(f, "%s=%s\n", def.key, it->second.c_str()) < 0) ok = false;
	}
	for(const SofiAudioOptionDef& d:SofiGetAudioOptionDefs()){auto it=audioOptions.find(d.key);if(ok&&fprintf(f,"AUDIO:%s=%s\n",d.key,it->second.c_str())<0)ok=false;}
	if(midi!=audioOptions.end()&&ok&&fprintf(f,"AUDIO:dosbox_pure_midi=%s\n",midi->second.c_str())<0)ok=false;
	for(const SofiLauncherCoreOptionDef& d:SofiLauncherGetCoreOptionDefs()) { if(!strcmp(d.key,"dosbox_pure_cycles_max")) continue; auto it=coreOptions.find(d.key); if(ok&&fprintf(f,"CORE:%s=%s\n",d.key,it->second.c_str())<0)ok=false; }
	if (ferror(f)) ok = false;
	if (fclose(f) != 0) ok = false;
	return ok;
}


static void SofiLauncherInitializePropertiesDrafts(const std::string& exePath)
{
	if (exePath.empty()) return;
	SofiLauncherGameProfile loaded;
	const bool hasProfile = SofiLauncherLoadGameProfile(exePath, loaded);
	SofiLauncherVideoDraft.clear();
	for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs())
	{
		std::string value;
		if (hasProfile) { auto saved = loaded.videoOptions.find(def.key); if (saved != loaded.videoOptions.end()) value = saved->second; }
		if (value.empty() && hasProfile && loaded.videoOptions.find(def.key) == loaded.videoOptions.end() && !strcmp(def.key, "interface_crtfilter"))
			value = loaded.filter == 0 ? "false" : std::to_string(loaded.filter);
		if (value.empty()) { mtxCoreOptions.Lock(); const char* globalValue = GetSetting(def.key, def.defaultValue); value = globalValue ? globalValue : def.defaultValue; mtxCoreOptions.Unlock(); }
		bool valid = false; for (int i = 0; i < def.count; ++i) if (value == def.values[i]) { valid = true; break; }
		SofiLauncherVideoDraft[def.key] = valid ? value : def.defaultValue;
	}
	SofiLauncherAudioDraft.clear();
	for (const SofiAudioOptionDef& def : SofiGetAudioOptionDefs())
	{
		std::string value; auto saved = loaded.audioOptions.find(def.key);
		if (hasProfile && saved != loaded.audioOptions.end()) value = saved->second;
		if (value.empty()) { mtxCoreOptions.Lock(); const char* globalValue = GetSetting(def.key, def.defaultValue); value = globalValue ? globalValue : def.defaultValue; mtxCoreOptions.Unlock(); }
		if (!SofiLauncherIsValidAudioValue(def.key, value)) value = def.defaultValue;
		SofiLauncherAudioDraft[def.key] = value;
	}
	mtxCoreOptions.Lock();
	const retro_core_option_v2_definition* midi = SofiLauncherFindCoreOption("dosbox_pure_midi");
	if (midi && midi->values && midi->values[0].value)
	{
		auto saved = loaded.audioOptions.find("dosbox_pure_midi");
		if (hasProfile && saved != loaded.audioOptions.end()) SofiLauncherAudioDraft["dosbox_pure_midi"] = saved->second;
		else { const char* globalValue = GetSetting("dosbox_pure_midi", midi->default_value); if (globalValue) SofiLauncherAudioDraft["dosbox_pure_midi"] = globalValue; }
	}
	mtxCoreOptions.Unlock();
	SofiLauncherCoreDraft.clear(); if (hasProfile) SofiLauncherCoreDraft = loaded.coreOptions;
	for (const SofiLauncherCoreOptionDef& def : SofiLauncherGetCoreOptionDefs())
	{
		std::string value; auto saved = SofiLauncherCoreDraft.find(def.key);
		if (hasProfile && saved != SofiLauncherCoreDraft.end()) value = saved->second;
		if (value.empty()) { mtxCoreOptions.Lock(); const retro_core_option_v2_definition* option = SofiLauncherFindCoreOption(def.key); const char* globalValue = option ? GetSetting(def.key, option->default_value) : NULL; value = globalValue ? globalValue : (option && option->default_value ? option->default_value : ""); mtxCoreOptions.Unlock(); }
		if (!SofiLauncherIsValidCoreValue(def.key, value)) { mtxCoreOptions.Lock(); const retro_core_option_v2_definition* option = SofiLauncherFindCoreOption(def.key); value = option && option->default_value ? option->default_value : ""; mtxCoreOptions.Unlock(); }
		SofiLauncherCoreDraft[def.key] = value;
	}
	if (hasProfile && loaded.hasCyclesMax)
		SofiLauncherCoreDraft["dosbox_pure_cycles_max"] = loaded.cyclesMax;
	SofiLauncherVideoDraftCyclesMax = SofiLauncherCoreDraft.find("dosbox_pure_cycles_max") != SofiLauncherCoreDraft.end() ? SofiLauncherCoreDraft["dosbox_pure_cycles_max"] : "";
	SofiLauncherVideoDraftExe = exePath; SofiLauncherAudioDraftExe = exePath; SofiLauncherCoreDraftExe = exePath;
	SofiLauncherVideoDraftDirty = false; SofiLauncherAudioDraftDirty = false; SofiLauncherCoreDraftDirty = false;
	SofiLauncherPropertiesWasOpen = true;
}

static void SofiLauncherResetPropertiesDraftsToDefaults()
{
	for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs()) SofiLauncherVideoDraft[def.key] = def.defaultValue;
	for (const SofiAudioOptionDef& def : SofiGetAudioOptionDefs()) SofiLauncherAudioDraft[def.key] = def.defaultValue;
	mtxCoreOptions.Lock();
	const retro_core_option_v2_definition* midi = SofiLauncherFindCoreOption("dosbox_pure_midi");
	if (midi && midi->default_value) SofiLauncherAudioDraft["dosbox_pure_midi"] = midi->default_value;
	for (const SofiLauncherCoreOptionDef& def : SofiLauncherGetCoreOptionDefs()) { const retro_core_option_v2_definition* option = SofiLauncherFindCoreOption(def.key); SofiLauncherCoreDraft[def.key] = option && option->default_value ? option->default_value : ""; }
	mtxCoreOptions.Unlock();
	SofiLauncherVideoDraftCyclesMax = SofiLauncherCoreDraft["dosbox_pure_cycles_max"];
	SofiLauncherVideoDraftDirty = true; SofiLauncherAudioDraftDirty = true; SofiLauncherCoreDraftDirty = true;
	SofiLauncherProfileStatus = "Valores predeterminados restaurados. Presioná GUARDAR para conservarlos.";
}

static void SofiLauncherDiscardPropertiesDrafts()
{
	SofiLauncherVideoDraftExe.clear(); SofiLauncherAudioDraftExe.clear(); SofiLauncherCoreDraftExe.clear();
	SofiLauncherVideoDraftDirty = false; SofiLauncherAudioDraftDirty = false; SofiLauncherCoreDraftDirty = false;
	SofiLauncherPropertiesWasOpen = false; SofiLauncherProfileStatus.clear();
}

static void SofiLauncherApplyProfileCyclesMax(const std::string& value)
{
	if (value.empty()) return;
	mtxCoreOptions.Lock();
	ZL_Json previous = ConfigOverrides.GetByKey("dosbox_pure_cycles_max");
	SofiLauncherCyclesMaxHadPreviousOverride = ConfigOverrides.HasKey("dosbox_pure_cycles_max");
	SofiLauncherCyclesMaxPreviousOverride = (SofiLauncherCyclesMaxHadPreviousOverride && previous.GetType() == ZL_Json::TYPE_STRING) ? previous.GetString() : "";
	SofiLauncherCyclesMaxPreviousOverrideCaptured = true;
	ConfigOverrides["dosbox_pure_cycles_max"].SetString(value.c_str());
	ConfigCache.Erase("dosbox_pure_cycles_max");
	VariablesUpdated = true;
	mtxCoreOptions.Unlock();
}

static void SofiLauncherRestoreProfileCyclesMax()
{
	if (!SofiLauncherCyclesMaxPreviousOverrideCaptured) return;
	mtxCoreOptions.Lock();
	if (SofiLauncherCyclesMaxHadPreviousOverride) ConfigOverrides["dosbox_pure_cycles_max"].SetString(SofiLauncherCyclesMaxPreviousOverride.c_str());
	else ConfigOverrides.Erase("dosbox_pure_cycles_max");
	ConfigCache.Erase("dosbox_pure_cycles_max");
	VariablesUpdated = true;
	mtxCoreOptions.Unlock();
	SofiLauncherCyclesMaxPreviousOverrideCaptured = false;
	SofiLauncherCyclesMaxHadPreviousOverride = false;
	SofiLauncherCyclesMaxPreviousOverride.clear();
}

struct SofiLauncherPreviousVideoOverride { std::string key; bool hadOverride; std::string value; };
static std::vector<SofiLauncherPreviousVideoOverride> SofiLauncherPreviousVideoOverrides;
static void SofiLauncherRestoreProfileVideoOverrides();

static void SofiLauncherApplyVideoOverrides(const std::map<std::string, std::string>& values)
{
	SofiLauncherRestoreProfileVideoOverrides();
	mtxCoreOptions.Lock();
	SofiLauncherPreviousVideoOverrides.clear();
	for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs())
	{
		std::map<std::string, std::string>::const_iterator it = values.find(def.key);
		if (it == values.end()) continue;
		SofiLauncherPreviousVideoOverride previous;
		previous.key = def.key;
		previous.hadOverride = ConfigOverrides.HasKey(def.key);
		ZL_Json oldValue = ConfigOverrides.GetByKey(def.key);
		previous.value = (previous.hadOverride && oldValue.GetType() == ZL_Json::TYPE_STRING) ? oldValue.GetString() : "";
		SofiLauncherPreviousVideoOverrides.push_back(previous);
		ConfigOverrides[def.key].SetString(it->second.c_str());
		ConfigCache.Erase(def.key);
		if (!strcmp(def.key, "dosbox_pure_aspect_correction")) DoApplyGeometry = true;
	}
	if (!SofiLauncherPreviousVideoOverrides.empty()) VariablesUpdated = true;
	mtxCoreOptions.Unlock();
}

static std::vector<SofiLauncherPreviousVideoOverride> SofiLauncherPreviousAudioOverrides;
static void SofiLauncherRestoreProfileAudioOverrides(){if(SofiLauncherPreviousAudioOverrides.empty())return;mtxCoreOptions.Lock();for(const auto& p:SofiLauncherPreviousAudioOverrides){if(p.hadOverride)ConfigOverrides[p.key.c_str()].SetString(p.value.c_str());else ConfigOverrides.Erase(p.key.c_str());ConfigCache.Erase(p.key.c_str());}VariablesUpdated=true;mtxCoreOptions.Unlock();SofiLauncherPreviousAudioOverrides.clear();}
static void SofiLauncherApplyAudioOverrides(const std::map<std::string,std::string>& values){
 SofiLauncherRestoreProfileAudioOverrides();mtxCoreOptions.Lock();SofiLauncherPreviousAudioOverrides.clear();
 for(const SofiAudioOptionDef& d:SofiGetAudioOptionDefs()){auto it=values.find(d.key);if(it==values.end())continue;SofiLauncherPreviousVideoOverride p;p.key=d.key;p.hadOverride=ConfigOverrides.HasKey(d.key);ZL_Json old=ConfigOverrides.GetByKey(d.key);p.value=(p.hadOverride&&old.GetType()==ZL_Json::TYPE_STRING)?old.GetString():"";SofiLauncherPreviousAudioOverrides.push_back(p);ConfigOverrides[d.key].SetString(it->second.c_str());ConfigCache.Erase(d.key);}
 auto midi=values.find("dosbox_pure_midi");if(midi!=values.end()){SofiLauncherPreviousVideoOverride p;p.key="dosbox_pure_midi";p.hadOverride=ConfigOverrides.HasKey(p.key.c_str());ZL_Json old=ConfigOverrides.GetByKey(p.key.c_str());p.value=(p.hadOverride&&old.GetType()==ZL_Json::TYPE_STRING)?old.GetString():"";SofiLauncherPreviousAudioOverrides.push_back(p);ConfigOverrides[p.key.c_str()].SetString(midi->second.c_str());ConfigCache.Erase(p.key.c_str());}
 if(!SofiLauncherPreviousAudioOverrides.empty())VariablesUpdated=true;mtxCoreOptions.Unlock();
}
static void SofiLauncherRestoreProfileVideoOverrides()
{
	if (SofiLauncherPreviousVideoOverrides.empty()) return;
	mtxCoreOptions.Lock();
	for (const SofiLauncherPreviousVideoOverride& previous : SofiLauncherPreviousVideoOverrides)
	{
		if (previous.hadOverride) ConfigOverrides[previous.key.c_str()].SetString(previous.value.c_str());
		else ConfigOverrides.Erase(previous.key.c_str());
		ConfigCache.Erase(previous.key.c_str());
		if (previous.key == "dosbox_pure_aspect_correction") DoApplyGeometry = true;
	}
	VariablesUpdated = true;
	mtxCoreOptions.Unlock();
	SofiLauncherPreviousVideoOverrides.clear();
}

static std::vector<SofiLauncherPreviousVideoOverride> SofiLauncherPreviousCoreOverrides;
static void SofiLauncherRestoreProfileCoreOverrides()
{
 if(SofiLauncherPreviousCoreOverrides.empty()) return;
 mtxCoreOptions.Lock();
 for(const auto& p:SofiLauncherPreviousCoreOverrides){if(p.hadOverride)ConfigOverrides[p.key.c_str()].SetString(p.value.c_str());else ConfigOverrides.Erase(p.key.c_str());ConfigCache.Erase(p.key.c_str());}
 VariablesUpdated=true;mtxCoreOptions.Unlock();SofiLauncherPreviousCoreOverrides.clear();
}
static void SofiLauncherApplyCoreOverrides(const std::map<std::string,std::string>& values)
{
 SofiLauncherRestoreProfileCoreOverrides();mtxCoreOptions.Lock();SofiLauncherPreviousCoreOverrides.clear();
 for(const SofiLauncherCoreOptionDef& d:SofiLauncherGetCoreOptionDefs()){
  if(!strcmp(d.key,"dosbox_pure_cycles_max")) continue;
  auto it=values.find(d.key);if(it==values.end())continue;
  SofiLauncherPreviousVideoOverride p;p.key=d.key;p.hadOverride=ConfigOverrides.HasKey(d.key);ZL_Json old=ConfigOverrides.GetByKey(d.key);p.value=(p.hadOverride&&old.GetType()==ZL_Json::TYPE_STRING)?old.GetString():"";
  SofiLauncherPreviousCoreOverrides.push_back(p);ConfigOverrides[d.key].SetString(it->second.c_str());ConfigCache.Erase(d.key);
 }
 if(!SofiLauncherPreviousCoreOverrides.empty())VariablesUpdated=true;
 mtxCoreOptions.Unlock();
}
static std::map<std::string, unsigned int> SofiLauncherImageTextures;
static std::map<std::string, bool> SofiLauncherImageTextureAttempts;
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
static bool SofiUtf8ToWide(const std::string& in, std::wstring& out)
{
	int n=MultiByteToWideChar(CP_UTF8,0,in.c_str(),-1,NULL,0); if(n<=1) return false;
	std::vector<wchar_t> b((size_t)n); if(!MultiByteToWideChar(CP_UTF8,0,in.c_str(),-1,b.data(),n)) return false;
	out.assign(b.data()); return true;
}
static bool SofiReadImageBytes(const std::wstring& path, std::vector<unsigned char>& bytes)
{
	HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
	if(f==INVALID_HANDLE_VALUE) return false;
	LARGE_INTEGER sz; bool valid=GetFileSizeEx(f,&sz)&&sz.QuadPart>0&&sz.QuadPart<=50*1024*1024;
	if(!valid){CloseHandle(f);return false;} bytes.resize((size_t)sz.QuadPart);
	DWORD got=0; bool ok=ReadFile(f,bytes.data(),(DWORD)bytes.size(),&got,NULL)&&got==bytes.size(); CloseHandle(f);
	if(!ok) bytes.clear(); return ok;
}

static unsigned int SofiCreateBackgroundTexture(const std::vector<unsigned char>& bytes)
{
	int width=0,height=0,channels=0;
	unsigned char* pixels=stbi_load_from_memory(bytes.data(),(int)bytes.size(),&width,&height,&channels,3);
	if(!pixels||width<=0||height<=0){if(pixels)stbi_image_free(pixels);return 0;}
	typedef void (APIENTRY *GenFn)(int,unsigned int*);
	typedef void (APIENTRY *BindFn)(unsigned int,unsigned int);
	typedef void (APIENTRY *ParamFn)(unsigned int,unsigned int,int);
	typedef void (APIENTRY *ImageFn)(unsigned int,int,int,int,int,int,unsigned int,unsigned int,const void*);
	typedef void (APIENTRY *PixelStoreFn)(unsigned int,int);
	GenFn gen=(GenFn)SDL_GL_GetProcAddress("glGenTextures");
	BindFn bind=(BindFn)SDL_GL_GetProcAddress("glBindTexture");
	ParamFn param=(ParamFn)SDL_GL_GetProcAddress("glTexParameteri");
	ImageFn image=(ImageFn)SDL_GL_GetProcAddress("glTexImage2D");
	PixelStoreFn pixelStore=(PixelStoreFn)SDL_GL_GetProcAddress("glPixelStorei");
	if(!gen||!bind||!param||!image||!pixelStore){stbi_image_free(pixels);return 0;}
	unsigned int texture=0;gen(1,&texture);
	if(!texture){stbi_image_free(pixels);return 0;}
	bind(0x0DE1,texture);
	param(0x0DE1,0x2801,0x2601);param(0x0DE1,0x2800,0x2601);
	param(0x0DE1,0x2802,0x812F);param(0x0DE1,0x2803,0x812F);
	pixelStore(0x0CF5,1);image(0x0DE1,0,0x1907,width,height,0,0x1907,0x1401,pixels);
	pixelStore(0x0CF5,4);bind(0x0DE1,0);stbi_image_free(pixels);
	return texture;
}

static unsigned int SofiOS2ToolbarTextures[14] = {};
static bool SofiOS2ToolbarTextureAttempted[14] = {};
static unsigned int SofiLoadOS2ToolbarTexture(int index)
{
 if(index<0||index>=14)return 0;
 if(SofiOS2ToolbarTextures[index]||SofiOS2ToolbarTextureAttempted[index])return SofiOS2ToolbarTextures[index];
 static const char* files[14]={"00_os2_warp_logo.png","01_switch_application.png","02_lockup.png","03_find.png","04_shutdown.png",NULL,"06_object_tray.png","07_drives.png","08_printer.png","09_voice_manager.png","10_volume.png","11_system_setup.png","12_command_prompt.png","13_help.png"};
 if(!files[index])return 0;
 wchar_t exe[MAX_PATH]={};DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH);if(!n||n>=MAX_PATH)return 0;
 std::wstring path(exe,n);size_t slash=path.find_last_of(L"\\/");if(slash==std::wstring::npos)return 0;
 path.resize(slash+1);path.append(L"SOFI Space\\os2\\");
 int nn=MultiByteToWideChar(CP_UTF8,0,files[index],-1,NULL,0);if(nn<=1)return 0;
 std::vector<wchar_t> wide((size_t)nn);if(!MultiByteToWideChar(CP_UTF8,0,files[index],-1,wide.data(),nn))return 0;path.append(wide.data());
 std::vector<unsigned char> bytes;if(!SofiReadImageBytes(path,bytes)){SofiOS2ToolbarTextureAttempted[index]=true;return 0;}
 int w=0,h=0,c=0;unsigned char* px=stbi_load_from_memory(bytes.data(),(int)bytes.size(),&w,&h,&c,4);
 if(!px||w<=0||h<=0){if(px)stbi_image_free(px);SofiOS2ToolbarTextureAttempted[index]=true;return 0;}
 typedef void(APIENTRY*GenFn)(int,unsigned int*);typedef void(APIENTRY*BindFn)(unsigned int,unsigned int);typedef void(APIENTRY*ParamFn)(unsigned int,unsigned int,int);typedef void(APIENTRY*ImageFn)(unsigned int,int,int,int,int,int,unsigned int,unsigned int,const void*);typedef void(APIENTRY*PixelFn)(unsigned int,int);
 GenFn gen=(GenFn)SDL_GL_GetProcAddress("glGenTextures");BindFn bind=(BindFn)SDL_GL_GetProcAddress("glBindTexture");ParamFn param=(ParamFn)SDL_GL_GetProcAddress("glTexParameteri");ImageFn image=(ImageFn)SDL_GL_GetProcAddress("glTexImage2D");PixelFn pixel=(PixelFn)SDL_GL_GetProcAddress("glPixelStorei");
 if(!gen||!bind||!param||!image||!pixel){stbi_image_free(px);return 0;}
 unsigned int tex=0;gen(1,&tex);if(tex){bind(0x0DE1,tex);param(0x0DE1,0x2801,0x2601);param(0x0DE1,0x2800,0x2601);param(0x0DE1,0x2802,0x812F);param(0x0DE1,0x2803,0x812F);pixel(0x0CF5,1);image(0x0DE1,0,0x1908,w,h,0,0x1908,0x1401,px);pixel(0x0CF5,4);SofiOS2ToolbarTextures[index]=tex;}
 bind(0x0DE1,0);stbi_image_free(px);if(!tex)SofiOS2ToolbarTextureAttempted[index]=true;return tex;
}
static unsigned int SofiOS2DesktopTextures[9] = {};
static bool SofiOS2DesktopTextureAttempted[9] = {};
static unsigned int SofiLoadOS2DesktopTexture(int index)
{
	static const char* files[9]={"W4_OS2SYS.png","W4_WP_ASSISTANCE.png","W4_WP_CONNECTIONSFOLDER.png","W4_WP_PROGRAMSFOLDER.png","W4_WP_START.png","W4_WP_DRIVES.png","W4_WP_PROMPTS2.png","W4_WP_CONFIG.png","W4_WP_SHREDDER.png"};
	if(index<0||index>=9)return 0;
	if(SofiOS2DesktopTextures[index]||SofiOS2DesktopTextureAttempted[index])return SofiOS2DesktopTextures[index];
	wchar_t exe[MAX_PATH]={};DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH);if(!n||n>=MAX_PATH)return 0;
	std::wstring path(exe,n);size_t slash=path.find_last_of(L"\\/");if(slash==std::wstring::npos)return 0;
	path.resize(slash+1);path.append(L"SOFI Space\\os2\\");
	int nn=MultiByteToWideChar(CP_UTF8,0,files[index],-1,NULL,0);if(nn<=1)return 0;
	std::vector<wchar_t> wide((size_t)nn);if(!MultiByteToWideChar(CP_UTF8,0,files[index],-1,wide.data(),nn))return 0;path.append(wide.data());
	std::vector<unsigned char> bytes;if(!SofiReadImageBytes(path,bytes)){SofiOS2DesktopTextureAttempted[index]=true;return 0;}
	int w=0,h=0,c=0;unsigned char* px=stbi_load_from_memory(bytes.data(),(int)bytes.size(),&w,&h,&c,4);
	if(!px||w<=0||h<=0){if(px)stbi_image_free(px);SofiOS2DesktopTextureAttempted[index]=true;return 0;}
	typedef void(APIENTRY*GenFn)(int,unsigned int*);typedef void(APIENTRY*BindFn)(unsigned int,unsigned int);typedef void(APIENTRY*ParamFn)(unsigned int,unsigned int,int);typedef void(APIENTRY*ImageFn)(unsigned int,int,int,int,int,int,unsigned int,unsigned int,const void*);typedef void(APIENTRY*PixelFn)(unsigned int,int);
	GenFn gen=(GenFn)SDL_GL_GetProcAddress("glGenTextures");BindFn bind=(BindFn)SDL_GL_GetProcAddress("glBindTexture");ParamFn param=(ParamFn)SDL_GL_GetProcAddress("glTexParameteri");ImageFn image=(ImageFn)SDL_GL_GetProcAddress("glTexImage2D");PixelFn pixel=(PixelFn)SDL_GL_GetProcAddress("glPixelStorei");
	if(!gen||!bind||!param||!image||!pixel){stbi_image_free(px);return 0;}
	unsigned int tex=0;gen(1,&tex);if(tex){bind(0x0DE1,tex);param(0x0DE1,0x2801,0x2601);param(0x0DE1,0x2800,0x2601);param(0x0DE1,0x2802,0x812F);param(0x0DE1,0x2803,0x812F);pixel(0x0CF5,1);image(0x0DE1,0,0x1908,w,h,0,0x1908,0x1401,px);pixel(0x0CF5,4);SofiOS2DesktopTextures[index]=tex;}
	bind(0x0DE1,0);stbi_image_free(px);if(!tex)SofiOS2DesktopTextureAttempted[index]=true;return tex;
}
static unsigned int SofiOS2TitleControlTextures[3] = {};
static bool SofiOS2TitleControlTextureAttempted[3] = {};
static unsigned int SofiLoadOS2TitleControlTexture(int index)
{
 if(index<0||index>=3)return 0;
 if(SofiOS2TitleControlTextures[index]||SofiOS2TitleControlTextureAttempted[index])return SofiOS2TitleControlTextures[index];
 static const char* files[3]={"os2_close.png","os2_minimize_restore.png","os2_maximize.png"};
 wchar_t exe[MAX_PATH]={};DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH);if(!n||n>=MAX_PATH)return 0;
 std::wstring path(exe,n);size_t slash=path.find_last_of(L"\\/");if(slash==std::wstring::npos)return 0;
 path.resize(slash+1);path.append(L"SOFI Space\\os2\\");
 int nn=MultiByteToWideChar(CP_UTF8,0,files[index],-1,NULL,0);if(nn<=1)return 0;
 std::vector<wchar_t> wide((size_t)nn);if(!MultiByteToWideChar(CP_UTF8,0,files[index],-1,wide.data(),nn))return 0;path.append(wide.data());
 std::vector<unsigned char> bytes;if(!SofiReadImageBytes(path,bytes)){SofiOS2TitleControlTextureAttempted[index]=true;return 0;}
 int w=0,h=0,ch=0;unsigned char* px=stbi_load_from_memory(bytes.data(),(int)bytes.size(),&w,&h,&ch,4);
 if(!px||w<=0||h<=0){if(px)stbi_image_free(px);SofiOS2TitleControlTextureAttempted[index]=true;return 0;}
 typedef void(APIENTRY*GenFn)(int,unsigned int*);typedef void(APIENTRY*BindFn)(unsigned int,unsigned int);typedef void(APIENTRY*ParamFn)(unsigned int,unsigned int,int);typedef void(APIENTRY*ImageFn)(unsigned int,int,int,int,int,int,unsigned int,unsigned int,const void*);typedef void(APIENTRY*PixelFn)(unsigned int,int);
 GenFn gen=(GenFn)SDL_GL_GetProcAddress("glGenTextures");BindFn bind=(BindFn)SDL_GL_GetProcAddress("glBindTexture");ParamFn param=(ParamFn)SDL_GL_GetProcAddress("glTexParameteri");ImageFn image=(ImageFn)SDL_GL_GetProcAddress("glTexImage2D");PixelFn pixel=(PixelFn)SDL_GL_GetProcAddress("glPixelStorei");
 if(!gen||!bind||!param||!image||!pixel){stbi_image_free(px);return 0;}
 unsigned int tex=0;gen(1,&tex);if(tex){bind(0x0DE1,tex);param(0x0DE1,0x2801,0x2601);param(0x0DE1,0x2800,0x2601);param(0x0DE1,0x2802,0x812F);param(0x0DE1,0x2803,0x812F);pixel(0x0CF5,1);image(0x0DE1,0,0x1908,w,h,0,0x1908,0x1401,px);pixel(0x0CF5,4);SofiOS2TitleControlTextures[index]=tex;}
 bind(0x0DE1,0);stbi_image_free(px);if(!tex)SofiOS2TitleControlTextureAttempted[index]=true;return tex;
}
static unsigned int SofiLoadOS2WallpaperTexture()
{
	static unsigned int texture=0;static bool attempted=false;if(texture||attempted)return texture;attempted=true;
	wchar_t exe[MAX_PATH]={};DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH);if(!n||n>=MAX_PATH)return 0;
	std::wstring path(exe,n);size_t slash=path.find_last_of(L"\\/");if(slash==std::wstring::npos)return 0;
	path.resize(slash+1);path.append(L"SOFI Space\\os2\\toplight.gif");
	std::vector<unsigned char> bytes;if(!SofiReadImageBytes(path,bytes))return 0;
	texture=SofiCreateBackgroundTexture(bytes);return texture;
}
static unsigned int SofiLoadWin3xSplashTexture()
{
	static unsigned int texture = 0;
	static bool attempted = false;
	if (attempted) return texture;
	attempted = true;
	std::vector<unsigned char> bytes(sofi_win3x_splash_png,
		sofi_win3x_splash_png + sizeof(sofi_win3x_splash_png));
	texture = SofiCreateBackgroundTexture(bytes);
	return texture;
}

static unsigned int SofiCreateIconTexture(const std::vector<unsigned char>& bytes)
{
	int width=0,height=0,channels=0;
	unsigned char* pixels=stbi_load_from_memory(bytes.data(),(int)bytes.size(),&width,&height,&channels,4);
	if(!pixels||width<=0||height<=0){if(pixels)stbi_image_free(pixels);return 0;}
	typedef void (APIENTRY *GenFn)(int,unsigned int*);
	typedef void (APIENTRY *BindFn)(unsigned int,unsigned int);
	typedef void (APIENTRY *ParamFn)(unsigned int,unsigned int,int);
	typedef void (APIENTRY *ImageFn)(unsigned int,int,int,int,int,int,unsigned int,unsigned int,const void*);
	typedef void (APIENTRY *PixelStoreFn)(unsigned int,int);
	GenFn gen=(GenFn)SDL_GL_GetProcAddress("glGenTextures");
	BindFn bind=(BindFn)SDL_GL_GetProcAddress("glBindTexture");
	ParamFn param=(ParamFn)SDL_GL_GetProcAddress("glTexParameteri");
	ImageFn image=(ImageFn)SDL_GL_GetProcAddress("glTexImage2D");
	PixelStoreFn pixelStore=(PixelStoreFn)SDL_GL_GetProcAddress("glPixelStorei");
	if(!gen||!bind||!param||!image||!pixelStore){stbi_image_free(pixels);return 0;}
	unsigned int texture=0;gen(1,&texture);
	if(!texture){stbi_image_free(pixels);return 0;}
	bind(0x0DE1,texture);
	param(0x0DE1,0x2801,0x2601);param(0x0DE1,0x2800,0x2601);
	param(0x0DE1,0x2802,0x812F);param(0x0DE1,0x2803,0x812F);
	pixelStore(0x0CF5,1);image(0x0DE1,0,0x1908,width,height,0,0x1908,0x1401,pixels);
	pixelStore(0x0CF5,4);bind(0x0DE1,0);stbi_image_free(pixels);
	return texture;
}
static unsigned int SofiLoadBackgroundFileTexture(const std::string& path, int skin)
{
	if(path.empty())return 0;
	const size_t extensionPos = path.find_last_of('.');
	if (extensionPos == std::string::npos) return 0;
	std::string extension = path.substr(extensionPos);
	for (char& c : extension) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
	if (extension != ".jpg" && extension != ".jpeg") return 0;
	std::map<std::string, unsigned int>& textureCache = SofiGetBackgroundTextureCache(skin);
	auto cached=textureCache.find(path);
	if(cached!=textureCache.end())return cached->second;
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	std::wstring wide; if(!SofiUtf8ToWide(path,wide))return 0;
	std::vector<unsigned char> bytes; if(!SofiReadImageBytes(wide,bytes))return 0;
	unsigned int texture=SofiCreateBackgroundTexture(bytes);
	if(texture)textureCache[path]=texture;
	return texture;
#else
	return 0;
#endif
}
static unsigned int SofiLoadWin3xPresetBackgroundTexture(int selection)
{
	const char* fileName = selection == 3 ? "SOFI_Win3x_Sofi_Chibi_1080p.jpg" :
		(selection == 4 ? "SOFI_Win3x_Modern_1080p.jpg" :
		(selection == 5 ? "SOFI_Win3x_Classic_1080p.jpg" : NULL));
	if (!fileName) return 0;
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	wchar_t exe[MAX_PATH] = {};
	DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
	if (n && n < MAX_PATH)
	{
		std::wstring fullPath(exe, n);
		const size_t slash = fullPath.find_last_of(L"\\/");
		if (slash != std::wstring::npos)
		{
			fullPath.resize(slash + 1);
			fullPath.append(L"SOFI Space\\backgrounds\\");
			const int wideLength = MultiByteToWideChar(CP_UTF8, 0, fileName, -1, NULL, 0);
			if (wideLength > 1)
			{
				std::vector<wchar_t> wideName((size_t)wideLength);
				if (MultiByteToWideChar(CP_UTF8, 0, fileName, -1, wideName.data(), wideLength))
				{
					fullPath.append(wideName.data());
					const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, fullPath.c_str(), -1, NULL, 0, NULL, NULL);
					if (utf8Length > 1)
					{
						std::vector<char> utf8Path((size_t)utf8Length);
						if (WideCharToMultiByte(CP_UTF8, 0, fullPath.c_str(), -1, utf8Path.data(), utf8Length, NULL, NULL))
						{
							const unsigned int texture = SofiLoadBackgroundFileTexture(std::string(utf8Path.data()), 3);
							if (texture) return texture;
						}
					}
				}
			}
		}
	}
#endif
	const std::string relativePath = std::string("SOFI Space/backgrounds/") + fileName;
	return SofiLoadBackgroundFileTexture(relativePath, 3);
}

static unsigned int SofiWin3xLoadCustomIconTexture(int icon)
{
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	if (icon < 0 || icon >= 18) return 0;
	static std::map<int, std::string> loadedPaths;
	static std::map<int, unsigned int> textures;
	const bool os2 = SofiIsOS2Skin(SofiSkinSelection);
	const int cacheKey = icon + (os2 ? 100 : 0);
	const std::string key = std::string(os2 ? "winos2_custom_icon_" : "win3x_custom_icon_") + std::to_string(icon);
	ZL_String saved = ZL_Application::SettingsGet(key.c_str());
	const std::string customPath(saved.c_str());
	const std::string styleKey = os2 ? "winos2_icon_style" : "win3x_icon_style";
	ZL_String savedStyle = ZL_Application::SettingsGet(styleKey.c_str());
	std::string style(savedStyle.c_str());
	if (style != "modern" && style != "chibi") style = "classic";
	// The selected pack is the active artwork set. Per-icon custom files remain
	// available as a fallback when that pack does not contain a readable image.
	const std::string packPath = std::string("SOFI Space/icons/") + (os2 ? "winos2/" : "") + style +
		"/" + (os2 ? "winos2_icon_" : "win3x_icon_") + std::to_string(icon) + ".png";
	// A user-selected icon overrides the pack; the pack remains the fallback.
	std::string path = customPath.empty() ? packPath : customPath;
	auto cached = textures.find(cacheKey);
	if (cached != textures.end() && loadedPaths[cacheKey] == path) return cached->second;
	auto readIcon = [](const std::string& candidate, std::vector<unsigned char>& bytes) -> bool
	{
		std::wstring wide;
		if (!SofiUtf8ToWide(candidate, wide)) return false;
		// Resolve relative asset paths beside the executable for portable installs.
		if (wide.find(L":") == std::wstring::npos && (wide.empty() || (wide[0] != L'\\' && wide[0] != L'/')))
		{
			wchar_t executablePath[MAX_PATH] = {};
			const DWORD executableLength = GetModuleFileNameW(NULL, executablePath, MAX_PATH);
			if (!executableLength || executableLength >= MAX_PATH) return false;
			std::wstring base(executablePath, executableLength);
			const size_t separator = base.find_last_of(L"\\/");
			if (separator == std::wstring::npos) return false;
			base.resize(separator + 1);
			wide = base + wide;
		}
		return SofiReadImageBytes(wide, bytes);
	};
	std::vector<unsigned char> bytes;
	if (!readIcon(path, bytes))
	{
		if (path == packPath || !readIcon(packPath, bytes)) return 0;
		path = packPath;
	}
	const unsigned int texture = SofiCreateIconTexture(bytes);
	if (!texture) return 0;
	loadedPaths[cacheKey] = path;
	textures[cacheKey] = texture;
	return texture;
#else
	(void)icon; return 0;
#endif
}
static unsigned int SofiWinOS2LoadApplicationIconTexture(int icon)
{
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	if (icon < 0 || icon >= 18) return 0;
	static std::map<int, std::string> loadedPaths;
	static std::map<int, unsigned int> textures;
	const std::string key = "winos2_custom_icon_" + std::to_string(icon);
	ZL_String saved = ZL_Application::SettingsGet(key.c_str());
	const std::string customPath(saved.c_str());
	ZL_String savedStyle = ZL_Application::SettingsGet("winos2_icon_style");
	std::string style(savedStyle.c_str());
	if (style != "modern" && style != "chibi") style = "classic";
	const std::string packPath = std::string("SOFI Space/icons/winos2/") + style +
		"/winos2_icon_" + std::to_string(icon) + ".png";
	std::string path = customPath.empty() ? packPath : customPath;
	auto cached = textures.find(icon);
	if (cached != textures.end() && loadedPaths[icon] == path) return cached->second;
	auto readIcon = [](const std::string& candidate, std::vector<unsigned char>& bytes) -> bool
	{
		std::wstring wide;
		if (!SofiUtf8ToWide(candidate, wide)) return false;
		if (wide.find(L":") == std::wstring::npos && (wide.empty() || (wide[0] != L'\\' && wide[0] != L'/')))
		{
			wchar_t executablePath[MAX_PATH] = {};
			const DWORD executableLength = GetModuleFileNameW(NULL, executablePath, MAX_PATH);
			if (!executableLength || executableLength >= MAX_PATH) return false;
			std::wstring base(executablePath, executableLength);
			const size_t separator = base.find_last_of(L"\\/");
			if (separator == std::wstring::npos) return false;
			base.resize(separator + 1);
			wide = base + wide;
		}
		return SofiReadImageBytes(wide, bytes);
	};
	std::vector<unsigned char> bytes;
	if (!readIcon(path, bytes))
	{
		if (path == packPath || !readIcon(packPath, bytes)) return 0;
		path = packPath;
	}
	const unsigned int texture = SofiCreateIconTexture(bytes);
	if (!texture) return 0;
	loadedPaths[icon] = path;
	textures[icon] = texture;
	return texture;
#else
	(void)icon; return 0;
#endif
}
static void SofiRestoreAfterNativeFileDialog(HWND owner)
{
#if defined(_WIN32)
	if (owner && IsWindow(owner))
	{
		if (IsIconic(owner)) ShowWindow(owner, SW_RESTORE);
		BringWindowToTop(owner);
		SetForegroundWindow(owner);
	}
#else
	(void)owner;
#endif
}


static bool SofiWinOS2SelectCustomFont()
{
#if defined(_WIN32)
 wchar_t selected[32768]={};
 static const wchar_t filter[]=L"Fuentes TrueType (*.ttf)\0*.ttf\0\0";
 HWND owner=GetActiveWindow();
 if(!owner) owner=GetForegroundWindow();
 OPENFILENAMEW dialog={};
 dialog.lStructSize=sizeof(dialog);
 dialog.hwndOwner=owner;
 dialog.lpstrFilter=filter;
 dialog.lpstrFile=selected;
 dialog.nMaxFile=32768;
 dialog.lpstrTitle=L"Instalar fuente TrueType para SOFI OS/2";
 dialog.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 HMODULE lib=LoadLibraryW(L"comdlg32.dll");
 if(!lib) return false;
 typedef BOOL (WINAPI *OpenFn)(LPOPENFILENAMEW);
 OpenFn open=(OpenFn)GetProcAddress(lib,"GetOpenFileNameW");
 const bool accepted=open&&open(&dialog);
 FreeLibrary(lib);
 SofiRestoreAfterNativeFileDialog(owner);
 if(!accepted) return false;
 if(SofiWinOS2Typography.fontDirectory.empty()) SofiWinOS2LoadFontLibrary();
 std::wstring destination;
 if(!SofiUtf8ToWide(SofiWinOS2Typography.fontDirectory,destination)) return false;
 if(!CreateDirectoryW(destination.c_str(),NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS) return false;
 if(!destination.empty()&&destination.back()!=L'\\'&&destination.back()!=L'/') destination+=L"\\";
 destination+=L"Custom.ttf";
 if(!CopyFileW(selected,destination.c_str(),TRUE)) return false;
 const int utf8Length=WideCharToMultiByte(CP_UTF8,0,destination.c_str(),-1,NULL,0,NULL,NULL);
 if(utf8Length<=1) return false;
 std::vector<char> utf8Path((size_t)utf8Length);
 if(!WideCharToMultiByte(CP_UTF8,0,destination.c_str(),-1,utf8Path.data(),utf8Length,NULL,NULL)) return false;
 ImFont* font=ImGui::GetIO().Fonts->AddFontFromFileTTF(utf8Path.data(),18.0f,NULL,SofiWinOS2GetGlyphRanges());
 if(!font) return false;
 ZL_Application::SettingsSet("winos2_custom_font_path",utf8Path.data());
 SofiWinOS2Typography.library[SOFI_WIN3X_FONT_CUSTOM][SOFI_WIN3X_FONT_REGULAR]=font;
 SofiWinOS2Typography.selectedFamily=SOFI_WIN3X_FONT_CUSTOM;
 for(int role=0;role<SOFI_WIN3X_FONT_ROLE_COUNT;++role)
  SofiWinOS2Typography.roles[role].family=SOFI_WIN3X_FONT_CUSTOM;
 SofiOS2FontAtlasRebuildPending=true;
 DirtySettings();
 return true;
#else
 return false;
#endif
}

static bool SofiWin3xSelectCustomFont()
{
#if defined(_WIN32)
	wchar_t selected[32768] = {};
	static const wchar_t filter[] = L"Fuentes TrueType (*.ttf)\0*.ttf\0\0";
	HWND owner = GetActiveWindow();
	if (!owner) owner = GetForegroundWindow();
	OPENFILENAMEW dialog = {};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = owner;
	dialog.lpstrFilter = filter;
	dialog.lpstrFile = selected;
	dialog.nMaxFile = 32768;
	dialog.lpstrTitle = L"Instalar fuente TrueType para SOFI Win3x";
	dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	HMODULE lib = LoadLibraryW(L"comdlg32.dll");
	if (!lib) return false;
	typedef BOOL (WINAPI *OpenFn)(LPOPENFILENAMEW);
	OpenFn open = (OpenFn)GetProcAddress(lib, "GetOpenFileNameW");
	const bool accepted = open && open(&dialog);
	FreeLibrary(lib);
	SofiRestoreAfterNativeFileDialog(owner);
	if (!accepted) return false;
	std::wstring destination;
	if (!SofiUtf8ToWide(SofiCurrentWin3xTypography().fontDirectory, destination)) return false;
	if (!CreateDirectoryW(destination.c_str(), NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
	if (destination.empty() || (destination.back() != L'\\' && destination.back() != L'/')) destination += L"\\";
	destination += L"Custom.ttf";
	if (!CopyFileW(selected, destination.c_str(), FALSE)) return false;
	const int utf8Length = WideCharToMultiByte(CP_UTF8, 0, destination.c_str(), -1, NULL, 0, NULL, NULL);
	if (utf8Length <= 1) return false;
	std::vector<char> utf8Path((size_t)utf8Length);
	if (!WideCharToMultiByte(CP_UTF8, 0, destination.c_str(), -1, utf8Path.data(), utf8Length, NULL, NULL)) return false;
	ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(utf8Path.data(), 18.0f, NULL, SofiWin3xGetGlyphRanges());
	if (!font) return false;
	const std::string customFontPathKey = std::string(SofiCurrentSkinSettingsPrefix()) + "custom_font_path";
	ZL_Application::SettingsSet(customFontPathKey.c_str(), utf8Path.data());
	SofiCurrentWin3xTypography().library[SOFI_WIN3X_FONT_CUSTOM][SOFI_WIN3X_FONT_REGULAR] = font;
	SofiCurrentWin3xTypography().selectedFamily = SOFI_WIN3X_FONT_CUSTOM;
	for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role)
		SofiCurrentWin3xTypography().roles[role].family = SOFI_WIN3X_FONT_CUSTOM;
	SofiWin3xFontAtlasRebuildPending = true;
	DirtySettings();
	return true;
#else
	return false;
#endif
}

static bool SofiWin3xSelectCustomIcon(int icon)
{
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	if (icon < 0 || icon >= 18) return false;
	wchar_t selected[32768] = {};
	static const wchar_t filter[] = L"Imágenes (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0Todos los archivos (*.*)\0*.*\0\0";
	HWND owner = GetActiveWindow();
	if (!owner) owner = GetForegroundWindow();
	OPENFILENAMEW dialog = {};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = owner;
	dialog.lpstrFilter = filter;
	dialog.lpstrFile = selected;
	dialog.nMaxFile = 32768;
	dialog.lpstrTitle = L"Seleccionar icono personalizado";
	dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	HMODULE lib = LoadLibraryW(L"comdlg32.dll");
	if (!lib) return false;
	typedef BOOL (WINAPI *OpenFn)(LPOPENFILENAMEW);
	OpenFn open = (OpenFn)GetProcAddress(lib, "GetOpenFileNameW");
	const bool accepted = open && open(&dialog);
	FreeLibrary(lib);
	SofiRestoreAfterNativeFileDialog(owner);
	if (!accepted) return false;
	// Keep custom icons inside the SOFI Space installation, not in the user's source folder.
	wchar_t executablePath[MAX_PATH] = {};
	const DWORD executableLength = GetModuleFileNameW(NULL, executablePath, MAX_PATH);
	if (!executableLength || executableLength >= MAX_PATH) return false;
	std::wstring destination(executablePath, executableLength);
	const size_t separator = destination.find_last_of(L"\\/");
	if (separator == std::wstring::npos) return false;
	destination.resize(separator + 1);
	const std::wstring sofiSpaceDirectory = destination + L"SOFI Space";
	if (!CreateDirectoryW(sofiSpaceDirectory.c_str(), NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
	const bool os2 = SofiIsOS2Skin(SofiSkinSelection);
	const std::wstring iconsRoot = sofiSpaceDirectory + L"\\icons";
	if (!CreateDirectoryW(iconsRoot.c_str(), NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
	const std::wstring iconDirectory = os2 ? iconsRoot + L"\\winos2" : iconsRoot;
	if (!CreateDirectoryW(iconDirectory.c_str(), NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
	const wchar_t* extension = wcsrchr(selected, L'.');
	if (!extension || (_wcsicmp(extension,L".png") && _wcsicmp(extension,L".jpg") && _wcsicmp(extension,L".jpeg") && _wcsicmp(extension,L".bmp"))) return false;
	const std::wstring fileName = std::wstring(os2 ? L"winos2_icon_" : L"win3x_icon_") + std::to_wstring(icon) + extension;
	const std::wstring destinationFile = iconDirectory + L"\\" + fileName;
	if (!CopyFileW(selected, destinationFile.c_str(), FALSE)) return false;
	const std::string relativePath = std::string("SOFI Space/icons/") + (os2 ? "winos2/winos2_icon_" : "win3x_icon_") + std::to_string(icon) +
		(extension[1] == L'p' || extension[1] == L'P' ? ".png" :
		(extension[1] == L'j' || extension[1] == L'J' ? (_wcsicmp(extension,L".jpeg") == 0 ? ".jpeg" : ".jpg") : ".bmp"));
	const std::string key = std::string(os2 ? "winos2_custom_icon_" : "win3x_custom_icon_") + std::to_string(icon);
	ZL_Application::SettingsSet(key.c_str(), relativePath.c_str());
	DirtySettings();
	return true;
#else
	(void)icon; return false;
#endif
}

static unsigned int SofiLoadRetroBackgroundTexture(int skin)
{
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	wchar_t exe[MAX_PATH]={};DWORD n=GetModuleFileNameW(NULL,exe,MAX_PATH);
	if(!n||n>=MAX_PATH)return 0;
	std::wstring path(exe,n);size_t slash=path.find_last_of(L"\\/");
	if(slash==std::wstring::npos)return 0;
	path.resize(slash+1);path.append(L"retro_90s.jpg");
	int len=WideCharToMultiByte(CP_UTF8,0,path.c_str(),-1,NULL,0,NULL,NULL);
	if(len<=1)return 0;std::vector<char> utf8((size_t)len);
	if(!WideCharToMultiByte(CP_UTF8,0,path.c_str(),-1,utf8.data(),len,NULL,NULL))return 0;
	unsigned int texture = SofiLoadBackgroundFileTexture(std::string(utf8.data()), skin);
	if (texture) return texture;

	// Also support development layouts where the asset remains beside the source tree.
	texture = SofiLoadBackgroundFileTexture("retro_90s.jpg", skin);
	if (texture) return texture;
	return SofiLoadBackgroundFileTexture("main/retro_90s.jpg", skin);
#else
	return 0;
#endif
}
static bool SofiSelectCustomBackground()
{
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	wchar_t selected[32768]={};
	static const wchar_t filter[]=L"JPEG images (*.jpg;*.jpeg)\0*.jpg;*.jpeg\0\0";
	HWND owner=GetActiveWindow();if(!owner)owner=GetForegroundWindow();
	OPENFILENAMEW d={};d.lStructSize=sizeof(d);d.hwndOwner=owner;d.lpstrFilter=filter;d.lpstrFile=selected;d.nMaxFile=32768;
	d.lpstrTitle=(SofiSkinSelection == 2 || SofiSkinSelection == 4) ? L"Select custom background" : L"Seleccionar fondo personalizado";
	d.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
	HMODULE lib=LoadLibraryW(L"comdlg32.dll");if(!lib)return false;
	typedef BOOL(WINAPI*OpenFn)(LPOPENFILENAMEW);OpenFn open=(OpenFn)GetProcAddress(lib,"GetOpenFileNameW");
	bool accepted=open&&open(&d);FreeLibrary(lib);
	SofiRestoreAfterNativeFileDialog(owner);
	if(!accepted)return false;
	int len=WideCharToMultiByte(CP_UTF8,0,selected,-1,NULL,0,NULL,NULL);if(len<=1)return false;
	std::vector<char> utf8((size_t)len);if(!WideCharToMultiByte(CP_UTF8,0,selected,-1,utf8.data(),len,NULL,NULL))return false;
	SofiCustomBackgroundPath.assign(utf8.data());
	SofiGetBackgroundTextureCache(SofiSkinSelection).erase(SofiCustomBackgroundPath);
	SofiBackgroundSelection=2;
	SofiSaveBackgroundForSkin(SofiSkinSelection);
	if (SofiSkinSelection == 1)
	{
		ZL_Application::SettingsSet("space_background","custom");
		ZL_Application::SettingsSet("space_background_custom",SofiCustomBackgroundPath.c_str());
	}
	DirtySettings();
	return true;
#else
	return false;
#endif
}

static void SofiJpegWrite(void* ctx,void* data,int size)
{
	std::vector<unsigned char>* out=(std::vector<unsigned char>*)ctx;
	const unsigned char* p=(const unsigned char*)data; out->insert(out->end(),p,p+size);
}
static bool SofiLauncherCreateCardImage(const std::wstring& input,const std::wstring& output)
{
	std::vector<unsigned char> fileBytes; if(!SofiReadImageBytes(input,fileBytes)){SofiLauncherImageStatus="No se pudo leer el archivo seleccionado.";return false;}
	int sw=0,sh=0,ch=0; unsigned char* src=stbi_load_from_memory(fileBytes.data(),(int)fileBytes.size(),&sw,&sh,&ch,3);
	if(!src||sw<=0||sh<=0){if(src)stbi_image_free(src);SofiLauncherImageStatus="El archivo no es una imagen válida o no se pudo decodificar.";return false;}
	const int targetW=153,targetH=198;
	std::vector<unsigned char> pixels(targetW*targetH*3);
	// Stretch every source image to fill the complete 153x198 portrait area.
	for(int y=0;y<targetH;y++) for(int x=0;x<targetW;x++)
	{
		double fx=((x+0.5)*sw/targetW)-0.5, fy=((y+0.5)*sh/targetH)-0.5;
		int x0=(int)(std::max)(0.0,(std::min)((double)sw-1.0,std::floor(fx))), y0=(int)(std::max)(0.0,(std::min)((double)sh-1.0,std::floor(fy)));
		int x1=(std::min)(x0+1,sw-1),y1=(std::min)(y0+1,sh-1);
		double dx=(std::max)(0.0,(std::min)(1.0,fx-std::floor(fx))),dy=(std::max)(0.0,(std::min)(1.0,fy-std::floor(fy)));
		for(int c=0;c<3;c++){
			double a=src[(y0*sw+x0)*3+c],b=src[(y0*sw+x1)*3+c],d=src[(y1*sw+x0)*3+c],e=src[(y1*sw+x1)*3+c];
			double top=a+(b-a)*dx,bot=d+(e-d)*dx;
			pixels[(y*targetW+x)*3+c]=(unsigned char)(top+(bot-top)*dy+0.5);
		}
	}
	stbi_image_free(src);
	std::vector<unsigned char> jpg; bool ok=false;
	for(int q=90;q>=35;q-=5){jpg.clear();if(!stbi_write_jpg_to_func(SofiJpegWrite,&jpg,targetW,targetH,3,pixels.data(),q))return false;if(jpg.size()<=300*1024){ok=true;break;}}
	if(!ok){SofiLauncherImageStatus="No se pudo optimizar la imagen por debajo de 300 KB.";return false;}
	HANDLE f=CreateFileW(output.c_str(),GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
	if(f==INVALID_HANDLE_VALUE){SofiLauncherImageStatus="No se pudo crear el archivo de imagen en GLImage (error "+std::to_string(GetLastError())+").";return false;} DWORD put=0; bool saved=WriteFile(f,jpg.data(),(DWORD)jpg.size(),&put,NULL)&&put==jpg.size(); DWORD writeError=saved?0:GetLastError(); CloseHandle(f); if(!saved){SofiLauncherImageStatus="No se pudo escribir la imagen optimizada (error "+std::to_string(writeError)+").";return false;} return true;
}
static unsigned int SofiLauncherLoadImageTexture(const std::string& imagePath)
{
	if (imagePath.empty()) return 0;
	auto cached = SofiLauncherImageTextures.find(imagePath);
	if (cached != SofiLauncherImageTextures.end()) return cached->second;
	if (SofiLauncherImageTextureAttempts[imagePath]) return 0;
	SofiLauncherImageTextureAttempts[imagePath] = true;
	std::wstring path;
	if (!SofiUtf8ToWide(imagePath, path)) { SofiLauncherImageStatus = "No se pudo convertir la ruta de la imagen."; return 0; }
	std::vector<unsigned char> bytes;
	if (!SofiReadImageBytes(path, bytes)) { SofiLauncherImageStatus = "No se pudo abrir la copia guardada de la imagen."; return 0; }
	int w=0,h=0,c=0;
	unsigned char* px=stbi_load_from_memory(bytes.data(),(int)bytes.size(),&w,&h,&c,3);
	if(!px){SofiLauncherImageStatus="No se pudo decodificar la copia optimizada.";return 0;}
	typedef void (APIENTRY *GenFn)(int,unsigned int*); typedef void (APIENTRY *BindFn)(unsigned int,unsigned int);
	typedef void (APIENTRY *ParamFn)(unsigned int,unsigned int,int); typedef void (APIENTRY *ImageFn)(unsigned int,int,int,int,int,int,unsigned int,unsigned int,const void*);
	GenFn gen=(GenFn)SDL_GL_GetProcAddress("glGenTextures");
	BindFn bind=(BindFn)SDL_GL_GetProcAddress("glBindTexture");
	ParamFn param=(ParamFn)SDL_GL_GetProcAddress("glTexParameteri");
	ImageFn image=(ImageFn)SDL_GL_GetProcAddress("glTexImage2D");
	typedef void (APIENTRY *PixelStoreFn)(unsigned int,int);
	PixelStoreFn pixelStore=(PixelStoreFn)SDL_GL_GetProcAddress("glPixelStorei");
	if(!gen||!bind||!param||!image||!pixelStore){stbi_image_free(px);SofiLauncherImageStatus="No se pudieron inicializar las funciones gráficas para mostrar la imagen.";return 0;}
	unsigned int texture=0;
	gen(1,&texture);
	if(!texture){stbi_image_free(px);SofiLauncherImageStatus="No se pudo crear la textura de la imagen.";return 0;}
	bind(0x0DE1,texture);
	param(0x0DE1,0x2801,0x2601);param(0x0DE1,0x2800,0x2601);param(0x0DE1,0x2802,0x812F);param(0x0DE1,0x2803,0x812F);
	pixelStore(0x0CF5,1); // GL_UNPACK_ALIGNMENT: RGB rows of 153 pixels are 459 bytes.
	image(0x0DE1,0,0x1907,w,h,0,0x1907,0x1401,px);
	pixelStore(0x0CF5,4); // Restore OpenGL default alignment.
	bind(0x0DE1,0);stbi_image_free(px);
	SofiLauncherImageTextures[imagePath]=texture;
	SofiLauncherImageStatus="Imagen cargada correctamente.";
	return texture;
}
static bool SofiLauncherSelectImage()
{
	SofiLauncherImageStatus.clear();
	SofiGameProfileTemplate* profile = SofiLauncherFindProfile(SofiLauncherSelectedProfileId);
	if (!profile) { SofiLauncherImageStatus = "Primero seleccioná una tarjeta."; return false; }
	wchar_t selected[32768]={};static const wchar_t filter[]=L"Imágenes (*.png;*.jpg;*.jpeg)\0*.png;*.jpg;*.jpeg\0Todos los archivos (*.*)\0*.*\0\0";
	HWND owner=GetActiveWindow();if(!owner)owner=GetForegroundWindow();
	OPENFILENAMEW d={};d.lStructSize=sizeof(d);d.hwndOwner=owner;d.lpstrFilter=filter;d.lpstrFile=selected;d.nMaxFile=32768;d.lpstrTitle=L"Seleccionar imagen para la tarjeta";
	d.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
	HMODULE lib=LoadLibraryW(L"comdlg32.dll");if(!lib){SofiLauncherImageStatus="No se pudo abrir el selector de archivos de Windows.";return false;}
	typedef BOOL(WINAPI*OpenFn)(LPOPENFILENAMEW);OpenFn open=(OpenFn)GetProcAddress(lib,"GetOpenFileNameW");bool accepted=open&&open(&d);DWORD dialogError=accepted?0:CommDlgExtendedError();FreeLibrary(lib);
	Sleep(500);
	if(owner){ShowWindow(owner,SW_RESTORE);BringWindowToTop(owner);SetForegroundWindow(owner);}
	if(!accepted){if(dialogError)SofiLauncherImageStatus="El selector de Windows informó un error ("+std::to_string(dialogError)+").";else SofiLauncherImageStatus="No se seleccionó ningún archivo.";return false;}
	std::wstring folder;if(!SofiUtf8ToWide(SofiLauncherDataPath,folder)){SofiLauncherImageStatus="No se pudo convertir la carpeta de datos del programa.";return false;}
	if(!CreateDirectoryW(folder.c_str(),NULL)){DWORD e=GetLastError();if(e!=ERROR_ALREADY_EXISTS){SofiLauncherImageStatus="No se pudo crear la carpeta de datos DOSBoxPure (error "+std::to_string(e)+").";return false;}}
	folder.append(L"\\GLImage");
	if(!CreateDirectoryW(folder.c_str(),NULL)){DWORD e=GetLastError();if(e!=ERROR_ALREADY_EXISTS){SofiLauncherImageStatus="No se pudo crear la carpeta GLImage (error "+std::to_string(e)+").";return false;}}
	const std::string profileId=profile->Id();
	const std::wstring wideId(profileId.begin(),profileId.end());
	std::wstring dest=folder+L"\\"+wideId+L".jpg";
	if(!SofiLauncherCreateCardImage(selected,dest))return false;
	int n=WideCharToMultiByte(CP_UTF8,0,dest.c_str(),-1,NULL,0,NULL,NULL);if(n<=1)return false;
	std::vector<char> utf8((size_t)n);if(!WideCharToMultiByte(CP_UTF8,0,dest.c_str(),-1,utf8.data(),n,NULL,NULL))return false;
	const std::string previousPath=profile->imagePath;
	profile->imagePath.assign(utf8.data());
	if(!SofiLauncherSaveProfileLibraryEntry(*profile)){profile->imagePath=previousPath;return false;}
	SofiLauncherImagePath=profile->imagePath;
	SofiLauncherImageTextureAttempts.erase(SofiLauncherImagePath);
	SofiLauncherImageTextures.erase(SofiLauncherImagePath);
	const unsigned int texture=SofiLauncherLoadImageTexture(SofiLauncherImagePath);
	if(!texture&&SofiLauncherImageStatus=="Imagen cargada correctamente.")SofiLauncherImageStatus="La copia se guardó, pero no se pudo crear la textura para mostrarla.";
	return texture!=0;
}
#else
static unsigned int SofiLoadOS2ToolbarTexture(int){return 0;}
static unsigned int SofiLoadOS2DesktopTexture(int){return 0;}
static unsigned int SofiLoadOS2WallpaperTexture(){return 0;}
static unsigned int SofiLoadRetroBackgroundTexture(int){return 0;}
static unsigned int SofiLoadBackgroundFileTexture(const std::string&, int){return 0;}
static bool SofiSelectCustomBackground(){return false;}
static bool SofiLauncherSelectImage(){return false;}
#endif
static unsigned int SofiLauncherEnsureImageTexture()
{
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	return SofiLauncherLoadImageTexture(SofiLauncherImagePath);
#else
	return 0;
#endif
}
static bool SofiLauncherDeleteProfile(const std::string& profileId)
{
	auto it = std::find_if(SofiLauncherProfiles.begin(), SofiLauncherProfiles.end(), [&](const SofiGameProfileTemplate& p) { return p.Id() == profileId; });
	if (it == SofiLauncherProfiles.end()) return false;
	const size_t index = (size_t)(it - SofiLauncherProfiles.begin());
	const SofiGameProfileTemplate removedProfile = *it;
	const std::string imagePath = removedProfile.imagePath;
	SofiLauncherProfiles.erase(it);
	if (!SofiLauncherSaveLibrary())
	{
		SofiLauncherProfiles.insert(SofiLauncherProfiles.begin() + index, removedProfile);
		SofiLauncherProfileStatus = "No se pudo eliminar el perfil de la biblioteca.";
		return false;
	}
	bool imageStillUsed = false;
	for (const SofiGameProfileTemplate& p : SofiLauncherProfiles)
		if (!imagePath.empty() && p.imagePath == imagePath) { imageStillUsed = true; break; }
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
	if (!imagePath.empty() && !imageStillUsed)
	{
		std::wstring wideImage;
		if (SofiUtf8ToWide(imagePath, wideImage)) DeleteFileW(wideImage.c_str());
		SofiLauncherImageTextures.erase(imagePath);
		SofiLauncherImageTextureAttempts.erase(imagePath);
	}
#endif
	if (SofiLauncherSelectedProfileId == profileId)
	{
		SofiLauncherRestoreProfileCyclesMax();
		SofiLauncherRestoreProfileVideoOverrides();
		SofiLauncherRestoreProfileAudioOverrides();
		SofiLauncherRestoreProfileCoreOverrides();
		SofiLauncherProfileFilterActive = false;
		SofiLauncherProfileCyclesMaxActive = false;
		SofiLauncherProfileCyclesMax.clear();
		SofiLauncherSelectedProfileId.clear();
		SofiLauncherExePath.clear();
		SofiLauncherSetupPath.clear();
		SofiLauncherImagePath.clear();
		SofiLauncherCardSelected = false;
		SofiLauncherPropertiesOpen = false;
	}
	SofiLauncherProfileStatus = "Perfil eliminado de SOFIA-Pure.";
	return true;
}


static void SofiLauncherActivateProfile(SofiGameProfileTemplate& profile, bool runSetup)
{
	const std::string& target = runSetup ? profile.setupPath : profile.exePath;
	if (target.empty()) return;
	SofiLauncherSelectedProfileId = profile.Id();
	SofiLauncherExePath = profile.exePath;
	SofiLauncherSetupPath = profile.setupPath;
	SofiLauncherImagePath = profile.imagePath;
	SofiLauncherGameProfile launchProfile;
	SofiLauncherRestoreProfileVideoOverrides();
	SofiLauncherRestoreProfileCoreOverrides();
	SofiLauncherProfileFilterActive = !profile.exePath.empty() && SofiLauncherLoadGameProfile(profile.exePath, launchProfile);
	SofiLauncherProfileFilter = SofiLauncherProfileFilterActive ? launchProfile.filter : 0;
	SofiLauncherProfileCyclesMaxActive = SofiLauncherProfileFilterActive && launchProfile.hasCyclesMax;
	SofiLauncherProfileCyclesMax = SofiLauncherProfileCyclesMaxActive ? launchProfile.cyclesMax : "";
	SofiLauncherRestoreProfileCyclesMax();
	if (SofiLauncherProfileFilterActive)
	{
		SofiLauncherApplyVideoOverrides(launchProfile.videoOptions);
		SofiLauncherApplyAudioOverrides(launchProfile.audioOptions);
		SofiLauncherApplyCoreOverrides(launchProfile.coreOptions);
	}
	if (SofiLauncherProfileCyclesMaxActive) SofiLauncherApplyProfileCyclesMax(SofiLauncherProfileCyclesMax);
	DoApplyInterfaceOptions = true;
	SofiLauncherWaitingForGameExit = true;
	SofiLauncherGameWasRunning = false;
	SofiUIVisible = false;
	DBPS_OpenContent(target.c_str());
}

static void OnDropFile(const ZL_String& path)
{
	DBPS_OpenContent(path.c_str());
}

static void OnJoyDeviceChange(bool added, int which)
{
	RefreshJoysticks();
}

// Forward ZillaLib pointer input to Dear ImGui. ZillaLib uses a bottom-left
// origin, while ImGui expects top-left screen coordinates.
static void OnImGuiPointerMove(ZL_PointerMoveEvent& e)
{
	if (e.which != 0 || !ImGuiReady) return;
	SofiActivateImGuiContextForCurrentSkin();
	if (!SofiUIVisible || SofiCommanderCaptured) return;
	const ImVec2 logicalPos = SofiMapPointerToLogical((float)e.x, (float)(ZLHEIGHT - e.y));
	ImGui::GetIO().AddMousePosEvent(logicalPos.x, logicalPos.y);
}

static void OnImGuiPointerDown(ZL_PointerPressEvent& e)
{
	if (e.which != 0 || !ImGuiReady) return;
	SofiActivateImGuiContextForCurrentSkin();
	if (!SofiUIVisible || e.button < ZL_BUTTON_LEFT || e.button > ZL_BUTTON_RIGHT) return;
	ImGuiIO& io = ImGui::GetIO();

	if (SofiCommanderCaptured)
	{
		if (e.button == ZL_BUTTON_MIDDLE)
		{
			// Middle click releases Pure's relative-mode capture and returns ownership to SOFI.
			SofiCommanderCaptured = false;
			SofiSuppressMiddleMenu = true;
			SofiSuppressMiddleRelease = true;
			ZL_Display::SetPointerLock(false);
			io.AddMouseButtonEvent(0, false);
			io.AddMouseButtonEvent(1, false);
			io.AddMouseButtonEvent(2, false);
		}
		return;
	}

	// A left click on the Commander image hands exclusive mouse ownership to Pure.
	// Clicks on the title bar/frame remain available for moving and resizing the window.
	if (e.button == ZL_BUTTON_LEFT && SofiCommanderHovered)
	{
		SofiCommanderCaptured = true;
		SofiSuppressMiddleRelease = false;
		PointerLockPos = ZL_Vector((scalar)e.x, (scalar)e.y);
		io.AddMouseButtonEvent(0, false);
		io.AddMouseButtonEvent(1, false);
		io.AddMouseButtonEvent(2, false);
		return;
	}

	const ImVec2 logicalPos = SofiMapPointerToLogical((float)e.x, (float)(ZLHEIGHT - e.y));
	io.AddMousePosEvent(logicalPos.x, logicalPos.y);
	const int button = (e.button == ZL_BUTTON_LEFT ? 0 : e.button == ZL_BUTTON_RIGHT ? 1 : 2);
	io.AddMouseButtonEvent(button, true);
}

static void OnImGuiPointerUp(ZL_PointerPressEvent& e)
{
	if (e.which != 0 || !ImGuiReady) return;
	SofiActivateImGuiContextForCurrentSkin();
	if (e.button < ZL_BUTTON_LEFT || e.button > ZL_BUTTON_RIGHT) return;
	if (e.button == ZL_BUTTON_MIDDLE && SofiSuppressMiddleRelease)
	{
		SofiSuppressMiddleRelease = false;
		return;
	}
	if (SofiCommanderCaptured) return;

	ImGuiIO& io = ImGui::GetIO();
	const ImVec2 logicalPos = SofiMapPointerToLogical((float)e.x, (float)(ZLHEIGHT - e.y));
	io.AddMousePosEvent(logicalPos.x, logicalPos.y);
	const int button = (e.button == ZL_BUTTON_LEFT ? 0 : e.button == ZL_BUTTON_RIGHT ? 1 : 2);
	io.AddMouseButtonEvent(button, false);
}

static void OnImGuiMouseWheel(ZL_MouseWheelEvent& e)
{
	if (e.which != 0 || !ImGuiReady) return;
	SofiActivateImGuiContextForCurrentSkin();
	if (!SofiUIVisible || SofiCommanderCaptured) return;
	ImGui::GetIO().AddMouseWheelEvent((float)e.x, (float)e.y);
}

static void OnImGuiWindowActivated(ZL_WindowActivateEvent& e)
{
	if (ImGuiReady)
	{
		SofiActivateImGuiContextForCurrentSkin();
		// A focus transition must never turn a held OS button into a fresh ImGui click.
		// Park the pointer until the next real motion event and clear every supported button.
		ImGuiIO& io = ImGui::GetIO();
		if (SofiCommanderCaptured)
		{
			SofiCommanderCaptured = false;
			ZL_Display::SetPointerLock(false);
		}
		SofiSuppressMiddleRelease = false;
		io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		io.AddMouseButtonEvent(0, false);
		io.AddMouseButtonEvent(1, false);
		io.AddMouseButtonEvent(2, false);
	}
}

static void OnResized(ZL_WindowResizeEvent& ev)
{
	if (ev.window_fullscreen) ZL_Application::SettingsSet("screen_fullscreen", "true");
	else
	{
		ZL_Application::SettingsDel("screen_fullscreen");
		if (ev.window_maximized) ZL_Application::SettingsSet("screen_maximized", "true");
		else
		{
			ZL_Application::SettingsDel("screen_maximized");
			ZL_Application::SettingsSet("screen_width", (int)ZLWIDTH);
			ZL_Application::SettingsSet("screen_height", (int)ZLHEIGHT);
		}
	}
	DirtySettings();
	DoApplyGeometry = true;
}

static void ApplyGeometry()
{
	DoApplyGeometry = false;
	float core_ar = av.geometry.aspect_ratio, win_w = ZLWIDTH, win_h = ZL_Math::Max(ZLHEIGHT, 1.0f), win_ar = win_w / win_h, osd_w = DBPS_OSD_WIDTH, osd_h = DBPS_OSD_HEIGHT, osd_ar = osd_w / osd_h;
	if (DrawStretched) core_ar = win_ar;

	if (Scaling == 'I')
	{
		int int_w = (int)av.geometry.base_width, int_h = (int)(av.geometry.base_width / core_ar + 0.499f);
		while (int_w * 2 <= win_w && int_h * 2 <= win_h) { int_w *= 2; int_h *= 2; }
		while (int_w     >  win_w || int_h     >  win_h) { int_w /= 2; int_h /= 2; }
		core_rec = ZL_Rectf::BySize((float)(int)(win_w / 2 - int_w / 2 + .4999f), (float)(int)(win_h / 2 - int_h / 2 + .4999f), (float)int_w, (float)int_h);
	}
	else if (win_ar > core_ar) core_rec = ZL_Rectf((float)(int)((win_w - win_h * core_ar) * 0.5f + .4999f), 0, (float)(int)((win_w + win_h * core_ar) * 0.5f + .4999f), win_h);
	else                       core_rec = ZL_Rectf(0, (float)(int)((win_h - win_w / core_ar) * 0.5f + .4999f), win_w, (float)(int)((win_h + win_w / core_ar) * 0.5f + .4999f));

	if (win_ar > osd_ar) { osd_rec = ZL_Rectf((float)(int)((win_w - win_h * osd_ar) * 0.5f + .4999f), 0, (float)(int)((win_w + win_h * osd_ar) * 0.5f + .4999f), win_h); }
	else                 { osd_rec = ZL_Rectf(0, (float)(int)((win_h - win_w / osd_ar) * 0.5f + .4999f), win_w, (float)(int)((win_h + win_w / osd_ar) * 0.5f + .4999f)); }

	// Default (sharper) scaling will use nearest neighbor filter with no shader if scale factor is either large or (near) integer
	const float coreScale = (core_rec.Height() / av.geometry.base_height), coreScaleFrac = (coreScale - (int)coreScale);
	const bool coreScaleLinear = (CRTFilter || Scaling == 'B' || ((!Scaling || Scaling == 'D') && (coreScale < 3 && coreScaleFrac > 0.01f && coreScaleFrac < 0.99f)));
	srfCore.SetTextureFilterMode(coreScaleLinear, coreScaleLinear);
	DrawCoreShader = (shdrCore && (CRTFilter || Scaling == 'X' || !(!Scaling || Scaling == 'D') || coreScaleLinear));
}

static void ApplyInterfaceOptions()
{
	DoApplyInterfaceOptions = false;

	#define xstr(a) str(a)
	#define str(a) #a

	// GLSL shader code for CRT shader
	const char fragment_shader_crt_src[] = ZL_SHADER_SOURCE_HEADER(ZL_GLES_PRECISION_LOW) xstr(
		uniform sampler2D u_texture;
		varying vec2 v_texcoord;
		uniform float TextureSize_x;
		uniform float TextureSize_y;
		uniform float InputSize_x;
		uniform float InputSize_y;
		uniform float ShadowMask;
		uniform float ScanlineThinness; // Scanline Intensity (0.50 = fused scanlines, 0.70 = recommended default, 1.00 = thinner scanlines (too thin))
		uniform float HorizontalBlur; // Horizontal scan blur/sharpness (<-3.0 = sharper, -3.0 = pixely, -2.5 = default, -2.0 = smooth, -1.0 = too blurry)
		uniform float MaskValue; // Shadow mask effect (0.25 = large amount of mask (not recommended, too dark), 0.50 = recommended default, 1.00 = no shadow mask)
		uniform float Curvature; // Screen curvature (0.02 default, 0.0 none)
		uniform float Corner; // Rounded corner size (3 small, 11 large, 0 none)

		vec3 ToSrgb(vec3 c) { return vec3(1.055)*pow(c, vec3(1.0/2.4)) - vec3(0.055); }
		vec3 FromSrgb(vec3 c) { return pow((c + vec3(0.055))/vec3(1.055), vec3(2.4)); }
		vec3 PixFetch(vec2 uv) { return FromSrgb(texture2D(u_texture, uv, -16.0).rgb); }

		void main()
		{
			// Convert to {-1 to 1} range
			vec2 texsize = vec2(TextureSize_x, TextureSize_y);
			vec2 inpsize = vec2(InputSize_x, InputSize_y);
			vec2 pos = (texsize * v_texcoord * 2.0) / inpsize - 1.0;
			float vin = 1.0;

			if (Curvature != 0.0)
			{
				// Optional apply warp
				// Warp scanlines but not phosphor mask (0.0 = no warp, 1.0/64.0 = light warping, 1.0/32.0 = more warping)
				// Want x and y warping to be different (based on aspect)
				vec2 warp;
				warp.x = Curvature;
				warp.y = (3.0 / 4.0) * warp.x; // assume 4:3 aspect
				// Distort pushes image outside {-1 to 1} range
				pos *= (pos * pos).yx * warp + 1.0;
				vin = ((pos.x < -1.0 || pos.x > 1.0 || pos.y < -1.0 || pos.y > 1.0) ? 0.0 : 1.0);
			}

			if (Corner != 0.0)
			{
				vec2 dst = clamp(pos*pos, 0.0, 1.0);
				vin *= clamp(0.001 * (Corner + 998.0) * (dst.x * dst.y - dst.x - dst.y) * InputSize_y + InputSize_y, 0.0, 1.0);
			}

			// Leave in {0 to inpsize}
			pos = (pos + 1.0) * inpsize * 0.5;
			//--------------------------------------------------------------
			// Snap to center of first scanline
			float y0 = floor(pos.y - 0.5) + 0.5;
			// Snap to center of one of four pixels
			float x0 = floor(pos.x - 1.5) + 0.5;
			// Inital UV position
			vec2 texel = 1.0 / texsize;
			vec2 uv = vec2(x0, y0) * texel;
			vec3 colA0 = PixFetch(uv); uv.x += texel.x;
			vec3 colA1 = PixFetch(uv); uv.x += texel.x;
			vec3 colA2 = PixFetch(uv); uv.x += texel.x;
			vec3 colA3 = PixFetch(uv); uv.y += texel.y;
			vec3 colB3 = PixFetch(uv); uv.x -= texel.x;
			vec3 colB2 = PixFetch(uv); uv.x -= texel.x;
			vec3 colB1 = PixFetch(uv); uv.x -= texel.x;
			vec3 colB0 = PixFetch(uv);

			//--------------------------------------------------------------
			// Vertical filter
			// Scanline intensity is using sine wave
			// Easy filter window and integral used later in exposure
			float off = pos.y - y0;
			float pi2 = 6.28318530717958;
			float scanA = cos(min(0.5, off * ScanlineThinness) * pi2) * 0.5 + 0.5;
			float scanB = cos(min(0.5, -off * ScanlineThinness + ScanlineThinness) * pi2) * 0.5 + 0.5;
			//--------------------------------------------------------------
			// Horizontal kernel is simple Gaussian filter
			float off0 = pos.x - x0;
			float off1 = off0 - 1.0;
			float off2 = off0 - 2.0;
			float off3 = off0 - 3.0;
			float pix0 = exp2(HorizontalBlur*off0*off0);
			float pix1 = exp2(HorizontalBlur*off1*off1);
			float pix2 = exp2(HorizontalBlur*off2*off2);
			float pix3 = exp2(HorizontalBlur*off3*off3);
			float pixT = (1.0/(pix0 + pix1 + pix2 + pix3));
			// Get rid of wrong pixels on edge
			pixT *= vin;
			scanA *= pixT;
			scanB *= pixT;
			// Apply horizontal and vertical filters
			vec3 color = (colA0*pix0 + colA1*pix1 + colA2*pix2 + colA3*pix3)*scanA + (colB0*pix0 + colB1*pix1 + colB2*pix2 + colB3*pix3)*scanB;

			//--------------------------------------------------------------
			// Apply phosphor mask
			if (ShadowMask == 1.0) {} // no mask
			else if (ShadowMask == 2.0) // Aperture-grille
			{
				vec3 m = vec3(1.0);
				float x = fract(gl_FragCoord.x*(1.0 / 3.0));
				if      (x < (1.0 / 3.0)) m.r = MaskValue;
				else if (x < (2.0 / 3.0)) m.g = MaskValue;
				else                      m.b = MaskValue;
				color *= m;
			}
			else
			{
				vec3 m = vec3(MaskValue);
				float x;
				if (ShadowMask == 3.0) // Aperture-grille
				{
					x = fract(gl_FragCoord.x*(1.0 / 3.0));
				}
				if (ShadowMask == 4.0) // Stretched VGA style shadow mask
				{
					x = fract((gl_FragCoord.x + gl_FragCoord.y*2.9999)*(1.0 / 6.0));
				}
				if (ShadowMask == 5.0) // VGA style shadow mask.
				{
					x = fract((gl_FragCoord.x + floor(gl_FragCoord.y * 0.5)*2.9999)*(1.0 / 6.0));
				}
				if      (x < (1.0 / 3.0)) m.r = 1.0;
				else if (x < (2.0 / 3.0)) m.g = 1.0;
				else                      m.b = 1.0;
				color *= m;
			}

			//--------------------------------------------------------------
			// Optional color processing
			// Tonal curve parameters
			float contrast = 1.0;
			float saturation = 0.0;
			float tonemask = MaskValue;
			//--------------------------------------------------------------
			if (ShadowMask == 1.0) tonemask = 1.0;
			//--------------------------------------------------------------
			if (ShadowMask == 2.0)
			{
				// Normal R mask is {1.0,mask,mask}
				// LITE   R mask is {mask,1.0,1.0}
				tonemask = 0.5 + tonemask*0.5;
			}
			//--------------------------------------------------------------
			float midOut = 0.18 / ((1.5 - ScanlineThinness)*(0.5*tonemask + 0.5));
			float pMidIn = pow(0.18, contrast);
			vec4 tone;
			tone.x = contrast;
			tone.y = ((-pMidIn) + midOut) / ((1.0 - pMidIn)*midOut);
			tone.z = ((-pMidIn)*midOut + pMidIn) / (midOut*(-pMidIn) + midOut);
			tone.w = contrast + saturation;
			// Tonal control, start by protecting from /0
			float peak = max(1.0 / (256.0*65536.0), max(color.r, max(color.g, color.b)));
			// Compute the ratios of {R,G,B}
			vec3 ratio = color*(1.0/peak);
			// Apply tonal curve to peak value
			peak = pow(peak, tone.x);
			peak = peak*(1.0/(peak*tone.y + tone.z));
			// Apply saturation
			ratio = pow(ratio, vec3(tone.w, tone.w, tone.w));
			// Reconstruct color
			gl_FragColor.rgb = ratio*peak;
			gl_FragColor.rgb = ToSrgb(gl_FragColor.rgb);
			gl_FragColor.a = 1.0;
		}
	);

	// Simplified shader code to do nicer upscaling
	const char fragment_shader_scaling_src[] = ZL_SHADER_SOURCE_HEADER(ZL_GLES_PRECISION_LOW) xstr(
		uniform sampler2D u_texture;
		varying vec2 v_texcoord;
		uniform float TextureSize_x;
		uniform float TextureSize_y;

		vec3 ToSrgb(vec3 c) { return vec3(1.055)*pow(c, vec3(1.0/2.4)) - vec3(0.055); }
		vec3 FromSrgb(vec3 c) { return pow((c + vec3(0.055))/vec3(1.055), vec3(2.4)); }
		vec3 PixFetch(vec2 uv) { return FromSrgb(texture2D(u_texture, uv, -16.0).rgb); }

		void main()
		{
			vec2 texsize = vec2(TextureSize_x, TextureSize_y);
			vec2 pos = texsize * v_texcoord;
			float y0 = floor(pos.y - 0.5) + 0.5;
			float x0 = floor(pos.x - 1.5) + 0.5;
			vec2 texel = 1.0 / texsize;
			vec2 uv = vec2(x0, y0) * texel;
			vec3 colA0 = PixFetch(uv).rgb; uv.x += texel.x;
			vec3 colA1 = PixFetch(uv).rgb; uv.x += texel.x;
			vec3 colA2 = PixFetch(uv).rgb; uv.x += texel.x;
			vec3 colA3 = PixFetch(uv).rgb; uv.y += texel.y;
			vec3 colB3 = PixFetch(uv).rgb; uv.x -= texel.x;
			vec3 colB2 = PixFetch(uv).rgb; uv.x -= texel.x;
			vec3 colB1 = PixFetch(uv).rgb; uv.x -= texel.x;
			vec3 colB0 = PixFetch(uv).rgb; 
			float off = pos.y - y0;
			float scanA = cos(min(0.5, off * 0.5) * 6.28318530717958) * 0.5 + 0.5;
			float scanB = cos(min(0.5, 0.5 - off * 0.5) * 6.28318530717958) * 0.5 + 0.5;
			float off0 = pos.x - x0;
			float off1 = off0 - 1.0;
			float off2 = off0 - 2.0;
			float off3 = off0 - 3.0;
			float pix0 = exp2(-6.0*off0*off0);
			float pix1 = exp2(-6.0*off1*off1);
			float pix2 = exp2(-6.0*off2*off2);
			float pix3 = exp2(-6.0*off3*off3);
			float pixT = (1.0/(pix0 + pix1 + pix2 + pix3));
			gl_FragColor = vec4(ToSrgb((colA0*pix0 + colA1*pix1 + colA2*pix2 + colA3*pix3)*(scanA*pixT) + (colB0*pix0 + colB1*pix1 + colB2*pix2 + colB3*pix3)*(scanB*pixT)), 1.0);
		}
	);

	mtxCoreOptions.Lock();
	int hkm = atoi(GetSetting("interface_hotkeymod", "1"));
	HotkeyMod = ((hkm & 1) ? ZLKMOD_CTRL : 0) | ((hkm & 2) ? ZLKMOD_ALT : 0) | ((hkm & 4) ? ZLKMOD_SHIFT : 0) | ((hkm & 8) ? ZLKMOD_META : 0) | ((hkm & 16) ? ZLKMOD_MODE : 0);

	SpeedModHold = ((GetSetting("interface_speedtoggle", "toggle")[0]|0x20) == 'h');
	const bool defaultPointerLock = ((GetSetting("interface_lockmouse", "false")[0]|0x20) == 't');
	DisableSystemALT = ((GetSetting("interface_systemhotkeys", "true")[0]|0x20) == 'f');
	UseMiddleMouseMenu = ((GetSetting("interface_middlemouse", "false")[0]|0x20) == 't');
	DrawStretched = !strcmp(GetSetting("dosbox_pure_aspect_correction", "false"), "fill");
	Scaling = (GetSetting("interface_scaling", "default")[0]&0x5f);
	CRTFilter = (SofiLauncherProfileFilterActive ? SofiLauncherProfileFilter : atoi(GetSetting("interface_crtfilter", "false")));
	const int audlatency = ZL_Math::Max(atoi(GetSetting("interface_audiolatency", "25")), 5);

	static const char* sLastShaderSrc;
	const bool useCoreShader = (CRTFilter || !Scaling || Scaling == 'D');
	const char* shaderSrc = (CRTFilter ? fragment_shader_crt_src : (Scaling == 'X' ? xbrz_fragment_shader_src : (useCoreShader ? fragment_shader_scaling_src : NULL)));
	if (shaderSrc != sLastShaderSrc) { sLastShaderSrc = shaderSrc; const char* vertexSrc = (Scaling == 'X' && !CRTFilter ? xbrz_vertex_shader_src : NULL); shdrCore = (shaderSrc ? ZL_Shader(shaderSrc, vertexSrc, "TextureSize_x", "TextureSize_y", (CRTFilter ? 8 : 0), "InputSize_x", "InputSize_y", "ShadowMask", "ScanlineThinness", "HorizontalBlur", "MaskValue", "Curvature", "Corner") : ZL_Shader()); }

	const int crtscanline  = atoi(GetSetting("interface_crtscanline" , "2")); //{ "0", "No scanline gaps" },{ "4", "Weak gaps" },{ "8", "Strong gaps" },
	const int crtblur      = atoi(GetSetting("interface_crtblur"     , "2")); //{ "0", "Blurry" },{ "1", "Smooth" },{ "2", "Default" },{ "3", "Pixely" },{ "4", "Sharper" },
	const int crtmask      = atoi(GetSetting("interface_crtmask"     , "2")); //{ "0", "Disabled" },{ "1", "Weak" },{ "2", "Default" },{ "3", "Strong" },{ "4", "Very Strong" },
	const int crtcurvature = atoi(GetSetting("interface_crtcurvature", "2")); //{ "0", "Disabled" },{ "1", "Weak" },{ "2", "Default" },{ "3", "Strong" },{ "4", "Very Strong" },
	const int crtcorner    = atoi(GetSetting("interface_crtcorner"   , "2")); //{ "0", "Disabled" },{ "1", "Weak" },{ "2", "Default" },{ "3", "Strong" },{ "4", "Very Strong" },

	float newFastRate = ZL_Math::Max((float)atof(GetSetting("interface_fastrate", "5")), 0.000f);
	float newSlowRate = ZL_Math::Min((float)atof(GetSetting("interface_slowrate", "0.3")), 0.999f);
	if (newFastRate <= 0) { newFastRate = 0; } else if (newFastRate < 1.001f) { newFastRate = 1.001f; }

	mtxCoreOptions.Unlock();

	const float ScanlineThinness = 0.5f + (crtscanline * 0.05f);
	const float HorizontalBlur = (crtblur == 0 ? -1.f : crtblur == 1 ? -2.f : crtblur == 2 ? -2.5f : (float)-crtblur);
	const float MaskValue = 1.0f - (0.25f * crtmask);
	const float Curvature = 0.01f * crtcurvature;
	const float Corner = 2.2f * crtcorner;

	if (useCoreShader || Scaling == 'X')
		shdrCore.SetUniform(s(srfCore.GetWidth()), s(srfCore.GetHeight()), s(srfCore.GetWidth()*srfCore.GetScaleW()), s(srfCore.GetHeight()*srfCore.GetScaleH()), s(CRTFilter), s(ScanlineThinness), s(HorizontalBlur), s(MaskValue), s(Curvature), s(Corner));

	if (newFastRate != FastRate || newSlowRate != SlowRate)
	{
		FastRate = newFastRate;
		SlowRate = newSlowRate;
		if (ThrottleMode) ApplyFPSLimit(); // apply change
	}

	if (audlatency != AudioLatency)
	{
		AudioSkip = true;
		AudioLatency = audlatency;
		ZL_Audio::Init(audlatency * 44100 / 1000);
	}

	if (defaultPointerLock != DefaultPointerLock)
	{
		if (DefaultPointerLock == PointerLock) { PointerLock ^= true; vecNotify.push_back({ ZL_TextBuffer(fntOSD, (PointerLock ? "Locked mouse pointer" : "Unlocked mouse pointer")), 500, RETRO_LOG_INFO, ZLTICKS, 0.0f }); }
		DefaultPointerLock = defaultPointerLock;
	}

	ApplyGeometry(); // apply int scaling, shader use, texture scaling mode
}

static bool DrawIntro()
{
	static ZL_Surface srfLogo;
	if (!srfLogo)
		srfLogo = ZL_Surface(ZL_File(sofia_splash_png, sizeof(sofia_splash_png)));

	static ticks_t animstart;
	if (!animstart) animstart = ZLTICKS+50;

	const float early = ZL_Easing::OutCubic(ZL_Math::Clamp01(ZLSINCEF(animstart, 250)));
	const float f = ZL_Easing::InOutQuart(ZL_Math::Clamp01(ZLSINCEF(animstart+300, 1000)));
	const float scale = 1.5f*(ZLASPECTR > 1 ? 1/ZLASPECTR : 1); //ZL_Math::Min(ZLWIDTH, ZLHEIGHT) / 1800.0f;;
	const float logoW = scale * 0.93769841772151898734177215189873f, spineW = scale * 0.52397310126582278481012658227848f;
	const bool holdIntro = (f >= 1.0f && !IntroDismissRequested);
	// Keep the logo in front of the camera while the splash waits for a key.
	const float dist = (holdIntro ? -6.0f : (1-f)*-10);
	const float rot = (1-f)*0.69813170079773183076947630739551f;
	const float ups = f * 0.21f * scale;
	const ZL_Color colBG     = (holdIntro ? ZLBLACK : ZLLUMA(0, (early < 1 ? 1.0-(early*.49f) : (0.7f-f)*.7f)));
	const ZL_Color colLogo   = (holdIntro ? ZLWHITE : ZLLUMA(early, early < 1 ? early : f < 0.5 ? 1.0 : ZL_Easing::InQuad(1.0f - (f * 2.0f - 1.0f))));
	const ZL_Color colSpine  = (holdIntro ? ZLLUMA(0.95f, 1.0f) : ZLLUMA(early*0.94901960784313725490196078431373f, colLogo.a));
	const ZL_Matrix mtxBase  = ZL_Matrix::MakePerspectiveHorizontal(40, ZLASPECTR, 0, 1) * ZL_Matrix::MakeTranslate(0, ups, dist);
	const ZL_Matrix mtxSpine = mtxBase * ZL_Matrix::MakeRotate(ZL_Quat::FromRotateY(rot+PIHALF)) * ZL_Matrix::MakeTranslate(spineW, 0, -logoW);
	const ZL_Matrix mtxLogo  = mtxBase * ZL_Matrix::MakeRotate(ZL_Quat::FromRotateY(rot));

	ZL_Display::FillRect(0, 0, ZLWIDTH, ZLHEIGHT, colBG);
	ZL_Display::PushMatrix();
	if (mtxSpine.PerspectiveTransformPositionTo2D(ZL_Vector3(-spineW,0)).x > mtxSpine.PerspectiveTransformPositionTo2D(ZL_Vector3(spineW,0)).x)
	{
		ZL_Display::SetMatrix(mtxSpine);
		ZL_Display::FillQuad(-spineW,-scale , spineW,-scale , spineW,scale , -spineW,scale , colSpine);
	}
	ZL_Display::SetMatrix(mtxLogo);
	srfLogo.DrawQuad(-logoW,-scale , logoW,-scale , logoW,scale , -logoW,scale , colLogo);
	ZL_Display::PopMatrix();

	if (f == 1.0f && IntroDismissRequested) { srfLogo = ZL_Surface(); IntroActive = false; return true; }
	return false;
}

static void OnDraw()
{
	SynchronizeSettings(false);

	// SOFI CHIBI watchdog: libVLC must yield whenever DOSBox owns the session,
	// the Win3x UI is hidden, the Chibi window is closed/minimized, or the app
	// itself has lost keyboard focus. This is UI-side only; the core is untouched.
	if (SofiIsWin3xSkin(SofiSkinSelection))
	{
		const bool appHasFocus = SDL_GetKeyboardFocus() != NULL;
		const bool chibiShouldPlay = SofiWin3xChibiVisible && !SofiWin3xChibiMinimized &&
			SofiUIVisible && !SofiCommanderCaptured && !DBPS_IsGameRunning() && appHasFocus;
		SofiWin3xChibiVideo.SetPaused(!chibiShouldPlay);
	}

	if (SofiSuppressMiddleMenu) SofiSuppressMiddleMenu = false;
	else if (!SofiCommanderCaptured && UseMiddleMouseMenu && ZL_Input::Down(ZL_BUTTON_MIDDLE)) DBPS_ToggleOSD();

	bool showOSD = DBPS_IsShowingOSD();
	// Do not let the SOFI Space/Commander ImGui layer cover the running game.
	// Keep pointer capture intact so Pure can continue receiving captured mouse input.
	if (!showOSD) SofiCommanderHovered = false;
	static bool doPointerLock, doHideCursor, lastHiddenCursor;
	// The system cursor stays hidden: ImGui draws SOFI's cursor, while Pure's OSD
	// cursor is rendered inside Commander only when Pure owns the captured pointer.
	if (ImGuiReady)
	{
		// DOSBOX diagnostic mode hands the visible system cursor back to Pure's OSD.
		SDL_ShowCursor(0);
		lastHiddenCursor = false;
		doHideCursor = false;
	}
	if ((SofiCommanderCaptured || (!ImGuiReady && PointerLock && !showOSD)) && !ThrottlePaused)
	{
		if (!doPointerLock)
		{
			ZL_Display::SetPointerLock((doPointerLock = true));
			if (!SofiCommanderCaptured) PointerLockPos = ZL_Input::Pointer();
		}
		PointerLockPos = (showOSD ? osd_rec : core_rec).Clamp(PointerLockPos + ZL_Input::MouseDelta());
	}
	else
	{
		if (doPointerLock) ZL_Display::SetPointerLock((doPointerLock = false));
		if (!ImGuiReady)
		{
			bool showCursorAgain = (doPointerLock && !showOSD && doHideCursor && lastHiddenCursor); // show when pausing or disabling pointer lock
			if (!doHideCursor && ZL_Input::Held()) doHideCursor = true; // start hiding cursor from the first click
			if ((doHideCursor && lastHiddenCursor != ((showOSD ? osd_rec : core_rec) + 10).Contains(ZL_Input::Pointer())) || showCursorAgain)
			{
				SDL_ShowCursor((int)lastHiddenCursor);
				lastHiddenCursor ^= true;
				if (showCursorAgain) doHideCursor = false;
			}
		}
	}

	if (!ThrottlePaused)
	{
		retro_run();
		if (ThrottleMode == RETRO_THROTTLE_FRAME_STEPPING) ThrottlePaused = true;
		if (ThrottleMode == RETRO_THROTTLE_FAST_FORWARD && (av.timing.fps * FastRate) >= FAST_FPS_LIMIT)
			for (int repeats = (int)FastRate; --repeats;)
				retro_run();
		if (ThrottleMode == RETRO_THROTTLE_FAST_FORWARD && !FastRate)
			for (retro_time_t rt = dbp_cpu_features_get_time_usec(), rtMax = rt + ((retro_time_t)1200000 / (retro_time_t)av.timing.fps); rt < rtMax; rt = dbp_cpu_features_get_time_usec())
				retro_run();
	}

	// Reset DOSBox Pure after its shared post-game finish path, without waiting for a key.
	if (DBPS_ConsumePostGameReset())
	{
		DBPS_ForceResetToMenu();
		if (SofiLauncherWaitingForGameExit)
		{
			SofiLauncherWaitingForGameExit = false;
			SofiLauncherGameWasRunning = false;
			SofiLauncherProfileFilterActive = false;
			SofiLauncherProfileCyclesMaxActive = false;
			SofiLauncherProfileCyclesMax.clear();
			SofiLauncherRestoreProfileCyclesMax();
			SofiLauncherRestoreProfileVideoOverrides();
			SofiLauncherRestoreProfileAudioOverrides();
			SofiLauncherRestoreProfileCoreOverrides();
		}
		DoApplyInterfaceOptions = true;
		if (ImGuiReady)
		{
			ImGuiIO& io = ImGui::GetIO();
			io.AddMouseButtonEvent(0, false);
			io.AddMouseButtonEvent(1, false);
			io.AddMouseButtonEvent(2, false);
			ImGui::ClearActiveID();
			ImGui::GetCurrentContext()->MovingWindow = NULL;
		}
		SofiCommanderCaptured = false;
		ZL_Display::SetPointerLock(false);
		SofiUIVisible = true;
		showOSD = DBPS_IsShowingOSD();
	}

	// Restore SOFI Space only after the launched DOS program has actually run and then exited.
	if (SofiLauncherWaitingForGameExit)
	{
		const bool gameRunning = DBPS_IsGameRunning();
		const bool osdShowing = DBPS_IsShowingOSD();
		if (gameRunning && !osdShowing)
			SofiLauncherGameWasRunning = true;
		else if (SofiLauncherGameWasRunning && !gameRunning && osdShowing)
		{
			SofiLauncherWaitingForGameExit = false;
			SofiLauncherGameWasRunning = false;
			SofiLauncherProfileFilterActive = false;
			SofiLauncherProfileCyclesMaxActive = false;
			SofiLauncherProfileCyclesMax.clear();
			SofiLauncherRestoreProfileCyclesMax();
			SofiLauncherRestoreProfileVideoOverrides();
			SofiLauncherRestoreProfileAudioOverrides();
			SofiLauncherRestoreProfileCoreOverrides();
			DoApplyInterfaceOptions = true;
			// A mouse release may have occurred while SOFI was hidden behind the DOS game.
			// Clear ImGui's button state before showing the launcher again to prevent stuck window drags.
			ImGuiIO& io = ImGui::GetIO();
			io.AddMouseButtonEvent(0, false);
			io.AddMouseButtonEvent(1, false);
			io.AddMouseButtonEvent(2, false);
			// The game may have hidden SOFI while ImGui was dragging a window.
			// Explicitly cancel both the active widget and ImGui's moving-window state.
			ImGui::ClearActiveID();
			ImGui::GetCurrentContext()->MovingWindow = NULL;
			SofiCommanderCaptured = false;
			ZL_Display::SetPointerLock(false);
			SofiUIVisible = true;
		}
	}

	if (DoSave) RunSave();
	if (DoLoad) RunLoad();
	if (DoApplyInterfaceOptions) ApplyInterfaceOptions();
	if (DoApplyGeometry) ApplyGeometry();

	extern void ZL_GL_ResetFrameBuffer();
	ZL_GL_ResetFrameBuffer();

	ZL_Display::ClearFill();

	float win_w = ZLWIDTH, win_h = ZLHEIGHT, win_ar = win_w / win_h;
	{
		const float VerticesBox[] = { core_rec.left,core_rec.high , core_rec.right,core_rec.high , core_rec.left,core_rec.low , core_rec.right,core_rec.low };
		const float u = srfCore.GetScaleW(), v = srfCore.GetScaleH(), TexCoordBox[] = { 0,v , u,v , 0,0 , u,0 };
		if (DrawCoreShader) shdrCore.Activate();
		srfCore.DrawBox(VerticesBox, TexCoordBox, ZLWHITE);
		if (DrawCoreShader) shdrCore.Deactivate();
	}

	static float osdf;
	static bool pastFirstFrame;
	if (!pastFirstFrame) { osdf = (showOSD ? 1.0f : 0.0f); pastFirstFrame = true; }
	osdf = (showOSD ? ZL_Math::Min(osdf + ZLELAPSEDF(3), 1.0f) : ZL_Math::Max(osdf - ZLELAPSEDF(3), 0.0f));
	if (osdf)
	{
		ZL_Rectf fill1, fill2;
		float u = srfOSD.GetScaleW(), v = srfOSD.GetScaleH(), osd_w = srfOSD.GetWidth() * u, osd_h = srfOSD.GetHeight() * v, osd_ar = osd_w / osd_h, TexCoordBox[] = { 0,0 , u,0 , 0,v , u,v };
		if (win_ar > osd_ar) { fill1 = ZL_Rectf(0, 0, osd_rec.left, win_h); fill2 = ZL_Rectf(osd_rec.right-1, 0, win_w, win_h); }
		else                 { fill1 = ZL_Rectf(0, 0, win_w, osd_rec.low);  fill2 = ZL_Rectf(0, osd_rec.high-1, win_w, win_h);  }
		const float VerticesBox[]   = { osd_rec.left,osd_rec.high , osd_rec.right,osd_rec.high , osd_rec.left,osd_rec.low , osd_rec.right,osd_rec.low };
		ZL_Color osdcol = ZLALPHA(ZL_Easing::InOutQuad(osdf));
		shdrOSD.Activate();
		srfOSD.DrawBox(VerticesBox,   TexCoordBox, osdcol);
		shdrOSD.Deactivate();
		ZL_Display::FillRect(fill1, colOSDBG * osdcol);
		ZL_Display::FillRect(fill2, colOSDBG * osdcol);
	}

	if (ThrottleMode != RETRO_THROTTLE_NONE)
	{
		float x = 10, y = ZLFROMH(60); ZL_Color colbg = ZLLUMA(.2, .5), colfg = ZLLUMA(.8, .5);
		ZL_Display::FillRect(x, y, x+50, y+50, colbg);
		if (ThrottleMode == RETRO_THROTTLE_FAST_FORWARD)   ZL_Display::FillTriangle(x+ 5,y+5 , x+ 5,y+45 , x+25,y+25, colfg);
		if (ThrottleMode == RETRO_THROTTLE_FAST_FORWARD)   ZL_Display::FillTriangle(x+25,y+5 , x+25,y+45 , x+45,y+25, colfg);
		if (ThrottleMode == RETRO_THROTTLE_SLOW_MOTION)    ZL_Display::FillTriangle(x+ 5,y+5 , x+ 5,y+45 , x+25,y+25, colfg);
		if (ThrottleMode == RETRO_THROTTLE_SLOW_MOTION)    ZL_Display::FillRect(    x+30,y+5 , x+35,y+45 , colfg);
		if (ThrottleMode == RETRO_THROTTLE_SLOW_MOTION)    ZL_Display::FillRect(    x+40,y+5 , x+45,y+45 , colfg);
		if (ThrottleMode == RETRO_THROTTLE_FRAME_STEPPING) ZL_Display::FillRect(    x+10,y+5 , x+20,y+45 , colfg);
		if (ThrottleMode == RETRO_THROTTLE_FRAME_STEPPING) ZL_Display::FillRect(    x+30,y+5 , x+40,y+45 , colfg);
	}

	if (txtOSD.GetWidth(1) && ZLSINCE(txtOSDTick) < 1500)
	{
		float x = ZLFROMW(8), y = ZLFROMH(25);
		for (int ofs = 0; ofs != 9; ofs++) txtOSD.Draw(x + 2*(ofs%3), y + 2*(ofs/3), ZLBLACK);
		txtOSD.Draw(x + 2, y + 2);
	}

	for (size_t i = vecNotify.size(); i--;)
	{
		SNotify& n = vecNotify[i];
		if (!n.ticks) n.ticks = ZLTICKS; // fix notifications fired during startup
		int since = ZLSINCE(n.ticks), duration = (int)n.duration;
		if (since >= duration + 500) { vecNotify.erase(vecNotify.begin() + i); continue; }

		if (!n.y)
		{
			n.y = 10;
			if (SofiIsWin3xSkin(SofiSkinSelection))
				SofiPlaySystemSound(n.level == RETRO_LOG_ERROR ? "error" : "notification");
			restart: for (SNotify& nn : vecNotify)
				if (&n != &nn && nn.y && n.y > (nn.y - 5) && n.y < nn.y + nn.txt.GetHeight() + 30)
					{ n.y = nn.y + nn.txt.GetHeight() + 30; goto restart; }
		}
		float y = n.y, w = n.txt.GetWidth() + 20, h = n.txt.GetHeight() + 20;
		float x = -w * (since < 100 ? ZL_Easing::OutCubic(1.f - since / 100.f) : (since < duration ? 0 : ZL_Easing::InCubic((since - duration) / 500.f)));
		ZL_Color colbg = ZLLUM(.2);
		ZL_Display::FillRect(x, y +  0, x + w,      y + h -  0,     colbg);
		ZL_Display::FillRect(x, y + 10, x + w + 10, y + h - 10,     colbg);
		ZL_Display::FillCircle(         x + w,      y     + 10, 10, colbg);
		ZL_Display::FillCircle(         x + w,      y + h - 10, 10, colbg);

		ZL_Color col = (n.level == RETRO_LOG_ERROR ? ZLRGB(1,.1,.1) : (n.level == RETRO_LOG_WARN ? ZLRGB(1,.9,0) : ZLRGB(.3,.8,1)));
		n.txt.Draw(x + 10 + 3, y + 17 - 3, ZLBLACK);
		n.txt.Draw(x + 10 + 0, y + 17 + 0, col);
	}

	#if defined(ZILLALOG)
	extern Bit32u DBP_MIXER_DoneSamplesCount();
	const float dbgy = ZLFROMH(30);
	ZL_Display::FillRect(ZLFROMW(428), dbgy, ZLFROMW(4), dbgy - 88, ZLLUMA(0, .5));
	fntOSD.Draw(ZLFROMW(420), dbgy - 24, ZL_String::format("FPS: %u - Video: %.0f x %.0f\nTexture: %d x %d - Viewport: %.0f x %.0f", ZL_Application::FPS, 
		srfCore.GetWidth() * srfCore.GetScaleW(), srfCore.GetHeight() * srfCore.GetScaleH(),
		srfCore.GetWidth(), srfCore.GetHeight(), ZLWIDTH, ZLHEIGHT),                          ZLLUMA(1, .75), ZL_Origin::TopLeft);
	fntOSD.Draw(ZLFROMW(420), dbgy - 78, "[AUDIO] Samples:           - Stretch:",                    ZLLUMA(1, .75), ZL_Origin::TopLeft);
	fntOSD.Draw(ZLFROMW(220), dbgy - 78, ZL_String::format("%d", (int)DBP_MIXER_DoneSamplesCount()), ZLLUMA(1, .75), ZL_Origin::TopRight);
	fntOSD.Draw(ZLFROMW( 20), dbgy - 78, ZL_String::format("%5.3f", ui_last_audio_stretch),          ZLLUMA(1, .75), ZL_Origin::TopRight);
	if (ui_last_audio_stretch) ui_last_audio_stretch = ZL_Math::Lerp(ui_last_audio_stretch, 1.0f, 0.1f);
	#endif

	// Diagnostic build: skip SOFI Splash and start DOSBox immediately.
	static bool introdone = true;
	if (!introdone) introdone = DrawIntro();
}

static void OnLoad(int argc, char *argv[])
{
	retro_system_info sys;
	retro_get_system_info(&sys); // #1
	retro_set_environment(retro_environment_cb); //#2
	retro_init(); //#3

	const int init_mod = SDL_GetLockModStates();
	const uint16_t key_modifiers =
		((init_mod & (ZLKMOD_NUM)) ? RETROKMOD_NUMLOCK : 0) |
		((init_mod & (ZLKMOD_CAPS)) ? RETROKMOD_CAPSLOCK : 0) |
		((init_mod & (ZLKMOD_RESERVED)) ? RETROKMOD_SCROLLOCK : 0);
	DBPS_InitLEDs(key_modifiers);

	retro_game_info game = {0};
	int argi = 1;
	for (; argi < argc; argi++) { if (argv[argi][0] != '-') { game.path = argv[argi++]; break; } }
	if (!game.path && ZL_Application::SettingsHas("default_content")) game.path = GetSetting("default_content");
	const bool gameLoaded = retro_load_game(&game); //#4
	for (; argi < argc; argi++) { if (argv[argi][0] != '-') { DBPS_AddDisc(argv[argi]); } }

	retro_set_input_poll(retro_input_poll_cb);
	retro_set_input_state(retro_input_state_cb);
	retro_set_video_refresh(retro_video_refresh_cb);

	retro_get_system_av_info(&av); // #5

	for (int i = 0; i != 4; i++)
		retro_set_controller_port_device(i, RETRO_DEVICE_JOYPAD);

	ZL_Application::SetFpsLimit((float)av.timing.fps);
	srfCore = ZL_Surface(av.geometry.max_width, av.geometry.max_height);
	srfOSD = ZL_Surface(DBPS_OSD_WIDTH, DBPS_OSD_HEIGHT, true);
	shdrOSD = ZL_Shader(ZL_SHADER_SOURCE_HEADER(ZL_GLES_PRECISION_LOW) "uniform sampler2D u_texture; varying vec4 v_color; varying vec2 v_texcoord; void main() { gl_FragColor = v_color * texture2D(u_texture, v_texcoord); }");
	IMGUI_CHECKVERSION();
	SofiLegacyImGuiContext = ImGui::CreateContext();
	ImGui::SetCurrentContext(SofiLegacyImGuiContext);
	ImGui::GetIO().IniFilename = SofiCommanderIniPath.empty() ? NULL : SofiCommanderIniPath.c_str();
	ImGui::StyleColorsDark();
	SofiLoadNavigationFont();
	if (ImGui_ImplOpenGL3_Init("#version 130"))
	{
		SofiWin3xImGuiContext = ImGui::CreateContext();
		ImGui::SetCurrentContext(SofiWin3xImGuiContext);
		ImGui::GetIO().IniFilename = SofiWin3xIniPath.empty() ? NULL : SofiWin3xIniPath.c_str();
		ImGui::StyleColorsDark();
		SofiWin3xLoadFontLibrary();
		if (ImGui_ImplOpenGL3_Init("#version 130"))
		{
			// OS/2 owns a third ImGui context and INI file. Its shell and assets
			// will be introduced independently; this context is not Win3x-derived.
			SofiOS2ImGuiContext = ImGui::CreateContext();
			ImGui::SetCurrentContext(SofiOS2ImGuiContext);
			ImGui::GetIO().IniFilename = SofiOS2IniPath.empty() ? NULL : SofiOS2IniPath.c_str();
			ImGui::StyleColorsDark();
			SofiOS2LoadDesktopFont();
			if (ImGui_ImplOpenGL3_Init("#version 130"))
			{
				ImGuiReady = true;
				SofiActivateImGuiContextForCurrentSkin();
			}
			else
			{
				ImGui::SetCurrentContext(SofiWin3xImGuiContext);
				ImGui::DestroyContext(SofiOS2ImGuiContext);
				SofiOS2ImGuiContext = NULL;
				ImGui::SetCurrentContext(SofiLegacyImGuiContext);
				ImGuiReady = true;
				SofiActivateImGuiContextForCurrentSkin();
			}
		}
		else
		{
			ImGui::SetCurrentContext(SofiLegacyImGuiContext);
			ImGui::DestroyContext(SofiWin3xImGuiContext);
			SofiWin3xImGuiContext = NULL;
			ImGui_ImplOpenGL3_Shutdown();
			ImGui::DestroyContext(SofiLegacyImGuiContext);
			SofiLegacyImGuiContext = NULL;
		}
	}
	else
	{
		ImGui::DestroyContext(SofiLegacyImGuiContext);
		SofiLegacyImGuiContext = NULL;
	}
	if (!ImGuiReady) ImGui::SetCurrentContext(NULL);
	DoApplyGeometry = DoApplyInterfaceOptions = true;
}

static struct sDOSBoxPure : public ZL_Application
{
	sDOSBoxPure() : ZL_Application(70) { }

	virtual void Load(int argc, char *argv[])
	{
		ZL_String basePath;
		#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
		// Windows portable mode: all settings and launcher data live beside the executable.
		Cross::MakePathAbsolute(Cross::NormalizePath(basePath.assign(argc ? argv[0] : "1").append("/../DOSBoxPure")));
		if (libretro_vfs_implementation_dir *d = retro_vfs_opendir_impl(basePath.c_str(), true))
		{
			retro_vfs_closedir_impl(d);
		}
		else
		{
			retro_vfs_mkdir_impl(basePath.c_str());
		}
		#else
		if (FILE* curdirf = fopen_wrap("DOSBoxPure.cfg", "rb")) // If cfg file exists in current working directory, use that
		{
			fclose(curdirf);
			Cross::MakePathAbsolute(basePath.assign("DOSBoxPure")); // relative to current working directory
		}
		else
		{
			bool useHome = false;
			// On Linux/macOS we default to home directory
			if (const char* homeEnvU8 = getenv("HOME"))
			{
				#if defined(__APPLE__)
				basePath.assign(homeEnvU8).append("/Library/Application Support/DOSBoxPure");
				#else
				basePath.assign(homeEnvU8).append("/.config/DOSBoxPure");
				#endif
				useHome = (retro_vfs_mkdir_impl(basePath.c_str()) != -1);
			}

			if (useHome)
			{
				// Use home subdirectory only if DOSBoxPure.cfg can be written there
				FILE* f = fopen_wrap(basePath.append(1, CROSS_FILESPLIT).append("DOSBoxPure.cfg").c_str(), "ab+");
				useHome = (f != NULL);
				if (useHome) { fclose(f); basePath.resize(basePath.length() - 4); } // success
			}
			if (!useHome)
			{
				// Otherwise use the current working directory on Linux/macOS.
				Cross::MakePathAbsolute(basePath.assign("DOSBoxPure")); // relative to current working directory
			}
		}
		#endif
		ZL_Application::SettingsInit(basePath.c_str());
		SofiConfigFilePath.assign(basePath.c_str()).append(".cfg");
		ZL_String savedWin3xLanguage = ZL_Application::SettingsGet("sofi_win3x_language");
		SofiWin3xLanguage = !strcmp(savedWin3xLanguage.c_str(), "english") ? 1 : 0;
		ZL_String savedSofiSkin = ZL_Application::SettingsGet("interface_skin");
		SofiSkinSelection = (!strcmp(savedSofiSkin.c_str(), "none")) ? 1 : ((!strcmp(savedSofiSkin.c_str(), "neon_blue_eng")) ? 2 : ((!strcmp(savedSofiSkin.c_str(), "sofi_win3x_eng")) ? 4 : ((!strcmp(savedSofiSkin.c_str(), "sofi_win3x")) ? 3 : ((!strcmp(savedSofiSkin.c_str(), "os2_warp4")) ? 5 : 0))));
		if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection)) SofiWin3xLoadSession();
		ZL_String savedWin3xZoom = ZL_Application::SettingsGet("sofi_win3x_zoom");
		if (savedWin3xZoom.c_str()[0])
		{
			SofiWin3xZoom = (float)atof(savedWin3xZoom.c_str());
			if (SofiWin3xZoom < 1.0f) SofiWin3xZoom = 1.0f;
			if (SofiWin3xZoom > 1.5f) SofiWin3xZoom = 1.5f;
		}
		SofiLoadBackgroundForSkin(SofiSkinSelection, true);
		SofiLauncherExePath.assign(ZL_Application::SettingsGet("interface_launcher_exe"));
					SofiLauncherSetupPath.assign(ZL_Application::SettingsGet("interface_launcher_setup"));
		SofiLauncherDataPath.assign(basePath.c_str());
		SofiLauncherLoadLibrary();
		SofiLauncherImagePath.assign(ZL_Application::SettingsGet("interface_launcher_image"));
		// Keep the Commander layout beside DOSBox Pure's own configuration file.
		SofiCommanderIniPath.assign(basePath.c_str()).append(".imgui.ini");
		SofiWin3xIniPath.assign(basePath.c_str()).append(".sofi-win3x.imgui.ini");
		SofiOS2IniPath.assign(basePath.c_str()).append(".sofi-os2-warp4.imgui.ini");
		SofiCommanderSetGeometryPathForSkin();
		SofiCommanderLoadGeometry();
		ZL_String customPathSaves = ZL_Application::SettingsGet("path_saves"), customPathSystem = ZL_Application::SettingsGet("path_system");
		for (bool useCustomPathSaves = !customPathSaves.empty(), useCustomPathSystem = !customPathSystem.empty();;)
		{
			if (useCustomPathSaves) Cross::NormalizePath(Cross::MakePathAbsolute(PathSaves.assign(customPathSaves)));
			else PathSaves.assign(basePath.c_str(), basePath.length() - 10).append("saves"); // home path is absolute

			if (useCustomPathSystem) Cross::NormalizePath(Cross::MakePathAbsolute(PathSystem.assign(customPathSystem)));
			else PathSystem.assign(basePath.c_str(), basePath.length() - 10).append("system");

			bool invalidPathSaves = (retro_vfs_mkdir_impl(PathSaves.c_str()) == -1), invalidPathSystem = (retro_vfs_mkdir_impl(PathSystem.c_str()) == -1);
			if ((!invalidPathSaves || !useCustomPathSaves) && (!invalidPathSystem || !useCustomPathSystem)) break;
			useCustomPathSaves &= !invalidPathSaves;
			useCustomPathSystem &= !invalidPathSystem;
		}

		bool screen_fullscreen = (((*ZL_Application::SettingsGet("screen_fullscreen").c_str())|0x20) == 't'); // 't'rue
		bool screen_maximized = (((*ZL_Application::SettingsGet("screen_maximized").c_str())|0x20) == 't'); // 't'rue
		int screen_width = atoi(ZL_Application::SettingsGet("screen_width").c_str());
		int screen_height = atoi(ZL_Application::SettingsGet("screen_height").c_str());

		if (!ZL_Display::Init("SOFIA Space", (screen_width < 80 ? 1280 : screen_width), (screen_height < 60 ? 720 : screen_height), ZL_DISPLAY_RESIZABLE | ZL_DISPLAY_MINIMIZEDAUDIO | ZL_DISPLAY_PREVENTALTENTER | ZL_DISPLAY_PREVENTALTF4 | (screen_fullscreen ? ZL_DISPLAY_FULLSCREEN : 0) | (screen_maximized ? ZL_DISPLAY_MAXIMIZED : 0))) return;
		ZL_Display::ClearFill(ZL_Color::White);
		ZL_Display::SetAA(true);
		ZL_Input::Init();

		// Load early so the core can send RETRO_ENVIRONMENT_SET_MESSAGE_EXT
		enum { typomodernottfzlib_size = 8699, typomodernottf_size = 19568 };
		extern const unsigned char* typomodernottfzlib;
		std::vector<unsigned char> typomodernottf;
		ZL_Compression::Decompress(typomodernottfzlib, (size_t)typomodernottfzlib_size, typomodernottf, (size_t)typomodernottf_size);
		fntOSD = ZL_Font(ZL_File(&typomodernottf[0], typomodernottfzlib_size), 25);
		txtOSD = ZL_TextBuffer(fntOSD).SetDrawOrigin(ZL_Origin::TopRight);

		ZL_Display::sigKeyDown.connect(OnKeyDown);
		ZL_Display::sigKeyUp.connect(OnKeyUp);
		ZL_Display::sigPointerMove.connect(OnImGuiPointerMove);
		ZL_Display::sigPointerDown.connect(OnImGuiPointerDown);
		ZL_Display::sigPointerUp.connect(OnImGuiPointerUp);
		ZL_Display::sigMouseWheel.connect(OnImGuiMouseWheel);
		ZL_Display::sigActivated.connect(OnImGuiWindowActivated);
		ZL_Display::sigDropFile.connect(OnDropFile);
		ZL_Display::sigJoyDeviceChange.connect(OnJoyDeviceChange);
		ZL_Display::sigResized.connect(OnResized);
		ZL_Joystick::Init();
		RefreshJoysticks();

		if (ZL_Application::SettingsHas("interface_contentpath"))
			DBPS_BrowsePath.assign(ZL_Application::SettingsGet("interface_contentpath"));

		DefaultPointerLock = PointerLock = ((GetSetting("interface_lockmouse", "false")[0]|0x20) == 't');
		AudioLatency = ZL_Math::Max(atoi(GetSetting("interface_audiolatency", "25")), 5);

		const char *arg_host = NULL, *arg_connect = NULL;
		for (int argi = 1; argi < argc; argi++)
		{
			if (argv[argi][0] != '-') continue;
			const char* val = strchr(argv[argi],'=');
			switch (argv[argi][1]|0x20)
			{
				case 'h': arg_host    = ((val && val[1]) ? (val + 1) : ""); break;
				case 'c': arg_connect = ((val && val[1]) ? (val + 1) : NULL); break;
				case 'p': if (val && val[1]) { net_port = (Bit16u)atoi(val + 1); } break;
			}
		}
		if (arg_host || arg_connect)
			DBPS_NetworkConnect(!arg_connect, (arg_connect ? arg_connect : (*arg_host ? arg_host : NULL)));

		OnLoad(argc, argv);

		ZL_Audio::HookAudioMix(AudioMix);
		ZL_Audio::Init(AudioLatency * 44100 / 1000);
		// Initialize Win3x system sounds only after the application audio subsystem is ready.
		SofiConfigureSystemSoundsForSkin(SofiSkinSelection);
		// Play CONFIRM once the Win3x ImGui splash has completed.
		if (SofiIsWin3xSkin(SofiSkinSelection)) SofiBeginWin3xSplash();
	}

	virtual void AfterFrame()
	{
		SofiActivateImGuiContextForCurrentSkin();
		OnDraw();
		if (ImGuiReady && srfOSD.GetGLTexture() && DBPS_IsShowingOSD())
		{
			ImGuiIO& io = ImGui::GetIO();
			io.FontGlobalScale = SofiIsWin3xSkin(SofiSkinSelection)
				? SofiCurrentWin3xTypography().roles[SOFI_WIN3X_FONT_TEXT].size / 18.0f
				: (SofiIsOS2Skin(SofiSkinSelection)
					? SofiWinOS2Typography.roles[SOFI_WIN3X_FONT_TEXT].size / (18.0f * SOFI_OS2_WORKSPACE_ZOOM)
					: 1.0f);
			SofiUpdateUIScaling(io);
			io.DeltaTime = (float)ZL_Application::Elapsed;
			if (io.DeltaTime <= 0.0f) io.DeltaTime = 1.0f / 60.0f;
			if (SofiIsOS2Skin(SofiSkinSelection) && !SofiWinOS2Typography.libraryLoaded)
			{
				SofiWinOS2LoadFontLibrary();
				if (SofiOS2FontAtlasRebuildPending)
				{
					ImGui_ImplOpenGL3_DestroyFontsTexture();
					ImGui::GetIO().Fonts->Build();
					ImGui_ImplOpenGL3_CreateFontsTexture();
					SofiOS2FontAtlasRebuildPending = false;
				}
			}
			ImGui_ImplOpenGL3_NewFrame();
			if (SofiCommanderCaptured)
			{
				const ImVec2 logicalPos = SofiMapPointerToLogical((float)PointerLockPos.x, (float)(ZLHEIGHT - PointerLockPos.y));
				io.AddMousePosEvent(logicalPos.x, logicalPos.y);
			}
			ImGui::NewFrame();
			ImFont* win3xFrameFont = NULL;
			if (SofiIsWin3xSkin(SofiSkinSelection))
				win3xFrameFont = SofiWin3xGetRoleFont(SOFI_WIN3X_FONT_TEXT);
			ImFont* os2FrameFont = SofiIsOS2Skin(SofiSkinSelection) ? SofiWinOS2GetRoleFont(SOFI_WIN3X_FONT_TEXT) : NULL;
			if (win3xFrameFont) ImGui::PushFont(win3xFrameFont);
			if (os2FrameFont) ImGui::PushFont(os2FrameFont);
			// Exactly one software cursor owner: SOFI outside Commander, Pure inside it.
			io.MouseDrawCursor = SofiUIVisible && !SofiCommanderCaptured;

			#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
			const bool drawWin3xStartupSplash = SofiWin3xSplashActive && SofiIsWin3xSkin(SofiSkinSelection);
			if (drawWin3xStartupSplash && SofiWin3xSplashStartTime < 0.0)
				SofiWin3xSplashStartTime = ImGui::GetTime();
			else
			#endif
			if (SofiUIVisible)
			{
			// SOFI Space background is independent from the selected UI skin.
			{
				ImDrawList* bg = ImGui::GetBackgroundDrawList();
				const float w = io.DisplaySize.x, h = io.DisplaySize.y;
				if (SofiIsOS2Skin(SofiSkinSelection))
				{
					// Authentic OS/2 Warp 4 wallpaper, kept below the independent top toolbar.
					const float top=50.0f*(w/1920.0f);
					const unsigned int wallpaper = SofiBackgroundSelection == 2 && !SofiCustomBackgroundPath.empty()
						? SofiLoadBackgroundFileTexture(SofiCustomBackgroundPath, SofiSkinSelection)
						: SofiLoadOS2WallpaperTexture();
					if(wallpaper)bg->AddImage((ImTextureID)(intptr_t)wallpaper,ImVec2(0.0f,top),ImVec2(w,h));
					else bg->AddRectFilled(ImVec2(0.0f,top),ImVec2(w,h),IM_COL32(0,20,100,255));
				}
				else if (SofiIsWin3xSkin(SofiSkinSelection))
				{
					// Win3x keeps its classic tiled desktop unless a custom image was selected.
					unsigned int customTexture = (SofiBackgroundSelection == 2)
						? SofiLoadBackgroundFileTexture(SofiCustomBackgroundPath, SofiSkinSelection)
						: SofiLoadWin3xPresetBackgroundTexture(SofiBackgroundSelection);
					if (customTexture)
					{
						bg->AddImage((ImTextureID)(intptr_t)customTexture, ImVec2(0.0f, 0.0f), ImVec2(w, h));
					}
					else
					{
						// Windows 3.1-style tiled desktop pattern: restrained 16-color gray weave.
						const float tile = 32.0f;
						const float block = 8.0f;
						bg->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(w, h), IM_COL32(192, 192, 192, 255));
						for (float y = 0.0f; y < h; y += tile)
						{
							for (float x = 0.0f; x < w; x += tile)
							{
								for (int row = 0; row < 4; ++row)
								{
									for (int col = 0; col < 4; ++col)
									{
										if (((row + col) & 1) == 0) continue;
										const ImU32 shade = ((row & 1) == 0)
											? IM_COL32(176, 176, 176, 255)
											: IM_COL32(208, 208, 208, 255);
										bg->AddRectFilled(ImVec2(x + col * block, y + row * block),
											ImVec2(x + (col + 1) * block, y + (row + 1) * block), shade);
									}
								}
							}
						}
					}
				}
				else
				{
					unsigned int texture = 0;
					if (SofiBackgroundSelection == 0) texture = SofiLoadNeonBlueTexture();
					else if (SofiBackgroundSelection == 1) texture = SofiLoadRetroBackgroundTexture(SofiSkinSelection);
					else texture = SofiLoadBackgroundFileTexture(SofiCustomBackgroundPath, SofiSkinSelection);
					if (texture)
						bg->AddImage((ImTextureID)(intptr_t)texture, ImVec2(0.0f, 0.0f), ImVec2(w, h));
					else if (SofiSkinSelection == 1)
						bg->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), IM_COL32(8, 24, 48, 255));
					else
					{
						const unsigned int fallback = SofiLoadNeonBlueTexture();
						if (fallback) bg->AddImage((ImTextureID)(intptr_t)fallback, ImVec2(0, 0), ImVec2(w, h));
					}
				}
			}

			// Neon Blue skin taskbar: full-width bottom strip with a right-aligned clock and date.
			// This visual element belongs to the skin and is hidden when the skin is set to None.
			if (SofiSkinSelection != 1 && !SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
			{
				ImDrawList* taskbar = ImGui::GetForegroundDrawList();
				const float taskbarHeight = 44.0f;
				const float taskbarTop = io.DisplaySize.y - taskbarHeight;
				const ImU32 taskbarFill = IM_COL32(5, 15, 31, 238);
				const ImU32 taskbarEdge = IM_COL32(40, 190, 255, 190);
				taskbar->AddRectFilled(ImVec2(0.0f, taskbarTop), io.DisplaySize, taskbarFill,
					16.0f, ImDrawFlags_RoundCornersTopLeft | ImDrawFlags_RoundCornersTopRight);
				taskbar->AddLine(ImVec2(16.0f, taskbarTop), ImVec2(io.DisplaySize.x - 16.0f, taskbarTop), taskbarEdge, 1.0f);

				taskbar->AddText(ImGui::GetFont(), 18.0f, ImVec2(22.0f, taskbarTop + 12.0f),
					IM_COL32(205, 235, 255, 255), "Sofía Space");

				const std::time_t now = std::time(NULL);
				const std::tm* localTime = std::localtime(&now);
				if (localTime)
				{
					char clockText[16] = {};
					char dateText[32] = {};
					std::strftime(clockText, sizeof(clockText), "%H:%M", localTime);
					std::strftime(dateText, sizeof(dateText), "%d/%m/%Y", localTime);
					const ImVec2 clockSize = ImGui::CalcTextSize(clockText);
					const ImVec2 dateSize = ImGui::CalcTextSize(dateText);
					const float rightPadding = 18.0f;
					taskbar->AddText(ImVec2(io.DisplaySize.x - rightPadding - clockSize.x, taskbarTop + 4.0f),
						IM_COL32(225, 245, 255, 255), clockText);
					taskbar->AddText(ImVec2(io.DisplaySize.x - rightPadding - dateSize.x, taskbarTop + 23.0f),
						IM_COL32(130, 175, 205, 255), dateText);
				}
			}

			// OS/2 Warp 4 Workplace Shell: continuous gray bar with subtle raised controls.
			if (SofiIsOS2Skin(SofiSkinSelection))
			{
				ImDrawList* os2=ImGui::GetForegroundDrawList();
				const float s=io.DisplaySize.x/1920.0f, bh=50.0f*s;
				const ImU32 face=IM_COL32(190,192,194,255), hi=IM_COL32(250,250,250,255), lo=IM_COL32(91,94,98,255), ink=IM_COL32(28,29,32,255);
				const char* os2HoveredTip=nullptr;
				ImVec2 os2TipMouse(0.0f,0.0f);
				ImFont* os2Font=SofiOS2DesktopFont?SofiOS2DesktopFont:ImGui::GetFont();
				os2->AddRectFilled(ImVec2(0,0),ImVec2(io.DisplaySize.x,bh),face);
				os2->AddLine(ImVec2(0,0),ImVec2(io.DisplaySize.x,0),hi,s);
				os2->AddLine(ImVec2(0,bh-s),ImVec2(io.DisplaySize.x,bh-s),lo,s);
				auto button=[&](float x,float w,int id,float iw,float ih){
					ImVec2 a(x*s,2*s),b((x+w)*s,bh-3*s);
					// OS/2-style raised 3D button: outer shadow, bright bevel, and inner edge.
					os2->AddRectFilled(ImVec2(a.x+s,a.y+s),ImVec2(b.x+s,b.y+s),IM_COL32(72,74,77,150));
					os2->AddRectFilled(a,b,face);
					os2->AddLine(a,ImVec2(b.x-s,a.y),IM_COL32(255,255,255,255),2*s);
					os2->AddLine(a,ImVec2(a.x,b.y-s),IM_COL32(255,255,255,255),2*s);
					os2->AddLine(ImVec2(a.x+2*s,b.y-2*s),ImVec2(b.x-2*s,b.y-2*s),IM_COL32(105,108,112,255),2*s);
					os2->AddLine(ImVec2(b.x-2*s,a.y+2*s),ImVec2(b.x-2*s,b.y-2*s),IM_COL32(0,0,0,255),2*s);
					os2->AddLine(ImVec2(a.x+2*s,a.y+2*s),ImVec2(b.x-2*s,a.y+2*s),IM_COL32(225,226,228,255),s);
					os2->AddLine(ImVec2(a.x+2*s,a.y+2*s),ImVec2(a.x+2*s,b.y-2*s),IM_COL32(225,226,228,255),s);
					unsigned int t=SofiLoadOS2ToolbarTexture(id);
					if(t){ImVec2 c((a.x+b.x)*.5f,(a.y+b.y)*.5f);os2->AddImage((ImTextureID)(intptr_t)t,ImVec2(c.x-iw*s*.5f,c.y-ih*s*.5f),ImVec2(c.x+iw*s*.5f,c.y+ih*s*.5f));}
					const char* tip=nullptr;
					switch(id){
						case 0: tip="Iniciar la aplicación o abrir el objeto"; break;
						case 1: tip="Conmutar a otra aplicación"; break;
						case 2: tip="Bloquear"; break;
						case 3: tip="Buscar objetos"; break;
						case 4: tip="Concluir OS/2"; break;
						case 6: tip="Seleccionar opciones de bandeja de objetos"; break;
						case 7: tip="Unidades"; break;
						case 8: tip="Impresoras"; break;
						case 9: tip="Gestor de Voz"; break;
						case 10: tip="Volumen"; break;
						case 11: tip="Configuración del sistema"; break;
						case 12: tip="Indicadores de mandatos"; break;
						case 13: tip="Centro de asistencia"; break;
					}
					if(tip && ImGui::IsMouseHoveringRect(a,b,false)){
						os2HoveredTip=tip;
						os2TipMouse=io.MousePos;
					}
				};
				button(2,104,0,96,25.3f);
				for(int i=0;i<4;++i)button(108+i*55,53,i+1,34,29);
				// Recessed CPU usage graph, sampled from the host's real processor counters.
				const float gl=328*s,gr=754*s,gt=4*s,gb=bh-4*s;
				os2->AddRectFilled(ImVec2(gl,gt),ImVec2(gr,gb),IM_COL32(207,209,211,255));
				os2->AddLine(ImVec2(gl,gt),ImVec2(gr,gt),lo,s);os2->AddLine(ImVec2(gl,gt),ImVec2(gl,gb),lo,s);
				static FILETIME pi={},pk={},pu={};static bool primed=false;static float usage=0,samples[180]={};static int head=0;static double sampledAt=0;
				double now=ImGui::GetTime();
				#if defined(_WIN32)
				if(now-sampledAt>=.20){FILETIME idle={},kernel={},user={};if(GetSystemTimes(&idle,&kernel,&user)){
					auto ticks=[](const FILETIME& f)->unsigned long long{return ((unsigned long long)f.dwHighDateTime<<32)|f.dwLowDateTime;};
					if(primed){unsigned long long di=ticks(idle)-ticks(pi),total=(ticks(kernel)-ticks(pk))+(ticks(user)-ticks(pu));if(total)usage=(float)(100.0*(double)(total>di?total-di:0)/(double)total);}
					pi=idle;pk=kernel;pu=user;primed=true;}samples[head]=usage;head=(head+1)%180;sampledAt=now;}
				#endif
				for(int i=1;i<180;++i){int a=(head+i-1)%180,b=(head+i)%180;float x1=gl+(i-1)/179.0f*(gr-gl),x2=gl+i/179.0f*(gr-gl);float y1=gb-2*s-samples[a]/100.0f*(gb-gt-4*s),y2=gb-2*s-samples[b]/100.0f*(gb-gt-4*s);os2->AddLine(ImVec2(x1,y1),ImVec2(x2,y2),IM_COL32(0,24,205,255),1.5f*s);}
				const int ids[7]={6,7,8,9,10,11,12};for(int i=0;i<7;++i)button(756+i*55,53,ids[i],34,29);
				button(1647,54,13,32,29);
				const float cr=io.DisplaySize.x-2*s, clockWidth=210*s, cl=cr-clockWidth;
				const ImVec2 clockMin(cl,3*s), clockMax(cr,bh-3*s);
				// Warp clock: a broad, chunky raised panel with the original's strong lower shadow.
				os2->AddRectFilled(ImVec2(cl,4*s),ImVec2(cr+1*s,bh-1*s),IM_COL32(0,0,0,255));
				os2->AddRectFilled(clockMin,clockMax,IM_COL32(205,207,209,255));
				os2->AddLine(clockMin,ImVec2(cr,3*s),IM_COL32(255,255,255,255),2*s);
				os2->AddLine(clockMin,ImVec2(cl,bh-3*s),IM_COL32(255,255,255,255),2*s);
				os2->AddLine(ImVec2(cl+2*s,bh-4*s),ImVec2(cr-1*s,bh-4*s),IM_COL32(70,72,75,255),s);
				std::time_t nowTime=std::time(NULL);std::tm tmNow={};
				#if defined(_WIN32)
				localtime_s(&tmNow,&nowTime);
				#else
				if(const std::tm* local=std::localtime(&nowTime))tmNow=*local;
				#endif
				char clock[24]={};std::strftime(clock,sizeof(clock),"%I:%M:%S %p",&tmNow);
				ImFont* clockFont=os2Font;
				const float clockSize=22.0f*s;
				ImVec2 cs=clockFont->CalcTextSizeA(clockSize,FLT_MAX,0.0f,clock);
				const ImVec2 clockPos(cl+(clockWidth-cs.x)*0.5f,(bh-clockSize)*0.5f-1*s);
				const ImU32 clockInk=IM_COL32(24,25,27,255);
				os2->AddText(clockFont,clockSize,ImVec2(clockPos.x+0.7f*s,clockPos.y),clockInk,clock);
				os2->AddText(clockFont,clockSize,clockPos,clockInk,clock);
				// Workplace Shell desktop objects. Each object keeps an independent, persistent desktop position.
				static ImVec2 os2DesktopObjectPos[2] = { ImVec2(136.0f,148.0f), ImVec2(136.0f,252.0f) };
				static bool os2DesktopObjectPositionsLoaded = false;
				static int os2DraggingDesktopObject = -1;
				if (!os2DesktopObjectPositionsLoaded)
				{
					for (int i=0;i<2;++i)
					{
						const std::string keyX = i==0 ? "winos2_desktop_os2_x" : "winos2_desktop_system_x";
						const std::string keyY = i==0 ? "winos2_desktop_os2_y" : "winos2_desktop_system_y";
						ZL_String savedX=ZL_Application::SettingsGet(keyX.c_str()), savedY=ZL_Application::SettingsGet(keyY.c_str());
						if(savedX.c_str()[0] && savedY.c_str()[0]) os2DesktopObjectPos[i]=ImVec2((float)atof(savedX.c_str()),(float)atof(savedY.c_str()));
					}
					os2DesktopObjectPositionsLoaded=true;
				}
				// OS/2 desktop objects use their own explicit resources. The OS/2
				// logo and the System object are different assets and are loaded
				// from the packaged SOFI Space/os2 directory.
				ImDrawList* desktopDraw=ImGui::GetBackgroundDrawList();
				auto desktopObject=[&](unsigned int tex,const char* label,float x,float y,bool selected=false){
					const float iconSize=76.0f*s;
					ImVec2 p(x*s,y*s);
					if(selected){
						const float hatch=5.0f*s;
						for(float k=0.0f;k<=iconSize*2.0f;k+=hatch){
							const float x1=(k>iconSize)?(k-iconSize):0.0f, y1=k-x1;
							const float x2=(k<iconSize)?k:iconSize, y2=k-x2;
							desktopDraw->AddLine(ImVec2(p.x+x1,p.y+iconSize-y1),ImVec2(p.x+x2,p.y+iconSize-y2),IM_COL32(230,230,230,235),1.0f*s);
						}
					}
					if(tex)desktopDraw->AddImage((ImTextureID)(intptr_t)tex,ImVec2(p.x+(iconSize-52*s)*0.5f,p.y+(iconSize-52*s)*0.5f),ImVec2(p.x+(iconSize+52*s)*0.5f,p.y+(iconSize+52*s)*0.5f));
				ImVec2 ts=os2Font->CalcTextSizeA(17.0f*s,FLT_MAX,0.0f,label);
				desktopDraw->AddText(os2Font,17.0f*s,ImVec2(p.x+(iconSize-ts.x)*0.5f,p.y+iconSize+5.0f*s),IM_COL32(255,255,255,255),label);
				};
				desktopObject(SofiLoadOS2ToolbarTexture(0),"os2",os2DesktopObjectPos[0].x,os2DesktopObjectPos[0].y);
				desktopObject(SofiLoadOS2DesktopTexture(0),"sistema os2",os2DesktopObjectPos[1].x,os2DesktopObjectPos[1].y);
				// Click selects; dragging moves; double-click still opens the selected desktop object.
				const ImVec2 os2IconMin(os2DesktopObjectPos[0].x*s,os2DesktopObjectPos[0].y*s);
				const ImVec2 os2IconMax((os2DesktopObjectPos[0].x+76.0f)*s,(os2DesktopObjectPos[0].y+102.0f)*s);
				const ImVec2 systemOS2IconMin(os2DesktopObjectPos[1].x*s,os2DesktopObjectPos[1].y*s);
				const ImVec2 systemOS2IconMax((os2DesktopObjectPos[1].x+76.0f)*s,(os2DesktopObjectPos[1].y+102.0f)*s);
				const ImVec2 desktopIconMins[2]={os2IconMin,systemOS2IconMin}, desktopIconMaxs[2]={os2IconMax,systemOS2IconMax};
				if(ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { os2DraggingDesktopObject=-1; for(int i=0;i<2;++i) if(ImGui::IsMouseHoveringRect(desktopIconMins[i],desktopIconMaxs[i],false)){os2DraggingDesktopObject=i;break;} }
				if(os2DraggingDesktopObject>=0 && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) { const ImVec2 delta=io.MouseDelta; os2DesktopObjectPos[os2DraggingDesktopObject].x=ImMax(4.0f,ImMin(os2DesktopObjectPos[os2DraggingDesktopObject].x+delta.x/s,io.DisplaySize.x/s-80.0f)); os2DesktopObjectPos[os2DraggingDesktopObject].y=ImMax(50.0f,ImMin(os2DesktopObjectPos[os2DraggingDesktopObject].y+delta.y/s,io.DisplaySize.y/s-110.0f)); }
				if(os2DraggingDesktopObject>=0 && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) { const int moved=os2DraggingDesktopObject; const std::string keyX=moved==0 ? "winos2_desktop_os2_x" : "winos2_desktop_system_x", keyY=moved==0 ? "winos2_desktop_os2_y" : "winos2_desktop_system_y"; ZL_Application::SettingsSet(keyX.c_str(),std::to_string(os2DesktopObjectPos[moved].x).c_str()); ZL_Application::SettingsSet(keyY.c_str(),std::to_string(os2DesktopObjectPos[moved].y).c_str()); DirtySettings(); os2DraggingDesktopObject=-1; }
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
					ImGui::IsMouseHoveringRect(os2IconMin, os2IconMax, false) && !ImGui::IsMouseDragging(ImGuiMouseButton_Left))
				{
					SofiWinOS2MainOpen = true;
					SofiCurrentWin3xSession().groupOpen[0] = true;
					SofiCurrentWin3xSession().groupMinimized[0] = false;
					SofiCurrentWin3xSession().groupApplyPosition[0] = true;
				}
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
					ImGui::IsMouseHoveringRect(systemOS2IconMin, systemOS2IconMax, false) && !ImGui::IsMouseDragging(ImGuiMouseButton_Left))
				{
					SofiWinOS2SystemOpen = true;
				}
				// WINOS2 is the independent visual instance of the Win3x shell.
				// Draw the tooltip last in the foreground layer so it stays above toolbar controls and SOFI.
				if(os2HoveredTip){
					const float fs=13.0f*s, padX=5.0f*s, padY=3.0f*s;
					ImVec2 ts=os2Font->CalcTextSizeA(fs,FLT_MAX,0.0f,os2HoveredTip);
					ImVec2 p(os2TipMouse.x+8.0f*s,os2TipMouse.y+12.0f*s);
					if(p.x+ts.x+padX*2>io.DisplaySize.x)p.x=io.DisplaySize.x-ts.x-padX*2-2*s;
					if(p.y+ts.y+padY*2>io.DisplaySize.y)p.y=os2TipMouse.y-ts.y-padY*2-4*s;
					os2->AddRectFilled(ImVec2(p.x,p.y),ImVec2(p.x+ts.x+padX*2,p.y+ts.y+padY*2),IM_COL32(255,255,0,255));
					os2->AddRect(ImVec2(p.x,p.y),ImVec2(p.x+ts.x+padX*2,p.y+ts.y+padY*2),IM_COL32(0,0,0,255),0.0f,s);
					os2->AddText(os2Font,fs,ImVec2(p.x+padX,p.y+padY),IM_COL32(0,0,0,255),os2HoveredTip);
				}
			}

			// Neon Blue INFO panel: two clearly separated sections above the taskbar.
			if (SofiSkinSelection != 1 && !SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
			{
				SYSTEM_INFO systemInfo = {};
				GetSystemInfo(&systemInfo);
				MEMORYSTATUSEX memoryStatus = {};
				memoryStatus.dwLength = sizeof(memoryStatus);
				const bool memoryAvailable = (GlobalMemoryStatusEx(&memoryStatus) != 0);
				const unsigned long long memoryGB = memoryAvailable
					? (unsigned long long)((memoryStatus.ullTotalPhys + (1024ULL * 1024ULL * 512ULL)) / (1024ULL * 1024ULL * 1024ULL))
					: 0ULL;
				const char* architecture = "Unknown";
				switch (systemInfo.wProcessorArchitecture)
				{
					case PROCESSOR_ARCHITECTURE_AMD64: architecture = "x64"; break;
					case PROCESSOR_ARCHITECTURE_INTEL: architecture = "x86"; break;
#ifdef PROCESSOR_ARCHITECTURE_ARM64
					case PROCESSOR_ARCHITECTURE_ARM64: architecture = "ARM64"; break;
#endif
				}
				char cpuName[64] = {};
				char gpuName[64] = {};
				SofiGetCpuBrand(cpuName, sizeof(cpuName));
				SofiGetGpuName(gpuName, sizeof(gpuName));
				const unsigned int physicalCores = SofiGetPhysicalCoreCount();
				const int screenWidth = GetSystemMetrics(SM_CXSCREEN);
				const int screenHeight = GetSystemMetrics(SM_CYSCREEN);
				// Fit the INFO panel to its content and anchor its bottom edge above the taskbar.
				ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16.0f,
					io.DisplaySize.y - 44.0f - 8.0f), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
				ImGui::SetNextWindowSize(ImVec2(306.6f, 0.0f), ImGuiCond_Always);
				ImGui::SetNextWindowBgAlpha(120.0f / 255.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.5f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 18.0f));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(7, 22, 40, 255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(65, 190, 245, 205));
				if (ImGui::Begin("SOFI INFO", NULL,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
					ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
					ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
					ImGuiWindowFlags_AlwaysAutoResize))
				{
					ImGui::SetWindowFontScale(1.15f);
					auto drawInfoValue = [&](const std::string& value)
					{
						const ImVec2 textSize = ImGui::CalcTextSize(value.c_str());
						const float availableWidth = ImGui::GetContentRegionAvail().x;
						if (textSize.x <= availableWidth)
						{
							ImGui::TextColored(ImVec4(0.88f, 0.94f, 1.0f, 1.0f), "%s", value.c_str());
							return;
						}
						const ImVec2 textPos = ImGui::GetCursorScreenPos();
						const float lineHeight = ImGui::GetTextLineHeight();
						const float gap = 28.0f;
						const float offset = fmodf((float)ImGui::GetTime() * 32.0f, textSize.x + gap);
						const ImVec2 clipMax(textPos.x + availableWidth, textPos.y + lineHeight);
						ImDrawList* drawList = ImGui::GetWindowDrawList();
						drawList->PushClipRect(textPos, clipMax, true);
						const ImU32 valueColor = IM_COL32(224, 240, 255, 255);
						drawList->AddText(ImVec2(textPos.x - offset, textPos.y), valueColor, value.c_str());
						drawList->AddText(ImVec2(textPos.x - offset + textSize.x + gap, textPos.y), valueColor, value.c_str());
						drawList->PopClipRect();
						ImGui::Dummy(ImVec2(availableWidth, lineHeight));
					};
					ImGui::TextColored(ImVec4(0.35f, 0.82f, 1.0f, 1.0f), SofiText("INFORMACIÓN", "INFORMATION"));
					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), SofiText("Tema:", "Theme:"));
					ImGui::SameLine(142.0f);
					ImGui::TextColored(ImVec4(0.88f, 0.94f, 1.0f, 1.0f), "Neon-Blue");
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), SofiText("Plataforma:", "Platform:"));
					ImGui::SameLine(142.0f);
					ImGui::TextColored(ImVec4(0.88f, 0.94f, 1.0f, 1.0f), "Windows 11 Style");
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), SofiText("Motor:", "Engine:"));
					ImGui::SameLine(142.0f);
					ImGui::TextColored(ImVec4(0.88f, 0.94f, 1.0f, 1.0f), "MS-DOS Pure");
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), SofiText("Resolución:", "Resolution:"));
					ImGui::SameLine(142.0f);
					if (screenWidth > 0 && screenHeight > 0)
						drawInfoValue(std::to_string(screenWidth) + " x " + std::to_string(screenHeight));
					else
						ImGui::TextColored(ImVec4(0.88f, 0.94f, 1.0f, 1.0f), SofiText("N/D", "N/A"));

					ImGui::Dummy(ImVec2(0.0f, 16.0f));
					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.35f, 0.82f, 1.0f, 1.0f), SofiText("SISTEMA", "SYSTEM"));
					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), "CPU");
					ImGui::SameLine(142.0f);
					drawInfoValue(cpuName);
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), SofiText("NÚCLEOS / HILOS", "CORES / THREADS"));
					ImGui::SameLine(170.0f);
					drawInfoValue(std::to_string(physicalCores) + " / " + std::to_string((unsigned int)systemInfo.dwNumberOfProcessors));
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), "GPU");
					ImGui::SameLine(142.0f);
					drawInfoValue(gpuName);
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), SofiText("MEMORIA RAM", "RAM"));
					ImGui::SameLine(142.0f);
					if (memoryAvailable)
						drawInfoValue(std::to_string((unsigned long long)memoryGB) + " GB");
					else
						ImGui::TextColored(ImVec4(0.88f, 0.94f, 1.0f, 1.0f), SofiText("N/D", "N/A"));
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), SofiText("SISTEMA", "SYSTEM"));
					ImGui::SameLine(142.0f);
					drawInfoValue(std::string("Windows ") + architecture);
					ImGui::TextColored(ImVec4(0.68f, 0.82f, 0.95f, 1.0f), "SOFIA SPACE");
					ImGui::SameLine(142.0f);
					ImGui::TextColored(ImVec4(0.88f, 0.94f, 1.0f, 1.0f), "BUILD #" SOFI_STRINGIZE(SOFIA_SPACE_BUILD));
				}
				ImGui::End();
				ImGui::PopStyleColor(2);
				ImGui::PopStyleVar(4);
			}

			// Independent SOFI Space background selector: compact control in the empty upper-left workspace.
			if (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
			{
			ImGui::SetNextWindowPos(ImVec2(132.0f, 16.0f), ImGuiCond_Always);
			ImGui::SetNextWindowSize(ImVec2(330.0f, 44.0f), ImGuiCond_Always);
			ImGui::Begin("##SofiBackgroundSelectorWindow", NULL,
				ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
				ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
				ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing);
			const bool backgroundEnglish = (SofiSkinSelection == 2 || SofiSkinSelection == 4);
			ImGui::TextDisabled(backgroundEnglish ? "BACKGROUND" : "FONDO");
			ImGui::SameLine(0.0f, 8.0f);
			ImGui::SetNextItemWidth(150.0f);
			const char* backgroundPreview = SofiBackgroundSelection == 0 ? "Neon Blue" :
				(SofiBackgroundSelection == 1 ? "Retro 90s" : (backgroundEnglish ? "Custom image" : "Imagen personalizada"));
			if (ImGui::BeginCombo("##SofiBackgroundSelector", backgroundPreview))
			{
				if (ImGui::Selectable("Neon Blue", SofiBackgroundSelection == 0))
				{
					SofiBackgroundSelection = 0;
					SofiSaveBackgroundForSkin(SofiSkinSelection);
					if (SofiSkinSelection == 1) ZL_Application::SettingsSet("space_background", "neon_blue");
					DirtySettings();
				}
				if (ImGui::Selectable("Retro 90s", SofiBackgroundSelection == 1))
				{
					SofiBackgroundSelection = 1;
					SofiSaveBackgroundForSkin(SofiSkinSelection);
					if (SofiSkinSelection == 1) ZL_Application::SettingsSet("space_background", "retro_90s");
					DirtySettings();
				}
				if (ImGui::Selectable(backgroundEnglish ? "Custom image" : "Imagen personalizada", SofiBackgroundSelection == 2))
					SofiSelectCustomBackground();
				ImGui::EndCombo();
			}
			ImGui::SameLine(0.0f, 6.0f);
			if (ImGui::SmallButton(backgroundEnglish ? "Browse..." : "Elegir...")) SofiSelectCustomBackground();
			ImGui::End();
			}

			// Global skin selection is handled by THEME while Win3x is active.
			if (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
			{
				// Skin selector: anchored at the upper-right, below the application title bar.
				ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 190.0f, (SofiIsWin3xSkin(SofiSkinSelection)) ? 8.0f : 114.0f), ImGuiCond_Always);
				ImGui::SetNextWindowSize(ImVec2(180.0f, 42.0f), ImGuiCond_Always);
				ImGui::Begin("##SofiSkinSelectorWindow", NULL,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
					ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
					ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
					ImGuiWindowFlags_NoFocusOnAppearing);
				ImGui::TextDisabled("SKIN");
				ImGui::SameLine(0.0f, 8.0f);
				ImGui::SetNextItemWidth(112.0f);
				const char* skinPreview = (SofiSkinSelection == 0) ? "Neon Blue" :
					((SofiSkinSelection == 2) ? "Neon Blue ENG" : ((SofiSkinSelection == 4) ? "Win3x ENG" : ((SofiSkinSelection == 3) ? "Win3x" : ((SofiSkinSelection == 5) ? "OS/2 Warp 4" : "None"))));
				if (ImGui::BeginCombo("##SofiSkinSelector", skinPreview))
				{
					if (ImGui::Selectable("Neon Blue", SofiSkinSelection == 0))
						SofiRequestSkinSelection(0);
					if (SofiSkinSelection == 0) ImGui::SetItemDefaultFocus();
					if (ImGui::Selectable("Neon Blue ENG", SofiSkinSelection == 2))
						SofiRequestSkinSelection(2);
					if (SofiSkinSelection == 2) ImGui::SetItemDefaultFocus();
					if (ImGui::Selectable("None", SofiSkinSelection == 1))
						SofiRequestSkinSelection(1);
					if (SofiSkinSelection == 1) ImGui::SetItemDefaultFocus();
					if (ImGui::Selectable("Win3x", SofiSkinSelection == 3))
						SofiRequestSkinSelection(3);
					if (SofiSkinSelection == 3) ImGui::SetItemDefaultFocus();
					if (ImGui::Selectable("Win3x ENG", SofiSkinSelection == 4)) SofiRequestSkinSelection(4);
					if (SofiSkinSelection == 4) ImGui::SetItemDefaultFocus();
					if (ImGui::Selectable("OS/2 Warp 4", SofiSkinSelection == 5)) SofiRequestSkinSelection(5);
					if (SofiSkinSelection == 5) ImGui::SetItemDefaultFocus();
					ImGui::EndCombo();
				}
				ImGui::End();
			}


			// SOFI Space navigation: center the Neon Blue rail vertically; preserve None geometry.
			if (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
			{
			const float navigationWindowHeight = (SofiSkinSelection != 1) ? 780.0f : 390.0f;
			const float navigationWindowY = (SofiSkinSelection != 1)
				? (io.DisplaySize.y - navigationWindowHeight) * 0.5f
				: 104.0f;
			ImGui::SetNextWindowPos(ImVec2(8.0f, navigationWindowY), ImGuiCond_Always);
			ImGui::SetNextWindowSize((SofiSkinSelection != 1) ? ImVec2(214.0f, 780.0f) : ImVec2(96.0f, 390.0f), ImGuiCond_Always);
			ImGui::Begin("SOFI Navigation", NULL,
				ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
				ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
				ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);

			// The Neon Blue frame is drawn behind the buttons and fitted to their measured item bounds.

			ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, (SofiSkinSelection != 1) ? 10.0f : 5.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, (SofiSkinSelection != 1) ? ImVec2(8.0f, 22.0f) : ImVec2(4.0f, 13.0f));
			ImGui::SetWindowFontScale((SofiSkinSelection != 1) ? 1.3f : 1.0f);
			ImDrawList* navigationDrawList = nullptr;
			ImDrawListSplitter navigationSplitter;
			ImVec2 navigationGroupMin(0.0f, 0.0f);
			if (SofiSkinSelection != 1)
			{
				navigationDrawList = ImGui::GetWindowDrawList();
				navigationSplitter.Split(navigationDrawList, 2);
				navigationSplitter.SetCurrentChannel(navigationDrawList, 1);
				const float navigationButtonHeight = 69.3f;
				const float navigationButtonCount = 7.0f;
				const float navigationSpacingCount = navigationButtonCount - 1.0f;
				const float navigationGroupHeight = navigationButtonCount * navigationButtonHeight
					+ navigationSpacingCount * ImGui::GetStyle().ItemSpacing.y;
				const float navigationAvailableHeight = ImGui::GetContentRegionAvail().y;
				const float navigationTopPadding = (navigationAvailableHeight - navigationGroupHeight) * 0.5f;
				if (navigationTopPadding > 0.0f)
					ImGui::SetCursorPosY(ImGui::GetCursorPosY() + navigationTopPadding);
			}
if (SofiSkinSelection != 1)
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
if (SofiSkinSelection != 1)
			{
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(10, 28, 48, 225));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(35, 105, 145, 190));
				const bool navigationInicioPressed = SofiNavigationButton("##SofiNavInicio", SofiText("INICIO", "HOME"), 0, ImVec2(198.0f, 69.3f), true);
				navigationGroupMin = ImGui::GetItemRectMin();
				if (navigationInicioPressed)
				{
					SofiCommanderOpen = false;
					SofiCommanderFocused = false;
					SofiCommanderFocusRequested = false;
					SofiCommanderMinimized = false;
					SofiCommanderApplyMinimized = false;
					SofiLauncherOpen = false;
					SofiLauncherPropertiesOpen = false;
					SofiLauncherCreateProfileOpen = false;
					SofiLauncherCreateProfileRequested = false;
					SofiLauncherDeleteProfileOpen = false;
					SofiVideoPanelOpen = false;
					SofiAudioPanelOpen = false;
					SofiOSDPanelOpen = false;
					SofiInputPanelOpen = false;
					SofiCorePanelOpen = false;
					SofiAboutOpen = false;
				}
				ImGui::PopStyleColor(4);
			}
const bool selected = SofiCommanderOpen && !SofiCommanderMinimized;
			ImGui::PushStyleColor(ImGuiCol_Button,
				selected ? IM_COL32(12, 75, 120, 245) : IM_COL32(10, 28, 48, 225));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
			ImGui::PushStyleColor(ImGuiCol_Border,
				selected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
			if ((SofiSkinSelection != 1) ? SofiNavigationButton("##SofiNavExplorer", SofiText("EXPLORADOR", "EXPLORER"), 1, ImVec2(198.0f, 69.3f), true) : ImGui::Button(SofiText("EXPLORADOR", "EXPLORER"), ImVec2(88.0f, 44.0f)))
			{
				if (!SofiCommanderOpen)
				{
					SofiCommanderOpen = true;
					SofiCommanderFocusRequested = true;
					SofiCommanderMinimized = false;
					SofiCommanderApplyMinimized = true;
					SofiCommanderApplyGeometry = (SofiActiveCommanderMaximized || SofiActiveCommanderRestoreSize.x > 0.0f);
				}
				else if (SofiCommanderMinimized)
				{
					SofiCommanderMinimized = false;
					SofiCommanderFocusRequested = true;
					SofiCommanderApplyMinimized = true;
				}
				else
				{
					SofiCommanderMinimized = true;
					SofiCommanderFocused = false;
				}
			}
			ImGui::PopStyleColor(4);
			if (SofiSkinSelection == 1)
			{
const bool launcherSelected = SofiLauncherOpen;
			ImGui::PushStyleColor(ImGuiCol_Button,
				launcherSelected ? IM_COL32(12, 75, 120, 245) : IM_COL32(10, 28, 48, 225));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
			ImGui::PushStyleColor(ImGuiCol_Border,
				launcherSelected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
			if (ImGui::Button("GAME LAUNCHER", (SofiSkinSelection != 1) ? ImVec2(198.0f, 69.3f) : ImVec2(88.0f, 44.0f)))
				SofiToggleMainPanel(SofiLauncherOpen);
			ImGui::PopStyleColor(4);
			}

const bool coreSelected = SofiCorePanelOpen;
			ImGui::PushStyleColor(ImGuiCol_Button,
				coreSelected ? IM_COL32(12, 75, 120, 245) : IM_COL32(10, 28, 48, 225));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
			ImGui::PushStyleColor(ImGuiCol_Border,
				coreSelected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
			if ((SofiSkinSelection != 1) ? SofiNavigationButton("##SofiNavCore", "CORE", 2, ImVec2(198.0f, 69.3f), true) : ImGui::Button("CORE", ImVec2(88.0f, 44.0f)))
				SofiToggleCorePanel();
			ImGui::PopStyleColor(4);
const bool videoSelected = SofiVideoPanelOpen;
			ImGui::PushStyleColor(ImGuiCol_Button,
				videoSelected ? IM_COL32(12, 75, 120, 245) : IM_COL32(10, 28, 48, 225));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
			ImGui::PushStyleColor(ImGuiCol_Border,
				videoSelected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
			if ((SofiSkinSelection != 1) ? SofiNavigationButton("##SofiNavVideo", "VIDEO", 3, ImVec2(198.0f, 69.3f), true) : ImGui::Button("VIDEO", ImVec2(88.0f, 44.0f)))
				SofiToggleMainPanel(SofiVideoPanelOpen);
			ImGui::PopStyleColor(4);
const bool audioSelected = SofiAudioPanelOpen;
			ImGui::PushStyleColor(ImGuiCol_Button,
				audioSelected ? IM_COL32(12, 75, 120, 245) : IM_COL32(10, 28, 48, 225));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
			ImGui::PushStyleColor(ImGuiCol_Border,
				audioSelected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
			if ((SofiSkinSelection != 1) ? SofiNavigationButton("##SofiNavAudio", "AUDIO", 4, ImVec2(198.0f, 69.3f), true) : ImGui::Button("AUDIO", ImVec2(88.0f, 44.0f)))
				SofiToggleMainPanel(SofiAudioPanelOpen);
			ImGui::PopStyleColor(4);
const bool osdSelected = SofiOSDPanelOpen;
			ImGui::PushStyleColor(ImGuiCol_Button,
				osdSelected ? IM_COL32(12, 75, 120, 245) : IM_COL32(10, 28, 48, 225));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
			ImGui::PushStyleColor(ImGuiCol_Border,
				osdSelected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
			if ((SofiSkinSelection != 1) ? SofiNavigationButton("##SofiNavOSD", "SOFI OSD", 5, ImVec2(198.0f, 69.3f), true) : ImGui::Button("SOFI OSD", ImVec2(88.0f, 44.0f)))
				SofiToggleMainPanel(SofiOSDPanelOpen);
			ImGui::PopStyleColor(4);
			if (SofiSkinSelection != 1)
			{
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(10, 28, 48, 225));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(35, 105, 145, 190));
				const bool navigationRestorePressed = SofiNavigationButton("##SofiNavRestore", SofiText("RESTAURAR", "RESTORE"), 6, ImVec2(198.0f, 69.3f), true);
				const ImVec2 navigationGroupMax = ImGui::GetItemRectMax();
				if (navigationRestorePressed)
				{
					SofiConfigResetDialog = 1;
					ImGui::OpenPopup(SofiText("RESTAURAR CONFIGURACIÓN", "RESTORE SETTINGS"));
				}
				ImGui::PopStyleColor(4);
				// Fit the frame to the real first/last button rectangles with one uniform 4 px inset.
				navigationSplitter.SetCurrentChannel(navigationDrawList, 0);
				const ImVec2 navigationFrameMin(navigationGroupMin.x - 4.0f, navigationGroupMin.y - 4.0f);
				const ImVec2 navigationFrameMax(navigationGroupMax.x + 4.0f, navigationGroupMax.y + 4.0f);
				navigationDrawList->AddRectFilled(navigationFrameMin, navigationFrameMax,
					IM_COL32(7, 22, 40, 138), 16.0f);
				navigationDrawList->AddRect(navigationFrameMin, navigationFrameMax,
					IM_COL32(65, 190, 245, 205), 16.0f, 0, 2.5f);
				navigationSplitter.SetCurrentChannel(navigationDrawList, 1);
				navigationSplitter.Merge(navigationDrawList);
				ImGui::PopStyleVar();

				if (ImGui::BeginPopupModal(SofiText("RESTAURAR CONFIGURACIÓN", "RESTORE SETTINGS"), NULL, ImGuiWindowFlags_AlwaysAutoResize))
				{
					if (SofiConfigResetDialog == 1)
					{
						ImGui::TextWrapped("%s", SofiText("¿Desea restablecer todas las configuraciones globales a sus valores de fábrica?", "Do you want to restore all global settings to their factory defaults?"));
						if (ImGui::Button(SofiText("ACEPTAR", "OK"), ImVec2(120.0f, 0.0f))) SofiConfigResetDialog = 2;
						ImGui::SameLine();
						if (ImGui::Button(SofiText("CANCELAR", "CANCEL"), ImVec2(120.0f, 0.0f))) { SofiConfigResetDialog = 0; ImGui::CloseCurrentPopup(); }
					}
					else if (SofiConfigResetDialog == 2)
					{
						ImGui::TextUnformatted(SofiText("¿Está seguro?", "Are you sure?"));
						if (ImGui::Button(SofiText("SÍ", "YES"), ImVec2(120.0f, 0.0f)))
						{
						// The settings backend writes <prefix>.cfg. Clear the pending save timer before deleting it.
						dirtySettingsTick = 0;
						if (!SofiConfigFilePath.empty() && remove(SofiConfigFilePath.c_str()) == 0)
						{
							SofiConfigResetDialog = 3;
							// "confirm" is reserved exclusively for the SOFI startup sound.
						}
						else
						{
							SofiConfigResetDialog = 5;
							if (SofiIsWin3xSkin(SofiSkinSelection)) SofiPlaySystemSound("error");
						}
					}
					ImGui::SameLine();
					if (ImGui::Button("NO", ImVec2(120.0f, 0.0f))) SofiConfigResetDialog = 4;
				}
				else if (SofiConfigResetDialog == 3)
				{
					ImGui::TextWrapped("%s", SofiText("La configuración de SOFIA Space se ha restablecido a sus valores predeterminados de fábrica. La aplicación se cerrará para aplicar los cambios. Vuelva a abrirla.", "SOFIA Space settings have been restored to factory defaults. The application will close to apply the changes. Please reopen it."));
					if (ImGui::Button(SofiText("ACEPTAR", "OK"), ImVec2(120.0f, 0.0f))) exit(0);
				}
				else if (SofiConfigResetDialog == 4)
				{
					ImGui::TextUnformatted(SofiText("Las configuraciones no se han modificado.", "Settings were not changed."));
					if (ImGui::Button(SofiText("ACEPTAR", "OK"), ImVec2(120.0f, 0.0f))) { SofiConfigResetDialog = 0; ImGui::CloseCurrentPopup(); }
				}
				else if (SofiConfigResetDialog == 5)
				{
					ImGui::TextWrapped("%s", SofiText("No se pudo eliminar DOSBoxPure.cfg. No se modificó la configuración.", "Could not delete DOSBoxPure.cfg. Settings were not changed."));
					if (ImGui::Button(SofiText("ACEPTAR", "OK"), ImVec2(120.0f, 0.0f))) { SofiConfigResetDialog = 0; ImGui::CloseCurrentPopup(); }
				}
				ImGui::EndPopup();
			}
			}

			if (SofiSkinSelection == 1)
			{
				const bool inputSelected = SofiInputPanelOpen;
				ImGui::PushStyleColor(ImGuiCol_Button,
					inputSelected ? IM_COL32(12, 75, 120, 245) : IM_COL32(10, 28, 48, 225));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
				ImGui::PushStyleColor(ImGuiCol_Border,
					inputSelected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
				if (ImGui::Button("INPUT", ImVec2(88.0f, 44.0f)))
					SofiToggleMainPanel(SofiInputPanelOpen);
				ImGui::PopStyleColor(4);
			}			ImGui::PopStyleVar(2);
			ImGui::End();
			}

			// HUB por skin: None recupera el diseño completo de #667; Neon Blue conserva el HUB compacto actual.
if (SofiSkinSelection == 1)
{
// Permanent launcher hub workspace. The active skin will own its visual treatment;
			// game cards remain children of this stable, transparent area.
			if (SofiUIVisible)
			{
				const ImVec2 hubDisplaySize = ImGui::GetIO().DisplaySize;
				const ImVec2 hubPos(112.0f, 76.0f);
				const ImVec2 hubDefaultSize(
					(hubDisplaySize.x > hubPos.x + 16.0f) ? hubDisplaySize.x - hubPos.x : 16.0f,
					(hubDisplaySize.y > 120.0f) ? hubDisplaySize.y - 120.0f : 16.0f);
				ImGui::SetNextWindowPos(hubPos, ImGuiCond_FirstUseEver);
				ImGui::SetNextWindowSize(hubDefaultSize, ImGuiCond_FirstUseEver);
				const ImGuiWindowFlags hubFlags =
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
					(SofiLauncherPropertiesOpen ? ImGuiWindowFlags_NoBringToFrontOnFocus : 0);
				if (ImGui::Begin("##SofiLauncherHub", NULL, hubFlags))
				{
					// Temporary visible hub frame; the active skin will replace this treatment later.
					const ImVec2 hubMin = ImGui::GetWindowPos();
					const ImVec2 hubSize = ImGui::GetWindowSize();
					const ImVec2 hubMax(hubMin.x + hubSize.x, hubMin.y + hubSize.y);
					ImDrawList* hubDraw = ImGui::GetWindowDrawList();
					hubDraw->AddRectFilled(hubMin, hubMax, IM_COL32(7, 17, 31, 220), 12.0f);
					hubDraw->AddRect(hubMin, hubMax, IM_COL32(65, 145, 205, 230), 12.0f, 0, 2.0f);
					hubDraw->AddText(ImVec2(hubMin.x + 22.0f, hubMin.y + 16.0f), IM_COL32(205, 230, 250, 255), "GAME LIBRARY");
					hubDraw->AddLine(ImVec2(hubMin.x + 18.0f, hubMin.y + 42.0f), ImVec2(hubMax.x - 18.0f, hubMin.y + 42.0f), IM_COL32(65, 145, 205, 150), 1.0f);
					ImGui::SetCursorScreenPos(ImVec2(hubMin.x + 22.0f, hubMin.y + 58.0f));

					// Each card owns its executable, setup path and stable profile identity.
					ImGui::BeginChild("##SofiLauncherCards", ImVec2(0.0f, -70.0f), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
					const float cardWidth = 153.0f;
					const float cardNameAreaHeight = 31.5f; // 75% of the original 42 px name area.
					const float cardHeight = 240.0f;
					const ImVec2 cardsViewportPos = ImGui::GetWindowPos();
					const ImVec2 cardsViewportSize = ImGui::GetWindowSize();
					const ImVec2 cardsMousePos = ImGui::GetIO().MousePos;
					const bool mouseInsideCardsViewport =
						cardsMousePos.x >= cardsViewportPos.x && cardsMousePos.x <= cardsViewportPos.x + cardsViewportSize.x &&
						cardsMousePos.y >= cardsViewportPos.y && cardsMousePos.y <= cardsViewportPos.y + cardsViewportSize.y;
					if (mouseInsideCardsViewport)
					{
						const float edgeZone = 42.0f;
						const float scrollSpeed = 520.0f * ImGui::GetIO().DeltaTime;
						const float scrollMaxX = ImGui::GetScrollMaxX();
						const float scrollMaxY = ImGui::GetScrollMaxY();
						float nextScrollX = ImGui::GetScrollX();
						float nextScrollY = ImGui::GetScrollY();
						if (cardsMousePos.x <= cardsViewportPos.x + edgeZone && nextScrollX > 0.0f)
							nextScrollX -= scrollSpeed;
						else if (cardsMousePos.x >= cardsViewportPos.x + cardsViewportSize.x - edgeZone && nextScrollX < scrollMaxX)
							nextScrollX += scrollSpeed;
						if (cardsMousePos.y <= cardsViewportPos.y + edgeZone && nextScrollY > 0.0f)
							nextScrollY -= scrollSpeed;
						else if (cardsMousePos.y >= cardsViewportPos.y + cardsViewportSize.y - edgeZone && nextScrollY < scrollMaxY)
							nextScrollY += scrollSpeed;
						ImGui::SetScrollX(nextScrollX);
						ImGui::SetScrollY(nextScrollY);
					}
					const float availableWidth = ImGui::GetContentRegionAvail().x;
					const float cardSpacingX = ImGui::GetStyle().ItemSpacing.x;
					int columns = (int)((availableWidth + cardSpacingX) / (cardWidth + cardSpacingX));
					if (columns < 1) columns = 1;
					bool deletePopupRequested = false;
					int pendingCardDragSource = -1;
					int pendingCardDropTarget = -1;
					auto handleCardDragDrop = [&](const std::string& profileId, const char* profileName, size_t targetIndex)
					{
						if (ImGui::BeginDragDropSource())
						{
							ImGui::SetDragDropPayload("SOFI_GAME_LIBRARY_CARD", profileId.c_str(), profileId.size() + 1);
							ImGui::TextUnformatted(profileName);
							ImGui::EndDragDropSource();
						}
						if (ImGui::BeginDragDropTarget())
						{
							if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("SOFI_GAME_LIBRARY_CARD"))
							{
								const std::string draggedId((const char*)payload->Data);
								for (size_t i = 0; i < SofiLauncherProfiles.size(); ++i)
									if (SofiLauncherProfiles[i].Id() == draggedId) { pendingCardDragSource = (int)i; break; }
								pendingCardDropTarget = (int)targetIndex;
							}
							ImGui::EndDragDropTarget();
						}
					};
					static std::map<std::string, double> cardNameHoverStart;
					for (size_t profileIndex = 0; profileIndex < SofiLauncherProfiles.size(); ++profileIndex)
					{
						SofiGameProfileTemplate& profile = SofiLauncherProfiles[profileIndex];
						ImGui::BeginGroup();
						const ImVec2 cardPos = ImGui::GetCursorScreenPos();
						const ImVec2 cardMax(cardPos.x + cardWidth, cardPos.y + cardHeight);
						const ImVec2 imageMax(cardPos.x + cardWidth, cardPos.y + 198.0f);
						ImDrawList* draw = ImGui::GetWindowDrawList();
						draw->AddRectFilled(cardPos, cardMax, IM_COL32(15, 31, 49, 235), 5.0f);
						draw->AddRectFilled(cardPos, imageMax, IM_COL32(7, 17, 29, 255), 5.0f);
						if (profile.imagePath.empty())
						{
							const char* placeholder = "SIN IMAGEN";
							const ImVec2 textSize = ImGui::CalcTextSize(placeholder);
							draw->AddText(ImVec2(cardPos.x + (cardWidth - textSize.x) * 0.5f, cardPos.y + 91.0f), IM_COL32(125, 155, 180, 255), placeholder);
						}
						else
						{
							const unsigned int texture = SofiLauncherLoadImageTexture(profile.imagePath);
							if (texture) draw->AddImage((ImTextureID)(intptr_t)texture, cardPos, imageMax);
							else
							{
								const char* placeholder = "IMAGEN NO DISPONIBLE";
								const ImVec2 textSize = ImGui::CalcTextSize(placeholder);
								draw->AddText(ImVec2(cardPos.x + (cardWidth - textSize.x) * 0.5f, cardPos.y + 91.0f), IM_COL32(220, 150, 130, 255), placeholder);
							}
						}

						// Subtle Neon Blue edge separates each artwork from the card frame.
						draw->AddRect(ImVec2(cardPos.x + 1.0f, cardPos.y + 1.0f),
							ImVec2(imageMax.x - 1.0f, imageMax.y - 1.0f), IM_COL32(65, 190, 245, 125), 5.0f, 0, 1.0f);
						draw->AddLine(ImVec2(cardPos.x + 1.0f, imageMax.y), ImVec2(cardMax.x - 1.0f, imageMax.y),
							IM_COL32(65, 190, 245, 105), 1.0f);

						// Keep the card's selection hit-area separate from the three-dot menu.
						// Overlapping ImGui items otherwise let the larger card button consume the click.
						bool cardClicked = false;
						ImGui::SetCursorScreenPos(cardPos);
						ImGui::InvisibleButton(("##SofiCardBody_" + profile.Id()).c_str(), ImVec2(cardWidth - 40.0f, 198.0f));
						cardClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
						handleCardDragDrop(profile.Id(), profile.Name().c_str(), profileIndex);
						ImGui::SetCursorScreenPos(ImVec2(cardPos.x + cardWidth - 40.0f, cardPos.y + 40.0f));
						if (ImGui::InvisibleButton(("##SofiCardBodyRight_" + profile.Id()).c_str(), ImVec2(40.0f, 158.0f)))
							cardClicked = true;
						handleCardDragDrop(profile.Id(), profile.Name().c_str(), profileIndex);
						const bool cardDoubleClicked = cardClicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
						if (cardClicked)
						{
							SofiLauncherSelectedProfileId = profile.Id();
							SofiLauncherCardSelected = true;
							SofiLauncherExePath = profile.exePath;
							SofiLauncherSetupPath = profile.setupPath;
							SofiLauncherImagePath = profile.imagePath;
						}
						if (cardDoubleClicked && !profile.exePath.empty())
							SofiLauncherActivateProfile(profile, false);

						const std::string& cardName = profile.Name();
						const ImVec2 nameMin(cardPos.x + 12.0f, cardPos.y + 198.0f);
						const ImVec2 nameMax(cardPos.x + cardWidth - 12.0f, nameMin.y + cardNameAreaHeight);
						const ImVec2 nameSize = ImGui::CalcTextSize(cardName.c_str());
						const float nameY = nameMin.y + (cardNameAreaHeight - ImGui::GetTextLineHeight()) * 0.5f;
						const bool nameHovered = ImGui::IsMouseHoveringRect(nameMin, nameMax, true);
						float nameX = nameMin.x;
						if (nameHovered && nameSize.x > (nameMax.x - nameMin.x))
						{
							const std::string nameId = profile.Id();
						if (cardNameHoverStart.find(nameId) == cardNameHoverStart.end())
							cardNameHoverStart[nameId] = ImGui::GetTime();
						const float scrollRange = nameSize.x + (nameMax.x - nameMin.x);
						const float scrollOffset = (float)fmod((ImGui::GetTime() - cardNameHoverStart[nameId]) * 35.0, scrollRange);
						nameX -= scrollOffset;
					}
					else if (!nameHovered)
						cardNameHoverStart.erase(profile.Id());
					draw->PushClipRect(nameMin, nameMax, true);
					draw->AddText(ImVec2(nameX, nameY), IM_COL32(225, 240, 255, 255), cardName.c_str());
					draw->PopClipRect();
						ImGui::SetCursorScreenPos(ImVec2(cardPos.x + cardWidth - 34.0f, cardPos.y + 6.0f));
						const ImVec2 menuPos = ImGui::GetCursorScreenPos();
						if (ImGui::InvisibleButton(("##SofiCardMenu_" + profile.Id()).c_str(), ImVec2(28.0f, 28.0f)))
							ImGui::OpenPopup(("##SofiCardActions_" + profile.Id()).c_str());
						const bool menuHovered = ImGui::IsItemHovered();
						draw->AddRectFilled(menuPos, ImVec2(menuPos.x + 28.0f, menuPos.y + 28.0f),
							IM_COL32(12, 24, 38, menuHovered ? 245 : 205), 5.0f);
						for (int dot = -1; dot <= 1; ++dot)
							draw->AddCircleFilled(ImVec2(menuPos.x + 14.0f, menuPos.y + 14.0f + dot * 6.0f), 1.7f, IM_COL32(240, 248, 255, 255));
						if (ImGui::BeginPopup(("##SofiCardActions_" + profile.Id()).c_str()))
						{
							if (ImGui::MenuItem(SofiText("Agregar ejecutable...", "Add executable...")))
							{
								SofiLauncherExePath = profile.exePath;
								if (SofiLauncherSelectExe())
								{
									profile.exePath = SofiLauncherExePath;
									SofiLauncherSelectedProfileId = profile.Id();
									SofiLauncherSaveProfileLibraryEntry(profile);
								}
							}
							if (ImGui::MenuItem(SofiText("Agregar SETUP...", "Add SETUP...")))
							{
								SofiLauncherSetupPath = profile.setupPath;
								if (SofiLauncherSelectSetup())
								{
									profile.setupPath = SofiLauncherSetupPath;
									SofiLauncherSelectedProfileId = profile.Id();
									SofiLauncherSaveProfileLibraryEntry(profile);
								}
							}
							if (ImGui::MenuItem(SofiText("CONFIG", "SETTINGS"), NULL, false, !profile.exePath.empty()))
							{
								SofiLauncherSelectedProfileId = profile.Id();
								SofiLauncherExePath = profile.exePath;
								SofiLauncherSetupPath = profile.setupPath;
								SofiLauncherImagePath = profile.imagePath;
								SofiLauncherPropertiesOpen = true;
							}
							ImGui::Separator();
							if (ImGui::MenuItem(SofiText("Ejecutar SETUP", "Run SETUP"), NULL, false, !profile.setupPath.empty()))
								SofiLauncherActivateProfile(profile, true);
							ImGui::Separator();
							if (ImGui::MenuItem(SofiText("Eliminar perfil...", "Delete profile...")))
							{
								SofiLauncherDeleteProfileId = profile.Id();
								SofiLauncherDeleteProfileOpen = true;
								deletePopupRequested = true;
							}
							ImGui::SetWindowFontScale(1.0f);
							ImGui::EndPopup();
						}
						ImGui::SetCursorScreenPos(ImVec2(cardPos.x, cardPos.y + 198.0f));
						ImGui::Dummy(ImVec2(cardWidth, cardHeight - 198.0f));
						ImGui::EndGroup();
						if (((profileIndex + 1) % (size_t)columns) != 0 && profileIndex + 1 < SofiLauncherProfiles.size())
							ImGui::SameLine();
					}
					ImGui::EndChild();
					if (pendingCardDragSource >= 0 && pendingCardDropTarget >= 0 &&
						pendingCardDragSource != pendingCardDropTarget &&
						pendingCardDragSource < (int)SofiLauncherProfiles.size() &&
						pendingCardDropTarget < (int)SofiLauncherProfiles.size())
					{
						std::vector<SofiGameProfileTemplate> previousOrder = SofiLauncherProfiles;
						SofiGameProfileTemplate draggedProfile = SofiLauncherProfiles[(size_t)pendingCardDragSource];
						SofiLauncherProfiles.erase(SofiLauncherProfiles.begin() + pendingCardDragSource);
						SofiLauncherProfiles.insert(SofiLauncherProfiles.begin() + pendingCardDropTarget, draggedProfile);
						if (!SofiLauncherSaveLibrary())
						{
							SofiLauncherProfiles.swap(previousOrder);
							SofiLauncherProfileStatus = "No se pudo guardar el nuevo orden de las tarjetas.";
						}
					}
					if (deletePopupRequested) ImGui::OpenPopup("##SofiDeleteGameProfile");
					if (SofiLauncherDeleteProfileOpen)
					{
						ImGui::SetNextWindowSize(ImVec2(420.0f, 0.0f), ImGuiCond_Appearing);
						if (ImGui::BeginPopupModal("##SofiDeleteGameProfile", &SofiLauncherDeleteProfileOpen, ImGuiWindowFlags_AlwaysAutoResize))
						{
							SofiGameProfileTemplate* deleting = SofiLauncherFindProfile(SofiLauncherDeleteProfileId);
							ImGui::TextUnformatted(SofiText("ELIMINAR PERFIL", "DELETE PROFILE"));
							ImGui::Spacing();
							if (deleting) ImGui::TextWrapped(SofiText("¿Querés eliminar el perfil de %s?", "Do you want to delete the profile for %s?"), deleting->Name().c_str());
							else ImGui::TextUnformatted(SofiText("Este perfil ya no está disponible.", "This profile is no longer available."));
							ImGui::TextWrapped("%s", SofiText("Se quitarán la tarjeta y su imagen guardada. Los ejecutables, SETUP y archivos originales del juego no se borrarán.", "The card and its saved image will be removed. The game executables, SETUP files, and original files will not be deleted."));
							ImGui::Spacing();
							if (!deleting) ImGui::BeginDisabled();
							if (ImGui::Button(SofiText("ELIMINAR", "DELETE"), ImVec2(140.0f, 34.0f)))
							{
								if (SofiLauncherDeleteProfile(SofiLauncherDeleteProfileId))
								{
									SofiLauncherDeleteProfileOpen = false;
								SofiLauncherDeleteProfileId.clear();
								ImGui::CloseCurrentPopup();
								}
							}
							if (!deleting) ImGui::EndDisabled();
							ImGui::SameLine();
							if (ImGui::Button(SofiText("CANCELAR", "CANCEL"), ImVec2(120.0f, 34.0f)))
							{
								SofiLauncherDeleteProfileOpen = false;
								SofiLauncherDeleteProfileId.clear();
								ImGui::CloseCurrentPopup();
							}
							ImGui::SetWindowFontScale(1.0f);
							ImGui::EndPopup();
						}
					}
					ImGui::SetCursorScreenPos(ImVec2(hubMax.x - 58.0f, hubMax.y - 58.0f));
					if (ImGui::Button("+", ImVec2(40.0f, 40.0f)))
					{
						SofiLauncherNewProfileName[0] = 0;
						SofiLauncherCreateProfileOpen = true;
						ImGui::OpenPopup("##SofiCreateGameProfile");
					}
					if (SofiLauncherCreateProfileOpen)
					{
						ImGui::SetNextWindowSize(ImVec2(430.0f, 0.0f), ImGuiCond_Appearing);
						if (ImGui::BeginPopupModal("##SofiCreateGameProfile", &SofiLauncherCreateProfileOpen, ImGuiWindowFlags_AlwaysAutoResize))
						{
							ImGui::TextUnformatted(SofiText("CREAR PERFIL DE JUEGO", "CREATE GAME PROFILE"));
							ImGui::Spacing();
							ImGui::TextUnformatted(SofiText("Nombre del juego", "Game name"));
							ImGui::SetNextItemWidth(-1.0f);
							ImGui::InputText("##SofiNewGameName", SofiLauncherNewProfileName, sizeof(SofiLauncherNewProfileName));
							ImGui::Spacing();
							ImGui::TextWrapped("%s", SofiText("Una vez creado el perfil, el nombre del juego no podrá modificarse.", "Once the profile is created, the game name cannot be changed."));
							ImGui::TextWrapped("%s", SofiText("Agregar ejecutable y configurar desde el menú de tres puntos (⋮) de la tarjeta.", "Add the executable and configure it from the card’s three-dot (⋮) menu."));
							ImGui::Spacing();
							const bool validName = SofiLauncherNewProfileName[0] != 0;
							if (!validName) ImGui::BeginDisabled();
							if (ImGui::Button(SofiText("CREAR PERFIL", "CREATE PROFILE"), ImVec2(150.0f, 34.0f)))
							{
								if (SofiLauncherCreateProfile(SofiLauncherNewProfileName))
								{
									SofiLauncherCreateProfileOpen = false;
								ImGui::CloseCurrentPopup();
								SofiLauncherProfileStatus = "Perfil creado y guardado en la biblioteca.";
								SofiLauncherNewProfileName[0] = 0;
								}
								else SofiLauncherProfileStatus = "No se pudo guardar el perfil. Revisá la carpeta DOSBoxPure.";
							}
							if (!validName) ImGui::EndDisabled();
							ImGui::SameLine();
							if (ImGui::Button(SofiText("CANCELAR", "CANCEL"), ImVec2(120.0f, 34.0f)))
							{
								SofiLauncherCreateProfileOpen = false;
								ImGui::CloseCurrentPopup();
							}
							ImGui::SetWindowFontScale(1.0f);
							ImGui::EndPopup();
						}
					}
					if (!SofiLauncherProfileStatus.empty())
					{
						ImGui::SetCursorScreenPos(ImVec2(hubMin.x + 22.0f, hubMax.y - 42.0f));
						ImGui::TextDisabled("%s", SofiTranslate(SofiLauncherProfileStatus.c_str()));
					}
				}
				// Clicking unused workspace clears only the Game Launcher card selection.
				if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
				{
					SofiLauncherCardSelected = false;
					SofiLauncherSelectedProfileId.clear();
				}
				ImGui::End();
			}
}
else if (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
{
// Permanent launcher hub workspace. The active skin will own its visual treatment;
			// game cards remain children of this stable, transparent area.
			if (SofiUIVisible)
			{
				const float hubCardWidth = 153.0f;
				const float hubCardHeight = 240.0f;
				const float hubCardSpacing = 8.0f;
				const float hubPadding = 8.0f;
				const float hubArrowWidth = 18.0f;
				const float hubArrowGap = 6.0f;
				const float hubAddGap = 8.0f;
				const float hubAddWidth = 40.0f;
				const float hubFiveCardsWidth = hubCardWidth * 5.0f + hubCardSpacing * 4.0f;
				const float hubFrameWidth = hubPadding * 2.0f + hubArrowWidth * 2.0f + hubArrowGap * 2.0f + hubFiveCardsWidth;
				const float hubWindowWidth = hubFrameWidth + hubAddGap + hubAddWidth + hubPadding;
				const ImVec2 hubDisplaySize = ImGui::GetIO().DisplaySize;
				const ImGuiWindow* infoWindow = ImGui::FindWindowByName("SOFI INFO");
				const float hubInfoGap = 38.0f; // Approximately 1 cm at 96 DPI.
				const float hubAvailableWidth = infoWindow
					? ImMax(16.0f, infoWindow->Pos.x - hubInfoGap - 16.0f)
					: ImMax(16.0f, hubDisplaySize.x - hubWindowWidth - 32.0f);
				const ImVec2 hubDefaultSize(
					ImMin(hubWindowWidth, hubAvailableWidth),
					(hubDisplaySize.y > hubCardHeight + 32.0f) ? hubCardHeight + hubPadding * 2.0f : hubDisplaySize.y - 92.0f);
				const ImVec2 hubPos(
					infoWindow ? infoWindow->Pos.x - hubInfoGap - hubDefaultSize.x : 16.0f,
					infoWindow ? infoWindow->Pos.y : 76.0f);
				ImGui::SetNextWindowPos(hubPos, ImGuiCond_Always);
				ImGui::SetNextWindowSize(hubDefaultSize, ImGuiCond_Always);
				const ImGuiWindowFlags hubFlags =
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
					ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
					(SofiLauncherPropertiesOpen ? ImGuiWindowFlags_NoBringToFrontOnFocus : 0);
				if (ImGui::Begin("##SofiLauncherHub", NULL, hubFlags))
				{
					// Transparent HUB: one compact frame around a single horizontal row.
					const ImVec2 hubMin = ImGui::GetWindowPos();
					const ImVec2 hubSize = ImGui::GetWindowSize();
					ImDrawList* hubDraw = ImGui::GetWindowDrawList();
					const float cardsViewportWidth = ImMax(1.0f, hubSize.x - hubPadding * 3.0f - hubArrowWidth * 2.0f - hubArrowGap * 2.0f - hubAddGap - hubAddWidth);
					const float hubFrameRight = hubMin.x + hubPadding * 2.0f + hubArrowWidth * 2.0f + hubArrowGap * 2.0f + cardsViewportWidth;
					const ImVec2 hubFrameMax(hubFrameRight, hubMin.y + hubSize.y);
					hubDraw->AddRectFilled(hubMin, hubFrameMax, IM_COL32(7, 22, 40, 138), 16.0f);
					hubDraw->AddRect(hubMin, hubFrameMax, IM_COL32(65, 190, 245, 205), 16.0f, 0, 2.5f);

					const float cardWidth = hubCardWidth;
					const float cardNameAreaHeight = 31.5f; // 75% of the original 42 px name area.
					const float cardHeight = hubCardHeight;
					const float cardSpacingX = hubCardSpacing;
					const float cardsContentWidth = SofiLauncherProfiles.empty() ? 0.0f :
						(float)SofiLauncherProfiles.size() * (cardWidth + cardSpacingX) - cardSpacingX;
					const float cardsScrollMaxX = ImMax(0.0f, cardsContentWidth - cardsViewportWidth);
					static float SofiLauncherHubScrollX = 0.0f;
					SofiLauncherHubScrollX = ImClamp(SofiLauncherHubScrollX, 0.0f, cardsScrollMaxX);

					ImGui::SetCursorScreenPos(ImVec2(hubMin.x + hubPadding, hubMin.y + (hubSize.y - 24.0f) * 0.5f));
					ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, 3.0f));
					const bool hubCanScrollLeft = SofiLauncherHubScrollX > 0.0f;
					if (!hubCanScrollLeft) ImGui::BeginDisabled();
					ImGui::ArrowButton("##SofiHubLeft", ImGuiDir_Left);
					if (ImGui::IsItemActivated())
						SofiLauncherHubScrollX = ImMax(0.0f, SofiLauncherHubScrollX - (cardWidth + cardSpacingX));
					if (!hubCanScrollLeft) ImGui::EndDisabled();
					ImGui::PopStyleVar();

					const ImVec2 cardsViewportPos(hubMin.x + hubPadding + hubArrowWidth + hubArrowGap, hubMin.y + hubPadding);
					ImGui::SetCursorScreenPos(cardsViewportPos);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(cardSpacingX, ImGui::GetStyle().ItemSpacing.y));
					ImGui::BeginChild("##SofiLauncherCards", ImVec2(cardsViewportWidth, cardHeight), false,
						ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
					ImGui::PopStyleVar(2);
					ImGui::SetScrollX(SofiLauncherHubScrollX);

					// Each card keeps its executable, setup path and stable profile identity.
					bool deletePopupRequested = false;
					int pendingCardDragSource = -1;
					int pendingCardDropTarget = -1;
					auto handleCardDragDrop = [&](const std::string& profileId, const char* profileName, size_t targetIndex)
					{
						if (ImGui::BeginDragDropSource())
						{
							ImGui::SetDragDropPayload("SOFI_GAME_LIBRARY_CARD", profileId.c_str(), profileId.size() + 1);
							ImGui::TextUnformatted(profileName);
							ImGui::EndDragDropSource();
						}
						if (ImGui::BeginDragDropTarget())
						{
							if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("SOFI_GAME_LIBRARY_CARD"))
							{
								const std::string draggedId((const char*)payload->Data);
								for (size_t i = 0; i < SofiLauncherProfiles.size(); ++i)
									if (SofiLauncherProfiles[i].Id() == draggedId) { pendingCardDragSource = (int)i; break; }
								pendingCardDropTarget = (int)targetIndex;
							}
							ImGui::EndDragDropTarget();
						}
					};
					static std::map<std::string, double> cardNameHoverStart;
					for (size_t profileIndex = 0; profileIndex < SofiLauncherProfiles.size(); ++profileIndex)
					{
						SofiGameProfileTemplate& profile = SofiLauncherProfiles[profileIndex];
						ImGui::BeginGroup();
						const ImVec2 cardPos = ImGui::GetCursorScreenPos();
						const ImVec2 cardMax(cardPos.x + cardWidth, cardPos.y + cardHeight);
						const ImVec2 imageMax(cardPos.x + cardWidth, cardPos.y + 198.0f);
						ImDrawList* draw = ImGui::GetWindowDrawList();
						draw->AddRectFilled(cardPos, cardMax, IM_COL32(15, 31, 49, 235), 5.0f);
						draw->AddRectFilled(cardPos, imageMax, IM_COL32(7, 17, 29, 255), 5.0f);
						if (profile.imagePath.empty())
						{
							const char* placeholder = "SIN IMAGEN";
							const ImVec2 textSize = ImGui::CalcTextSize(placeholder);
							draw->AddText(ImVec2(cardPos.x + (cardWidth - textSize.x) * 0.5f, cardPos.y + 91.0f), IM_COL32(125, 155, 180, 255), placeholder);
						}
						else
						{
							const unsigned int texture = SofiLauncherLoadImageTexture(profile.imagePath);
							if (texture) draw->AddImage((ImTextureID)(intptr_t)texture, cardPos, imageMax);
							else
							{
								const char* placeholder = "IMAGEN NO DISPONIBLE";
								const ImVec2 textSize = ImGui::CalcTextSize(placeholder);
								draw->AddText(ImVec2(cardPos.x + (cardWidth - textSize.x) * 0.5f, cardPos.y + 91.0f), IM_COL32(220, 150, 130, 255), placeholder);
							}
						}

						// Keep the card's selection hit-area separate from the three-dot menu.
						// Overlapping ImGui items otherwise let the larger card button consume the click.
						bool cardClicked = false;
						ImGui::SetCursorScreenPos(cardPos);
						ImGui::InvisibleButton(("##SofiCardBody_" + profile.Id()).c_str(), ImVec2(cardWidth - 40.0f, 198.0f));
						cardClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
						handleCardDragDrop(profile.Id(), profile.Name().c_str(), profileIndex);
						ImGui::SetCursorScreenPos(ImVec2(cardPos.x + cardWidth - 40.0f, cardPos.y + 40.0f));
						if (ImGui::InvisibleButton(("##SofiCardBodyRight_" + profile.Id()).c_str(), ImVec2(40.0f, 158.0f)))
							cardClicked = true;
						handleCardDragDrop(profile.Id(), profile.Name().c_str(), profileIndex);
						const bool cardDoubleClicked = cardClicked && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
						if (cardClicked)
						{
							SofiLauncherSelectedProfileId = profile.Id();
							SofiLauncherCardSelected = true;
							SofiLauncherExePath = profile.exePath;
							SofiLauncherSetupPath = profile.setupPath;
							SofiLauncherImagePath = profile.imagePath;
						}
						if (cardDoubleClicked && !profile.exePath.empty())
							SofiLauncherActivateProfile(profile, false);

						const std::string& cardName = profile.Name();
						const ImVec2 nameMin(cardPos.x + 12.0f, cardPos.y + 198.0f);
						const ImVec2 nameMax(cardPos.x + cardWidth - 12.0f, nameMin.y + cardNameAreaHeight);
						const ImVec2 nameSize = ImGui::CalcTextSize(cardName.c_str());
						const float nameY = nameMin.y + (cardNameAreaHeight - ImGui::GetTextLineHeight()) * 0.5f;
						const bool nameHovered = ImGui::IsMouseHoveringRect(nameMin, nameMax, true);
						float nameX = nameMin.x;
						if (nameHovered && nameSize.x > (nameMax.x - nameMin.x))
						{
							const std::string nameId = profile.Id();
						if (cardNameHoverStart.find(nameId) == cardNameHoverStart.end())
							cardNameHoverStart[nameId] = ImGui::GetTime();
						const float scrollRange = nameSize.x + (nameMax.x - nameMin.x);
						const float scrollOffset = (float)fmod((ImGui::GetTime() - cardNameHoverStart[nameId]) * 35.0, scrollRange);
						nameX -= scrollOffset;
					}
					else if (!nameHovered)
						cardNameHoverStart.erase(profile.Id());
					draw->PushClipRect(nameMin, nameMax, true);
					draw->AddText(ImVec2(nameX, nameY), IM_COL32(225, 240, 255, 255), cardName.c_str());
					draw->PopClipRect();
						ImGui::SetCursorScreenPos(ImVec2(cardPos.x + cardWidth - 34.0f, cardPos.y + 6.0f));
						const ImVec2 menuPos = ImGui::GetCursorScreenPos();
						if (ImGui::InvisibleButton(("##SofiCardMenu_" + profile.Id()).c_str(), ImVec2(28.0f, 28.0f)))
							ImGui::OpenPopup(("##SofiCardActions_" + profile.Id()).c_str());
						const bool menuHovered = ImGui::IsItemHovered();
						draw->AddRectFilled(menuPos, ImVec2(menuPos.x + 28.0f, menuPos.y + 28.0f),
							IM_COL32(12, 24, 38, menuHovered ? 245 : 205), 5.0f);
						for (int dot = -1; dot <= 1; ++dot)
							draw->AddCircleFilled(ImVec2(menuPos.x + 14.0f, menuPos.y + 14.0f + dot * 6.0f), 1.7f, IM_COL32(240, 248, 255, 255));
						ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 9.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 8.0f));
						ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
						ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(7, 22, 40, 248));
						ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(65, 190, 245, 220));
						ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(10, 60, 92, 220));
						ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(15, 100, 150, 245));
						ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(20, 135, 190, 255));
						ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(220, 240, 255, 255));
						ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(65, 190, 245, 150));
						if (ImGui::BeginPopup(("##SofiCardActions_" + profile.Id()).c_str()))
						{
							if (ImGui::MenuItem(SofiText("Agregar ejecutable...", "Add executable...")))
							{
								SofiLauncherExePath = profile.exePath;
								if (SofiLauncherSelectExe())
								{
									profile.exePath = SofiLauncherExePath;
									SofiLauncherSelectedProfileId = profile.Id();
									SofiLauncherSaveProfileLibraryEntry(profile);
								}
							}
							if (ImGui::MenuItem(SofiText("Agregar SETUP...", "Add SETUP...")))
							{
								SofiLauncherSetupPath = profile.setupPath;
								if (SofiLauncherSelectSetup())
								{
									profile.setupPath = SofiLauncherSetupPath;
									SofiLauncherSelectedProfileId = profile.Id();
									SofiLauncherSaveProfileLibraryEntry(profile);
								}
							}
							if (ImGui::MenuItem(SofiText("CONFIG", "SETTINGS"), NULL, false, !profile.exePath.empty()))
							{
								SofiLauncherSelectedProfileId = profile.Id();
								SofiLauncherExePath = profile.exePath;
								SofiLauncherSetupPath = profile.setupPath;
								SofiLauncherImagePath = profile.imagePath;
								SofiLauncherPropertiesOpen = true;
							}
							ImGui::Separator();
							if (ImGui::MenuItem(SofiText("Ejecutar SETUP", "Run SETUP"), NULL, false, !profile.setupPath.empty()))
								SofiLauncherActivateProfile(profile, true);
							ImGui::Separator();
							if (ImGui::MenuItem(SofiText("Eliminar perfil...", "Delete profile...")))
							{
								SofiLauncherDeleteProfileId = profile.Id();
								SofiLauncherDeleteProfileOpen = true;
								deletePopupRequested = true;
							}
							ImGui::SetWindowFontScale(1.0f);
							ImGui::EndPopup();
						}
						ImGui::PopStyleColor(7);
						ImGui::PopStyleVar(3);
						ImGui::SetCursorScreenPos(ImVec2(cardPos.x, cardPos.y + 198.0f));
						ImGui::Dummy(ImVec2(cardWidth, cardHeight - 198.0f));
						ImGui::EndGroup();
						if (profileIndex + 1 < SofiLauncherProfiles.size())
							ImGui::SameLine();
					}
					ImGui::EndChild();

					ImGui::SetCursorScreenPos(ImVec2(hubFrameRight - hubArrowWidth - hubArrowGap, hubMin.y + (hubSize.y - 24.0f) * 0.5f));
					ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, 3.0f));
					const bool hubCanScrollRight = SofiLauncherHubScrollX < cardsScrollMaxX;
					if (!hubCanScrollRight) ImGui::BeginDisabled();
					ImGui::ArrowButton("##SofiHubRight", ImGuiDir_Right);
					if (ImGui::IsItemActivated())
						SofiLauncherHubScrollX = ImMin(cardsScrollMaxX, SofiLauncherHubScrollX + (cardWidth + cardSpacingX));
					if (!hubCanScrollRight) ImGui::EndDisabled();
					ImGui::PopStyleVar();

					if (pendingCardDragSource >= 0 && pendingCardDropTarget >= 0 &&
						pendingCardDragSource != pendingCardDropTarget &&
						pendingCardDragSource < (int)SofiLauncherProfiles.size() &&
						pendingCardDropTarget < (int)SofiLauncherProfiles.size())
					{
						std::vector<SofiGameProfileTemplate> previousOrder = SofiLauncherProfiles;
						SofiGameProfileTemplate draggedProfile = SofiLauncherProfiles[(size_t)pendingCardDragSource];
						SofiLauncherProfiles.erase(SofiLauncherProfiles.begin() + pendingCardDragSource);
						SofiLauncherProfiles.insert(SofiLauncherProfiles.begin() + pendingCardDropTarget, draggedProfile);
						if (!SofiLauncherSaveLibrary())
						{
							SofiLauncherProfiles.swap(previousOrder);
							SofiLauncherProfileStatus = "No se pudo guardar el nuevo orden de las tarjetas.";
						}
					}
					if (deletePopupRequested) ImGui::OpenPopup("##SofiDeleteGameProfile");
					if (SofiLauncherDeleteProfileOpen)
					{
						ImGui::SetNextWindowSize(ImVec2(420.0f, 0.0f), ImGuiCond_Appearing);
						if (ImGui::BeginPopupModal("##SofiDeleteGameProfile", &SofiLauncherDeleteProfileOpen, ImGuiWindowFlags_AlwaysAutoResize))
						{
							SofiGameProfileTemplate* deleting = SofiLauncherFindProfile(SofiLauncherDeleteProfileId);
							ImGui::TextUnformatted(SofiText("ELIMINAR PERFIL", "DELETE PROFILE"));
							ImGui::Spacing();
							if (deleting) ImGui::TextWrapped(SofiText("¿Querés eliminar el perfil de %s?", "Do you want to delete the profile for %s?"), deleting->Name().c_str());
							else ImGui::TextUnformatted(SofiText("Este perfil ya no está disponible.", "This profile is no longer available."));
							ImGui::TextWrapped("%s", SofiText("Se quitarán la tarjeta y su imagen guardada. Los ejecutables, SETUP y archivos originales del juego no se borrarán.", "The card and its saved image will be removed. The game executables, SETUP files, and original files will not be deleted."));
							ImGui::Spacing();
							if (!deleting) ImGui::BeginDisabled();
							if (ImGui::Button(SofiText("ELIMINAR", "DELETE"), ImVec2(140.0f, 34.0f)))
							{
								if (SofiLauncherDeleteProfile(SofiLauncherDeleteProfileId))
								{
									SofiLauncherDeleteProfileOpen = false;
								SofiLauncherDeleteProfileId.clear();
								ImGui::CloseCurrentPopup();
								}
							}
							if (!deleting) ImGui::EndDisabled();
							ImGui::SameLine();
							if (ImGui::Button(SofiText("CANCELAR", "CANCEL"), ImVec2(120.0f, 34.0f)))
							{
								SofiLauncherDeleteProfileOpen = false;
								SofiLauncherDeleteProfileId.clear();
								ImGui::CloseCurrentPopup();
							}
							ImGui::EndPopup();
						}
					}
					ImGui::SetCursorScreenPos(ImVec2(hubFrameRight + hubAddGap, hubMin.y + (hubSize.y - 40.0f) * 0.5f));
					if (ImGui::Button("+", ImVec2(40.0f, 40.0f)))
					{
						SofiLauncherNewProfileName[0] = 0;
						SofiLauncherCreateProfileOpen = true;
						ImGui::OpenPopup("##SofiCreateGameProfile");
					}
					if (!SofiLauncherProfileStatus.empty() && ImGui::IsItemHovered())
						ImGui::SetTooltip("%s", SofiTranslate(SofiLauncherProfileStatus.c_str()));
					if (SofiLauncherCreateProfileRequested)
					{
						SofiLauncherNewProfileName[0] = 0;
						SofiLauncherCreateProfileOpen = true;
						ImGui::OpenPopup("##SofiCreateGameProfile");
						SofiLauncherCreateProfileRequested = false;
					}
					if (SofiLauncherCreateProfileOpen)
					{
						ImGui::SetNextWindowSize(ImVec2(430.0f, 0.0f), ImGuiCond_Appearing);
						if (ImGui::BeginPopupModal("##SofiCreateGameProfile", &SofiLauncherCreateProfileOpen, ImGuiWindowFlags_AlwaysAutoResize))
						{
							ImGui::TextUnformatted(SofiText("CREAR PERFIL DE JUEGO", "CREATE GAME PROFILE"));
							ImGui::Spacing();
							ImGui::TextUnformatted(SofiText("Nombre del juego", "Game name"));
							ImGui::SetNextItemWidth(-1.0f);
							ImGui::InputText("##SofiNewGameName", SofiLauncherNewProfileName, sizeof(SofiLauncherNewProfileName));
							ImGui::Spacing();
							ImGui::TextWrapped("%s", SofiText("Una vez creado el perfil, el nombre del juego no podrá modificarse.", "Once the profile is created, the game name cannot be changed."));
							ImGui::TextWrapped("%s", SofiText("Agregar ejecutable y configurar desde el menú de tres puntos (⋮) de la tarjeta.", "Add the executable and configure it from the card’s three-dot (⋮) menu."));
							ImGui::Spacing();
							const bool validName = SofiLauncherNewProfileName[0] != 0;
							if (!validName) ImGui::BeginDisabled();
							if (ImGui::Button(SofiText("CREAR PERFIL", "CREATE PROFILE"), ImVec2(150.0f, 34.0f)))
							{
								if (SofiLauncherCreateProfile(SofiLauncherNewProfileName))
								{
									SofiLauncherCreateProfileOpen = false;
								ImGui::CloseCurrentPopup();
								SofiLauncherProfileStatus = "Perfil creado y guardado en la biblioteca.";
								SofiLauncherNewProfileName[0] = 0;
								}
								else SofiLauncherProfileStatus = "No se pudo guardar el perfil. Revisá la carpeta DOSBoxPure.";
							}
							if (!validName) ImGui::EndDisabled();
							ImGui::SameLine();
							if (ImGui::Button(SofiText("CANCELAR", "CANCEL"), ImVec2(120.0f, 34.0f)))
							{
								SofiLauncherCreateProfileOpen = false;
								ImGui::CloseCurrentPopup();
							}
							ImGui::EndPopup();
						}
					}

				}
				ImGui::End();
			}
}


			// Initial SOFI Win3x Program Manager shell. Existing skins keep their own drawing paths.
			if ((SofiIsWin3xSkin(SofiSkinSelection) || (SofiIsOS2Skin(SofiSkinSelection) && SofiWinOS2MainOpen)) && SofiUIVisible)
			{
				bool& minimized = SofiCurrentWin3xSession().pmMinimized;
				bool& maximized = SofiCurrentWin3xSession().pmMaximized;
				int& pmAnimationMode = SofiCurrentWin3xSession().pmAnimationMode;
				float& pmAnimationTime = SofiCurrentWin3xSession().pmAnimationTime;
				ImVec2& pmAnimationStartPos = SofiCurrentWin3xSession().pmAnimationStartPos;
				ImVec2& pmAnimationStartSize = SofiCurrentWin3xSession().pmAnimationStartSize;
				ImVec2& pmAnimationTargetPos = SofiCurrentWin3xSession().pmAnimationTargetPos;
				ImVec2& pmAnimationTargetSize = SofiCurrentWin3xSession().pmAnimationTargetSize;
				bool& applyWindowSize = SofiCurrentWin3xSession().pmApplyWindowSize;
				bool& geometryLoaded = SofiCurrentWin3xSession().pmGeometryLoaded;
				ImVec2& restoredSize = SofiCurrentWin3xSession().pmRestoredSize;
				ImVec2& windowPos = SofiCurrentWin3xSession().pmWindowPos;
				ImVec2& restoredPos = SofiCurrentWin3xSession().pmRestoredPos;
				ImVec2& lastSavedPos = SofiCurrentWin3xSession().pmLastSavedPos;
				ImVec2& lastSavedSize = SofiCurrentWin3xSession().pmLastSavedSize;
				const ImVec2 display = ImGui::GetIO().DisplaySize;
				if (!geometryLoaded)
				{
					ZL_String savedXValue = ZL_Application::SettingsGet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_x" : "win3x_pm_x");
					ZL_String savedYValue = ZL_Application::SettingsGet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_y" : "win3x_pm_y");
					ZL_String savedWValue = ZL_Application::SettingsGet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_width" : "win3x_pm_width");
					ZL_String savedHValue = ZL_Application::SettingsGet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_height" : "win3x_pm_height");
					ZL_String savedMaxValue = ZL_Application::SettingsGet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_maximized" : "win3x_pm_maximized");
					const char* savedX = savedXValue.c_str();
					const char* savedY = savedYValue.c_str();
					const char* savedW = savedWValue.c_str();
					const char* savedH = savedHValue.c_str();
					if (savedX[0] && savedY[0] && savedW[0] && savedH[0])
					{
						windowPos = ImVec2((float)atof(savedX), (float)atof(savedY));
						restoredPos = windowPos;
						restoredSize = ImVec2((float)atof(savedW), (float)atof(savedH));
						lastSavedPos = windowPos;
						lastSavedSize = restoredSize;
						applyWindowSize = true;
					}
					maximized = savedMaxValue.c_str()[0] == '1';
					geometryLoaded = true;
				}
				auto saveProgramManagerGeometry = [&](const ImVec2& pos, const ImVec2& size, bool isMaximized)
				{
					const bool positionChanged = fabsf(pos.x - lastSavedPos.x) > 0.5f || fabsf(pos.y - lastSavedPos.y) > 0.5f;
					const bool sizeChanged = fabsf(size.x - lastSavedSize.x) > 0.5f || fabsf(size.y - lastSavedSize.y) > 0.5f;
					int& lastSavedMaximized = SofiCurrentWin3xSession().pmLastSavedMaximized;
					if (!positionChanged && !sizeChanged && lastSavedMaximized == (isMaximized ? 1 : 0)) return;
					ZL_Application::SettingsSet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_x" : "win3x_pm_x", std::to_string(pos.x).c_str());
					ZL_Application::SettingsSet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_y" : "win3x_pm_y", std::to_string(pos.y).c_str());
					ZL_Application::SettingsSet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_width" : "win3x_pm_width", std::to_string(size.x).c_str());
					ZL_Application::SettingsSet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_height" : "win3x_pm_height", std::to_string(size.y).c_str());
					ZL_Application::SettingsSet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_maximized" : "win3x_pm_maximized", isMaximized ? "1" : "0");
					lastSavedPos = pos;
					lastSavedSize = size;
					lastSavedMaximized = isMaximized ? 1 : 0;
					DirtySettings();
				};
				if (minimized || pmAnimationMode != 0)
				{
					if (pmAnimationMode == 0)
					{
						const ImVec2 minimizedPos(12.0f, display.y - 78.0f);
						const ImVec2 minimizedSize(78.0f, 66.0f);
						const float logoScale = 0.30f;
						ImGui::SetNextWindowPos(minimizedPos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(minimizedSize, ImGuiCond_Always);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
						ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
						ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0,0,0,0));
						if (ImGui::Begin("##Win3xMinimized", NULL, ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar))
						{
							const ImVec2 origin = ImGui::GetWindowPos();
							ImDrawList* logo = ImGui::GetWindowDrawList();
							const ImU32 black = IM_COL32(0,0,0,255), turquoise = IM_COL32(0,210,205,255);
							const ImU32 blue = IM_COL32(0,0,190,255), white = IM_COL32(238,238,238,255);
							auto point = [&](float x, float y) { return ImVec2(origin.x + x*logoScale, origin.y + y*logoScale); };
							auto fill = [&](float x1, float y1, float x2, float y2, ImU32 color) { logo->AddRectFilled(point(x1,y1), point(x2,y2), color); };
							// Rear DOS window.
							fill(42,4,224,100,black);
							fill(49,11,217,22,turquoise);
							fill(49,28,217,93,blue);
							logo->AddText(ImGui::GetFont(), ImGui::GetFontSize()*logoScale, point(57,35), white, "C:");
							// Rear file-list window.
							fill(111,55,238,158,black);
							fill(118,62,231,73,turquoise);
							fill(118,79,231,151,white);
							for (int line=0; line<5; ++line)
								fill(128,87+line*12,218,91+line*12,black);
							// Front Program Manager window with six colorful program tiles.
							fill(4,88,190,177,black);
							fill(11,95,183,106,turquoise);
							fill(11,112,183,170,white);
							for (int tile=0; tile<6; ++tile)
							{
								const float tx=25+(tile%3)*51, ty=119+(tile/3)*27;
								fill(tx,ty,tx+24,ty+18,black);
								fill(tx+6,ty+4,tx+18,ty+14,
									tile==0?IM_COL32(0,0,128,255):tile==1?IM_COL32(0,128,190,255):tile==2?IM_COL32(40,70,230,255):tile==3?IM_COL32(190,0,170,255):tile==4?IM_COL32(230,200,0,255):turquoise);
								fill(tx,ty+21,tx+24,ty+23,black);
							}
							logo->AddText(ImGui::GetFont(), ImGui::GetFontSize()*logoScale, point(16,181), black, "Windows 3.1");
							if (ImGui::InvisibleButton("##Win3xRestoreFromLogo", minimizedSize))
							{
								pmAnimationMode = 1;
								pmAnimationTime = 0.0f;
								pmAnimationStartPos = minimizedPos;
								pmAnimationStartSize = minimizedSize;
								pmAnimationTargetPos = maximized ? ImVec2(4.0f,4.0f) : restoredPos;
								pmAnimationTargetSize = maximized ? ImVec2(display.x-8.0f,display.y-8.0f) : restoredSize;
							}
						}
						ImGui::End();
						ImGui::PopStyleColor();
						ImGui::PopStyleVar(2);
					}
					else
					{
						pmAnimationTime += ImGui::GetIO().DeltaTime;
						const float linear = ImMin(pmAnimationTime / 0.24f,1.0f);
						const float eased = linear*linear*(3.0f-2.0f*linear);
						const ImVec2 animatedPos(pmAnimationStartPos.x+(pmAnimationTargetPos.x-pmAnimationStartPos.x)*eased,
							pmAnimationStartPos.y+(pmAnimationTargetPos.y-pmAnimationStartPos.y)*eased);
						const ImVec2 animatedSize(pmAnimationStartSize.x+(pmAnimationTargetSize.x-pmAnimationStartSize.x)*eased,
							pmAnimationStartSize.y+(pmAnimationTargetSize.y-pmAnimationStartSize.y)*eased);
						ImGui::SetNextWindowPos(animatedPos,ImGuiCond_Always);
						ImGui::SetNextWindowSize(animatedSize,ImGuiCond_Always);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0.0f,0.0f));
						ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(192,192,192,255));
						if(ImGui::Begin("##Win3xPMTransition",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoInputs))
						{
							ImDrawList* transitionDraw=ImGui::GetWindowDrawList();
							const ImVec2 transitionMin=ImGui::GetWindowPos();
							const ImVec2 transitionMax(transitionMin.x+ImGui::GetWindowSize().x,transitionMin.y+ImGui::GetWindowSize().y);
							transitionDraw->AddRectFilled(transitionMin,transitionMax,IM_COL32(192,192,192,255));
							transitionDraw->AddRect(transitionMin,transitionMax,IM_COL32(64,64,64,255));
							if(animatedSize.y>24.0f)
								transitionDraw->AddRectFilled(ImVec2(transitionMin.x+2.0f,transitionMin.y+2.0f),ImVec2(transitionMax.x-2.0f,transitionMin.y+23.0f),IM_COL32(0,0,128,255));
						}
						ImGui::End();
						ImGui::PopStyleColor();
						ImGui::PopStyleVar(3);
						if(linear>=1.0f)
						{
							const int completedMode=pmAnimationMode;
							pmAnimationMode=0;
							pmAnimationTime=0.0f;
							if(completedMode==2) minimized=true;
							else if(completedMode==1) minimized=false;
							else if(completedMode==4) applyWindowSize=true;
						}
					}
				}
				else
				{
					const float os2WorkTop = SofiIsOS2Skin(SofiSkinSelection) ? SofiOS2WorkAreaTop(display) : 4.0f;
					ImGui::SetNextWindowPos(maximized ? ImVec2(4.0f,os2WorkTop) : windowPos, ImGuiCond_Always);
					if (maximized || applyWindowSize)
					{
						ImGui::SetNextWindowSize(maximized ? ImVec2(display.x-8.0f,display.y-os2WorkTop-4.0f) : restoredSize, ImGuiCond_Always);
						applyWindowSize = false;
					}
					else
						ImGui::SetNextWindowSize(ImVec2(display.x-28,display.y-72), ImGuiCond_FirstUseEver);
					ImGui::SetNextWindowSizeConstraints(ImVec2(360.0f,420.0f), ImVec2(display.x-8.0f,display.y-8.0f));
					static int selectedProgramGroup = 0;
					static bool minimizeOnUse = false;
					static bool minimizeOnUseLoaded = false;
					if (!minimizeOnUseLoaded)
					{
						ZL_String savedMinimizeOnUse = ZL_Application::SettingsGet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_minimize_on_use" : "win3x_pm_minimize_on_use");
						minimizeOnUse = savedMinimizeOnUse.c_str()[0] == '1';
						minimizeOnUseLoaded = true;
					}
					const ImGuiWindowFlags flags=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus;
					if (ImGui::Begin("##Win3xProgramManager",NULL,flags))
					{
						const ImVec2 p=ImGui::GetWindowPos(), z=ImGui::GetWindowSize(), end(p.x+z.x,p.y+z.y);
						if (!maximized)
						{
							windowPos = p;
							restoredPos = p;
							restoredSize = z;
							saveProgramManagerGeometry(restoredPos, restoredSize, false);
						}
						else
							saveProgramManagerGeometry(restoredPos, restoredSize, true);
						ImDrawList* d=ImGui::GetWindowDrawList();
						const ImU32 gray=IM_COL32(192,192,192,255), dark=IM_COL32(64,64,64,255), white=IM_COL32(255,255,255,255), blue=IM_COL32(0,0,128,255);
						// One classic frame reduced by 40%: 7.2 px instead of 12 px, with an integrated bevel.
						d->AddRectFilled(p,end,gray);
						d->AddRect(p,end,dark,0,0,1.0f);
						// The slimmer bevel remains integrated into the single outer edge.
						d->AddRectFilled(ImVec2(p.x+1,p.y+1),ImVec2(end.x-1,p.y+2.2f),white);
						d->AddRectFilled(ImVec2(p.x+1,p.y+1),ImVec2(p.x+2.2f,end.y-1),white);
						d->AddRectFilled(ImVec2(p.x+1,end.y-2.2f),ImVec2(end.x-1,end.y-1),dark);
						d->AddRectFilled(ImVec2(end.x-2.2f,p.y+1),ImVec2(end.x-1,end.y-1),dark);
						d->AddRectFilled(ImVec2(p.x+2.4f,p.y+2.4f),ImVec2(end.x-2.4f,p.y+3.0f),IM_COL32(128,128,128,255));
						d->AddRectFilled(ImVec2(p.x+2.4f,end.y-3.0f),ImVec2(end.x-2.4f,end.y-2.4f),IM_COL32(128,128,128,255));
						d->AddRectFilled(ImVec2(p.x+7.2f,p.y+31.2f),ImVec2(end.x-7.2f,end.y-7.2f),white);
						d->AddRectFilled(ImVec2(p.x+7.2f,p.y+7.2f),ImVec2(end.x-7.2f,p.y+31.2f),blue);
						if (SofiIsOS2Skin(SofiSkinSelection))
						{
							const char* baseTitle = SofiIsEnglish() ? "Program Manager" : "Administrador de programas";
							const std::string os2ProgramManagerCaption = std::string(baseTitle) + " - Vista de iconos";
							const ImVec2 ts = SofiWin3xRoleTextSize(SOFI_WIN3X_FONT_TITLE, os2ProgramManagerCaption.c_str());
							SofiWin3xDrawRoleText(d, SOFI_WIN3X_FONT_TITLE, ImVec2(p.x+(z.x-ts.x)*.5f,p.y+9.2f), white, os2ProgramManagerCaption.c_str());
						}
						else
						{
							const char* title=SofiIsEnglish() ? "Program Manager" : "Administrador de programas";
							ImVec2 ts=SofiWin3xRoleTextSize(SOFI_WIN3X_FONT_TITLE,title);
							SofiWin3xDrawRoleText(d,SOFI_WIN3X_FONT_TITLE,ImVec2(p.x+(z.x-ts.x)*.5f,p.y+9.2f),white,title);
						}
						// Left system-menu button, exclusive to the Win3x Program Manager.
						const ImVec2 sysMin(p.x+8,p.y+7.2f), sysMax(p.x+28,p.y+27.2f);
						ImGui::SetCursorScreenPos(sysMin);
						ImGui::InvisibleButton("##Win3xSystemMenuButton",ImVec2(20,20));
						const bool systemMenuClicked=ImGui::IsItemClicked(ImGuiMouseButton_Left);
						d->AddRectFilled(sysMin,sysMax,gray);
						d->AddLine(sysMin,ImVec2(sysMax.x,sysMin.y),white);
						d->AddLine(sysMin,ImVec2(sysMin.x,sysMax.y),white);
						d->AddLine(ImVec2(sysMin.x,sysMax.y),sysMax,dark);
						d->AddLine(ImVec2(sysMax.x,sysMin.y),sysMax,dark);
						d->AddRectFilled(ImVec2(p.x+13.0f,p.y+14.25f),ImVec2(p.x+23.0f,p.y+18.75f),blue);
						d->AddLine(ImVec2(p.x+14.0f,p.y+14.0f),ImVec2(p.x+22.0f,p.y+14.0f),white);
						if(systemMenuClicked) { SofiPlaySystemSound("SELECT"); ImGui::OpenPopup("##Win3xSystemMenu"); }
						ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 4.0f));
						ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
						ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
						ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64,64,64,255));
						ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
						ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224,224,224,255));
						ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192,192,192,255));
						ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(160,160,160,255));
						ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128,128,128,255));
						ImGui::SetNextWindowPos(ImVec2(sysMin.x,sysMax.y-SofiWin3xPopupSlideOffset("pm-system",ImGui::IsPopupOpen("##Win3xSystemMenu"))),ImGuiCond_Always);
		if(ImGui::BeginPopup("##Win3xSystemMenu"))
						{
							if(ImGui::MenuItem(SofiIsEnglish() ? "Minimize" : "Minimizar"))
							{
								SofiPlaySystemSound("ENTER");
								pmAnimationMode=2; pmAnimationTime=0.0f;
								pmAnimationStartPos=p; pmAnimationStartSize=z;
								pmAnimationTargetPos=ImVec2(12.0f,display.y-40.0f);
								pmAnimationTargetSize=ImVec2(245.0f,30.0f);
							}
							if(ImGui::MenuItem(maximized ? (SofiIsEnglish() ? "Restore" : "Restaurar") : (SofiIsEnglish() ? "Maximize" : "Maximizar")))
							{
								SofiPlaySystemSound("ENTER");
								if(!maximized) { restoredSize=z; restoredPos=p; }
								else windowPos=restoredPos;
								maximized=!maximized;
								pmAnimationMode=4; pmAnimationTime=0.0f;
								pmAnimationStartPos=p; pmAnimationStartSize=z;
								pmAnimationTargetPos=maximized ? ImVec2(4.0f,4.0f) : restoredPos;
								pmAnimationTargetSize=maximized ? ImVec2(display.x-8.0f,display.y-8.0f) : restoredSize;
								applyWindowSize=false;
							}
						ImGui::Separator();
						if(ImGui::MenuItem(SofiIsEnglish() ? "Close" : "Cerrar")) { SofiPlaySystemSound("ENTER"); ZL_Application::Quit(); }
						ImGui::EndPopup();
					}
						ImGui::PopStyleColor(7);
						ImGui::PopStyleVar(3);
						// Classic Win3x menu strip. File is wired first; other menus are added only with real actions.
						bool win3xAboutRequested=false;
						const ImU32 menuText=IM_COL32(0,0,0,255);
						ImGui::SetCursorScreenPos(ImVec2(p.x+9,p.y+32));
						const bool fileMenuClicked=ImGui::InvisibleButton("##Win3xFileMenu",ImVec2(58,23));
						const ImVec2 fileMenuMin=ImGui::GetItemRectMin(), fileMenuMax=ImGui::GetItemRectMax();
						ImGui::SetCursorScreenPos(ImVec2(p.x+70,p.y+32));
						const bool optionsMenuClicked=ImGui::InvisibleButton("##Win3xOptionsMenu",ImVec2(75,23));
						const ImVec2 optionsMenuMin=ImGui::GetItemRectMin(), optionsMenuMax=ImGui::GetItemRectMax();
						ImGui::SetCursorScreenPos(ImVec2(p.x+148,p.y+32));
						const bool windowMenuClicked=ImGui::InvisibleButton("##Win3xWindowMenu",ImVec2(70,23));
						const ImVec2 windowMenuMin=ImGui::GetItemRectMin(), windowMenuMax=ImGui::GetItemRectMax();
						ImGui::SetCursorScreenPos(ImVec2(p.x+221,p.y+32));
						const bool helpMenuClicked=ImGui::InvisibleButton("##Win3xHelpMenu",ImVec2(54,23));
						const ImVec2 helpMenuMin=ImGui::GetItemRectMin(), helpMenuMax=ImGui::GetItemRectMax();
						if(fileMenuClicked) { SofiPlaySystemSound("SELECT"); ImGui::OpenPopup("##Win3xFilePopup"); }
						if(optionsMenuClicked) { SofiPlaySystemSound("SELECT"); ImGui::OpenPopup("##Win3xOptionsPopup"); }
						if(windowMenuClicked) { SofiPlaySystemSound("SELECT"); ImGui::OpenPopup("##Win3xWindowPopup"); }
						if(helpMenuClicked) { SofiPlaySystemSound("SELECT"); ImGui::OpenPopup("##Win3xHelpPopup"); }
						const bool fileMenuActive=ImGui::IsPopupOpen("##Win3xFilePopup");
						const bool optionsMenuActive=ImGui::IsPopupOpen("##Win3xOptionsPopup");
						const bool windowMenuActive=ImGui::IsPopupOpen("##Win3xWindowPopup");
						const bool helpMenuActive=ImGui::IsPopupOpen("##Win3xHelpPopup");
						const ImU32 menuSelectedBg=IM_COL32(0,0,128,255), menuSelectedText=IM_COL32(255,255,255,255);
						if(fileMenuActive) d->AddRectFilled(ImVec2(p.x+9,p.y+32),ImVec2(p.x+67,p.y+55),menuSelectedBg);
						if(optionsMenuActive) d->AddRectFilled(ImVec2(p.x+70,p.y+32),ImVec2(p.x+145,p.y+55),menuSelectedBg);
						if(windowMenuActive) d->AddRectFilled(ImVec2(p.x+148,p.y+32),ImVec2(p.x+218,p.y+55),menuSelectedBg);
						if(helpMenuActive) d->AddRectFilled(ImVec2(p.x+221,p.y+32),ImVec2(p.x+275,p.y+55),menuSelectedBg);
						SofiWin3xDrawRoleText(d,SOFI_WIN3X_FONT_MENU,ImVec2(p.x+15,p.y+36),fileMenuActive ? menuSelectedText : menuText,SofiIsEnglish() ? "File" : "Archivo");
						SofiWin3xDrawRoleText(d,SOFI_WIN3X_FONT_MENU,ImVec2(p.x+76,p.y+36),optionsMenuActive ? menuSelectedText : menuText,SofiIsEnglish() ? "Options" : "Opciones");
						SofiWin3xDrawRoleText(d,SOFI_WIN3X_FONT_MENU,ImVec2(p.x+154,p.y+36),windowMenuActive ? menuSelectedText : menuText,SofiIsEnglish() ? "Window" : "Ventana");
						SofiWin3xDrawRoleText(d,SOFI_WIN3X_FONT_MENU,ImVec2(p.x+227,p.y+36),helpMenuActive ? menuSelectedText : menuText,SofiIsEnglish() ? "Help" : "Ayuda");
						ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(5.0f,4.0f));
						ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1.0f);
						ImFont* menuRoleFont=SofiWin3xGetRoleFont(SOFI_WIN3X_FONT_MENU);
						const float menuRoleSize=SofiCurrentWin3xTypography().roles[SOFI_WIN3X_FONT_MENU].size;
						const float menuBaseSize=menuRoleFont ? menuRoleFont->FontSize : ImGui::GetFontSize();
						if(menuRoleFont) ImGui::PushFont(menuRoleFont);
						ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(255,255,255,255));
						ImGui::PushStyleColor(ImGuiCol_Border,IM_COL32(64,64,64,255));
						ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(0,0,0,255));
						ImGui::PushStyleColor(ImGuiCol_Header,IM_COL32(0,0,128,255));
						ImGui::PushStyleColor(ImGuiCol_HeaderHovered,IM_COL32(0,0,128,255));
						ImGui::PushStyleColor(ImGuiCol_HeaderActive,IM_COL32(0,0,96,255));
						ImGui::SetNextWindowPos(ImVec2(fileMenuMin.x,fileMenuMax.y-SofiWin3xPopupSlideOffset("pm-file",ImGui::IsPopupOpen("##Win3xFilePopup"))),ImGuiCond_Always);
						if(ImGui::BeginPopup("##Win3xFilePopup"))
						{
							ImGui::SetWindowFontScale(menuBaseSize>0.0f ? menuRoleSize/menuBaseSize : 1.0f);
							if(ImGui::MenuItem(SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? "Open" : "Abrir")))
							{
								SofiPlaySystemSound("ENTER");
								SofiWin3xGroupOpen[selectedProgramGroup]=true;
								SofiWin3xGroupMinimized[selectedProgramGroup]=false;
								SofiWin3xGroupApplyPosition[selectedProgramGroup]=true;
							}
							ImGui::Separator();
							if(ImGui::MenuItem(SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? "Quit Windows" : "Salir de Windows"))) { SofiPlaySystemSound("ENTER"); ZL_Application::Quit(); }
							ImGui::EndPopup();
						}
						ImGui::SetNextWindowPos(ImVec2(optionsMenuMin.x,optionsMenuMax.y-SofiWin3xPopupSlideOffset("pm-options",ImGui::IsPopupOpen("##Win3xOptionsPopup"))),ImGuiCond_Always);
						if(ImGui::BeginPopup("##Win3xOptionsPopup"))
						{
							ImGui::SetWindowFontScale(menuBaseSize>0.0f ? menuRoleSize/menuBaseSize : 1.0f);
							if(ImGui::MenuItem(SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? "Minimize on Use" : "Minimizar al usar"), nullptr, &minimizeOnUse))
							{
								SofiPlaySystemSound("ENTER");
								ZL_Application::SettingsSet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_pm_minimize_on_use" : "win3x_pm_minimize_on_use", minimizeOnUse ? "1" : "0");
								DirtySettings();
							}
							ImGui::EndPopup();
						}
						ImGui::SetNextWindowPos(ImVec2(windowMenuMin.x,windowMenuMax.y-SofiWin3xPopupSlideOffset("pm-window",ImGui::IsPopupOpen("##Win3xWindowPopup"))),ImGuiCond_Always);
						if(ImGui::BeginPopup("##Win3xWindowPopup"))
						{
							ImGui::SetWindowFontScale(menuBaseSize>0.0f ? menuRoleSize/menuBaseSize : 1.0f);
							if(ImGui::MenuItem(SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? "Cascade" : "Cascada")))
							{
								SofiPlaySystemSound("ENTER");
								for(int group=0;group<3;++group) if(SofiWin3xGroupOpen[group])
								{
									SofiWin3xGroupMinimized[group]=false;
									SofiWin3xGroupRestoredPos[group]=ImVec2(36.0f+group*36.0f,52.0f+group*36.0f);
									SofiWin3xGroupApplyGeometry[group]=true;
								}
							}
							int openGroupCount=0; for(int group=0;group<3;++group) if(SofiWin3xGroupOpen[group]) ++openGroupCount;
							const bool canTileVertically=openGroupCount>0 && display.y>=openGroupCount*244.0f+42.0f;
							if(canTileVertically && ImGui::MenuItem(SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? "Tile" : "Mosaico")))
							{
								SofiPlaySystemSound("ENTER");
								int visibleGroups=0; for(int group=0;group<3;++group) if(SofiWin3xGroupOpen[group]) ++visibleGroups;
								if(visibleGroups>0)
								{
									const float tileHeight=(display.y-42.0f)/visibleGroups;
									int slot=0;
									for(int group=0;group<3;++group) if(SofiWin3xGroupOpen[group])
									{
										SofiWin3xGroupMinimized[group]=false;
										SofiWin3xGroupMaximized[group]=false;
										SofiWin3xGroupRestoredPos[group]=ImVec2(4.0f,4.0f+slot*tileHeight);
										SofiWin3xGroupRestoredSize[group]=ImVec2(display.x-8.0f,tileHeight-4.0f);
										SofiWin3xGroupApplyGeometry[group]=true;
										++slot;
									}
								}
							}
							ImGui::Separator();
							if (ImGui::MenuItem(SofiIsEnglish() ? "Show Sofi Chibi" : "Mostrar Sofi Chibi"))
						{
							SofiPlaySystemSound("ENTER");
							SofiWin3xChibiVisible = true;
							SofiWin3xChibiMinimized = false;
						}
						const char* groupNames[3]={SofiIsEnglish() ? "Main" : "Principal",SofiIsEnglish() ? "GAMES" : "JUEGOS",SofiIsEnglish() ? "HELP" : "AYUDA"};
							for(int group=0;group<3;++group)
								if(ImGui::MenuItem(groupNames[group],nullptr,selectedProgramGroup==group))
								{
									SofiPlaySystemSound("ENTER");
									selectedProgramGroup=group;
									SofiWin3xGroupOpen[group]=true;
									if (group == 2) SofiWin3xProgramInfoVideoActive = SofiWin3xChibiVideo.PlayAction(L"05_program_manager_informacion.mp4");
								if (group == 1) SofiWin3xGamesVideoActive = SofiWin3xChibiVideo.PlayAction(L"11_program_manager_juegos.mp4");
									SofiWin3xGroupMinimized[group]=false;
									SofiWin3xGroupApplyPosition[group]=true;
								}
							ImGui::EndPopup();
						}
						ImGui::SetNextWindowPos(ImVec2(helpMenuMin.x,helpMenuMax.y-SofiWin3xPopupSlideOffset("pm-help",ImGui::IsPopupOpen("##Win3xHelpPopup"))),ImGuiCond_Always);
						if(ImGui::BeginPopup("##Win3xHelpPopup"))
						{
							ImGui::SetWindowFontScale(menuBaseSize>0.0f ? menuRoleSize/menuBaseSize : 1.0f);
							if(ImGui::MenuItem(SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? "About" : "Acerca de"))) { SofiPlaySystemSound("ENTER"); win3xAboutRequested=true; }
							ImGui::EndPopup();
						}
						if(win3xAboutRequested) ImGui::OpenPopup("##Win3xAboutPopup");
						if(ImGui::BeginPopupModal("##Win3xAboutPopup",NULL,ImGuiWindowFlags_AlwaysAutoResize))
						{
							ImGui::TextUnformatted(SofiWin3xMaybeUppercaseText(SofiIsEnglish() ? "ABOUT SOFIA SPACE" : "ACERCA DE SOFIA SPACE"));
							ImGui::Separator();
							ImGui::TextUnformatted(SofiIsEnglish() ? "More information coming soon." : "Más información próximamente.");
							ImGui::Spacing();
							if(ImGui::Button(SofiIsEnglish() ? "CLOSE" : "CERRAR",ImVec2(120.0f,30.0f))) { SofiPlaySystemSound("ENTER"); ImGui::CloseCurrentPopup(); }
							ImGui::EndPopup();
						}
						ImGui::SetWindowFontScale(1.0f);
						if(menuRoleFont) ImGui::PopFont();
						ImGui::PopStyleColor(6);
						ImGui::PopStyleVar(4);
						const ImVec2 mn(end.x-58,p.y+7), mx(end.x-31,p.y+7);
						ImGui::SetCursorScreenPos(mn); ImGui::InvisibleButton("##Win3xMin",ImVec2(24,20)); bool doMin=ImGui::IsItemClicked(); const bool minDown=ImGui::IsItemActive();
						ImGui::SetCursorScreenPos(mx); ImGui::InvisibleButton("##Win3xMax",ImVec2(24,20)); bool doMax=ImGui::IsItemClicked(); const bool maxDown=ImGui::IsItemActive();
						auto control=[&](ImVec2 a,bool restore,bool down,bool minimize)
						{
							ImVec2 b(a.x+24,a.y+20);
							if(!down) d->AddRectFilled(ImVec2(a.x+2,a.y+2),ImVec2(b.x+2,b.y+2),dark);
							d->AddRectFilled(a,b,gray);
							if(down)
							{
								d->AddLine(a,ImVec2(b.x,a.y),dark); d->AddLine(a,ImVec2(a.x,b.y),dark);
								d->AddLine(ImVec2(a.x,b.y),b,white); d->AddLine(ImVec2(b.x,a.y),b,white);
							}
							else
							{
								d->AddLine(a,ImVec2(b.x,a.y),white); d->AddLine(a,ImVec2(a.x,b.y),white);
								d->AddLine(ImVec2(a.x,b.y),b,dark); d->AddLine(ImVec2(b.x,a.y),b,dark);
							}
							if(restore){d->AddTriangleFilled(ImVec2(a.x+6,a.y+6),ImVec2(a.x+18,a.y+6),ImVec2(a.x+12,a.y+2),dark);d->AddTriangleFilled(ImVec2(a.x+6,a.y+14),ImVec2(a.x+18,a.y+14),ImVec2(a.x+12,a.y+18),dark);}
							else if(minimize)d->AddTriangleFilled(ImVec2(a.x+6,a.y+7),ImVec2(a.x+18,a.y+7),ImVec2(a.x+12,a.y+15),dark);
							else d->AddTriangleFilled(ImVec2(a.x+6,a.y+13),ImVec2(a.x+18,a.y+13),ImVec2(a.x+12,a.y+5),dark);
						};
						control(mn,false,minDown,true); control(mx,maximized,maxDown,false);
						if(doMin)
						{
							SofiPlaySystemSound("SELECT");
							pmAnimationMode=2; pmAnimationTime=0.0f;
							pmAnimationStartPos=p; pmAnimationStartSize=z;
							pmAnimationTargetPos=ImVec2(12.0f,display.y-40.0f);
							pmAnimationTargetSize=ImVec2(245.0f,30.0f);
						}
						if(doMax)
						{
							SofiPlaySystemSound("SELECT");
							if(!maximized) { restoredSize=z; restoredPos=p; }
							else windowPos=restoredPos;
							maximized=!maximized;
							pmAnimationMode=4; pmAnimationTime=0.0f;
							pmAnimationStartPos=p; pmAnimationStartSize=z;
							const float os2WorkTop = SofiIsOS2Skin(SofiSkinSelection) ? SofiOS2WorkAreaTop(display) : 4.0f;
							pmAnimationTargetPos=maximized ? ImVec2(4.0f,os2WorkTop) : restoredPos;
							pmAnimationTargetSize=maximized ? ImVec2(display.x-8.0f,display.y-os2WorkTop-4.0f) : restoredSize;
							applyWindowSize=false;
						}
						// Drag only from the title-bar area between the system and window controls.
						const ImVec2 dragMin(p.x+32,p.y+6), dragMax(end.x-61,p.y+29);
						ImGui::SetCursorScreenPos(dragMin);
						ImGui::InvisibleButton("##Win3xTitleDrag",ImVec2(dragMax.x-dragMin.x,dragMax.y-dragMin.y));
						if(!maximized && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
						{
							const ImVec2 delta=ImGui::GetIO().MouseDelta;
							windowPos=ImVec2(p.x+delta.x,p.y+delta.y);
							ImGui::SetWindowPos(windowPos);
						}
						// Classic minimized Program Manager groups, anchored to the lower-left workspace edge.
 						const char* groupNames[3] = { SofiIsEnglish() ? "MAIN" : "PRINCIPAL", SofiIsEnglish() ? "GAMES" : "JUEGOS", SofiIsEnglish() ? "HELP" : "AYUDA" };
						for (int group = 0; group < 3; ++group)
						{
							ZL_String groupIconStyle = ZL_Application::SettingsGet((std::string(SofiCurrentSkinSettingsPrefix()) + "icon_style").c_str());
							const char* groupStyle = groupIconStyle.c_str();
							if (!groupStyle[0]) groupStyle = "classic";
						const std::string groupSizeKey = std::string(SofiCurrentSkinSettingsPrefix()) + "icon_size_" + groupStyle;
							ZL_String groupSavedSize = ZL_Application::SettingsGet(groupSizeKey.c_str());
							float groupIconSize = groupSavedSize.c_str()[0] ? (float)atof(groupSavedSize.c_str()) : (!strcmp(groupStyle, "chibi") ? 72.0f : (!strcmp(groupStyle, "modern") ? 64.0f : 36.0f));
							if (groupIconSize < 36.0f || groupIconSize > 96.0f) groupIconSize = 36.0f;
							const float groupIconHeight = groupIconSize * 0.72f;
							const float groupCellWidth = ImMax(58.0f, groupIconSize + 12.0f);
							const float groupCellHeight = groupIconHeight + 30.0f;
							const float groupGap = 14.0f;
							const float groupTotalWidth = groupCellWidth * 3.0f + groupGap * 2.0f;
							const ImVec2 iconPos(p.x + 22.0f + group * (groupCellWidth + groupGap), end.y - groupCellHeight - 8.0f);
							ImGui::SetCursorScreenPos(iconPos);
							ImGui::InvisibleButton(group == 0 ? "##Win3xGroupMain" : (group == 1 ? "##Win3xGroupGames" : "##Win3xGroupInfo"), ImVec2(groupCellWidth, groupCellHeight));
							if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && selectedProgramGroup != group)
							{
								selectedProgramGroup = group;
								SofiPlaySystemSound("select");
							}
							if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
							{
								SofiPlaySystemSound("enter");
								SofiWin3xGroupOpen[group] = true;
									if (group == 2) SofiWin3xProgramInfoVideoActive = SofiWin3xChibiVideo.PlayAction(L"05_program_manager_informacion.mp4");
								if (group == 1) SofiWin3xGamesVideoActive = SofiWin3xChibiVideo.PlayAction(L"11_program_manager_juegos.mp4");
								SofiWin3xGroupMinimized[group] = false;
								SofiWin3xGroupApplyPosition[group] = true;
								if (minimizeOnUse)
								{
									ImGuiWindow* pmWindow = ImGui::FindWindowByName("##Win3xProgramManager");
									pmAnimationMode = 2;
									pmAnimationTime = 0.0f;
									pmAnimationStartPos = pmWindow ? pmWindow->Pos : windowPos;
									pmAnimationStartSize = pmWindow ? pmWindow->Size : restoredSize;
									pmAnimationTargetPos = ImVec2(12.0f,display.y-40.0f);
									pmAnimationTargetSize = ImVec2(245.0f,30.0f);
								}
							}
							const ImU32 iconGray = IM_COL32(192,192,192,255), iconDark = IM_COL32(64,64,64,255);
							const ImVec2 a(iconPos.x + (groupCellWidth - groupIconSize) * 0.5f, iconPos.y + 1.0f), b(a.x + groupIconSize, a.y + groupIconHeight);
							const unsigned int groupIconTexture = SofiWin3xLoadCustomIconTexture(11 + group);
							if (groupIconTexture)
								d->AddImage((ImTextureID)(intptr_t)groupIconTexture, a, b);
							else
							{
							d->AddRectFilled(a, b, iconGray);
							d->AddRect(a, b, iconDark);
							if (selectedProgramGroup == group) d->AddRect(iconPos, ImVec2(iconPos.x + groupCellWidth, iconPos.y + groupCellHeight), IM_COL32(0,0,128,255), 0.0f, 0, 1.0f);
							d->AddLine(ImVec2(a.x+1,a.y+1), ImVec2(b.x-1,a.y+1), white);
							d->AddLine(ImVec2(a.x+1,a.y+1), ImVec2(a.x+1,b.y-1), white);
							d->AddLine(ImVec2(a.x+1,b.y-1), ImVec2(b.x-1,b.y-1), iconDark);
							d->AddRectFilled(ImVec2(a.x+3,a.y+3), ImVec2(b.x-3,a.y+9), blue);
							for (int mini = 0; mini < 6; ++mini)
							{
								const float mx = a.x + 7.0f + (mini % 3) * 11.0f;
								const float my = a.y + 13.0f + (mini / 3) * 9.0f;
								d->AddRectFilled(ImVec2(mx,my), ImVec2(mx+7.0f,my+6.0f), IM_COL32(255,255,255,255));
								d->AddRect(ImVec2(mx,my), ImVec2(mx+7.0f,my+6.0f), iconDark);
								d->AddRectFilled(ImVec2(mx+1.0f,my+1.0f), ImVec2(mx+6.0f,my+2.5f), mini % 2 ? IM_COL32(0,0,128,255) : IM_COL32(0,128,0,255));
							}
							}
							const ImVec2 labelSize = SofiWin3xRoleTextSize(SOFI_WIN3X_FONT_GROUP, groupNames[group]);
							SofiWin3xDrawRoleText(d, SOFI_WIN3X_FONT_GROUP, ImVec2(iconPos.x + (groupCellWidth-labelSize.x)*0.5f, iconPos.y+groupIconHeight+6.0f), IM_COL32(0,0,0,255), groupNames[group]);
						}
						if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
						{
							selectedProgramGroup = -1;
							SofiLauncherSelectedProfileId.clear();
							SofiLauncherCardSelected = false;
						}


					}
					ImGui::End();

					// State owned only by the Win3x INFORMATION group and its child windows.
					static int win3xInformationShortcutSelected = -1;
					static bool win3xInformationDetailsOpen = false;
					static bool win3xAboutReadmeOpen = false;
					static bool win3xSolitaireOpen = false;
					static bool win3xMinesweeperOpen = false;
					// MAIN, GAMES and INFO are the first instances of the reusable SOFI Win3x window system.
					for (int group = 0; group < 3; ++group)
					{
						const char* windowId = group == 0 ? "##Win3xMainGroupWindow" : (group == 1 ? "##Win3xGamesGroupWindow" : "##Win3xInfoGroupWindow");
						const ImVec2 initialPos(display.x * 0.5f - 260.0f + group * 36.0f, display.y * 0.5f - 180.0f + group * 30.0f);
						if (!SofiWin3xGroupGeometryInitialized[group])
						{
							const std::string keyX = (SofiIsOS2Skin(SofiSkinSelection) ? "winos2_group_" : "win3x_group_") + std::to_string(group) + "_x";
							const std::string keyY = (SofiIsOS2Skin(SofiSkinSelection) ? "winos2_group_" : "win3x_group_") + std::to_string(group) + "_y";
							ZL_String savedX = ZL_Application::SettingsGet(keyX.c_str());
							ZL_String savedY = ZL_Application::SettingsGet(keyY.c_str());
							if (savedX.c_str()[0] && savedY.c_str()[0])
								SofiWin3xGroupRestoredPos[group] = ImVec2((float)atof(savedX.c_str()), (float)atof(savedY.c_str()));
							else
								SofiWin3xGroupRestoredPos[group] = initialPos;
							ImGui::SetNextWindowPos(SofiWin3xGroupRestoredPos[group], ImGuiCond_Always);
							ImGui::SetNextWindowSize(SofiWin3xGroupRestoredSize[group], ImGuiCond_Always);
							SofiWin3xGroupGeometryInitialized[group] = true;
						}

						// The minimized group icon lives inside Program Manager. Animate
						// between that desktop icon and the group's saved window geometry.
						ImVec2 iconPos(20.0f + group * 82.0f, display.y - 80.0f);
						if (ImGuiWindow* programManager = ImGui::FindWindowByName("##Win3xProgramManager"))
							iconPos = ImVec2(programManager->Pos.x + 22.0f + group * 82.0f,
								programManager->Pos.y + programManager->Size.y - 77.0f);
						const ImVec2 iconSize(58.0f, 66.0f);
						int& animationMode = SofiCurrentWin3xSession().groupAnimationMode[group];
						float& animationTime = SofiCurrentWin3xSession().groupAnimationTime[group];
						auto beginGroupAnimation = [&](int mode, const ImVec2& fromPos, const ImVec2& fromSize,
							const ImVec2& toPos, const ImVec2& toSize)
						{
							animationMode = mode;
							animationTime = 0.0f;
							SofiCurrentWin3xSession().groupAnimationStartPos[group] = fromPos;
							SofiCurrentWin3xSession().groupAnimationStartSize[group] = fromSize;
							SofiCurrentWin3xSession().groupAnimationTargetPos[group] = toPos;
							SofiCurrentWin3xSession().groupAnimationTargetSize[group] = toSize;
						};

						if (SofiWin3xGroupOpen[group] && !SofiCurrentWin3xSession().groupAnimationWasOpen[group] && animationMode == 0)
							beginGroupAnimation(1, iconPos, iconSize, SofiWin3xGroupRestoredPos[group], SofiWin3xGroupRestoredSize[group]);
						else if (!SofiWin3xGroupOpen[group] && SofiCurrentWin3xSession().groupAnimationWasOpen[group] && animationMode == 0)
							beginGroupAnimation(3, SofiWin3xGroupRestoredPos[group], SofiWin3xGroupRestoredSize[group], iconPos, iconSize);

						if (SofiWin3xGroupMinimized[group] && !SofiCurrentWin3xSession().groupAnimationWasMinimized[group] && animationMode == 0)
							beginGroupAnimation(2, SofiWin3xGroupRestoredPos[group], SofiWin3xGroupRestoredSize[group], iconPos, iconSize);
						else if (!SofiWin3xGroupMinimized[group] && SofiCurrentWin3xSession().groupAnimationWasMinimized[group] && animationMode == 0 && SofiWin3xGroupOpen[group])
							beginGroupAnimation(1, iconPos, iconSize, SofiWin3xGroupRestoredPos[group], SofiWin3xGroupRestoredSize[group]);

						SofiCurrentWin3xSession().groupAnimationWasOpen[group] = SofiWin3xGroupOpen[group];
						SofiCurrentWin3xSession().groupAnimationWasMinimized[group] = SofiWin3xGroupMinimized[group];
						if ((!SofiWin3xGroupOpen[group] && animationMode != 3) ||
							(SofiWin3xGroupMinimized[group] && animationMode != 2 && animationMode != 1))
							continue;
						if (SofiWin3xGroupMaximized[group])
						{
							const float os2WorkTop = SofiIsOS2Skin(SofiSkinSelection) ? SofiOS2WorkAreaTop(display) : 4.0f;
							ImGui::SetNextWindowPos(ImVec2(4.0f,os2WorkTop), ImGuiCond_Always);
							ImGui::SetNextWindowSize(ImVec2(display.x-8.0f,display.y-os2WorkTop-4.0f), ImGuiCond_Always);
						}
						else if (SofiWin3xGroupApplyGeometry[group])
						{
							ImGui::SetNextWindowPos(SofiWin3xGroupRestoredPos[group], ImGuiCond_Always);
							ImGui::SetNextWindowSize(SofiWin3xGroupRestoredSize[group], ImGuiCond_Always);
							SofiWin3xGroupApplyGeometry[group] = false;
						}
						if (SofiWin3xGroupApplyPosition[group] && !SofiWin3xGroupMaximized[group])
						{
							ImGui::SetNextWindowPos(SofiWin3xGroupRestoredPos[group], ImGuiCond_Always);
							SofiWin3xGroupApplyPosition[group] = false;
						}

						// Smooth, time-based geometry transitions. No alpha fades or
						// changes to the saved/restored window dimensions.
						const int groupAnimationModeThisFrame = animationMode;
						const bool groupGeometryAnimationFrame = animationMode != 0;
						if (animationMode != 0)
						{
							animationTime += ImGui::GetIO().DeltaTime;
							const float linear = ImMin(animationTime / 0.24f, 1.0f);
							const float eased = linear * linear * (3.0f - 2.0f * linear);
							const ImVec2 fromPos = SofiCurrentWin3xSession().groupAnimationStartPos[group];
							const ImVec2 fromSize = SofiCurrentWin3xSession().groupAnimationStartSize[group];
							const ImVec2 toPos = SofiCurrentWin3xSession().groupAnimationTargetPos[group];
							const ImVec2 toSize = SofiCurrentWin3xSession().groupAnimationTargetSize[group];
							const ImVec2 animatedPos(fromPos.x + (toPos.x - fromPos.x) * eased,
								fromPos.y + (toPos.y - fromPos.y) * eased);
							const ImVec2 animatedSize(fromSize.x + (toSize.x - fromSize.x) * eased,
								fromSize.y + (toSize.y - fromSize.y) * eased);
							ImGui::SetNextWindowPos(animatedPos, ImGuiCond_Always);
							ImGui::SetNextWindowSize(animatedSize, ImGuiCond_Always);
							if (linear >= 1.0f)
							{
								const int completedMode = animationMode;
								animationMode = 0;
								animationTime = 0.0f;
								if (completedMode == 2) SofiWin3xGroupMinimized[group] = true;
								else if (completedMode == 3)
								{
									SofiWin3xGroupOpen[group] = false;
									SofiWin3xGroupMinimized[group] = false;
								}
							}
						}

						const bool groupIconTransition = groupAnimationModeThisFrame == 1 ||
							groupAnimationModeThisFrame == 2 || groupAnimationModeThisFrame == 3;
						ImGui::SetNextWindowSizeConstraints(groupIconTransition ? iconSize : ImVec2(360.0f,240.0f),
							ImVec2(FLT_MAX,FLT_MAX));
						ImGuiWindowFlags groupFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
							ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
						if (SofiWin3xGroupMaximized[group] || groupGeometryAnimationFrame)
							groupFlags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
						ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0.0f,0.0f));
						ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(255,255,255,255));
						const char* groupTitle = group == 0 ? (SofiIsEnglish() ? "Main" : "Principal") : (group == 1 ? (SofiIsEnglish() ? "GAMES" : "JUEGOS") : (SofiIsEnglish() ? "HELP" : "AYUDA"));
						if (ImGui::Begin(windowId,NULL,groupFlags))
						{
							const ImVec2 wp = ImGui::GetWindowPos();
							const ImVec2 ws = ImGui::GetWindowSize();
							if (group != 1 && ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
							{
								SofiLauncherSelectedProfileId.clear();
								SofiLauncherCardSelected = false;
							}
							if (!SofiWin3xGroupMaximized[group] && !groupGeometryAnimationFrame)
							{
								if (wp.x != SofiWin3xGroupRestoredPos[group].x || wp.y != SofiWin3xGroupRestoredPos[group].y)
								{
									SofiWin3xGroupRestoredPos[group] = wp;
									const std::string keyX = (SofiIsOS2Skin(SofiSkinSelection) ? "winos2_group_" : "win3x_group_") + std::to_string(group) + "_x";
									const std::string keyY = (SofiIsOS2Skin(SofiSkinSelection) ? "winos2_group_" : "win3x_group_") + std::to_string(group) + "_y";
									ZL_Application::SettingsSet(keyX.c_str(), std::to_string(wp.x).c_str());
									ZL_Application::SettingsSet(keyY.c_str(), std::to_string(wp.y).c_str());
									DirtySettings();
								}
								SofiWin3xGroupRestoredSize[group] = ws;
							}
							bool minimizeRequested = false;
							bool maximizeRequested = false;
							bool closeRequested = false;
							SofiWin3xDrawWindowChrome(groupTitle,groupTitle,SofiWin3xGroupMaximized[group],
								minimizeRequested,maximizeRequested,closeRequested,true,true);
							if (minimizeRequested)
								SofiWin3xGroupMinimized[group] = true;
							if (maximizeRequested)
							{
								if (!SofiWin3xGroupMaximized[group])
								{
									SofiWin3xGroupRestoredPos[group] = wp;
									SofiWin3xGroupRestoredSize[group] = ws;
								}
								SofiWin3xGroupMaximized[group] = !SofiWin3xGroupMaximized[group];
								SofiWin3xGroupApplyGeometry[group] = false;
								const float os2WorkTop = SofiIsOS2Skin(SofiSkinSelection) ? SofiOS2WorkAreaTop(display) : 4.0f;
								beginGroupAnimation(4, wp, ws,
									SofiWin3xGroupMaximized[group] ? ImVec2(4.0f, os2WorkTop) : SofiWin3xGroupRestoredPos[group],
									SofiWin3xGroupMaximized[group] ? ImVec2(display.x - 8.0f, display.y - os2WorkTop - 4.0f) : SofiWin3xGroupRestoredSize[group]);
							}
							if (closeRequested)
							{
								SofiWin3xGroupOpen[group] = false;
								SofiWin3xGroupMinimized[group] = false;
							}
							if (group == 0)
							{
								ImDrawList* mainGroupDrawList = ImGui::GetWindowDrawList();
								const ImU32 mainSelectionBlue = IM_COL32(0,0,128,255);
								const ImU32 mainSelectedText = IM_COL32(255,255,255,255);
								const char* mainIconNames[11] = {SofiIsEnglish() ? "Control\npanel" : "Panel de\ncontrol","Audio","Video",SofiIsEnglish() ? "Input" : "Entrada","SOFI OSD","MS-DOS\nCommander",SofiIsEnglish() ? "Fonts" : "Fuentes",SofiIsEnglish() ? "Theme" : "Tema",SofiIsEnglish() ? "Backgrounds" : "Fondos",SofiIsEnglish() ? "Icons" : "Iconos",SofiIsEnglish() ? "System sounds" : "Sonidos"};
								// Main uses the same automatic grid principle as Games. Keep the
								// requested first-row order without storing per-icon coordinates.
								const int mainIconDisplayOrder[11] = {0, 2, 1, 4, 3, 5, 6, 7, 8, 9, 10};
								ZL_String desktopIconStyle = ZL_Application::SettingsGet(SofiIsOS2Skin(SofiSkinSelection) ? "winos2_icon_style" : "win3x_icon_style");
								const char* desktopStyle = desktopIconStyle.c_str();
								if (!desktopStyle[0]) desktopStyle = "classic";
								const char* desktopSizeKey = SofiIsOS2Skin(SofiSkinSelection) ? (!strcmp(desktopStyle, "modern") ? "winos2_icon_size_modern" : (!strcmp(desktopStyle, "chibi") ? "winos2_icon_size_chibi" : "winos2_icon_size_classic")) : (!strcmp(desktopStyle, "modern") ? "win3x_icon_size_modern" : (!strcmp(desktopStyle, "chibi") ? "win3x_icon_size_chibi" : "win3x_icon_size_classic"));
								ZL_String savedDesktopIconSize = ZL_Application::SettingsGet(desktopSizeKey);
								if (savedDesktopIconSize.c_str()[0] != '\0') SofiCurrentWin3xIconDisplaySize() = (float)atof(savedDesktopIconSize.c_str());
								else SofiCurrentWin3xIconDisplaySize() = !strcmp(desktopStyle, "chibi") ? 72.0f : (!strcmp(desktopStyle, "modern") ? 64.0f : 36.0f);
								if (SofiCurrentWin3xIconDisplaySize() < 36.0f || SofiCurrentWin3xIconDisplaySize() > 96.0f) SofiCurrentWin3xIconDisplaySize() = 36.0f;
								const float iconSize = SofiCurrentWin3xIconDisplaySize();
								const float cellWidth = ImMax(76.0f, iconSize + 40.0f), cellHeight = iconSize + 52.0f;
								const float gapX = 12.0f, gapY = 12.0f;
								const float startX = wp.x + 22.0f, startY = wp.y + 58.0f;
								const float availableWidth = ws.x - 44.0f;
								int columns = (int)((availableWidth + gapX) / (cellWidth + gapX));
								if (columns < 1) columns = 1;
								for (int slot = 0; slot < 11; ++slot)
								{
									const int icon = mainIconDisplayOrder[slot];
									const int column = slot % columns;
									const int row = slot / columns;
									const ImVec2 iconPos(startX + column * (cellWidth + gapX), startY + row * (cellHeight + gapY));
									ImGui::SetCursorScreenPos(iconPos);
									ImGui::PushID(icon);
									ImGui::InvisibleButton("##Win3xMainProgramIcon", ImVec2(cellWidth, cellHeight));
									const bool hovered = ImGui::IsItemHovered();
									if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && SofiWin3xMainIconSelected != icon)
									{
										SofiWin3xMainIconSelected = icon;
										SofiPlaySystemSound("select");
									}
									SofiWin3xDrawMainProgramIcon(mainGroupDrawList, icon, ImVec2(iconPos.x + (cellWidth - iconSize) * 0.5f, iconPos.y + 3.0f));
									// MAIN labels keep their source casing. Typography's global uppercase
									// preference must not force this group into all-caps.
									const bool os2DesktopTypography=SofiIsOS2Skin(SofiSkinSelection);
									const std::string formattedMainIconName=os2DesktopTypography?SofiWinOS2FormatRoleText(SOFI_WIN3X_FONT_ICON,mainIconNames[icon]):std::string(mainIconNames[icon]);
									const char* displayedMainIconName=formattedMainIconName.c_str();
									ImFont* mainLabelFont=os2DesktopTypography?SofiWinOS2GetRoleFont(SOFI_WIN3X_FONT_ICON):SofiWin3xGetRoleFont(SOFI_WIN3X_FONT_ICON);
									const float mainLabelFontSize=os2DesktopTypography?SofiWinOS2Typography.roles[SOFI_WIN3X_FONT_ICON].size:SofiCurrentWin3xTypography().roles[SOFI_WIN3X_FONT_ICON].size;
									const ImVec2 labelSize=mainLabelFont?mainLabelFont->CalcTextSizeA(mainLabelFontSize,FLT_MAX,0.0f,displayedMainIconName):ImGui::CalcTextSize(displayedMainIconName);
									const ImVec2 labelPos(iconPos.x + (cellWidth - labelSize.x) * 0.5f, iconPos.y + iconSize + 21.0f);
									if (SofiWin3xMainIconSelected == icon)
										mainGroupDrawList->AddRectFilled(ImVec2(labelPos.x - 3, labelPos.y - 1), ImVec2(labelPos.x + labelSize.x + 3, labelPos.y + labelSize.y + 1), mainSelectionBlue);
									mainGroupDrawList->AddText(mainLabelFont ? mainLabelFont : ImGui::GetFont(), mainLabelFontSize,
										labelPos, SofiWin3xMainIconSelected == icon ? mainSelectedText : IM_COL32(0,0,0,255), displayedMainIconName);
									if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
									{
										SofiPlaySystemSound("enter");
										SofiWin3xMarkMainIconLaunch(ImVec2(iconPos.x + 16.0f, iconPos.y + 8.0f));
										switch (icon)
										{
											case 0:
								if (SofiIsOS2Skin(SofiSkinSelection)) SofiToggleMainPanel(SofiCorePanelOpen);
								else SofiToggleCorePanel();
								break;
											case 1: SofiToggleMainPanel(SofiAudioPanelOpen); break;
											case 2:
								if (SofiIsOS2Skin(SofiSkinSelection)) SofiToggleMainPanel(SofiVideoPanelOpen);
								else SofiWin3xTestPanelVOpen = true;
								break;
											case 3: SofiToggleMainPanel(SofiInputPanelOpen); break;
											case 4:
								if (SofiIsOS2Skin(SofiSkinSelection)) SofiToggleMainPanel(SofiOSDPanelOpen);
								else SofiWin3xMaquetaOSDOpen = true;
								break;
											case 5:
												if (!SofiCommanderOpen || SofiCommanderMinimized)
												{
													SofiCommanderOpen = true; SofiCommanderMinimized = false;
													SofiCommanderFocusRequested = true; SofiCommanderApplyMinimized = true;
													SofiCommanderApplyGeometry = (SofiActiveCommanderMaximized || SofiActiveCommanderRestoreSize.x > 0.0f);
												}
												else SofiCommanderFocusRequested = true;
												break;
											case 6:
												if (SofiIsOS2Skin(SofiSkinSelection))
												{
													if (!SofiWinOS2Session.fontsPanelOpen) SofiWinOS2BeginTypographyEdit();
													SofiWinOS2Session.fontsPanelOpen = true;
												}
												else
												{
													if (!SofiWin3xFontsPanelOpen) SofiWin3xBeginTypographyEdit();
													SofiWin3xFontsPanelOpen = true;
													if (SofiIsWin3xSkin(SofiSkinSelection)) SofiWin3xFontsVideoActive = SofiWin3xChibiVideo.PlayAction(L"03_fuentes.mp4");
												}
												break;
											case 7:
												if (SofiIsOS2Skin(SofiSkinSelection))
													SofiWinOS2Session.themePanelOpen = true;
												else
												{
													SofiActiveThemePendingSkin = SofiSkinSelection == 2 ? 2 : (SofiSkinSelection == 4 ? 4 : 0);
													SofiActiveThemePanelOpen = true;
													if (SofiIsWin3xSkin(SofiSkinSelection)) SofiWin3xThemeVideoActive = SofiWin3xChibiVideo.PlayAction(L"01_temas.mp4");
												}
												break;
											case 8: SofiActiveBackgroundsPanelOpen = true; break;
											case 9:
												SofiActiveIconsPanelOpen = true;
												if (SofiIsWin3xSkin(SofiSkinSelection)) SofiWin3xIconsVideoActive = SofiWin3xChibiVideo.PlayAction(L"10_iconos.mp4");
												break;
											case 10: SofiActiveSoundSelectorOpen = true; break;
																										
																					}
										if (minimizeOnUse) minimized = true;
									}
									ImGui::PopID();
								}
								if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
									SofiWin3xMainIconSelected = -1;
							}
							else if (group == 1)
							{
								// Win3x GAMES menu: reuse the existing library actions without changing other skins.
								ImDrawList* gamesDraw = ImGui::GetWindowDrawList();
								static char win3xNewGameName[128] = {};
								static bool win3xAddGameRequested = false;
								static std::string win3xPendingDeleteId;
								static bool win3xDeleteConfirmOpen = false;
								SofiGameProfileTemplate* selectedGame = SofiLauncherFindProfile(SofiLauncherSelectedProfileId);
								const ImVec2 gamesMenuPos(wp.x + 14.0f, wp.y + 32.0f);
								ImGui::SetCursorScreenPos(gamesMenuPos);
								const bool gamesFileClicked = ImGui::InvisibleButton("##Win3xGamesFileMenu", ImVec2(62.0f, 23.0f));
								const ImVec2 gamesFileMin = ImGui::GetItemRectMin(), gamesFileMax = ImGui::GetItemRectMax();
								ImGui::SetCursorScreenPos(ImVec2(wp.x + 80.0f, wp.y + 32.0f));
								const bool gamesEditClicked = ImGui::InvisibleButton("##Win3xGamesEditMenu", ImVec2(58.0f, 23.0f));
								const ImVec2 gamesEditMin = ImGui::GetItemRectMin(), gamesEditMax = ImGui::GetItemRectMax();
								ImGui::SetCursorScreenPos(ImVec2(wp.x + 148.0f, wp.y + 32.0f));
								const bool gamesConfigClicked = ImGui::InvisibleButton("##Win3xGamesConfigMenu", ImVec2(88.0f, 23.0f));
								const ImVec2 gamesConfigMin = ImGui::GetItemRectMin(), gamesConfigMax = ImGui::GetItemRectMax();
								if (gamesFileClicked) SofiPlaySystemSound("SELECT");
								if (gamesFileClicked) ImGui::OpenPopup("##Win3xGamesFilePopup");
								if (gamesEditClicked) SofiPlaySystemSound("SELECT");
								if (gamesEditClicked) ImGui::OpenPopup("##Win3xGamesEditPopup");
								if (gamesConfigClicked) SofiPlaySystemSound("SELECT");
								if (gamesConfigClicked) ImGui::OpenPopup("##Win3xGamesConfigPopup");
								const bool gamesFileActive = ImGui::IsPopupOpen("##Win3xGamesFilePopup");
								const bool gamesEditActive = ImGui::IsPopupOpen("##Win3xGamesEditPopup");
								const bool gamesConfigActive = ImGui::IsPopupOpen("##Win3xGamesConfigPopup");
								const ImU32 gamesMenuBlue = IM_COL32(0, 0, 128, 255);
								if (gamesFileActive) gamesDraw->AddRectFilled(gamesFileMin, gamesFileMax, gamesMenuBlue);
								if (gamesEditActive) gamesDraw->AddRectFilled(gamesEditMin, gamesEditMax, gamesMenuBlue);
								if (gamesConfigActive) gamesDraw->AddRectFilled(gamesConfigMin, gamesConfigMax, gamesMenuBlue);
								SofiWin3xDrawRoleText(gamesDraw, SOFI_WIN3X_FONT_MENU, ImVec2(wp.x + 20.0f, wp.y + 36.0f), gamesFileActive ? IM_COL32(255,255,255,255) : IM_COL32(0,0,0,255), SofiIsEnglish() ? "File" : "Archivo");
								SofiWin3xDrawRoleText(gamesDraw, SOFI_WIN3X_FONT_MENU, ImVec2(wp.x + 86.0f, wp.y + 36.0f), gamesEditActive ? IM_COL32(255,255,255,255) : IM_COL32(0,0,0,255), SofiIsEnglish() ? "Edit" : "Editar");
								SofiWin3xDrawRoleText(gamesDraw, SOFI_WIN3X_FONT_MENU, ImVec2(wp.x + 154.0f, wp.y + 36.0f), gamesConfigActive ? IM_COL32(255,255,255,255) : IM_COL32(0,0,0,255), SofiIsEnglish() ? "Configure" : "Configurar");
								// Classic Windows 3.x drop-down: square white panel, black frame,
								// raised top/left edges and a restrained dark lower/right edge.
								ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 0.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 5.0f));
								ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 1.0f));
								ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 0.35f);
								ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
								ImGui::PushStyleColor(ImGuiCol_BorderShadow, IM_COL32(64,64,64,180));
								ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
								ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0,0,128,255));
								ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0,0,128,255));
								ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,96,255));
								ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128,128,128,255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(242,242,242,255));
								ImGui::SetNextWindowPos(ImVec2(gamesFileMin.x, gamesFileMax.y - SofiWin3xPopupSlideOffset("games-file", ImGui::IsPopupOpen("##Win3xGamesFilePopup"))), ImGuiCond_Always);
								if (ImGui::BeginPopup("##Win3xGamesFilePopup"))
								{
									ImDrawList* gamesPopupDraw = ImGui::GetWindowDrawList();
									const ImVec2 gamesPopupMin = ImGui::GetWindowPos();
									const ImVec2 gamesPopupMax(gamesPopupMin.x + ImGui::GetWindowSize().x, gamesPopupMin.y + ImGui::GetWindowSize().y);
									gamesPopupDraw->AddRect(gamesPopupMin, gamesPopupMax, IM_COL32(0,0,0,255));
									gamesPopupDraw->AddLine(ImVec2(gamesPopupMin.x + 1.0f, gamesPopupMin.y + 1.0f), ImVec2(gamesPopupMax.x - 2.0f, gamesPopupMin.y + 1.0f), IM_COL32(255,255,255,255));
									gamesPopupDraw->AddLine(ImVec2(gamesPopupMin.x + 1.0f, gamesPopupMin.y + 1.0f), ImVec2(gamesPopupMin.x + 1.0f, gamesPopupMax.y - 2.0f), IM_COL32(255,255,255,255));
									gamesPopupDraw->AddLine(ImVec2(gamesPopupMin.x + 1.0f, gamesPopupMax.y - 2.0f), ImVec2(gamesPopupMax.x - 2.0f, gamesPopupMax.y - 2.0f), IM_COL32(96,96,96,255));
									gamesPopupDraw->AddLine(ImVec2(gamesPopupMax.x - 2.0f, gamesPopupMin.y + 1.0f), ImVec2(gamesPopupMax.x - 2.0f, gamesPopupMax.y - 2.0f), IM_COL32(96,96,96,255));
																		const bool addGameMenuSelected = ImGui::MenuItem(SofiIsEnglish() ? "Add Game" : "Agregar juego");
									SofiWin3xSoundItemFeedback(addGameMenuSelected);
									if (addGameMenuSelected)
									{
										win3xNewGameName[0] = 0;
										win3xAddGameRequested = true;
									}
									const bool deleteGameMenuSelected = ImGui::MenuItem(SofiIsEnglish() ? "Delete Game" : "Eliminar juego", NULL, false, SofiLauncherCardSelected && selectedGame != NULL);
									SofiWin3xSoundItemFeedback(deleteGameMenuSelected);
									if (deleteGameMenuSelected)
									{
										win3xPendingDeleteId = SofiLauncherSelectedProfileId;
										win3xDeleteConfirmOpen = true;
									}
									ImGui::Separator();
									const bool exitGamesMenuSelected = ImGui::MenuItem(SofiIsEnglish() ? "Exit" : "Salir");
									SofiWin3xSoundItemFeedback(exitGamesMenuSelected);
									if (exitGamesMenuSelected)
									{
										SofiWin3xGroupOpen[group] = false;
										SofiWin3xGroupMinimized[group] = false;
									}
									ImGui::EndPopup();
								}
								ImGui::SetNextWindowPos(ImVec2(gamesEditMin.x, gamesEditMax.y - SofiWin3xPopupSlideOffset("games-edit", ImGui::IsPopupOpen("##Win3xGamesEditPopup"))), ImGuiCond_Always);
								if (ImGui::BeginPopup("##Win3xGamesEditPopup"))
								{
									const bool addExeMenuSelected = ImGui::MenuItem(SofiIsEnglish() ? "Add executable..." : "Agregar ejecutable...", NULL, false, SofiLauncherCardSelected && selectedGame != NULL);
									SofiWin3xSoundItemFeedback(addExeMenuSelected);
									if (addExeMenuSelected)
									{
										SofiLauncherExePath = selectedGame->exePath;
										if (SofiLauncherSelectExe())
										{
											selectedGame->exePath = SofiLauncherExePath;
											SofiLauncherSelectedProfileId = selectedGame->Id();
											SofiLauncherSaveProfileLibraryEntry(*selectedGame);
										}
									}
									const bool addSetupMenuSelected = ImGui::MenuItem(SofiIsEnglish() ? "Add SETUP..." : "Agregar SETUP...", NULL, false, SofiLauncherCardSelected && selectedGame != NULL);
									SofiWin3xSoundItemFeedback(addSetupMenuSelected);
									if (addSetupMenuSelected)
									{
										SofiLauncherSetupPath = selectedGame->setupPath;
										if (SofiLauncherSelectSetup())
										{
											selectedGame->setupPath = SofiLauncherSetupPath;
											SofiLauncherSelectedProfileId = selectedGame->Id();
											SofiLauncherSaveProfileLibraryEntry(*selectedGame);
										}
									}
									ImGui::EndPopup();
								}
								ImGui::SetNextWindowPos(ImVec2(gamesConfigMin.x, gamesConfigMax.y - SofiWin3xPopupSlideOffset("games-config", ImGui::IsPopupOpen("##Win3xGamesConfigPopup"))), ImGuiCond_Always);
								if (ImGui::BeginPopup("##Win3xGamesConfigPopup"))
								{
									const bool configureGameMenuSelected = ImGui::MenuItem(SofiIsEnglish() ? "Configure game..." : "Configurar juego...", NULL, false, SofiLauncherCardSelected && selectedGame != NULL && !selectedGame->exePath.empty());
									SofiWin3xSoundItemFeedback(configureGameMenuSelected);
									if (configureGameMenuSelected)
									{
										SofiLauncherSelectedProfileId = selectedGame->Id();
										SofiLauncherExePath = selectedGame->exePath;
										SofiLauncherSetupPath = selectedGame->setupPath;
										SofiLauncherImagePath = selectedGame->imagePath;
										SofiLauncherPropertiesOpen = true;
									}
									ImGui::EndPopup();
								}
								ImGui::PopStyleColor(9);
								ImGui::PopStyleVar(6);
								if (win3xAddGameRequested) { ImGui::OpenPopup("###Win3xGamesAddGame"); win3xAddGameRequested = false; }
								ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
								ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 4.0f));
								ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 9.0f));
								ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
								ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(64,64,64,255));
								ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(0,0,128,255));
								ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, IM_COL32(128,128,128,255));
								ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
								ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
								ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
								ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(208,208,208,255));
								ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
								ImGui::PushStyleColor(ImGuiCol_BorderShadow, IM_COL32(64,64,64,160));
								ImGui::SetNextWindowSize(ImVec2(390.0f, 190.0f), ImGuiCond_Always);
				if (ImGui::BeginPopupModal(SofiIsEnglish() ? "Add Game###Win3xGamesAddGame" : "Agregar juego###Win3xGamesAddGame", NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar))
								{
									bool addMinimizeRequested = false, addMaximizeRequested = false, addCloseRequested = false;
									SofiWin3xDrawWindowChrome(SofiIsEnglish() ? "Add Game" : "Agregar juego", "Win3xGamesAddGameWindow", false, addMinimizeRequested, addMaximizeRequested, addCloseRequested);
									if (addCloseRequested) ImGui::CloseCurrentPopup();
									ImGui::SetCursorScreenPos(ImVec2(ImGui::GetWindowPos().x + 24.0f, ImGui::GetWindowPos().y + 48.0f));
									ImGui::TextUnformatted(SofiIsEnglish() ? "Game name" : "Nombre del juego");
									ImGui::SetNextItemWidth(300.0f);
									ImGui::InputText("##Win3xGamesNewName", win3xNewGameName, sizeof(win3xNewGameName));
									const bool validName = win3xNewGameName[0] != 0;
									if (!validName) ImGui::BeginDisabled();
									ImGui::SetCursorScreenPos(ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - 252.0f, ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - 42.0f));
									if (SofiWin3xDrawBeveledButton("##Win3xGamesCreate", SofiIsEnglish() ? "Create" : "Crear", ImVec2(110.0f, 26.0f)))
									{
										if (SofiLauncherCreateProfile(win3xNewGameName)) { win3xNewGameName[0] = 0; ImGui::CloseCurrentPopup(); }
										else SofiLauncherProfileStatus = SofiIsEnglish() ? "Could not save the game profile." : "No se pudo guardar el perfil del juego.";
									}
									if (!validName) ImGui::EndDisabled();
									ImGui::SameLine();
									if (SofiWin3xDrawBeveledButton("##Win3xGamesAddCancel", SofiIsEnglish() ? "Cancel" : "Cancelar", ImVec2(110.0f, 26.0f))) ImGui::CloseCurrentPopup();
									ImGui::EndPopup();
								}
								ImGui::PopStyleColor(14);
								ImGui::PopStyleVar(7);
								if (win3xDeleteConfirmOpen)
								{
									ImGui::OpenPopup("###Win3xGamesDeleteConfirm");
									win3xDeleteConfirmOpen = false;
								}
								ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
								ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
								ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 4.0f));
								ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 9.0f));
								ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
								ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(64,64,64,255));
								ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(0,0,128,255));
								ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, IM_COL32(128,128,128,255));
								ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
								ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
								ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
								ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(208,208,208,255));
								ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
								ImGui::PushStyleColor(ImGuiCol_BorderShadow, IM_COL32(64,64,64,160));
								ImGui::SetNextWindowSize(ImVec2(390.0f, 160.0f), ImGuiCond_Always);
				if (ImGui::BeginPopupModal(SofiIsEnglish() ? "Delete Game###Win3xGamesDeleteConfirm" : "Eliminar juego###Win3xGamesDeleteConfirm", NULL, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar))
								{
									bool deleteMinimizeRequested = false, deleteMaximizeRequested = false, deleteCloseRequested = false;
									SofiWin3xDrawWindowChrome(SofiIsEnglish() ? "Delete Game" : "Eliminar juego", "Win3xGamesDeleteWindow", false, deleteMinimizeRequested, deleteMaximizeRequested, deleteCloseRequested);
									if (deleteCloseRequested) { win3xPendingDeleteId.clear(); ImGui::CloseCurrentPopup(); }
									ImGui::SetCursorScreenPos(ImVec2(ImGui::GetWindowPos().x + 24.0f, ImGui::GetWindowPos().y + 48.0f));
									ImGui::TextUnformatted(SofiIsEnglish() ? "Delete the selected game?" : "¿Eliminar el juego seleccionado?");
									ImGui::SetCursorScreenPos(ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - 252.0f, ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - 42.0f));
									if (SofiWin3xDrawBeveledButton("##Win3xGamesDelete", SofiIsEnglish() ? "Delete" : "Eliminar", ImVec2(110.0f, 26.0f)))
									{
										if (SofiLauncherDeleteProfile(win3xPendingDeleteId))
											SofiPlaySystemSound("ENTER");
										else
											SofiPlaySystemSound("error");
										win3xPendingDeleteId.clear();
										ImGui::CloseCurrentPopup();
									}
									ImGui::SameLine();
									if (SofiWin3xDrawBeveledButton("##Win3xGamesDeleteCancel", SofiIsEnglish() ? "Cancel" : "Cancelar", ImVec2(110.0f, 26.0f))) { win3xPendingDeleteId.clear(); ImGui::CloseCurrentPopup(); }
									ImGui::EndPopup();
								}
								ImGui::PopStyleColor(14);
								ImGui::PopStyleVar(7);
								// Win3x GAMES: reuse the existing game library, but present each cover
								// at classic Program Manager icon scale. This branch is Win3x-only.
								ZL_String savedGameCoverSize = ZL_Application::SettingsGet("win3x_game_cover_size");
								float coverWidth = savedGameCoverSize.c_str()[0] ? (float)atof(savedGameCoverSize.c_str()) : 44.0f;
								if (coverWidth < 44.0f || coverWidth > 110.0f) coverWidth = 44.0f;
								const float coverHeight = coverWidth * (57.0f / 44.0f);
								const float cellWidth = ImMax(76.0f, coverWidth + 32.0f);
								// Match the classic Win3x Audio panel: white child viewport,
								// 20 px gray scrollbar, shown only when content overflows.
								ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 20.0f);
								ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
								ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(192,192,192,255));
								ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(128,128,128,255));
								ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(160,160,160,255));
								ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, IM_COL32(96,96,96,255));
								// Keep the scroll viewport inside the existing 3D window frame.
								const float gamesFrameInset = 7.2f;
								const float gamesScrollbarFrameGap = 2.4f;
								ImGui::SetCursorScreenPos(ImVec2(wp.x + gamesFrameInset, wp.y + 60.0f));
								const bool gamesContentVisible = ImGui::BeginChild("##Win3xGamesContent",
									ImVec2(ws.x - gamesFrameInset * 2.0f - gamesScrollbarFrameGap,
									ws.y - 60.0f - gamesFrameInset), false);
								gamesDraw = ImGui::GetWindowDrawList();
								const ImVec2 gamesViewportPos = ImGui::GetWindowPos();
								const ImVec2 gamesViewportSize = ImGui::GetWindowSize();
								const float gapX = 12.0f;
								const float gapY = 8.0f;
								const float startX = gamesViewportPos.x + 22.0f;
								const float startY = gamesViewportPos.y + 24.0f;
								const float availableWidth = gamesViewportSize.x - 44.0f;
								int columns = (int)((availableWidth + gapX) / (cellWidth + gapX));
								if (columns < 1) columns = 1;
								ImFont* gameNameFont = SofiWin3xGetRoleFont(SOFI_WIN3X_FONT_ICON);
								const float gameNameSize = SofiCurrentWin3xTypography().roles[SOFI_WIN3X_FONT_ICON].size;
								const float gameNameLineHeight = gameNameSize + 2.0f;
								std::vector<std::vector<std::string> > wrappedGameNames(SofiLauncherProfiles.size());
								std::vector<int> gameRowLineCounts((SofiLauncherProfiles.size() + (size_t)columns - 1) / (size_t)columns, 1);
								for (size_t i = 0; i < SofiLauncherProfiles.size(); ++i)
								{
									const std::string formattedName = SofiWin3xFormatRoleText(SOFI_WIN3X_FONT_ICON, SofiLauncherProfiles[i].Name().c_str());
									std::string currentLine, word;
									for (size_t ch = 0; ch <= formattedName.size(); ++ch)
									{
										const char c = ch < formattedName.size() ? formattedName[ch] : ' ';
										if (c != ' ') { word.push_back(c); continue; }
										if (word.empty()) continue;
										const std::string candidate = currentLine.empty() ? word : currentLine + " " + word;
										const float candidateWidth = gameNameFont ? gameNameFont->CalcTextSizeA(gameNameSize, FLT_MAX, 0.0f, candidate.c_str()).x : ImGui::CalcTextSize(candidate.c_str()).x;
										if (!currentLine.empty() && candidateWidth > cellWidth - 4.0f)
										{
											wrappedGameNames[i].push_back(currentLine);
											currentLine = word;
										}
										else currentLine = candidate;
										word.clear();
									}
									if (!currentLine.empty()) wrappedGameNames[i].push_back(currentLine);
									if (wrappedGameNames[i].empty()) wrappedGameNames[i].push_back("");
									const size_t row = i / (size_t)columns;
									gameRowLineCounts[row] = (std::max)(gameRowLineCounts[row], (int)wrappedGameNames[i].size());
								}
								std::vector<float> gameRowOffsets(gameRowLineCounts.size(), 0.0f);
								for (size_t row = 1; row < gameRowOffsets.size(); ++row)
									gameRowOffsets[row] = gameRowOffsets[row - 1] + coverHeight + 5.0f + gameRowLineCounts[row - 1] * gameNameLineHeight + gapY;
								bool gamesEntryClicked = false;
								for (size_t gameIndex = 0; gameIndex < SofiLauncherProfiles.size(); ++gameIndex)
								{
									SofiGameProfileTemplate& game = SofiLauncherProfiles[gameIndex];
									const int column = (int)(gameIndex % (size_t)columns);
									const int row = (int)(gameIndex / (size_t)columns);
									const float cellHeight = coverHeight + 5.0f + gameRowLineCounts[(size_t)row] * gameNameLineHeight;
									const ImVec2 cell(startX + column * (cellWidth + gapX), startY + gameRowOffsets[(size_t)row]);
									const ImVec2 imageMin(cell.x + (cellWidth-coverWidth)*0.5f, cell.y);
									const ImVec2 imageMax(imageMin.x + coverWidth, imageMin.y + coverHeight);
									const ImVec2 hitMax(cell.x + cellWidth, cell.y + cellHeight);
									ImGui::SetCursorScreenPos(cell);
									ImGui::PushID((int)gameIndex);
									ImGui::InvisibleButton("##Win3xGameEntry", ImVec2(cellWidth, cellHeight));
									const bool hovered = ImGui::IsItemHovered();
									const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
									SofiWin3xSoundItemFeedback(clicked);
									const bool doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
									const bool selected = SofiLauncherSelectedProfileId == game.Id();
									if (clicked)
									{
										gamesEntryClicked = true;
										SofiLauncherSelectedProfileId = game.Id();
										SofiLauncherCardSelected = true;
										SofiLauncherExePath = game.exePath;
										SofiLauncherSetupPath = game.setupPath;
										SofiLauncherImagePath = game.imagePath;
									}
									if (doubleClicked && !game.exePath.empty())
										SofiLauncherActivateProfile(game, false);
									if (selected)
										gamesDraw->AddRectFilled(ImVec2(cell.x-2.0f,cell.y-2.0f),ImVec2(hitMax.x+2.0f,hitMax.y),IM_COL32(0,0,128,255));
									if (!game.imagePath.empty())
									{
										const unsigned int texture = SofiLauncherLoadImageTexture(game.imagePath);
										if (texture) gamesDraw->AddImage((ImTextureID)(intptr_t)texture,imageMin,imageMax);
										else gamesDraw->AddRectFilled(imageMin,imageMax,IM_COL32(192,192,192,255));
									}
									else
									{
										gamesDraw->AddRectFilled(imageMin,imageMax,IM_COL32(192,192,192,255));
										gamesDraw->AddRect(imageMin,imageMax,IM_COL32(64,64,64,255));
									}
									for (size_t line = 0; line < wrappedGameNames[gameIndex].size(); ++line)
									{
										const std::string& label = wrappedGameNames[gameIndex][line];
										const float labelWidth = gameNameFont ? gameNameFont->CalcTextSizeA(gameNameSize, FLT_MAX, 0.0f, label.c_str()).x : ImGui::CalcTextSize(label.c_str()).x;
										const ImVec2 namePos(cell.x + (cellWidth-labelWidth)*0.5f, cell.y + coverHeight + 5.0f + line * gameNameLineHeight);
										gamesDraw->AddText(gameNameFont ? gameNameFont : ImGui::GetFont(), gameNameSize, namePos, selected ? IM_COL32(255,255,255,255) : IM_COL32(0,0,0,255), label.c_str());
									}
									ImGui::PopID();
								}
								const ImVec2 gamesMousePos = ImGui::GetIO().MousePos;
								const ImVec2 gamesContentMin = gamesViewportPos;
								const ImVec2 gamesContentMax(gamesViewportPos.x + gamesViewportSize.x, gamesViewportPos.y + gamesViewportSize.y);
								if (gamesContentVisible && ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !gamesEntryClicked &&
									gamesMousePos.x >= gamesContentMin.x && gamesMousePos.y >= gamesContentMin.y &&
									gamesMousePos.x < gamesContentMax.x && gamesMousePos.y < gamesContentMax.y)
								{
									SofiLauncherSelectedProfileId.clear();
									SofiLauncherCardSelected = false;
								}
								ImGui::EndChild();
								ImGui::PopStyleColor(5);
								ImGui::PopStyleVar();
							}
							else if (group == 2)
							{
								// Two classic Program Manager shortcuts, scoped to Win3x INFORMATION only.
								ImDrawList* infoGroupDraw = ImGui::GetWindowDrawList();
								const ImU32 selectionBlue = IM_COL32(0,0,128,255);
								const char* informationLabels[4] = {
									"Info",
									SofiIsEnglish() ? "About" : "Acerca de",
									SofiIsEnglish() ? "Solitaire" : "Solitario",
									SofiIsEnglish() ? "Minesweeper" : "Buscaminas"
								};
								ZL_String infoIconStyle = ZL_Application::SettingsGet((std::string(SofiCurrentSkinSettingsPrefix()) + "icon_style").c_str());
								const char* infoStyle = infoIconStyle.c_str();
								if (!infoStyle[0]) infoStyle = "classic";
								const std::string infoSizeKey = std::string(SofiCurrentSkinSettingsPrefix()) + "icon_size_" + infoStyle;
								ZL_String savedInfoIconSize = ZL_Application::SettingsGet(infoSizeKey.c_str());
								float infoIconSize = savedInfoIconSize.c_str()[0] ? (float)atof(savedInfoIconSize.c_str()) : (!strcmp(infoStyle, "chibi") ? 72.0f : (!strcmp(infoStyle, "modern") ? 64.0f : 36.0f));
								if (infoIconSize < 36.0f || infoIconSize > 96.0f) infoIconSize = 36.0f;
								const float infoCellWidth = ImMax(76.0f, infoIconSize + 40.0f);
								const float infoCellHeight = infoIconSize + 52.0f;
								const float infoGap = 12.0f;
								const float infoAvailableWidth = ws.x - 44.0f;
								int infoColumns = (int)((infoAvailableWidth + infoGap) / (infoCellWidth + infoGap));
								if (infoColumns < 1) infoColumns = 1;
								bool informationShortcutClicked = false;
								for (int shortcut = 0; shortcut < 4; ++shortcut)
								{
									const int column = shortcut % infoColumns;
									const int row = shortcut / infoColumns;
									const ImVec2 iconPos(wp.x + 22.0f + column * (infoCellWidth + infoGap), wp.y + 58.0f + row * (infoCellHeight + infoGap));
									ImGui::SetCursorScreenPos(iconPos);
									ImGui::PushID(220 + shortcut);
									ImGui::InvisibleButton("##Win3xInformationShortcut", ImVec2(infoCellWidth, infoCellHeight));
									const bool hovered = ImGui::IsItemHovered();
									const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
									const bool doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
									if (clicked)
									{
										win3xInformationShortcutSelected = shortcut;
										informationShortcutClicked = true;
									}
									if (doubleClicked)
									{
										SofiPlaySystemSound("ENTER");
										if (shortcut == 0) win3xInformationDetailsOpen = true;
										else if (shortcut == 1) win3xAboutReadmeOpen = true;
										else if (shortcut == 2) win3xSolitaireOpen = true;
										else win3xMinesweeperOpen = true;
									}
									else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
										SofiPlaySystemSound("SELECT");
									const float iconScale = infoIconSize / 40.0f;
									const ImVec2 iconMin(iconPos.x + (infoCellWidth - infoIconSize) * 0.5f, iconPos.y + 3.0f);
									const ImVec2 iconMax(iconMin.x + infoIconSize, iconMin.y + infoIconSize);
																		const unsigned int customInfoIcon = SofiWin3xLoadCustomIconTexture(14 + shortcut);
									if (customInfoIcon) infoGroupDraw->AddImage((ImTextureID)(intptr_t)customInfoIcon, iconMin, iconMax);
									else
									{
infoGroupDraw->AddRectFilled(iconMin, iconMax, IM_COL32(192,192,192,255));
									infoGroupDraw->AddRect(iconMin, iconMax, IM_COL32(0,0,0,255));
									infoGroupDraw->AddLine(ImVec2(iconMin.x+1.0f,iconMin.y+1.0f), ImVec2(iconMax.x-2.0f,iconMin.y+1.0f), IM_COL32(255,255,255,255));
									if (shortcut == 0)
									{
										infoGroupDraw->AddRectFilled(ImVec2(iconMin.x+5.0f,iconMin.y+5.0f), ImVec2(iconMax.x-5.0f,iconMax.y-5.0f), IM_COL32(0,0,128,255));
										SofiWin3xDrawRoleText(infoGroupDraw, SOFI_WIN3X_FONT_ICON, ImVec2(iconMin.x+16.0f,iconMin.y+7.0f), IM_COL32(255,255,255,255), "i");
									}
									else if (shortcut == 1)
									{
										infoGroupDraw->AddRectFilled(ImVec2(iconMin.x+7.0f,iconMin.y+5.0f), ImVec2(iconMax.x-7.0f,iconMax.y-5.0f), IM_COL32(255,255,255,255));
										infoGroupDraw->AddRectFilled(ImVec2(iconMin.x+7.0f,iconMin.y+5.0f), ImVec2(iconMax.x-7.0f,iconMin.y+12.0f), IM_COL32(0,0,128,255));
										infoGroupDraw->AddLine(ImVec2(iconMin.x+12.0f,iconMin.y+19.0f), ImVec2(iconMax.x-12.0f,iconMin.y+19.0f), IM_COL32(64,64,64,255));
										infoGroupDraw->AddLine(ImVec2(iconMin.x+12.0f,iconMin.y+26.0f), ImVec2(iconMax.x-12.0f,iconMin.y+26.0f), IM_COL32(64,64,64,255));
										infoGroupDraw->AddLine(ImVec2(iconMin.x+12.0f,iconMin.y+33.0f), ImVec2(iconMax.x-12.0f,iconMin.y+33.0f), IM_COL32(64,64,64,255));
									}
									else
									{
										infoGroupDraw->AddRectFilled(ImVec2(iconMin.x+8.0f,iconMin.y+8.0f),ImVec2(iconMin.x+26.0f,iconMin.y+34.0f),IM_COL32(255,255,255,255));
										infoGroupDraw->AddRect(ImVec2(iconMin.x+8.0f,iconMin.y+8.0f),ImVec2(iconMin.x+26.0f,iconMin.y+34.0f),IM_COL32(0,0,0,255));
										infoGroupDraw->AddRectFilled(ImVec2(iconMin.x+17.0f,iconMin.y+5.0f),ImVec2(iconMin.x+34.0f,iconMin.y+31.0f),IM_COL32(255,255,255,255));
										infoGroupDraw->AddRect(ImVec2(iconMin.x+17.0f,iconMin.y+5.0f),ImVec2(iconMin.x+34.0f,iconMin.y+31.0f),IM_COL32(0,0,0,255));
										SofiWin3xDrawRoleText(infoGroupDraw,SOFI_WIN3X_FONT_ICON,ImVec2(iconMin.x+20.0f,iconMin.y+8.0f),IM_COL32(180,0,0,255),"A");
									}
									}
const ImVec2 labelSize = SofiWin3xRoleTextSize(SOFI_WIN3X_FONT_ICON, informationLabels[shortcut]);
									const ImVec2 labelPos(iconPos.x + (infoCellWidth-labelSize.x)*0.5f, iconPos.y + infoIconSize + 21.0f);
									if (win3xInformationShortcutSelected == shortcut)
										infoGroupDraw->AddRectFilled(ImVec2(labelPos.x-3.0f,labelPos.y-1.0f), ImVec2(labelPos.x+labelSize.x+3.0f,labelPos.y+labelSize.y+1.0f), selectionBlue);
									SofiWin3xDrawRoleText(infoGroupDraw, SOFI_WIN3X_FONT_ICON, labelPos,
										win3xInformationShortcutSelected == shortcut ? IM_COL32(255,255,255,255) : IM_COL32(0,0,0,255),
										informationLabels[shortcut]);
									ImGui::PopID();
								}
								if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
									!informationShortcutClicked && !ImGui::IsAnyItemHovered())
									win3xInformationShortcutSelected = -1;
							}
							ImGui::SetCursorScreenPos(ImVec2(wp.x+14.0f,wp.y+60.0f));
						}
						ImGui::End();
						ImGui::PopStyleColor();
						ImGui::PopStyleVar(3);
					}

if (SofiWin3xProgramInfoVideoActive && (!SofiWin3xGroupOpen[2] || SofiWin3xGroupMinimized[2]))
					{
						SofiWin3xChibiVideo.ReturnToRest();
						SofiWin3xProgramInfoVideoActive = false;
					}

					// Independent Win3x INFO application window. Reuses system data, never Neon presentation.
					if (win3xInformationDetailsOpen)
					{
						ImGui::SetNextWindowSize(ImVec2(520.0f, 410.0f), ImGuiCond_FirstUseEver);
						ImGui::SetNextWindowPos(ImVec2(display.x*0.5f-260.0f, display.y*0.5f-205.0f), ImGuiCond_FirstUseEver);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f,0.0f));
						ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(192,192,192,255));
						ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
						if (ImGui::Begin("##Win3xInformationDetailsWindow", &win3xInformationDetailsOpen,
							ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
						{
							bool minimizeRequested=false, maximizeRequested=false, closeRequested=false;
							SofiWin3xDrawWindowChrome(SofiIsEnglish() ? "SOFIA SPACE INFORMATION" : "INFORMACIÓN DE SOFIA SPACE",
								"Win3xInformationDetails", false, minimizeRequested, maximizeRequested, closeRequested);
							if (closeRequested) win3xInformationDetailsOpen = false;
							const ImVec2 p=ImGui::GetWindowPos(), z=ImGui::GetWindowSize();
							ImGui::SetCursorScreenPos(ImVec2(p.x+18.0f,p.y+42.0f));
							ImGui::BeginChild("##Win3xInformationDetailsContent",ImVec2(z.x-36.0f,z.y-58.0f),false);
							SYSTEM_INFO systemInfo = {};
							GetSystemInfo(&systemInfo);
							MEMORYSTATUSEX memoryStatus = {};
							memoryStatus.dwLength = sizeof(memoryStatus);
							const bool memoryAvailable = GlobalMemoryStatusEx(&memoryStatus) != 0;
							const unsigned long long memoryGB = memoryAvailable ?
								(unsigned long long)((memoryStatus.ullTotalPhys + (1024ULL*1024ULL*512ULL))/(1024ULL*1024ULL*1024ULL)) : 0ULL;
							const char* architecture = "Unknown";
							switch(systemInfo.wProcessorArchitecture)
							{
								case PROCESSOR_ARCHITECTURE_AMD64: architecture="x64"; break;
								case PROCESSOR_ARCHITECTURE_INTEL: architecture="x86"; break;
#ifdef PROCESSOR_ARCHITECTURE_ARM64
								case PROCESSOR_ARCHITECTURE_ARM64: architecture="ARM64"; break;
#endif
							}
							char cpuName[64]={}, gpuName[64]={};
							SofiGetCpuBrand(cpuName,sizeof(cpuName));
							SofiGetGpuName(gpuName,sizeof(gpuName));
							const unsigned int physicalCores=SofiGetPhysicalCoreCount();
							const int screenWidth=GetSystemMetrics(SM_CXSCREEN), screenHeight=GetSystemMetrics(SM_CYSCREEN);
							ImGui::TextColored(ImVec4(0.0f,0.0f,0.5f,1.0f),"%s",SofiIsEnglish() ? "SOFIA SPACE" : "SOFIA SPACE");
							ImGui::Separator();
							auto infoRow = [&](const char* label,const std::string& value)
							{
								ImGui::Text("%s",label);
								ImGui::SameLine(176.0f);
								ImGui::TextUnformatted(value.c_str());
							};
							infoRow(SofiIsEnglish() ? "Skin:" : "Tema:", "Win3x");
							infoRow(SofiIsEnglish() ? "Platform:" : "Plataforma:", "Windows");
							infoRow(SofiIsEnglish() ? "Engine:" : "Motor:", "DOSBox Pure Unleashed");
							infoRow(SofiIsEnglish() ? "Resolution:" : "Resolución:",
								(screenWidth>0 && screenHeight>0) ? std::to_string(screenWidth)+" x "+std::to_string(screenHeight) : "N/D");
							ImGui::Spacing();
							ImGui::Separator();
							ImGui::TextColored(ImVec4(0.0f,0.0f,0.5f,1.0f),"%s",SofiIsEnglish() ? "SYSTEM" : "SISTEMA");
							ImGui::Separator();
							infoRow("CPU:",cpuName);
							infoRow(SofiIsEnglish() ? "CORES / THREADS:" : "NÚCLEOS / HILOS:",
								std::to_string(physicalCores)+" / "+std::to_string((unsigned int)systemInfo.dwNumberOfProcessors));
							infoRow("GPU:",gpuName);
							infoRow(SofiIsEnglish() ? "MEMORY:" : "MEMORIA RAM:",
								memoryAvailable ? std::to_string(memoryGB)+" GB" : "N/D");
							infoRow(SofiIsEnglish() ? "Architecture:" : "Arquitectura:",architecture);
							infoRow("BUILD:",std::string("#") + SOFI_STRINGIZE(SOFIA_SPACE_BUILD));
							ImGui::EndChild();
						}
						ImGui::End();
						ImGui::PopStyleColor(2);
						ImGui::PopStyleVar(3);
					}
					if (SofiWin3xProgramInfoVideoActive && !win3xInformationDetailsOpen)
					{
						SofiWin3xChibiVideo.ReturnToRest();
						SofiWin3xProgramInfoVideoActive = false;
					}

					// README is embedded as a Windows RCDATA resource; About never depends on a sidecar file.
					if (win3xAboutReadmeOpen)
					{
						ImGui::SetNextWindowSize(ImVec2(760.0f, 560.0f), ImGuiCond_FirstUseEver);
						ImGui::SetNextWindowPos(ImVec2(display.x*0.5f-380.0f, display.y*0.5f-280.0f), ImGuiCond_FirstUseEver);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0.0f,0.0f));
						ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(192,192,192,255));
						ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(0,0,0,255));
						if (ImGui::Begin("##Win3xAboutReadmeWindow",&win3xAboutReadmeOpen,
							ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
						{
							bool minimizeRequested=false, maximizeRequested=false, closeRequested=false;
							SofiWin3xDrawWindowChrome(SofiIsEnglish() ? "ABOUT SOFIA SPACE" : "ACERCA DE SOFIA SPACE",
								"Win3xAboutReadme",false,minimizeRequested,maximizeRequested,closeRequested);
							if (closeRequested) win3xAboutReadmeOpen=false;
							const ImVec2 p=ImGui::GetWindowPos(), z=ImGui::GetWindowSize();
							ImGui::SetCursorScreenPos(ImVec2(p.x+16.0f,p.y+40.0f));
							ImGui::BeginChild("##Win3xAboutReadmeScroll",ImVec2(z.x-32.0f,z.y-88.0f),true);
							static std::string embeddedReadme;
							static bool embeddedReadmeLoaded=false;
							if (!embeddedReadmeLoaded)
							{
								embeddedReadmeLoaded=true;
								HMODULE appModule=GetModuleHandleA(NULL);
								HRSRC readmeResource=FindResourceA(appModule,MAKEINTRESOURCEA(201),RT_RCDATA);
								if (readmeResource)
								{
									HGLOBAL readmeHandle=LoadResource(appModule,readmeResource);
									const DWORD readmeSize=SizeofResource(appModule,readmeResource);
									const char* readmeData=readmeHandle ? (const char*)LockResource(readmeHandle) : NULL;
									if (readmeData && readmeSize) embeddedReadme.assign(readmeData,readmeSize);
								}
							}
							if (!embeddedReadme.empty())
							{
								ImGui::PushTextWrapPos(0.0f);
								ImGui::TextUnformatted(embeddedReadme.c_str(),embeddedReadme.c_str()+embeddedReadme.size());
								ImGui::PopTextWrapPos();
							}
							else ImGui::TextUnformatted(SofiIsEnglish() ? "The embedded README resource could not be loaded." : "No se pudo cargar el README integrado.");
							ImGui::EndChild();
							ImGui::SetCursorScreenPos(ImVec2(p.x+z.x-132.0f,p.y+z.y-39.0f));
							if (SofiWin3xDrawBeveledButton("##Win3xAboutReadmeClose",SofiIsEnglish() ? "Close" : "Cerrar",ImVec2(108.0f,26.0f)))
							{
								SofiPlaySystemSound("ENTER");
								win3xAboutReadmeOpen=false;
							}
						}
						ImGui::End();
						ImGui::PopStyleColor(2);
						ImGui::PopStyleVar(3);
					}
					if (win3xSolitaireOpen)
					{
						SofiSolitaire::Render(&win3xSolitaireOpen, SofiIsEnglish(), SofiWin3xDrawWindowChrome, SofiLoadSolitaireCardTexture, SofiPlaySystemSound);
					}
					if (win3xMinesweeperOpen)
					{
						SofiMinesweeperUI::Render(&win3xMinesweeperOpen, SofiIsEnglish(), SofiWin3xDrawWindowChrome, SofiWin3xDrawRoleText, SofiWin3xGetRoleFont, SOFI_WIN3X_FONT_MENU, SofiCurrentWin3xTypography().roles[SOFI_WIN3X_FONT_MENU].size, SofiLoadMinesweeperChibiTvTexture(), SofiGetMinesweeperChibiAnimationTexture, SofiPlaySystemSound);
					}
				}
			}

			// OS/2 System window: all window chrome, controls and window state are owned by WinOS2.
			// Its layout may follow OS/2 conventions, but it does not inherit Win3x components.
			if (SofiIsOS2Skin(SofiSkinSelection) && SofiWinOS2SystemOpen && SofiUIVisible)
			{
				const ImVec2 display = ImGui::GetIO().DisplaySize;
				bool applyInitialSystemSize = false;
				if (!SofiWinOS2SystemGeometryInitialized)
				{
					ZL_String savedSystemX = ZL_Application::SettingsGet("winos2_system_x");
					ZL_String savedSystemY = ZL_Application::SettingsGet("winos2_system_y");
					ZL_String savedSystemWidth = ZL_Application::SettingsGet("winos2_system_width");
					ZL_String savedSystemHeight = ZL_Application::SettingsGet("winos2_system_height");
					const float savedX = (float)atof(savedSystemX.c_str());
					const float savedY = (float)atof(savedSystemY.c_str());
					const float savedWidth = (float)atof(savedSystemWidth.c_str());
					const float savedHeight = (float)atof(savedSystemHeight.c_str());
					if (savedSystemX.c_str()[0] && savedSystemY.c_str()[0])
						SofiWinOS2SystemWindowPos = ImVec2(savedX, savedY);
					if (savedSystemWidth.c_str()[0] && savedSystemHeight.c_str()[0] &&
						savedWidth >= 360.0f && savedHeight >= 420.0f)
						SofiWinOS2SystemWindowSize = ImVec2(savedWidth, savedHeight);
					else
						SofiWinOS2SystemWindowSize = ImVec2(display.x - 28.0f, display.y - 72.0f);
					SofiWinOS2SystemGeometryInitialized = true;
					applyInitialSystemSize = true;
				}
				SofiWinOS2SystemWindowSize.x = ImMax(360.0f, ImMin(SofiWinOS2SystemWindowSize.x, display.x - 8.0f));
				SofiWinOS2SystemWindowSize.y = ImMax(420.0f, ImMin(SofiWinOS2SystemWindowSize.y, display.y - 8.0f));
				SofiWinOS2SystemWindowPos.x = ImMax(4.0f, ImMin(SofiWinOS2SystemWindowPos.x, display.x - SofiWinOS2SystemWindowSize.x - 4.0f));
				SofiWinOS2SystemWindowPos.y = ImMax(SofiOS2WorkAreaTop(display), ImMin(SofiWinOS2SystemWindowPos.y, display.y - SofiWinOS2SystemWindowSize.y - 4.0f));
				ImGui::SetNextWindowPos(SofiWinOS2SystemWindowPos, ImGuiCond_Always);
				if (applyInitialSystemSize || SofiWinOS2SystemState.applyGeometry)
				{
					ImGui::SetNextWindowSize(SofiWinOS2SystemWindowSize, ImGuiCond_Always);
					SofiWinOS2SystemState.applyGeometry = false;
				}
				ImGui::SetNextWindowSizeConstraints(ImVec2(360.0f,420.0f), ImVec2(display.x-8.0f,display.y-8.0f));
				const ImGuiWindowFlags systemFlags = ImGuiWindowFlags_NoTitleBar |
					ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
					ImGuiWindowFlags_NoSavedSettings;
				bool minimizeRequested = false;
				bool maximizeRequested = false;
				bool closeRequested = false;
				bool& systemMaximized = SofiWinOS2SystemState.maximized;
				ImVec2& systemRestoredPos = SofiWinOS2SystemState.restoredPos;
				ImVec2& systemRestoredSize = SofiWinOS2SystemState.restoredSize;
				if (systemMaximized)
				{
					const float os2WorkTop = SofiOS2WorkAreaTop(display);
					ImGui::SetNextWindowPos(ImVec2(4.0f,os2WorkTop), ImGuiCond_Always);
					ImGui::SetNextWindowSize(ImVec2(display.x-8.0f,display.y-os2WorkTop-4.0f), ImGuiCond_Always);
				}
				if (ImGui::Begin("##WinOS2SystemWindow", NULL, systemFlags))
				{
					const ImVec2 p = ImGui::GetWindowPos();
					const ImVec2 z = ImGui::GetWindowSize();
					if (!systemMaximized)
					{
						const bool systemSizeChanged =
							fabsf(z.x - SofiWinOS2SystemWindowSize.x) > 0.5f ||
							fabsf(z.y - SofiWinOS2SystemWindowSize.y) > 0.5f;
						SofiWinOS2SystemWindowPos = p;
						SofiWinOS2SystemWindowSize = z;
						systemRestoredPos = p;
						systemRestoredSize = z;
						if (systemSizeChanged)
						{
							ZL_Application::SettingsSet("winos2_system_width", std::to_string(z.x).c_str());
							ZL_Application::SettingsSet("winos2_system_height", std::to_string(z.y).c_str());
							DirtySettings();
						}
					}
					SofiWinOS2DrawWindowChrome("Sistema OS/2", "WinOS2System", 0, systemMaximized,
						minimizeRequested, maximizeRequested, closeRequested);

					// Persist the position after title-bar dragging; otherwise SetNextWindowPos
					// would restore the previous coordinates on the following frame.
					if (!systemMaximized)
					{
						const ImVec2 positionAfterChrome = ImGui::GetWindowPos();
						if (fabsf(positionAfterChrome.x - p.x) > 0.5f ||
							fabsf(positionAfterChrome.y - p.y) > 0.5f)
						{
							ZL_Application::SettingsSet("winos2_system_x", std::to_string(positionAfterChrome.x).c_str());
							ZL_Application::SettingsSet("winos2_system_y", std::to_string(positionAfterChrome.y).c_str());
							DirtySettings();
						}
						SofiWinOS2SystemWindowPos = positionAfterChrome;
					}

					// OS/2 owns its own menu state and actions. The layout and behavior follow
					// Program Manager, while all geometry and group state resolve to WinOS2Session.
					
					if (!SofiWinOS2ProgramManager.minimizeOnUseLoaded)
					{
						ZL_String saved = ZL_Application::SettingsGet("winos2_pm_minimize_on_use");
						SofiWinOS2ProgramManager.minimizeOnUse = saved.c_str()[0] == '1';
						SofiWinOS2ProgramManager.minimizeOnUseLoaded = true;
					}

					bool os2AboutRequested = false;
					const ImU32 menuText = IM_COL32(0,0,0,255);
					const ImU32 menuSelectedBg = IM_COL32(0,0,128,255);
					const ImU32 menuSelectedText = IM_COL32(255,255,255,255);
					ImDrawList* systemDraw = ImGui::GetWindowDrawList();

                    // OS/2 menu bar: exactly three space characters between labels.
                    const float menuY=p.y+32.0f, menuH=23.0f;
                    const char* menuLabels[4]={"Carpeta","Editar","Ventana","Ayuda"};
                    const char* menuEnglish[4]={"Folder","Edit","Window","Help"};
                    const int mnemonic[4]={0,0,0,3}; // C, E, V, Y
                    const float menuGap=SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_MENU,"   ").x;
                    float menuXs[4]={p.x+9.0f,0,0,0};
                    float menuWs[4]={0,0,0,0};
                    for(int i=0;i<4;i++){
                        const char* label=SofiIsEnglish()?menuEnglish[i]:menuLabels[i];
                        menuWs[i]=SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_MENU,label).x+12.0f;
                        if(i<3)menuXs[i+1]=menuXs[i]+menuWs[i]+menuGap;
                    }
                    ImGui::SetCursorScreenPos(ImVec2(menuXs[0],menuY));const bool fileMenuClicked=ImGui::InvisibleButton("##WinOS2SystemFileMenu",ImVec2(menuWs[0],menuH));
                    const ImVec2 fileMenuMin=ImGui::GetItemRectMin(),fileMenuMax=ImGui::GetItemRectMax();
                    ImGui::SetCursorScreenPos(ImVec2(menuXs[1],menuY));const bool optionsMenuClicked=ImGui::InvisibleButton("##WinOS2SystemOptionsMenu",ImVec2(menuWs[1],menuH));
                    const ImVec2 optionsMenuMin=ImGui::GetItemRectMin(),optionsMenuMax=ImGui::GetItemRectMax();
                    ImGui::SetCursorScreenPos(ImVec2(menuXs[2],menuY));const bool windowMenuClicked=ImGui::InvisibleButton("##WinOS2SystemWindowMenu",ImVec2(menuWs[2],menuH));
                    const ImVec2 windowMenuMin=ImGui::GetItemRectMin(),windowMenuMax=ImGui::GetItemRectMax();
                    ImGui::SetCursorScreenPos(ImVec2(menuXs[3],menuY));const bool helpMenuClicked=ImGui::InvisibleButton("##WinOS2SystemHelpMenu",ImVec2(menuWs[3],menuH));
                    const ImVec2 helpMenuMin=ImGui::GetItemRectMin(),helpMenuMax=ImGui::GetItemRectMax();

                    if(fileMenuClicked){SofiPlaySystemSound("SELECT");ImGui::OpenPopup("##WinOS2SystemFilePopup");}
                    if(optionsMenuClicked){SofiPlaySystemSound("SELECT");ImGui::OpenPopup("##WinOS2SystemOptionsPopup");}
                    if(windowMenuClicked){SofiPlaySystemSound("SELECT");ImGui::OpenPopup("##WinOS2SystemWindowPopup");}
                    if(helpMenuClicked){SofiPlaySystemSound("SELECT");ImGui::OpenPopup("##WinOS2SystemHelpPopup");}

                    const bool fileActive=ImGui::IsPopupOpen("##WinOS2SystemFilePopup");
                    const bool optionsActive=ImGui::IsPopupOpen("##WinOS2SystemOptionsPopup");
                    const bool windowActive=ImGui::IsPopupOpen("##WinOS2SystemWindowPopup");
                    const bool helpActive=ImGui::IsPopupOpen("##WinOS2SystemHelpPopup");
                    if(fileActive)systemDraw->AddRectFilled(fileMenuMin,fileMenuMax,menuSelectedBg);
                    if(optionsActive)systemDraw->AddRectFilled(optionsMenuMin,optionsMenuMax,menuSelectedBg);
                    if(windowActive)systemDraw->AddRectFilled(windowMenuMin,windowMenuMax,menuSelectedBg);
                    if(helpActive)systemDraw->AddRectFilled(helpMenuMin,helpMenuMax,menuSelectedBg);
                    auto drawOS2MenuLabel=[&](int i,bool active){
                        const char* label=SofiIsEnglish()?menuEnglish[i]:menuLabels[i];
                        const ImVec2 labelSize=SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_MENU,label);
                        const ImVec2 pos(menuXs[i]+6.0f,menuY+(menuH-labelSize.y)*0.5f);
                        const ImU32 color=active?menuSelectedText:menuText;
                        SofiWinOS2DrawRoleText(systemDraw,SOFI_WIN3X_FONT_MENU,pos,color,label);
                        if(!SofiIsEnglish()){
                            char prefix[16]={0},letter[2]={menuLabels[i][mnemonic[i]],0};
                            memcpy(prefix,menuLabels[i],(size_t)mnemonic[i]);
                            const float left=SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_MENU,prefix).x;
                            const float width=SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_MENU,letter).x;
                            systemDraw->AddLine(ImVec2(pos.x+left,pos.y+labelSize.y-1.0f),ImVec2(pos.x+left+width,pos.y+labelSize.y-1.0f),color,1.0f);
                        }
                    };
                    drawOS2MenuLabel(0,fileActive);drawOS2MenuLabel(1,optionsActive);
                    drawOS2MenuLabel(2,windowActive);drawOS2MenuLabel(3,helpActive);

					ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(5.0f,4.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1.0f);
					ImFont* os2MenuFont=SofiWinOS2GetRoleFont(SOFI_WIN3X_FONT_MENU);
					if(os2MenuFont) ImGui::PushFont(os2MenuFont);
					const float menuRoleSize=SofiWinOS2Typography.roles[SOFI_WIN3X_FONT_MENU].size;
					const float menuBaseSize=os2MenuFont?os2MenuFont->FontSize:ImGui::GetFontSize();
					ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(206,206,206,255));
					ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(206,206,206,255));
					ImGui::PushStyleColor(ImGuiCol_Border,IM_COL32(64,64,64,255));
					ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(0,0,0,255));
					ImGui::PushStyleColor(ImGuiCol_Header,IM_COL32(0,0,128,255));
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered,IM_COL32(0,0,128,255));
					ImGui::PushStyleColor(ImGuiCol_HeaderActive,IM_COL32(0,0,96,255));

					ImGui::SetNextWindowPos(ImVec2(fileMenuMin.x,fileMenuMax.y-SofiWinOS2PopupSlideOffset("os2-pm-file",fileActive)),ImGuiCond_Always);
					if (ImGui::BeginPopup("##WinOS2SystemFilePopup"))
					{
						ImGui::SetWindowFontScale(menuBaseSize>0.0f ? menuRoleSize/menuBaseSize : 1.0f);
						if (ImGui::MenuItem(SofiIsEnglish() ? "Open" : "Abrir"))
						{
							SofiPlaySystemSound("ENTER");
							SofiWinOS2ProgramManager.groupOpen[SofiWinOS2ProgramManager.selectedGroup] = true;
							SofiWinOS2ProgramManager.groupMinimized[SofiWinOS2ProgramManager.selectedGroup] = false;
							SofiWinOS2ProgramManager.groupApplyPosition[SofiWinOS2ProgramManager.selectedGroup] = true;
							if (SofiWinOS2ProgramManager.minimizeOnUse) SofiWinOS2SystemOpen = false;
						}
						ImGui::Separator();
						if (ImGui::MenuItem(SofiIsEnglish() ? "Quit OS/2" : "Salir de OS/2"))
						{
							SofiPlaySystemSound("ENTER");
							ZL_Application::Quit();
						}
						ImGui::EndPopup();
					}

					ImGui::SetNextWindowPos(ImVec2(optionsMenuMin.x,optionsMenuMax.y-SofiWinOS2PopupSlideOffset("os2-pm-options",optionsActive)),ImGuiCond_Always);
					if (ImGui::BeginPopup("##WinOS2SystemOptionsPopup"))
					{
						ImGui::SetWindowFontScale(menuBaseSize>0.0f ? menuRoleSize/menuBaseSize : 1.0f);
						if (ImGui::MenuItem(SofiIsEnglish() ? "Minimize on Use" : "Minimizar al usar",nullptr,&SofiWinOS2ProgramManager.minimizeOnUse))
						{
							SofiPlaySystemSound("ENTER");
							ZL_Application::SettingsSet("winos2_pm_minimize_on_use",SofiWinOS2ProgramManager.minimizeOnUse ? "1" : "0");
							DirtySettings();
						}
						ImGui::EndPopup();
					}

					ImGui::SetNextWindowPos(ImVec2(windowMenuMin.x,windowMenuMax.y-SofiWinOS2PopupSlideOffset("os2-pm-window",windowActive)),ImGuiCond_Always);
					if (ImGui::BeginPopup("##WinOS2SystemWindowPopup"))
					{
						ImGui::SetWindowFontScale(menuBaseSize>0.0f ? menuRoleSize/menuBaseSize : 1.0f);
						if (ImGui::MenuItem(SofiIsEnglish() ? "Cascade" : "Cascada"))
						{
							SofiPlaySystemSound("ENTER");
							for (int group=0; group<3; ++group)
								if (SofiWinOS2ProgramManager.groupOpen[group])
								{
									SofiWinOS2ProgramManager.groupMinimized[group] = false;
									SofiWinOS2ProgramManager.groupRestoredPos[group] = ImVec2(36.0f+group*36.0f,52.0f+group*36.0f);
									SofiWinOS2ProgramManager.groupApplyGeometry[group] = true;
								}
						}
						int openGroupCount = 0;
						for (int group=0; group<3; ++group) if (SofiWinOS2ProgramManager.groupOpen[group]) ++openGroupCount;
						const bool canTile = openGroupCount>0 && display.y>=openGroupCount*244.0f+42.0f;
						if (canTile && ImGui::MenuItem(SofiIsEnglish() ? "Tile" : "Mosaico"))
						{
							SofiPlaySystemSound("ENTER");
							int visibleGroups = 0;
							for (int group=0; group<3; ++group) if (SofiWinOS2ProgramManager.groupOpen[group]) ++visibleGroups;
							if (visibleGroups>0)
							{
								const float tileHeight = (display.y-42.0f)/visibleGroups;
								int slot = 0;
								for (int group=0; group<3; ++group) if (SofiWinOS2ProgramManager.groupOpen[group])
								{
									SofiWinOS2ProgramManager.groupMinimized[group] = false;
									SofiWinOS2ProgramManager.groupMaximized[group] = false;
									SofiWinOS2ProgramManager.groupRestoredPos[group] = ImVec2(4.0f,4.0f+slot*tileHeight);
									SofiWinOS2ProgramManager.groupRestoredSize[group] = ImVec2(display.x-8.0f,tileHeight-4.0f);
									SofiWinOS2ProgramManager.groupApplyGeometry[group] = true;
									++slot;
								}
							}
						}
						ImGui::Separator();
						const char* os2GroupNames[3] = {SofiIsEnglish() ? "Main" : "Principal",SofiIsEnglish() ? "GAMES" : "JUEGOS",SofiIsEnglish() ? "HELP" : "AYUDA"};
						for (int group=0; group<3; ++group)
							if (ImGui::MenuItem(os2GroupNames[group],nullptr,SofiWinOS2ProgramManager.selectedGroup==group))
							{
								SofiPlaySystemSound("ENTER");
								SofiWinOS2ProgramManager.selectedGroup = group;
								SofiWinOS2ProgramManager.groupOpen[group] = true;
								SofiWinOS2ProgramManager.groupMinimized[group] = false;
								SofiWinOS2ProgramManager.groupApplyPosition[group] = true;
								if (SofiWinOS2ProgramManager.minimizeOnUse) SofiWinOS2SystemOpen = false;
							}
						ImGui::EndPopup();
					}

					ImGui::SetNextWindowPos(ImVec2(helpMenuMin.x,helpMenuMax.y-SofiWinOS2PopupSlideOffset("os2-pm-help",helpActive)),ImGuiCond_Always);
					if (ImGui::BeginPopup("##WinOS2SystemHelpPopup"))
					{
						ImGui::SetWindowFontScale(menuBaseSize>0.0f ? menuRoleSize/menuBaseSize : 1.0f);
						if (ImGui::MenuItem(SofiIsEnglish() ? "About" : "Acerca de"))
						{
							SofiPlaySystemSound("ENTER");
							os2AboutRequested = true;
						}
						ImGui::EndPopup();
					}
					if (os2AboutRequested) ImGui::OpenPopup("##WinOS2SystemAboutPopup");
					if (ImGui::BeginPopupModal("##WinOS2SystemAboutPopup",NULL,ImGuiWindowFlags_AlwaysAutoResize))
					{
						ImGui::TextUnformatted(SofiIsEnglish() ? "ABOUT OS/2 SYSTEM" : "ACERCA DE SISTEMA OS/2");
						ImGui::Separator();
						ImGui::TextUnformatted(SofiIsEnglish() ? "OS/2 System window." : "Ventana Sistema OS/2.");
						ImGui::Spacing();
						if (ImGui::Button(SofiIsEnglish() ? "CLOSE" : "CERRAR",ImVec2(120.0f,30.0f)))
						{
							SofiPlaySystemSound("ENTER");
							ImGui::CloseCurrentPopup();
						}
						ImGui::EndPopup();
					}
					ImGui::SetWindowFontScale(1.0f);
					
					ImGui::PopStyleColor(7);
					ImGui::PopStyleVar(4);
					if(os2MenuFont) ImGui::PopFont();

					// Desktop object owned by the real SystemOS2 window (not the PM mockup).
					// A single click selects it; the OS/2 double-click gesture opens its panel.
					{
						static bool fontsDesktopIconSelected = false;
						const ImVec2 cellMin(p.x + 18.0f, p.y + 63.0f);
						const ImVec2 cellSize(76.0f, 78.0f);
						ImGui::SetCursorScreenPos(cellMin);
						const bool iconPressed = ImGui::InvisibleButton("##WinOS2SystemFontsDesktopIcon", cellSize);
						const bool iconHovered = ImGui::IsItemHovered();
						if (iconPressed)
						{
							fontsDesktopIconSelected = true;
							SofiPlaySystemSound("SELECT");
						}
						else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !iconHovered)
							fontsDesktopIconSelected = false;

						const unsigned int fontsIconTexture = SofiWinOS2LoadApplicationIconTexture(6);
						const ImVec2 iconMin(cellMin.x + 18.0f, cellMin.y + 2.0f);
						const ImVec2 iconMax(iconMin.x + 40.0f, iconMin.y + 40.0f);
						if (fontsIconTexture)
							systemDraw->AddImage((ImTextureID)(intptr_t)fontsIconTexture, iconMin, iconMax);
						else
						{
							const ImU32 ink = IM_COL32(0,0,0,255), paper = IM_COL32(255,255,255,255);
							systemDraw->AddRectFilled(iconMin, iconMax, paper);
							systemDraw->AddRect(iconMin, iconMax, ink, 0.0f, 0, 1.0f);
							systemDraw->AddText(ImVec2(iconMin.x + 7.0f, iconMin.y + 4.0f), IM_COL32(0,0,128,255), "A");
							systemDraw->AddLine(ImVec2(iconMin.x + 7.0f, iconMin.y + 27.0f), ImVec2(iconMin.x + 32.0f, iconMin.y + 27.0f), ink);
							systemDraw->AddLine(ImVec2(iconMin.x + 7.0f, iconMin.y + 32.0f), ImVec2(iconMin.x + 32.0f, iconMin.y + 32.0f), ink);
						}
						const char* fontsLabel = SofiIsEnglish() ? "Fonts" : "Fuentes";
						const std::string formattedFontsLabel = SofiWinOS2FormatRoleText(SOFI_WIN3X_FONT_ICON, fontsLabel);
						const ImVec2 labelSize = SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_ICON, formattedFontsLabel.c_str());
						const ImVec2 labelMin(cellMin.x + (cellSize.x - labelSize.x) * 0.5f - 3.0f, cellMin.y + 46.0f);
						if (fontsDesktopIconSelected)
						{
							systemDraw->AddRectFilled(ImVec2(labelMin.x, labelMin.y - 1.0f),
								ImVec2(labelMin.x + labelSize.x + 6.0f, labelMin.y + labelSize.y + 2.0f), IM_COL32(0,0,128,255));
						}
						SofiWinOS2DrawRoleText(systemDraw, SOFI_WIN3X_FONT_ICON,
							ImVec2(labelMin.x + 3.0f, labelMin.y), fontsDesktopIconSelected ? IM_COL32(255,255,255,255) : IM_COL32(0,0,0,255),
							formattedFontsLabel.c_str());

						if (iconHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						{
							SofiPlaySystemSound("ENTER");
							if (!SofiWinOS2Session.fontsPanelOpen)
								SofiWinOS2BeginTypographyEdit();
							SofiWinOS2Session.fontsPanelOpen = true;
						}
					}

					// Desktop shortcut for the OS/2-only Themes panel.
					{
						static bool themesDesktopIconSelected = false;
						const ImVec2 cellMin(p.x + 108.0f, p.y + 63.0f);
						const ImVec2 cellSize(76.0f, 78.0f);
						ImGui::SetCursorScreenPos(cellMin);
						const bool iconPressed = ImGui::InvisibleButton("##WinOS2SystemThemesDesktopIcon", cellSize);
						const bool iconHovered = ImGui::IsItemHovered();
						if (iconPressed)
						{
							themesDesktopIconSelected = true;
							SofiPlaySystemSound("SELECT");
						}
						else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !iconHovered)
							themesDesktopIconSelected = false;

						const unsigned int themesIconTexture = SofiWinOS2LoadApplicationIconTexture(7);
						const ImVec2 iconMin(cellMin.x + 18.0f, cellMin.y + 2.0f);
						const ImVec2 iconMax(iconMin.x + 40.0f, iconMin.y + 40.0f);
						if (themesIconTexture)
							systemDraw->AddImage((ImTextureID)(intptr_t)themesIconTexture, iconMin, iconMax);
						else
						{
							const ImU32 ink = IM_COL32(0,0,0,255), paper = IM_COL32(255,255,255,255);
							systemDraw->AddRectFilled(iconMin, iconMax, paper);
							systemDraw->AddRect(iconMin, iconMax, ink, 0.0f, 0, 1.0f);
							systemDraw->AddRectFilled(ImVec2(iconMin.x + 6.0f, iconMin.y + 7.0f),
								ImVec2(iconMin.x + 34.0f, iconMin.y + 32.0f), IM_COL32(0,0,128,255));
							systemDraw->AddRect(ImVec2(iconMin.x + 10.0f, iconMin.y + 11.0f),
								ImVec2(iconMin.x + 30.0f, iconMin.y + 28.0f), paper);
						}
						const char* themesLabel = SofiIsEnglish() ? "Themes" : "Temas";
						const std::string formattedThemesLabel = SofiWinOS2FormatRoleText(SOFI_WIN3X_FONT_ICON, themesLabel);
						const ImVec2 labelSize = SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_ICON, formattedThemesLabel.c_str());
						const ImVec2 labelMin(cellMin.x + (cellSize.x - labelSize.x) * 0.5f - 3.0f, cellMin.y + 46.0f);
						if (themesDesktopIconSelected)
							systemDraw->AddRectFilled(ImVec2(labelMin.x, labelMin.y - 1.0f),
								ImVec2(labelMin.x + labelSize.x + 6.0f, labelMin.y + labelSize.y + 2.0f), IM_COL32(0,0,128,255));
						SofiWinOS2DrawRoleText(systemDraw, SOFI_WIN3X_FONT_ICON,
							ImVec2(labelMin.x + 3.0f, labelMin.y),
							themesDesktopIconSelected ? IM_COL32(255,255,255,255) : IM_COL32(0,0,0,255),
							formattedThemesLabel.c_str());

						if (iconHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						{
							SofiPlaySystemSound("ENTER");
							SofiWinOS2Session.themePanelOpen = true;
						}
					}

					// Acceso directo al Panel Maestro OS/2, independiente de Fuentes y Temas.
					{
						static bool masterPanelDesktopIconSelected = false;
						const ImVec2 cellMin(p.x + 198.0f, p.y + 63.0f);
						const ImVec2 cellSize(76.0f, 78.0f);
						ImGui::SetCursorScreenPos(cellMin);
						const bool iconPressed = ImGui::InvisibleButton("##WinOS2SystemMasterPanelDesktopIcon", cellSize);
						const bool iconHovered = ImGui::IsItemHovered();
						if (iconPressed)
						{
							masterPanelDesktopIconSelected = true;
							SofiPlaySystemSound("SELECT");
						}
						else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !iconHovered)
							masterPanelDesktopIconSelected = false;

						const unsigned int masterPanelIconTexture = SofiLoadOS2DesktopTexture(7);
						const ImVec2 iconMin(cellMin.x + 18.0f, cellMin.y + 2.0f);
						const ImVec2 iconMax(iconMin.x + 40.0f, iconMin.y + 40.0f);
						if (masterPanelIconTexture)
							systemDraw->AddImage((ImTextureID)(intptr_t)masterPanelIconTexture, iconMin, iconMax);
						else
						{
							const ImU32 ink = IM_COL32(0,0,0,255), paper = IM_COL32(255,255,255,255);
							systemDraw->AddRectFilled(iconMin, iconMax, paper);
							systemDraw->AddRect(iconMin, iconMax, ink, 0.0f, 0, 1.0f);
							systemDraw->AddRectFilled(ImVec2(iconMin.x + 5.0f, iconMin.y + 6.0f),
								ImVec2(iconMin.x + 35.0f, iconMin.y + 15.0f), IM_COL32(0,0,128,255));
							for (int row = 0; row < 3; ++row)
								systemDraw->AddLine(ImVec2(iconMin.x + 8.0f, iconMin.y + 21.0f + row * 5.0f),
									ImVec2(iconMin.x + 32.0f, iconMin.y + 21.0f + row * 5.0f), ink);
						}
						const char* masterPanelLabel = SofiIsEnglish() ? "Master Panel" : "Panel Maestro";
						const std::string formattedMasterPanelLabel = SofiWinOS2FormatRoleText(SOFI_WIN3X_FONT_ICON, masterPanelLabel);
						const ImVec2 labelSize = SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_ICON, formattedMasterPanelLabel.c_str());
						const ImVec2 labelMin(cellMin.x + (cellSize.x - labelSize.x) * 0.5f - 3.0f, cellMin.y + 46.0f);
						if (masterPanelDesktopIconSelected)
							systemDraw->AddRectFilled(ImVec2(labelMin.x, labelMin.y - 1.0f),
								ImVec2(labelMin.x + labelSize.x + 6.0f, labelMin.y + labelSize.y + 2.0f), IM_COL32(0,0,128,255));
						SofiWinOS2DrawRoleText(systemDraw, SOFI_WIN3X_FONT_ICON,
							ImVec2(labelMin.x + 3.0f, labelMin.y),
							masterPanelDesktopIconSelected ? IM_COL32(255,255,255,255) : IM_COL32(0,0,0,255),
							formattedMasterPanelLabel.c_str());

						if (iconHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						{
							SofiPlaySystemSound("ENTER");
							SofiWinOS2MasterPanelOpen = true;
							SofiWinOS2MasterPanelFocusPending = true;
						}
					}

					if (maximizeRequested)
					{
						if (!systemMaximized)
						{
							systemRestoredPos = ImGui::GetWindowPos();
							systemRestoredSize = z;
							systemMaximized = true;
						}
						else
						{
							systemMaximized = false;
							SofiWinOS2SystemWindowPos = systemRestoredPos;
							SofiWinOS2SystemWindowSize = systemRestoredSize;
							SofiWinOS2SystemState.applyGeometry = true;
						}
					}
					if (minimizeRequested) SofiWinOS2SystemOpen = false;
					if (closeRequested) { SofiWinOS2SystemOpen = false; systemMaximized = false; }
				}
				ImGui::End();
			}
			// Neon Blue quick actions: centered under the HUB and in the free space above the taskbar.
			// This row is deliberately skin-scoped; None keeps its original layout untouched.
			if (SofiSkinSelection != 1 && !SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection) && SofiUIVisible)
			{
				ImGuiWindow* hubWindow = ImGui::FindWindowByName("##SofiLauncherHub");
				if (hubWindow && hubWindow->Active)
				{
					const float quickButtonWidth = 198.0f;
					const float quickButtonHeight = 69.3f;
					const float quickButtonGap = 75.6f; // 2 cm at 96 DPI.
					const float quickRowWidth = quickButtonWidth * 4.0f + quickButtonGap * 3.0f;
					const float taskbarTop = io.DisplaySize.y - 44.0f;
					const float hubBottom = hubWindow->Pos.y + hubWindow->Size.y;
					if (taskbarTop - hubBottom >= quickButtonHeight)
					{
						const ImGuiWindow* infoWindow = ImGui::FindWindowByName("SOFI INFO");
						const float desktopLeft = 16.0f;
						const float infoRight = infoWindow ? infoWindow->Pos.x + infoWindow->Size.x : io.DisplaySize.x - 16.0f;
						const float availableCenterX = (desktopLeft + infoRight) * 0.5f;
						const float rowX = availableCenterX - quickRowWidth * 0.5f;
						const float rowY = hubBottom + (taskbarTop - hubBottom - quickButtonHeight) * 0.5f;
						ImGui::SetNextWindowPos(ImVec2(rowX, rowY), ImGuiCond_Always);
						ImGui::SetNextWindowSize(ImVec2(quickRowWidth, quickButtonHeight), ImGuiCond_Always);
						ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
						ImGui::Begin("##SofiSpaceQuickButtons", NULL,
							ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
							ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
							ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
							ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
						ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 22.0f));
						ImGui::SetWindowFontScale(1.3f);
						ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
						ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(10, 28, 48, 225));
						ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
						ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
						ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(35, 105, 145, 190));
										const bool quickAddPressed = SofiNavigationButton("##SofiQuickAdd", SofiText("AGREGAR JUEGO", "ADD GAME"), 7, ImVec2(quickButtonWidth, quickButtonHeight));
					SofiDrawNavigationButtonBorder(IM_COL32(35, 105, 145, 190));
					if (quickAddPressed) SofiLauncherCreateProfileRequested = true;
				
					ImGui::SameLine(0.0f, quickButtonGap);
				const bool quickPlayPressed = SofiNavigationButton("##SofiQuickPlay", SofiText("JUGAR YA", "PLAY NOW"), 8, ImVec2(quickButtonWidth, quickButtonHeight));
					SofiDrawNavigationButtonBorder(IM_COL32(35, 105, 145, 190));
					if (quickPlayPressed)
				{
					std::vector<SofiGameProfileTemplate*> launchableProfiles;
					for (size_t i = 0; i < SofiLauncherProfiles.size(); ++i)
						if (!SofiLauncherProfiles[i].exePath.empty())
							launchableProfiles.push_back(&SofiLauncherProfiles[i]);
					if (!launchableProfiles.empty())
					{
						static bool randomSeeded = false;
						if (!randomSeeded)
						{
							std::srand((unsigned int)std::time(NULL));
							randomSeeded = true;
						}
						const size_t randomIndex = (size_t)std::rand() % launchableProfiles.size();
						SofiLauncherActivateProfile(*launchableProfiles[randomIndex], false);
					}
					else
						SofiLauncherProfileStatus = SofiText("No hay juegos con ejecutable disponibles para JUGAR YA.", "No games with an available executable are ready to PLAY NOW.");
				}
				
					ImGui::SameLine(0.0f, quickButtonGap);
const bool inputSelected = SofiInputPanelOpen;
						ImGui::PushStyleColor(ImGuiCol_Button,
							inputSelected ? IM_COL32(12, 75, 120, 245) : IM_COL32(10, 28, 48, 225));
						ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(15, 100, 150, 245));
						ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(20, 135, 190, 255));
						ImGui::PushStyleColor(ImGuiCol_Border,
							inputSelected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
						const bool quickInputPressed = SofiNavigationButton("##SofiQuickInput", "INPUT", 9, ImVec2(quickButtonWidth, quickButtonHeight));
						SofiDrawNavigationButtonBorder(inputSelected ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
						if (quickInputPressed) SofiToggleMainPanel(SofiInputPanelOpen);
						ImGui::PopStyleColor(4);
					ImGui::SameLine(0.0f, quickButtonGap);
ImGui::SameLine(0.0f, quickButtonGap);
					const bool quickAboutPressed = SofiNavigationButton("##SofiQuickAbout", SofiText("ACERCA DE", "ABOUT"), 10, ImVec2(quickButtonWidth, quickButtonHeight));
					SofiDrawNavigationButtonBorder(SofiAboutOpen ? IM_COL32(50, 205, 255, 255) : IM_COL32(35, 105, 145, 190));
					if (quickAboutPressed)
					{
						SofiAboutOpen = true;
						ImGui::OpenPopup("##SofiAbout");
					}
				if (SofiAboutOpen)
				{
						ImGui::SetNextWindowSize(ImVec2(380.0f, 0.0f), ImGuiCond_Appearing);
						if (ImGui::BeginPopupModal("##SofiAbout", &SofiAboutOpen, ImGuiWindowFlags_AlwaysAutoResize))
						{
							ImGui::TextUnformatted(SofiText("ACERCA DE SOFIA SPACE", "ABOUT SOFIA SPACE"));
							ImGui::Separator();
							ImGui::TextDisabled(SofiText("Contenido informativo próximamente.", "More information coming soon."));
							ImGui::Spacing();
							if (ImGui::Button(SofiText("CERRAR", "CLOSE"), ImVec2(120.0f, 34.0f)))
							{
								SofiAboutOpen = false;
								ImGui::CloseCurrentPopup();
							}
							ImGui::EndPopup();
						}
				}
				ImGui::PopStyleColor(4);
				ImGui::PopStyleVar(3);
				ImGui::End();
				ImGui::PopStyleVar();
				}
				}
			}

			if (SofiLauncherPropertiesOpen && !SofiIsOS2Skin(SofiSkinSelection))
			{
				const bool win3xProperties = (SofiIsWin3xSkin(SofiSkinSelection));
				static bool win3xPropertiesGeometryInitialized = false;
				static bool win3xPropertiesMaximized = false;
				static bool win3xPropertiesApplyGeometry = false;
				static ImVec2 win3xPropertiesRestorePos(180.0f, 90.0f);
				static ImVec2 win3xPropertiesRestoreSize(620.0f, 700.0f);
				const ImVec2 propertiesDisplay = ImGui::GetIO().DisplaySize;
				if (win3xProperties)
				{
					if (!win3xPropertiesGeometryInitialized)
					{
						win3xPropertiesRestorePos = ImVec2((propertiesDisplay.x - 620.0f) * 0.5f, (propertiesDisplay.y - 700.0f) * 0.5f);
						ImGui::SetNextWindowPos(win3xPropertiesRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(win3xPropertiesRestoreSize, ImGuiCond_Always);
						win3xPropertiesGeometryInitialized = true;
					}
					if (win3xPropertiesMaximized)
					{
						ImGui::SetNextWindowPos(ImVec2(4.0f, 4.0f), ImGuiCond_Always);
						ImGui::SetNextWindowSize(ImVec2(propertiesDisplay.x - 8.0f, propertiesDisplay.y - 8.0f), ImGuiCond_Always);
					}
					else if (win3xPropertiesApplyGeometry)
					{
						ImGui::SetNextWindowPos(win3xPropertiesRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(win3xPropertiesRestoreSize, ImGuiCond_Always);
						win3xPropertiesApplyGeometry = false;
					}
					ImGui::SetNextWindowSizeConstraints(ImVec2(420.0f, 360.0f), ImVec2(FLT_MAX, FLT_MAX));
					ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 20.0f);
					ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
					ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
					ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
					ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(128,128,128,255));
					ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
					ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224,224,224,255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192,192,192,255));
					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
					ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224,224,224,255));
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192,192,192,255));
					ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,128,255));
					ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128,128,128,255));
					ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,128,255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128,128,128,255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0,0,128,255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(192,192,192,255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(128,128,128,255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(160,160,160,255));
				}
				else
				{
					if (SofiSkinSelection != 1)
						ImGui::SetNextWindowPos(ImVec2(propertiesDisplay.x * 0.5f, propertiesDisplay.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
					else
						ImGui::SetNextWindowPos(ImVec2(180.0f, 150.0f), ImGuiCond_FirstUseEver);
					ImGui::SetNextWindowSize(ImVec2(620.0f, 700.0f), ImGuiCond_FirstUseEver);
				}
				const ImGuiWindowFlags propertiesFlags = win3xProperties
					? (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings)
					: ImGuiWindowFlags_NoCollapse;
				const bool propertiesWindowBegun = win3xProperties
					? ImGui::Begin("##Win3xGameProperties", NULL, propertiesFlags)
					: SofiBeginNeonWindow(SofiText("PROPIEDADES DEL JUEGO", "GAME PROPERTIES"), &SofiLauncherPropertiesOpen, propertiesFlags);
				if (propertiesWindowBegun)
				{
					if (win3xProperties)
					{
						const ImVec2 propertiesPos = ImGui::GetWindowPos();
						const ImVec2 propertiesSize = ImGui::GetWindowSize();
						if (!win3xPropertiesMaximized)
						{
							win3xPropertiesRestorePos = propertiesPos;
							win3xPropertiesRestoreSize = propertiesSize;
						}
						bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
						SofiWin3xDrawWindowChrome(SofiText("PROPIEDADES DEL JUEGO", "GAME PROPERTIES"), "Win3xGameProperties",
							win3xPropertiesMaximized, minimizeRequested, maximizeRequested, closeRequested, true, true);
						if (minimizeRequested || closeRequested) SofiLauncherPropertiesOpen = false;
						if (maximizeRequested)
						{
							if (!win3xPropertiesMaximized)
						{
							win3xPropertiesRestorePos = propertiesPos;
							win3xPropertiesRestoreSize = propertiesSize;
						}
						win3xPropertiesMaximized = !win3xPropertiesMaximized;
						win3xPropertiesApplyGeometry = true;
					}
						ImGui::SetCursorScreenPos(ImVec2(propertiesPos.x + 14.0f, propertiesPos.y + 39.0f));
					}
					else
						SofiCenterWindowIfAtLegacyDefault(ImVec2(180.0f, 150.0f));
					if (!SofiLauncherPropertiesWasOpen || SofiLauncherVideoDraftExe != SofiLauncherExePath || SofiLauncherAudioDraftExe != SofiLauncherExePath || SofiLauncherCoreDraftExe != SofiLauncherExePath)
						SofiLauncherInitializePropertiesDrafts(SofiLauncherExePath);
					static int selectedPropertiesSection = 0;
					auto propertiesItemFeedback = [&](bool activated) {
						if (win3xProperties) SofiWin3xSoundItemFeedback(activated);
					};
					bool propertiesTabBarOpen = false;
					if (win3xProperties)
					{
						ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
						const bool imageTabChanged = ImGui::RadioButton(SofiText("IMAGEN", "IMAGE"), &selectedPropertiesSection, 0);
						propertiesItemFeedback(imageTabChanged); ImGui::SameLine(0.0f, 22.0f);
						const bool videoTabChanged = ImGui::RadioButton(SofiText("VIDEO", "VIDEO"), &selectedPropertiesSection, 1);
						propertiesItemFeedback(videoTabChanged); ImGui::SameLine(0.0f, 22.0f);
						const bool audioTabChanged = ImGui::RadioButton(SofiText("SONIDO", "AUDIO"), &selectedPropertiesSection, 2);
						propertiesItemFeedback(audioTabChanged); ImGui::SameLine(0.0f, 22.0f);
						const bool coreTabChanged = ImGui::RadioButton("CORE", &selectedPropertiesSection, 3);
						propertiesItemFeedback(coreTabChanged);
						ImGui::PopStyleColor();
						ImGui::Separator();
					}
					else
						propertiesTabBarOpen = ImGui::BeginTabBar("##SofiGamePropertiesTabs");
					if (win3xProperties) ImGui::Indent(19.0f); // 0.5 cm: shift Win3x section content only.
					if (win3xProperties || propertiesTabBarOpen)
					{
						if (win3xProperties ? selectedPropertiesSection == 0 : ImGui::BeginTabItem(SofiText("IMAGEN", "IMAGE")))
						{
							if (win3xProperties)
								ImGui::BeginChild("##SofiGameImageOptions", ImVec2(0.0f, -104.0f), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
							ImGui::TextDisabled(SofiText("IMAGEN DE LA TARJETA  //  153 x 198", "CARD IMAGE  //  153 x 198"));
							const bool selectImagePressed = ImGui::Button(SofiText("SELECCIONAR IMAGEN", "SELECT IMAGE"), ImVec2(220.0f, 36.0f));
							propertiesItemFeedback(selectImagePressed);
							if (selectImagePressed) SofiLauncherSelectImage();
							const unsigned int previewTexture = SofiLauncherEnsureImageTexture();
							if (previewTexture)
							{
								ImGui::Spacing();
								ImGui::Image((ImTextureID)(intptr_t)previewTexture, ImVec2(153.0f, 198.0f));
								ImGui::TextDisabled(SofiText("Copia optimizada guardada en GLImage. El original no se modifica.", "Optimized copy saved in GLImage. The original is not modified."));
							}
							else ImGui::TextDisabled(SofiText("Todavía no hay una imagen seleccionada.", "No image selected yet."));
							if(!SofiLauncherImageStatus.empty())ImGui::TextWrapped("%s",SofiTranslate(SofiLauncherImageStatus.c_str()));
							if (win3xProperties) ImGui::EndChild();
							if (!win3xProperties) ImGui::EndTabItem();
						}

						if (win3xProperties ? selectedPropertiesSection == 1 : ImGui::BeginTabItem(SofiText("VIDEO", "VIDEO")))
						{
							
							ImGui::TextDisabled(SofiText("PERFIL INDIVIDUAL  //  LOS CAMBIOS GLOBALES NO SE MODIFICAN", "PER-GAME PROFILE  //  GLOBAL SETTINGS ARE NOT MODIFIED"));
							ImGui::BeginChild("##SofiGameVideoOptions", ImVec2(0.0f, -104.0f), false, (win3xProperties ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground) : ImGuiWindowFlags_AlwaysVerticalScrollbar));
							const char* headings[] = { "ADAPTADORES DE VIDEO", "3DFX VOODOO", "PRESENTACIÓN DE IMAGEN" };
							for (int group = 0; group < 3; ++group)
							{
								if (group) ImGui::Spacing();
								ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate(headings[group]));
								for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs())
								{
									if (def.group != group) continue;
									std::string& activeValue = SofiLauncherVideoDraft[def.key];
									int selected = 0;
									for (int i = 0; i < def.count; ++i) if (activeValue == def.values[i]) { selected = i; break; }
									std::vector<const char*> translatedItems;
									translatedItems.reserve(def.count);
									for (int i = 0; i < def.count; ++i) translatedItems.push_back(SofiTranslate(def.items[i]));
									ImGui::SetNextItemWidth(300.0f);
									const bool videoOptionChanged = ImGui::Combo(SofiTranslate(def.label), &selected, translatedItems.data(), def.count);
									propertiesItemFeedback(videoOptionChanged);
									if (videoOptionChanged)
									{
										activeValue = def.values[selected];
										SofiLauncherVideoDraftDirty = true;
									}
									
								}
							}
							ImGui::EndChild();
						if (!win3xProperties) ImGui::EndTabItem();
						}

						if (win3xProperties ? selectedPropertiesSection == 2 : ImGui::BeginTabItem(SofiText("SONIDO", "AUDIO")))
						{
							
							ImGui::TextDisabled(SofiText("PERFIL INDIVIDUAL  //  LOS CAMBIOS GLOBALES NO SE MODIFICAN", "PER-GAME PROFILE  //  GLOBAL SETTINGS ARE NOT MODIFIED"));
							ImGui::BeginChild("##SofiGameAudioOptions",ImVec2(0.0f,-104.0f),false,(win3xProperties ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground) : ImGuiWindowFlags_AlwaysVerticalScrollbar));
							const char* groups[]={"AUDIO","SOUNDBLASTER","VOLUMEN","AVANZADO"};
							for(int group=0;group<4;++group){if(group)ImGui::Spacing();ImGui::TextColored(ImVec4(0.25f,0.75f,1.0f,1.0f),SofiTranslate(groups[group]));
								for(const SofiAudioOptionDef& d:SofiGetAudioOptionDefs())if(d.group==group){std::string& v=SofiLauncherAudioDraft[d.key];int selected=0;for(int i=0;i<d.count;++i)if(v==d.values[i]){selected=i;break;}std::vector<const char*> labels;for(int i=0;i<d.count;++i)labels.push_back(SofiTranslate(d.items[i]));ImGui::SetNextItemWidth(300.0f);const bool audioOptionChanged=ImGui::Combo(SofiTranslate(d.label),&selected,labels.data(),d.count);propertiesItemFeedback(audioOptionChanged);if(audioOptionChanged){v=d.values[selected];SofiLauncherAudioDraftDirty=true;}if(!strcmp(d.key,"dosbox_pure_sblaster_type")&&v=="awe32")ImGui::TextDisabled(SofiText("Requiere awe32.raw junto a DOSBoxPure.exe.","Place awe32.raw next to DOSBoxPure.exe."));}
								if(group==1){const retro_core_option_v2_definition* o=NULL;int selected=0;const char* preview=NULL;mtxCoreOptions.Lock();o=SofiLauncherFindCoreOption("dosbox_pure_midi");if(o&&o->values&&o->values[0].value){const char* active=SofiLauncherAudioDraft.count("dosbox_pure_midi")?SofiLauncherAudioDraft["dosbox_pure_midi"].c_str():o->default_value;for(int i=0;o->values[i].value;++i)if(!strcmp(active,o->values[i].value)){selected=i;break;}preview=o->values[selected].label?o->values[selected].label:o->values[selected].value;}mtxCoreOptions.Unlock();if(o&&o->values&&o->values[0].value){ImGui::SetNextItemWidth(300.0f);if(ImGui::BeginCombo(SofiTranslate("MIDI Output"),SofiTranslate(preview))){SofiWin3xComboOpened();for(int i=0;o->values[i].value;++i){const char* label=SofiTranslate(o->values[i].label?o->values[i].label:o->values[i].value);if(SofiWin3xSoundSelectable(label,i==selected)){SofiLauncherAudioDraft["dosbox_pure_midi"]=o->values[i].value;SofiLauncherAudioDraftDirty=true;}if(i==selected)ImGui::SetItemDefaultFocus();}ImGui::EndCombo();}}else ImGui::TextDisabled("%s",SofiTranslate("MIDI options unavailable."));}
							}
							ImGui::EndChild();if (!win3xProperties) ImGui::EndTabItem();
						}

						if (win3xProperties ? selectedPropertiesSection == 3 : ImGui::BeginTabItem(SofiText("CORE", "CORE")))
						{
							
							ImGui::TextDisabled(SofiText("PERFIL INDIVIDUAL  //  LOS CAMBIOS GLOBALES NO SE MODIFICAN", "PER-GAME PROFILE  //  GLOBAL SETTINGS ARE NOT MODIFIED"));
							ImGui::BeginChild("##SofiGameCoreOptions",ImVec2(0.0f,-104.0f),false,(win3xProperties ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground) : ImGuiWindowFlags_AlwaysVerticalScrollbar));
							const char* groupNames[]={"HARDWARE","OTROS SO","ESTADÍSTICAS"};
							for(int group=0;group<3;++group)
							{
								if(group)ImGui::Spacing();
								ImGui::TextColored(ImVec4(0.25f,0.75f,1.0f,1.0f),SofiTranslate(groupNames[group]));
								for(const SofiLauncherCoreOptionDef& d:SofiLauncherGetCoreOptionDefs())if(d.group==group)
								{
									std::vector<std::string> values,labels;std::string current=SofiLauncherCoreDraft[d.key];std::string preview=current;
									mtxCoreOptions.Lock();const retro_core_option_v2_definition* o=SofiLauncherFindCoreOption(d.key);if(o&&o->values)for(int i=0;o->values[i].value;++i){values.push_back(o->values[i].value);labels.push_back(o->values[i].label?o->values[i].label:o->values[i].value);}mtxCoreOptions.Unlock();
									int selected=0;for(int i=0;i<(int)values.size();++i)if(values[i]==current){selected=i;break;}
									if(values.empty()){ImGui::TextDisabled("%s: %s",SofiTranslate(d.label),SofiTranslate("unavailable"));continue;}
									preview=labels[selected];ImGui::SetNextItemWidth(300.0f);
									if(ImGui::BeginCombo(SofiTranslate(d.label),SofiTranslate(preview.c_str())))
									{
										SofiWin3xComboOpened();
										for(int i=0;i<(int)values.size();++i){const char* item=SofiTranslate(labels[i].c_str());if(SofiWin3xSoundSelectable(item,i==selected)){SofiLauncherCoreDraft[d.key]=values[i];SofiLauncherCoreDraftDirty=true;}if(i==selected)ImGui::SetItemDefaultFocus();}
										ImGui::EndCombo();
									}
									
								}
							}
							ImGui::EndChild();
							if (!win3xProperties) ImGui::EndTabItem();
						}
						if (!win3xProperties) ImGui::EndTabBar();
					}
					if (win3xProperties) ImGui::Unindent(19.0f);
					if (!win3xProperties) ImGui::Separator();
					if (!SofiLauncherProfileStatus.empty()) ImGui::TextWrapped("%s", SofiTranslate(SofiLauncherProfileStatus.c_str()));
					if (SofiLauncherVideoDraftDirty || SofiLauncherAudioDraftDirty || SofiLauncherCoreDraftDirty) ImGui::TextDisabled(SofiText("CAMBIOS SIN GUARDAR", "UNSAVED CHANGES"));
					bool saveProperties = false, resetProperties = false, cancelProperties = false;
					const float footerButtonsWidth = win3xProperties ? (82.0f * 3.0f + 8.0f * 2.0f) : (140.0f * 3.0f + ImGui::GetStyle().ItemSpacing.x * 2.0f);
					if (win3xProperties)
					{
						const float footerRightMargin = 24.0f, footerBottomMargin = 22.0f;
						ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 34.0f);
						ImGui::SetCursorPosX(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - footerRightMargin - footerButtonsWidth);
						auto drawWin3xButton = [&](const char* id, const char* label) -> bool
						{
							const ImVec2 buttonSize(82.0f, 24.0f);
							const ImVec2 buttonPos = ImGui::GetCursorScreenPos();
							const bool pressed = ImGui::InvisibleButton(id, buttonSize);
							const bool activated = ImGui::IsItemActivated();
							if (activated) SofiPlaySystemSound("SELECT");
							if (pressed) SofiPlaySystemSound("ENTER");
							const bool active = ImGui::IsItemActive();
							ImDrawList* draw = ImGui::GetWindowDrawList();
							const ImVec2 buttonMax(buttonPos.x + buttonSize.x, buttonPos.y + buttonSize.y);
							const ImU32 black = IM_COL32(0, 0, 0, 255);
							const ImU32 dark = IM_COL32(64, 64, 64, 255);
							const ImU32 shadow = IM_COL32(128, 128, 128, 255);
							const ImU32 face = IM_COL32(192, 192, 192, 255);
							const ImU32 white = IM_COL32(255, 255, 255, 255);
							draw->AddRectFilled(buttonPos, buttonMax, face);
							draw->AddRect(buttonPos, buttonMax, black, 0.0f, 0, 1.0f);
							if (active)
							{
								draw->AddLine(ImVec2(buttonPos.x + 1.0f, buttonPos.y + 1.0f), ImVec2(buttonMax.x - 2.0f, buttonPos.y + 1.0f), dark);
								draw->AddLine(ImVec2(buttonPos.x + 1.0f, buttonPos.y + 1.0f), ImVec2(buttonPos.x + 1.0f, buttonMax.y - 2.0f), dark);
								draw->AddLine(ImVec2(buttonPos.x + 1.0f, buttonMax.y - 2.0f), ImVec2(buttonMax.x - 2.0f, buttonMax.y - 2.0f), white);
								draw->AddLine(ImVec2(buttonMax.x - 2.0f, buttonPos.y + 1.0f), ImVec2(buttonMax.x - 2.0f, buttonMax.y - 2.0f), white);
								draw->AddLine(ImVec2(buttonPos.x + 2.0f, buttonPos.y + 2.0f), ImVec2(buttonMax.x - 3.0f, buttonPos.y + 2.0f), shadow);
								draw->AddLine(ImVec2(buttonPos.x + 2.0f, buttonPos.y + 2.0f), ImVec2(buttonPos.x + 2.0f, buttonMax.y - 3.0f), shadow);
							}
							else
							{
								draw->AddLine(ImVec2(buttonPos.x + 1.0f, buttonPos.y + 1.0f), ImVec2(buttonMax.x - 2.0f, buttonPos.y + 1.0f), white);
								draw->AddLine(ImVec2(buttonPos.x + 1.0f, buttonPos.y + 1.0f), ImVec2(buttonPos.x + 1.0f, buttonMax.y - 2.0f), white);
								draw->AddLine(ImVec2(buttonPos.x + 1.0f, buttonMax.y - 2.0f), ImVec2(buttonMax.x - 2.0f, buttonMax.y - 2.0f), dark);
								draw->AddLine(ImVec2(buttonMax.x - 2.0f, buttonPos.y + 1.0f), ImVec2(buttonMax.x - 2.0f, buttonMax.y - 2.0f), dark);
								draw->AddLine(ImVec2(buttonPos.x + 2.0f, buttonMax.y - 3.0f), ImVec2(buttonMax.x - 3.0f, buttonMax.y - 3.0f), shadow);
								draw->AddLine(ImVec2(buttonMax.x - 3.0f, buttonPos.y + 2.0f), ImVec2(buttonMax.x - 3.0f, buttonMax.y - 3.0f), shadow);
							}
							const ImVec2 textSize = ImGui::CalcTextSize(label);
							const ImVec2 textPos(buttonPos.x + (buttonSize.x - textSize.x) * 0.5f + (active ? 1.0f : 0.0f),
								buttonPos.y + (buttonSize.y - textSize.y) * 0.5f + (active ? 1.0f : 0.0f));
							draw->AddText(textPos, black, label);
							return pressed;
						};
						saveProperties = drawWin3xButton("##Win3xSaveProperties", SofiText("GUARDAR", "SAVE"));
						ImGui::SameLine(0.0f, 8.0f);
						resetProperties = drawWin3xButton("##Win3xResetProperties", SofiText("RESTAURAR", "RESET"));
						ImGui::SameLine(0.0f, 8.0f);
						cancelProperties = drawWin3xButton("##Win3xCancelProperties", SofiText("CANCELAR", "CANCEL"));
					}
					else
					{
						ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetStyle().WindowPadding.y - 36.0f);
						ImGui::SetCursorPosX(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - footerButtonsWidth);
						saveProperties = ImGui::Button(SofiText("GUARDAR", "SAVE"), ImVec2(140.0f, 36.0f));
						ImGui::SameLine();
						resetProperties = ImGui::Button(SofiText("RESTABLECER", "RESET"), ImVec2(140.0f, 36.0f));
						ImGui::SameLine();
						cancelProperties = ImGui::Button(SofiText("CANCELAR", "CANCEL"), ImVec2(140.0f, 36.0f));
					}
					if (saveProperties)
					{
						const std::string filterValue = SofiLauncherVideoDraft["interface_crtfilter"];
						const int filter = filterValue == "false" ? 0 : atoi(filterValue.c_str());
						std::string cyclesMax = SofiLauncherVideoDraftCyclesMax;
						auto cycles = SofiLauncherCoreDraft.find("dosbox_pure_cycles_max");
						if (cycles != SofiLauncherCoreDraft.end()) cyclesMax = cycles->second;
						if (SofiLauncherSaveGameProfile(SofiLauncherExePath, filter, cyclesMax, SofiLauncherVideoDraft, SofiLauncherAudioDraft, SofiLauncherCoreDraft))
						{
							SofiLauncherVideoDraftCyclesMax = cyclesMax;
							SofiLauncherVideoDraftDirty = false; SofiLauncherAudioDraftDirty = false; SofiLauncherCoreDraftDirty = false;
							SofiLauncherProfileStatus = SofiText("Perfil completo guardado para este juego.", "Complete profile saved for this game.");
						}
						else SofiLauncherProfileStatus = SofiText("No se pudo guardar el perfil del juego.", "Could not save the game profile.");
					}
					if (resetProperties) SofiLauncherResetPropertiesDraftsToDefaults();
					if (cancelProperties)
					{
						SofiLauncherDiscardPropertiesDrafts();
						SofiLauncherPropertiesOpen = false;
					}
				}
				ImGui::End();
				if (win3xProperties)
				{
					ImGui::PopStyleColor(22);
					ImGui::PopStyleVar(4);
				}
			}
			if (!SofiLauncherPropertiesOpen) SofiLauncherDiscardPropertiesDrafts();

			// AUDIO Win3x: only the window frame and geometry change; all audio controls remain shared.
			if (SofiAudioPanelOpen)
			{
				if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
				{
					const ImVec2 display = ImGui::GetIO().DisplaySize;
					const ImVec2 fixedSize(610.0f, 776.0f); // +1 cm aprox. de alto para dar espacio al pie
					if (!SofiWin3xAudioGeometryInitialized)
					{
						const float os2TopInset = SofiIsOS2Skin(SofiSkinSelection) ? 50.0f / SOFI_OS2_WORKSPACE_ZOOM : 0.0f;
						SofiWin3xAudioRestorePos = ImVec2((display.x - fixedSize.x) * 0.5f,
							os2TopInset + (display.y - os2TopInset - fixedSize.y) * 0.5f);
						SofiWin3xAudioRestoreSize = fixedSize;
						SofiWin3xAudioGeometryInitialized = true;
					}
					SofiWin3xAudioMaximized = false;
					ImGui::SetNextWindowPos(SofiWin3xAudioRestorePos, ImGuiCond_Always);
					ImGui::SetNextWindowSize(fixedSize, ImGuiCond_Always);
					ImGuiWindowFlags audioFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
						ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize;
					ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
					ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
					ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
					ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
					ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(96,96,96,255));
					ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
					ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224,224,224,255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192,192,192,255));
					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
					ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224,224,224,255));
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192,192,192,255));
					ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,128,255));
					ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,0,255));
					if (ImGui::Begin("##Win3xAudioPanel", NULL, audioFlags))
					{
						const ImVec2 wp = ImGui::GetWindowPos();
						const ImVec2 ws = ImGui::GetWindowSize();
						SofiWin3xAudioRestorePos = wp;
						bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
						SofiWin3xDrawWindowChrome(SofiText("SOFI SONIDO", "SOFI AUDIO"), SofiText("SONIDO", "AUDIO"), false, minimizeRequested, maximizeRequested, closeRequested, true, false);
						// Win3x title-bar dragging handled directly, independently of ImGui item order.
						static bool SofiWin3xAudioDragging = false;
						const ImVec2 audioDragMin(wp.x + 32.0f, wp.y + 5.0f);
						const ImVec2 audioDragMax(wp.x + ws.x - 32.0f, wp.y + 32.0f);
						if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
							ImGui::IsMouseHoveringRect(audioDragMin, audioDragMax, false))
						{
							SofiWin3xAudioDragging = true;
							ImGui::SetWindowFocus();
						}
						if (SofiWin3xAudioDragging && ImGui::IsMouseDown(ImGuiMouseButton_Left))
						{
							const ImVec2 dragDelta = ImGui::GetIO().MouseDelta;
							const ImVec2 movedPos(wp.x + dragDelta.x, wp.y + dragDelta.y);
							ImGui::SetWindowPos(movedPos, ImGuiCond_Always);
							SofiWin3xAudioRestorePos = movedPos;
						}
						else
							SofiWin3xAudioDragging = false;
						if (minimizeRequested || closeRequested) SofiAudioPanelOpen = false;

						ImDrawList* dl = ImGui::GetWindowDrawList();
						const float margin = 20.0f, gap = 20.0f;
						const float contentW = ws.x - margin * 2.0f;
						const float colW = (contentW - gap) * 0.5f;
						const float leftX = margin, rightX = margin + colW + gap;
						const float generalY = 78.0f, generalH = 190.0f, lowerY = 288.0f;
						const float lowerH = 738.0f - lowerY - 68.0f; // conservar la altura original de los marcos interiores
						const float sbH = 275.0f, midiY = lowerY + sbH + 18.0f, midiH = lowerH - sbH - 18.0f;
						auto frame = [&](const char* title, float x, float y, float w, float h)
						{
							ImVec2 p(wp.x+x,wp.y+y), q(p.x+w,p.y+h);
							ImVec2 ts=ImGui::CalcTextSize(title);
							dl->AddRect(p,q,IM_COL32(0,0,0,255));
							dl->AddRectFilled(ImVec2(p.x+8,p.y-7),ImVec2(p.x+ts.x+16,p.y+7),IM_COL32(255,255,255,255));
							dl->AddText(ImVec2(p.x+11,p.y-7),IM_COL32(0,0,0,255),title);
						};
						auto label = [&](const char* t,float x,float y)
						{
							ImGui::SetCursorScreenPos(ImVec2(wp.x+x,wp.y+y));
							ImGui::TextUnformatted(t);
						};
						auto comboAt = [&](const char* id,const char* key,const char* const* items,const char* const* values,int count,const char* def,float x,float y,float width)
						{
							int selected=0;
							mtxCoreOptions.Lock(); const char* active=GetSetting(key,def);
							for(int i=0;i<count;++i) if(active&&!strcmp(active,values[i])){selected=i;break;}
							mtxCoreOptions.Unlock();
							ImGui::SetCursorScreenPos(ImVec2(wp.x+x,wp.y+y)); ImGui::SetNextItemWidth(width);
							ImGui::PushID(id);
							if(ImGui::BeginCombo("##value",SofiTranslate(items[selected])))
							{
								SofiWin3xComboOpened();
								for(int i=0;i<count;++i) if(SofiWin3xSoundSelectable(SofiTranslate(items[i]),i==selected)) SofiVideoSetSetting(key,values[i]);
								ImGui::EndCombo();
							}
							{
								const ImVec2 a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
								dl->AddRect(ImVec2(a.x-1.0f,a.y-1.0f),ImVec2(b.x+1.0f,b.y+1.0f),IM_COL32(0,0,0,255));
							}
							ImGui::PopID();
						};
						auto check = [&](const char* id,const char* title,const char* key,const char* offValue,const char* onValue,float x,float y)
						{
							bool value=false;
							mtxCoreOptions.Lock();
							const char* active=GetSetting(key,offValue);
							value=active && !strcmp(active,onValue);
							mtxCoreOptions.Unlock();
							ImGui::SetCursorScreenPos(ImVec2(wp.x+x,wp.y+y));
							if(ImGui::InvisibleButton(id,ImVec2(260.0f,22.0f))) SofiVideoSetSetting(key,value?offValue:onValue);
							ImVec2 p=ImGui::GetItemRectMin();
							ImVec2 b0(p.x,p.y+3),b1(p.x+14,p.y+17);
							dl->AddRectFilled(b0,b1,IM_COL32(255,255,255,255));
							dl->AddRect(b0,b1,IM_COL32(0,0,0,255));
							if(value){dl->AddLine(ImVec2(b0.x+3,b0.y+3),ImVec2(b1.x-3,b1.y-3),IM_COL32(0,0,0,255),1.5f);dl->AddLine(ImVec2(b0.x+3,b1.y-3),ImVec2(b1.x-3,b0.y+3),IM_COL32(0,0,0,255),1.5f);}
							dl->AddText(ImVec2(p.x+22,p.y+2),IM_COL32(0,0,0,255),title);
						};
						frame("General",margin,generalY,contentW,generalH);
						frame("Sound Blaster",leftX,lowerY,colW,sbH);
						frame("MIDI",leftX,midiY,colW,midiH);
						const float volumeFrameH = lowerH + 28.0f; // extender solo el cuadro Volumen 0,75 cm aprox.
						frame(SofiText("Volumen","Volume"),rightX,lowerY,colW,volumeFrameH);

						label(SofiText("Latencia de audio (ms)","Audio latency (ms)"),margin+14,generalY+22);
						int latency=25;
						mtxCoreOptions.Lock();
						const char* latencySetting=GetSetting("interface_audiolatency","25");
						if(latencySetting) latency=atoi(latencySetting);
						mtxCoreOptions.Unlock();
						latency=ImClamp(((latency+2)/5)*5,10,100);
						ImGui::SetCursorScreenPos(ImVec2(wp.x+margin+14,wp.y+generalY+46));
						ImGui::SetNextItemWidth(150.0f);
						if(ImGui::InputInt("##AudioLatencyMs",&latency,5,10))
						{
							latency=ImClamp(((latency+2)/5)*5,10,100);
							SofiVideoSetSetting("interface_audiolatency",std::to_string(latency).c_str());
						}
						{
							const ImVec2 a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
							const float stepButtonsWidth = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemInnerSpacing.x * 2.0f;
							dl->AddRect(ImVec2(a.x-1.0f,a.y-1.0f),ImVec2(b.x-stepButtonsWidth+1.0f,b.y+1.0f),IM_COL32(0,0,0,255));
						}
						const float generalRightColumnX=rightX+14.0f;
						check("##StereoSwap",SofiText("Intercambiar canales estéreo","Swap stereo channels"),"dosbox_pure_swapstereo","false","true",generalRightColumnX,generalY+42);
						check("##GUS","Gravis Ultrasound","dosbox_pure_gus","false","true",generalRightColumnX,generalY+78);
						check("##Tandy","Tandy Sound","dosbox_pure_tandysound","auto","on",generalRightColumnX,generalY+114);
						ImGui::SetCursorScreenPos(ImVec2(wp.x+margin+14,wp.y+generalY+151));
						ImGui::TextDisabled(SofiText("Gravis Ultrasound requiere reiniciar el emulador. Puerto 0x240, IRQ 5, DMA 3.","Gravis Ultrasound requires an emulator restart. Port 0x240, IRQ 5, DMA 3."));

						const float ix=leftX+14, iw=colW-28;
						static const char* sbTypeItems[]={"SoundBlaster 16 (default)","SoundBlaster AWE32 / EMU8000","SoundBlaster Pro 2","SoundBlaster Pro","SoundBlaster 2.0","SoundBlaster 1.0","GameBlaster","none"};
						static const char* sbTypeValues[]={"sb16","awe32","sbpro2","sbpro1","sb2","sb1","gb","none"};
						static const char* sbConfigItems[]={"Port 0x220, IRQ 7, DMA 1/5","Port 0x220, IRQ 5, DMA 1/5","Port 0x240, IRQ 7, DMA 1/5","Port 0x240, IRQ 7, DMA 3/7","Port 0x240, IRQ 2, DMA 3/7","Port 0x240, IRQ 5, DMA 3/5","Port 0x240, IRQ 5, DMA 1/5","Port 0x240, IRQ 10, DMA 3/7","Port 0x280, IRQ 10, DMA 0/6","Port 0x280, IRQ 5, DMA 1/5"};
						static const char* sbConfigValues[]={"A220 I7 D1 H5","A220 I5 D1 H5","A240 I7 D1 H5","A240 I7 D3 H7","A240 I2 D3 H7","A240 I5 D3 H5","A240 I5 D1 H5","A240 I10 D3 H7","A280 I10 D0 H6","A280 I5 D1 H5"};
						static const char* fmItems[]={"Auto (based on SoundBlaster type)","CMS","OPL-2","Dual OPL-2","OPL-3","OPL-3 Gold","Disabled"};
						static const char* fmValues[]={"auto","cms","opl2","dualopl2","opl3","opl3gold","none"};
						label(SofiText("Tipo de Sound Blaster","Sound Blaster type"),ix,lowerY+20);
						comboAt("sbtype","dosbox_pure_sblaster_type",sbTypeItems,sbTypeValues,IM_ARRAYSIZE(sbTypeItems),"sb16",ix,lowerY+42,iw);
						label(SofiText("Configuración (1-10)","Configuration (1-10)"),ix,lowerY+91);
						int configIndex=1;
						mtxCoreOptions.Lock(); const char* config=GetSetting("dosbox_pure_sblaster_conf","A220 I7 D1 H5");
						for(int i=0;i<IM_ARRAYSIZE(sbConfigValues);++i) if(config&&!strcmp(config,sbConfigValues[i])) configIndex=i+1;
						mtxCoreOptions.Unlock();
						ImGui::SetCursorScreenPos(ImVec2(wp.x+ix,wp.y+lowerY+113)); ImGui::SetNextItemWidth(76);
						if(ImGui::InputInt("##SBConfigIndex",&configIndex,1,1)){configIndex=ImClamp(configIndex,1,10);SofiVideoSetSetting("dosbox_pure_sblaster_conf",sbConfigValues[configIndex-1]);}
						{
							const ImVec2 a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
							const float stepButtonsWidth = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemInnerSpacing.x * 2.0f;
							dl->AddRect(ImVec2(a.x-1.0f,a.y-1.0f),ImVec2(b.x-stepButtonsWidth+1.0f,b.y+1.0f),IM_COL32(0,0,0,255));
						}
						configIndex=ImClamp(configIndex,1,10);
						ImGui::SameLine(); ImGui::TextWrapped("%s",sbConfigItems[configIndex-1]);
						label(SofiText("Modo AdLib / FM","AdLib / FM mode"),ix,lowerY+158);
						comboAt("fm","dosbox_pure_sblaster_adlib_mode",fmItems,fmValues,IM_ARRAYSIZE(fmItems),"auto",ix,lowerY+180,iw);
						check("##NukedOPL3","High quality Nuked OPL3","dosbox_pure_sblaster_adlib_emu","default","nuked",ix,lowerY+224);
						mtxCoreOptions.Lock(); const char* activeType=GetSetting("dosbox_pure_sblaster_type","sb16"); bool awe=activeType&&!strcmp(activeType,"awe32"); mtxCoreOptions.Unlock();
						if(awe){ImGui::SetCursorScreenPos(ImVec2(wp.x+ix,wp.y+lowerY+258));dl->AddText(ImGui::GetFont(),ImGui::GetFontSize()*0.82f,ImGui::GetCursorScreenPos(),IM_COL32(96,96,96,255),SofiText("Requiere awe32.raw junto a DOSBoxPure.exe.","Place awe32.raw next to DOSBoxPure.exe."));}

						label(SofiText("Salida MIDI","MIDI output"),ix,midiY+20);
						{
							const retro_core_option_v2_definition* midiOption=NULL; int midiSelected=0; const char* midiPreview="MIDI options unavailable";
							mtxCoreOptions.Lock();
							for(const retro_core_option_v2_definition* it=SofiCoreOptionDefinitions;it&&it->key;++it) if(!strcmp(it->key,"dosbox_pure_midi")){midiOption=it;break;}
							if(midiOption&&midiOption->values&&midiOption->values[0].value){const char* active=GetSetting("dosbox_pure_midi",midiOption->default_value);for(int i=0;midiOption->values[i].value;++i)if(active&&!strcmp(active,midiOption->values[i].value)){midiSelected=i;break;}midiPreview=SofiTranslate(midiOption->values[midiSelected].label?midiOption->values[midiSelected].label:midiOption->values[midiSelected].value); if(midiPreview && !strncmp(midiPreview,"General MIDI SoundFont: ",24)) midiPreview += 24;}
							mtxCoreOptions.Unlock();
							ImGui::SetCursorScreenPos(ImVec2(wp.x+ix,wp.y+midiY+43)); ImGui::SetNextItemWidth(iw);
							if(ImGui::BeginCombo("##MIDIOutput",midiPreview)){SofiWin3xComboOpened();if(midiOption&&midiOption->values)for(int i=0;midiOption->values[i].value;++i){const char* t=SofiTranslate(midiOption->values[i].label?midiOption->values[i].label:midiOption->values[i].value);if(SofiWin3xSoundSelectable(t,i==midiSelected))SofiVideoSetSetting("dosbox_pure_midi",midiOption->values[i].value);}ImGui::EndCombo();}
							{
								const ImVec2 a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
								dl->AddRect(ImVec2(a.x-1.0f,a.y-1.0f),ImVec2(b.x+1.0f,b.y+1.0f),IM_COL32(0,0,0,255));
							}
						}

						static const char* volKeys[]={"dosbox_pure_volume_sb","dosbox_pure_volume_midi","dosbox_pure_volume_adlib","dosbox_pure_volume_speaker","dosbox_pure_volume_cdrom","dosbox_pure_volume_other"};
						static const char* volLabels[]={"Sound Blaster","MIDI Synthesizer","AdLib","PC-Speaker","CD-ROM Audio","Other Devices"};
						static const char* volValues[]={"0.05","0.1","0.15","0.2","0.25","0.3","0.35","0.4","0.45","0.5","0.55","0.6","0.65","0.7","0.75","0.8","0.85","0.9","0.95","1.0","1.1","1.2","1.3","1.4","1.5","1.6","1.7","1.8","1.9","2.0","2.25","2.5","2.75","3.0","3.25","3.5","3.75","4.0","4.25","4.5","4.75","5.0"};
						for(int ch=0;ch<6;++ch)
						{
							float v=1.0f; mtxCoreOptions.Lock(); const char* raw=GetSetting(volKeys[ch],"1.0"); if(raw)v=(float)atof(raw); mtxCoreOptions.Unlock();
							int pct=ImClamp((int)(v*100.0f+0.5f),5,500);
							float yy=lowerY+22.0f+ch*66.0f;
							label(volLabels[ch],rightX+14,yy);
							ImGui::SetCursorScreenPos(ImVec2(wp.x+rightX+14,wp.y+yy+24));
							ImGui::Text("%d%%",pct);
							ImGui::SetCursorScreenPos(ImVec2(wp.x+rightX+68,wp.y+yy+20));
							ImGui::SetNextItemWidth(colW-88);
							const ImVec2 volumeSliderPos=ImGui::GetCursorScreenPos();
							const float volumeSliderWidth=colW-88.0f;
							ImGui::PushID(ch);
							int slider=pct;
							if(ImGui::SliderInt("##Volume",&slider,5,500,"%d%%"))
							{
								int best=0,dist=10000;
								for(int j=0;j<IM_ARRAYSIZE(volValues);++j){int candidate=(int)(atof(volValues[j])*100.0f+0.5f);int d=abs(candidate-slider);if(d<dist){dist=d;best=j;}}
								SofiVideoSetSetting(volKeys[ch],volValues[best]);
							}
							const ImVec2 itemMin = ImGui::GetItemRectMin();
							const ImVec2 itemMax = ImGui::GetItemRectMax();
							const float trackY = itemMin.y + (itemMax.y - itemMin.y) * 0.5f;
							dl->AddLine(ImVec2(volumeSliderPos.x+4.0f,trackY),ImVec2(volumeSliderPos.x+volumeSliderWidth-4.0f,trackY),IM_COL32(0,0,0,255),1.0f);
							const float grabHalf = ImGui::GetStyle().GrabMinSize * 0.5f;
							const float t = ImClamp((slider - 5.0f) / 495.0f, 0.0f, 1.0f);
							const float grabCenter = volumeSliderPos.x + grabHalf + t * (volumeSliderWidth - 2.0f * grabHalf);
							dl->AddRectFilled(ImVec2(grabCenter-grabHalf,itemMin.y+2.0f),ImVec2(grabCenter+grabHalf,itemMax.y-2.0f),ImGui::GetColorU32(ImGuiCol_SliderGrab));
							ImGui::PopID();
						}
						// Win3x footer: same beveled button and spacing as the other property panels.
						const float acceptRightMargin = 24.0f, acceptBottomMargin = 22.0f;
						const ImVec2 acceptSize(82.0f, 24.0f);
						ImGui::SetCursorScreenPos(ImVec2(
							wp.x + ws.x - ImGui::GetStyle().WindowPadding.x - acceptRightMargin - acceptSize.x,
							wp.y + ws.y - acceptBottomMargin - acceptSize.y));
						if (SofiWin3xDrawBeveledButton("##Win3xAudioAccept", SofiText("ACEPTAR", "OK"), acceptSize))
						{
							SofiPlaySystemSound("ENTER");
							SofiAudioPanelOpen = false;
						}
					}

					ImGui::End();
					ImGui::PopStyleColor(16);
					ImGui::PopStyleVar(3);
				}
				else
				{
				if (SofiSkinSelection != 1)
					ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
				else
					ImGui::SetNextWindowPos(ImVec2(116.0f, 104.0f), ImGuiCond_FirstUseEver);
				ImGui::SetNextWindowSize(ImVec2(560.0f, 680.0f), ImGuiCond_FirstUseEver);
				if (SofiBeginNeonWindow("SOFI AUDIO", &SofiAudioPanelOpen,
					ImGuiWindowFlags_NoCollapse))
				{
					SofiCenterWindowIfAtLegacyDefault(ImVec2(116.0f, 104.0f));
					ImGui::TextDisabled(SofiTranslate("CONFIGURACIÓN ACTIVA  //  CAMBIOS EN EL EMULADOR"));
					ImGui::Separator();
					ImGui::BeginChild("##SofiAudioOptions", ImVec2(0.0f, 0.0f), false,
						ImGuiWindowFlags_AlwaysVerticalScrollbar);

					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("AUDIO"));
					static const char* latencyItems[] = { "10 ms", "15 ms", "20 ms", "25 ms", "30 ms", "35 ms", "40 ms", "45 ms", "50 ms", "55 ms", "60 ms", "65 ms", "70 ms", "75 ms", "80 ms", "85 ms", "90 ms", "95 ms", "100 ms" };
					static const char* latencyValues[] = { "10", "15", "20", "25", "30", "35", "40", "45", "50", "55", "60", "65", "70", "75", "80", "85", "90", "95", "100" };
					SofiVideoCombo("Audio Latency", "interface_audiolatency", latencyItems, latencyValues, IM_ARRAYSIZE(latencyItems), "25");
					ImGui::TextDisabled(SofiText("Versión independiente: la frecuencia de muestreo queda fijada por la compilación; la latencia se puede configurar.", "Standalone build: sample rate is fixed by the build; latency is configurable."));

					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("SOUNDBLASTER"));
					static const char* sbConfigItems[] = {
						"Port 0x220, IRQ 7, 8-Bit DMA 1, 16-bit DMA 5", "Port 0x220, IRQ 5, 8-Bit DMA 1, 16-bit DMA 5",
						"Port 0x240, IRQ 7, 8-Bit DMA 1, 16-bit DMA 5", "Port 0x240, IRQ 7, 8-Bit DMA 3, 16-bit DMA 7",
						"Port 0x240, IRQ 2, 8-Bit DMA 3, 16-bit DMA 7", "Port 0x240, IRQ 5, 8-Bit DMA 3, 16-bit DMA 5",
						"Port 0x240, IRQ 5, 8-Bit DMA 1, 16-bit DMA 5", "Port 0x240, IRQ 10, 8-Bit DMA 3, 16-bit DMA 7",
						"Port 0x280, IRQ 10, 8-Bit DMA 0, 16-bit DMA 6", "Port 0x280, IRQ 5, 8-Bit DMA 1, 16-bit DMA 5"
					};
					static const char* sbConfigValues[] = { "A220 I7 D1 H5", "A220 I5 D1 H5", "A240 I7 D1 H5", "A240 I7 D3 H7", "A240 I2 D3 H7", "A240 I5 D3 H5", "A240 I5 D1 H5", "A240 I10 D3 H7", "A280 I10 D0 H6", "A280 I5 D1 H5" };
					SofiVideoCombo("SoundBlaster Settings", "dosbox_pure_sblaster_conf", sbConfigItems, sbConfigValues, IM_ARRAYSIZE(sbConfigItems), "A220 I7 D1 H5");

					ImGui::Spacing();
 					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("MIDI OUTPUT"));
					SofiMidiCombo();

					static const char* volumeItems[] = { "5%", "10%", "15%", "20%", "25%", "30%", "35%", "40%", "45%", "50%", "55%", "60%", "65%", "70%", "75%", "80%", "85%", "90%", "95%", "100%", "110%", "120%", "130%", "140%", "150%", "160%", "170%", "180%", "190%", "200%", "225%", "250%", "275%", "300%", "325%", "350%", "375%", "400%", "425%", "450%", "475%", "500%" };
					static const char* volumeValues[] = { "0.05", "0.1", "0.15", "0.2", "0.25", "0.3", "0.35", "0.4", "0.45", "0.5", "0.55", "0.6", "0.65", "0.7", "0.75", "0.8", "0.85", "0.9", "0.95", "1.0", "1.1", "1.2", "1.3", "1.4", "1.5", "1.6", "1.7", "1.8", "1.9", "2.0", "2.25", "2.5", "2.75", "3.0", "3.25", "3.5", "3.75", "4.0", "4.25", "4.5", "4.75", "5.0" };
					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("VOLUMEN"));
					SofiVideoCombo("Sound Blaster", "dosbox_pure_volume_sb", volumeItems, volumeValues, IM_ARRAYSIZE(volumeItems), "1.0");
					SofiVideoCombo("MIDI Synthesizer", "dosbox_pure_volume_midi", volumeItems, volumeValues, IM_ARRAYSIZE(volumeItems), "1.0");
					SofiVideoCombo("Adlib", "dosbox_pure_volume_adlib", volumeItems, volumeValues, IM_ARRAYSIZE(volumeItems), "1.0");
					SofiVideoCombo("PC-Speaker", "dosbox_pure_volume_speaker", volumeItems, volumeValues, IM_ARRAYSIZE(volumeItems), "1.0");
					SofiVideoCombo("CD-ROM Audio", "dosbox_pure_volume_cdrom", volumeItems, volumeValues, IM_ARRAYSIZE(volumeItems), "1.0");
					SofiVideoCombo("Other Devices", "dosbox_pure_volume_other", volumeItems, volumeValues, IM_ARRAYSIZE(volumeItems), "1.0");

					static const char* sbTypeItems[] = { "SoundBlaster 16 (default)", "SoundBlaster AWE32 / EMU8000", "SoundBlaster Pro 2", "SoundBlaster Pro", "SoundBlaster 2.0", "SoundBlaster 1.0", "GameBlaster", "none" };
					static const char* sbTypeValues[] = { "sb16", "awe32", "sbpro2", "sbpro1", "sb2", "sb1", "gb", "none" };
					static const char* fmModeItems[] = { "Auto (based on SoundBlaster type)", "CMS (Creative Music System / GameBlaster)", "OPL-2", "Dual OPL-2", "OPL-3", "OPL-3 Gold", "Disabled" };
					static const char* fmModeValues[] = { "auto", "cms", "opl2", "dualopl2", "opl3", "opl3gold", "none" };
					static const char* adlibProviderItems[] = { "Default", "High quality Nuked OPL3" };
					static const char* adlibProviderValues[] = { "default", "nuked" };
					static const char* gusItems[] = { "Off (default)", "On" };
					static const char* gusValues[] = { "false", "true" };
					static const char* tandyItems[] = { "Off (default)", "On" };
					static const char* tandyValues[] = { "auto", "on" };
					static const char* stereoItems[] = { "Off (default)", "On" };
					static const char* stereoValues[] = { "false", "true" };

					ImGui::Spacing();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("AVANZADO"));
					SofiVideoCombo("SoundBlaster Type (restart required)", "dosbox_pure_sblaster_type", sbTypeItems, sbTypeValues, IM_ARRAYSIZE(sbTypeItems), "sb16");
					{
						mtxCoreOptions.Lock();
						const char* activeType = GetSetting("dosbox_pure_sblaster_type", "sb16");
						const bool awe32Active = activeType && !strcmp(activeType, "awe32");
						mtxCoreOptions.Unlock();
						if (awe32Active) ImGui::TextDisabled(SofiText("Requiere awe32.raw junto a DOSBoxPure.exe.", "Place awe32.raw next to DOSBoxPure.exe."));
					}
					SofiVideoCombo("SoundBlaster Adlib/FM Mode", "dosbox_pure_sblaster_adlib_mode", fmModeItems, fmModeValues, IM_ARRAYSIZE(fmModeItems), "auto");
					SofiVideoCombo("SoundBlaster Adlib Provider", "dosbox_pure_sblaster_adlib_emu", adlibProviderItems, adlibProviderValues, IM_ARRAYSIZE(adlibProviderItems), "default");
					SofiVideoCombo("Enable Gravis Ultrasound (restart required)", "dosbox_pure_gus", gusItems, gusValues, IM_ARRAYSIZE(gusItems), "false");
					SofiVideoCombo("Enable Tandy Sound Device (restart required)", "dosbox_pure_tandysound", tandyItems, tandyValues, IM_ARRAYSIZE(tandyItems), "auto");
					SofiVideoCombo("Swap Stereo Channels", "dosbox_pure_swapstereo", stereoItems, stereoValues, IM_ARRAYSIZE(stereoItems), "false");

					ImGui::EndChild();
				}
				ImGui::End();
			}
			if (sofiAudioPanelWasOpen && !SofiAudioPanelOpen)
				SynchronizeSettings(true);
			sofiAudioPanelWasOpen = SofiAudioPanelOpen;

			}
			if (sofiAudioPanelWasOpen && !SofiAudioPanelOpen) SynchronizeSettings(true);
			sofiAudioPanelWasOpen = SofiAudioPanelOpen;

			if (SofiWin3xAudioVideoActive && !SofiAudioPanelOpen)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xAudioVideoActive = false;
			}
			if (SofiWin3xVideoVideoActive && !SofiVideoPanelOpen)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xVideoVideoActive = false;
			}



			// PANEL DE PRUEBA: prototipo visual e independiente del panel CORE.
			// Todos los widgets usan estado local; no leen ni escriben opciones del core.
			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiWin3xTestPanelOpen)
			{
				static bool geometryInitialized = false;
				static bool dragging = false;
				static ImVec2 restorePos(0.0f, 0.0f);

				// HARDWARE: estados locales del prototipo.
				static int emulatedPerformance = 0;
				static int savedEmulatedPerformance = 0;
				static bool maximumMode = false;
				static int maximumPerformance = 0;
				static int performanceScale = 100;
				static int cpuUsageLimit = 100;
				static bool performanceScaleEditing = false, cpuUsageLimitEditing = false;
				static std::string savedCyclesValue = "auto";
				static int memorySize = 16;
				static int cpuType = 0;
				static int cpuCore = 1;
				static bool standardModem = false;

				// OTROS SO: estados locales del prototipo.
				static int osDiskModifications = 0;
				static int freeSpaceOnD = 0;
				static bool forceNormalCoreInOS = false;

				// ESTADÍSTICAS: estado local del prototipo.
				static bool showPerformanceStatistics = false;

				const ImVec2 display = ImGui::GetIO().DisplaySize;
				const ImVec2 initialPanelSize(723.0f, 688.0f);
				if (!geometryInitialized)
				{
					restorePos = ImVec2((display.x - initialPanelSize.x) * 0.5f, (display.y - initialPanelSize.y) * 0.5f);
					geometryInitialized = true;
				}
				// These prototypes have fixed content layouts: preserve their exact dimensions.
				ImGui::SetNextWindowSizeConstraints(initialPanelSize, initialPanelSize);
				ImGui::SetNextWindowSize(initialPanelSize, ImGuiCond_Always);
				ImGui::SetNextWindowPos(restorePos, ImGuiCond_Always);
				const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(232,232,232,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(216,216,216,255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,96,255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128,128,128,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0,0,128,255));
				if (ImGui::Begin("##Win3xTestPanel", NULL, flags))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					const ImVec2 ws = ImGui::GetWindowSize();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome(SofiText("SOFI PANEL DE CONTROL", "SOFI CONTROL PANEL"), SofiText("PANEL DE CONTROL", "CONTROL PANEL"), false,
						minimizeRequested, maximizeRequested, closeRequested, true, false);

					// The custom title bar remains draggable exactly like the approved test window.
					const ImVec2 dragMin(wp.x + 32.0f, wp.y + 5.0f);
					const ImVec2 dragMax(wp.x + ws.x - 32.0f, wp.y + 32.0f);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
						ImGui::IsMouseHoveringRect(dragMin, dragMax, false))
					{
						dragging = true;
						ImGui::SetWindowFocus();
					}
					if (dragging && ImGui::IsMouseDown(ImGuiMouseButton_Left))
					{
						const ImVec2 delta = ImGui::GetIO().MouseDelta;
						restorePos = ImVec2(wp.x + delta.x, wp.y + delta.y);
						ImGui::SetWindowPos(restorePos, ImGuiCond_Always);
					}
					else dragging = false;
					if (minimizeRequested || closeRequested) SofiWin3xTestPanelOpen = false;

					ImDrawList* dl = ImGui::GetWindowDrawList();
					auto frame = [&](const char* title, float x, float y, float w, float h)
					{
						const ImVec2 p(wp.x+x,wp.y+y), q(p.x+w,p.y+h);
						const ImVec2 ts=ImGui::CalcTextSize(title);
						dl->AddRect(p,q,IM_COL32(0,0,0,255),0.0f,0,1.0f);
						dl->AddRectFilled(ImVec2(p.x+8.0f,p.y-7.0f),ImVec2(p.x+ts.x+16.0f,p.y+7.0f),IM_COL32(255,255,255,255));
						dl->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(p.x+11.0f,p.y-7.0f),IM_COL32(0,0,0,255),title);
					};
					auto labelAt = [&](const char* label, float x, float y)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::TextUnformatted(label);
					};
					auto comboAt = [&](const char* id, const char* label, const char* const items[], int count, int* value, float x, float y, float width) -> bool
					{
						bool changed = false;
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::SetNextItemWidth(width);
						if (ImGui::BeginCombo(id, label))
						{
							for (int i = 0; i < count; ++i)
							{
								const bool selected = (*value == i);
								if (ImGui::Selectable(items[i], selected))
								{
									*value = i;
									changed = true;
								}
								if (selected) ImGui::SetItemDefaultFocus();
							}
							ImGui::EndCombo();
						}
						return changed;
					};
					auto inputAt = [&](const char* id, int* value, float x, float y, float width)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::SetNextItemWidth(width);
						ImGui::InputInt(id, value, 0, 0);
					};
					auto radioAt = [&](const char* label, int option, int* value, float x, float y)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::RadioButton(label, value, option);
					};
					auto checkAt = [&](const char* id, const char* title, bool* value, float x, float y, float width) -> bool
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						const bool pressed = ImGui::InvisibleButton(id, ImVec2(width, 22.0f));
						if (pressed) *value = !*value;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 b0(p.x, p.y + 3.0f), b1(p.x + 14.0f, p.y + 17.0f);
						dl->AddRectFilled(b0, b1, IM_COL32(255,255,255,255));
						dl->AddRect(b0, b1, IM_COL32(0,0,0,255));
						if (*value)
						{
							dl->AddLine(ImVec2(b0.x+3.0f,b0.y+3.0f),ImVec2(b1.x-3.0f,b1.y-3.0f),IM_COL32(0,0,0,255),1.5f);
							dl->AddLine(ImVec2(b0.x+3.0f,b1.y-3.0f),ImVec2(b1.x-3.0f,b0.y+3.0f),IM_COL32(0,0,0,255),1.5f);
						}
						dl->AddText(ImVec2(p.x+22.0f,p.y+2.0f),IM_COL32(0,0,0,255),title);
						return pressed;
					};
					auto compactRadioAt = [&](const char* label, int option, int* value, float x, float y, float width)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::PushID(label);
						if (ImGui::InvisibleButton("##CompactRadio", ImVec2(width, 22.0f))) *value = option;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 center(p.x + 7.0f, p.y + 10.0f);
						dl->AddCircle(center, 7.0f, IM_COL32(0,0,0,255), 0, 1.0f);
						if (*value == option)
							dl->AddCircleFilled(center, 4.0f, IM_COL32(0,0,0,255), 0);
						const char* labelEnd = strstr(label, "##");
						dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x+22.0f,p.y+2.0f),
							IM_COL32(0,0,0,255), label, labelEnd);
						ImGui::PopID();
					};

					static const char* emulatedPerformanceItems[] = {
						"Auto", "Max", "8086/8088 - 315 cps", "286 - 1320 cps", "286 - 2750 cps",
						"386 - 4720 cps", "386DX - 7800 cps", "486DX - 13400 cps", "486DX2 - 26800 cps",
						"Pentium - 77000 cps", "Pentium II - 200000 cps", "Pentium III - 500000 cps",
						"AMD Athlon - 1000000 cps"
					};
					static const char* maximumPerformanceItems[] = {
						"Unlimited", "8086/8088 - 315 cps", "286 - 1320 cps", "286 - 2750 cps",
						"386 - 4720 cps", "386DX - 7800 cps", "486DX - 13400 cps", "486DX2 - 26800 cps",
						"Pentium - 77000 cps", "Pentium II - 200000 cps", "Pentium III - 500000 cps",
						"AMD Athlon - 1000000 cps"
					};
					static const char* cpuTypeItems[] = {
						"Auto", "386", SofiText("386 (lento)", "386 (slow)"), SofiText("386 (precarga)", "386 (prefetch)"), SofiText("486 (lento)", "486 (slow)"),
						SofiText("Pentium (lento)", "Pentium (slow)"), "Pentium MMX (slow)"
					};
					static const char* cpuCoreItems[] = { "Auto", SofiText("Dinámico", "Dynamic"), "Normal", "Simple" };
					static const char* freeSpaceItems[] = {
						SofiText("1 GB (predeterminado)", "1 GB (default)"), "2 GB", "4 GB", "8 GB",
						SofiText("Descartar cambios en D:", "Discard changes on D:"), SofiText("Desactivar disco D: (usar solo CD-ROM)", "Disable drive D: (CD-ROM only)")
					};
					// Only values represented by this panel are exposed. Hidden core values remain untouched.
					static const char* cyclesCoreValues[] = { "auto", "max", "315", "1320", "2750", "4720", "7800", "13400", "26800", "77000", "200000", "500000", "1000000" };
					static const char* cyclesMaxCoreValues[] = { "none", "315", "1320", "2750", "4720", "7800", "13400", "26800", "77000", "200000", "500000", "1000000" };
					static const char* memoryCoreValues[] = { "4", "8", "16", "32", "64", "128", "256", "512" };
					static const char* cpuTypeCoreValues[] = { "auto", "386", "386_slow", "386_prefetch", "486_slow", "pentium_slow", "pentium_mmx" };
					static const char* cpuCoreCoreValues[] = { "auto", "dynamic", "normal", "simple" };
					static const char* diskCoreValues[] = { "false", "true", "diff" };
					static const char* freeSpaceCoreValues[] = { "1024", "2048", "4096", "8192", "discard", "hide" };
					auto readCoreValue = [&](const char* key, const char* fallback) -> std::string {
						std::string result = fallback ? fallback : "";
						mtxCoreOptions.Lock();
						const retro_core_option_v2_definition* option = SofiLauncherFindCoreOption(key);
						if (option && option->values && option->values[0].value) { const char* active = GetSetting(key, option->default_value); if (active) result = active; }
						mtxCoreOptions.Unlock();
						return result;
					};
					auto coreHasValue = [&](const char* key, const char* value) -> bool {
						bool valid = false; mtxCoreOptions.Lock();
						const retro_core_option_v2_definition* option = SofiLauncherFindCoreOption(key);
						if (option && option->values) for (int i=0; option->values[i].value; ++i) if (!strcmp(option->values[i].value,value)) { valid=true; break; }
						mtxCoreOptions.Unlock(); return valid;
					};
					auto writeCoreValue = [&](const char* key, const char* value) { if (coreHasValue(key,value)) SofiVideoSetSetting(key,value); };
					auto coreValueIndex = [&](const std::string& value, const char* const values[], int count, int fallback) -> int {
						for (int i=0;i<count;++i) if (value==values[i]) return i; return fallback;
					};
					auto corePercent = [&](const std::string& value, int fallback) -> int { return value.empty()?fallback:(int)((float)atof(value.c_str())*100.0f+0.5f); };
					auto percentString = [&](int percent, char* out, size_t size) {
						if (percent%10==0) snprintf(out,size,"%d.%d",percent/100,(percent%100)/10);
						else snprintf(out,size,"%d.%02d",percent/100,percent%100);
					};
					const std::string cyclesValue=readCoreValue("dosbox_pure_cycles","auto");
					const std::string cyclesMaxValue=readCoreValue("dosbox_pure_cycles_max","none");
					const std::string memoryValue=readCoreValue("dosbox_pure_memory_size","16");
					const std::string cpuTypeValue=readCoreValue("dosbox_pure_cpu_type","auto");
					const std::string cpuCoreValue=readCoreValue("dosbox_pure_cpu_core","auto");
					const std::string modemValue=readCoreValue("dosbox_pure_modem","null");
					const std::string diskValue=readCoreValue("dosbox_pure_bootos_ramdisk","false");
					const std::string freeSpaceValue=readCoreValue("dosbox_pure_bootos_dfreespace","1024");
					const std::string forceNormalValue=readCoreValue("dosbox_pure_bootos_forcenormal","false");
					const std::string statisticsValue=readCoreValue("dosbox_pure_perfstats","none");
					emulatedPerformance=coreValueIndex(cyclesValue,cyclesCoreValues,IM_ARRAYSIZE(cyclesCoreValues),0);
					maximumMode=(cyclesValue=="max"); if(!maximumMode) savedCyclesValue=cyclesValue;
					maximumPerformance=coreValueIndex(cyclesMaxValue,cyclesMaxCoreValues,IM_ARRAYSIZE(cyclesMaxCoreValues),0);
					memorySize=coreValueIndex(memoryValue,memoryCoreValues,IM_ARRAYSIZE(memoryCoreValues),-1)>=0 ? atoi(memoryValue.c_str()) : -1;
					cpuType=coreValueIndex(cpuTypeValue,cpuTypeCoreValues,IM_ARRAYSIZE(cpuTypeCoreValues),0);
					cpuCore=coreValueIndex(cpuCoreValue,cpuCoreCoreValues,IM_ARRAYSIZE(cpuCoreCoreValues),0);
					standardModem=(modemValue=="dial");
					osDiskModifications=coreValueIndex(diskValue,diskCoreValues,IM_ARRAYSIZE(diskCoreValues),0);
					freeSpaceOnD=coreValueIndex(freeSpaceValue,freeSpaceCoreValues,IM_ARRAYSIZE(freeSpaceCoreValues),0);
					forceNormalCoreInOS=(forceNormalValue=="true");
					showPerformanceStatistics=(statisticsValue!="none");
					if(!performanceScaleEditing) performanceScale=corePercent(readCoreValue("dosbox_pure_cycles_scale","1.0"),100);
					if(!cpuUsageLimitEditing) cpuUsageLimit=corePercent(readCoreValue("dosbox_pure_cycle_limit","1.0"),100);


					{
						frame(SofiText("Hardware", "Hardware"),18.0f,48.0f,687.0f,338.0f);
						frame(SofiText("Tamaño de memoria", "Memory Size"),26.0f,112.0f,671.0f,74.0f);
						frame(SofiText("Núcleo de CPU", "CPU Core"),387.0f,234.0f,226.0f,81.0f);

						labelAt(SofiText("Rendimiento emulado", "Emulated Performance"),54.0f,57.0f);
						if (maximumMode) { ImGui::BeginDisabled(); comboAt("##HardwarePerformance",emulatedPerformanceItems[emulatedPerformance],emulatedPerformanceItems,IM_ARRAYSIZE(emulatedPerformanceItems),&emulatedPerformance,54.0f,74.0f,218.0f); ImGui::EndDisabled(); }
						else if (comboAt("##HardwarePerformance",emulatedPerformanceItems[emulatedPerformance],emulatedPerformanceItems,IM_ARRAYSIZE(emulatedPerformanceItems),&emulatedPerformance,54.0f,74.0f,218.0f))
						{ if (emulatedPerformance==1) { savedCyclesValue=cyclesValue; writeCoreValue("dosbox_pure_cycles","max"); } else { savedCyclesValue=cyclesCoreValues[emulatedPerformance]; writeCoreValue("dosbox_pure_cycles",cyclesCoreValues[emulatedPerformance]); } }
						if (checkAt("##HardwareMaximum",SofiText("Máximo", "Maximum"),&maximumMode,282.0f,74.0f,120.0f))
						{ if(maximumMode) { if(cyclesValue!="max") savedCyclesValue=cyclesValue; emulatedPerformance=1; writeCoreValue("dosbox_pure_cycles","max"); }
						else { const char* restoreValue=coreHasValue("dosbox_pure_cycles",savedCyclesValue.c_str())?savedCyclesValue.c_str():"auto"; writeCoreValue("dosbox_pure_cycles",restoreValue); emulatedPerformance=coreValueIndex(restoreValue,cyclesCoreValues,IM_ARRAYSIZE(cyclesCoreValues),0); } }
						if(maximumMode && emulatedPerformance!=1) emulatedPerformance=1;

						labelAt(SofiText("Rendimiento emulado máximo", "Maximum Emulated Performance"),375.0f,57.0f);
						if(comboAt("##HardwareMaximumPerformance",maximumPerformanceItems[maximumPerformance],maximumPerformanceItems,IM_ARRAYSIZE(maximumPerformanceItems),&maximumPerformance,375.0f,74.0f,300.0f)) writeCoreValue("dosbox_pure_cycles_max",cyclesMaxCoreValues[maximumPerformance]);

						labelAt(SofiText("Escala de rendimiento", "Performance Scale"),26.0f,263.0f);
						inputAt("##HardwarePerformanceScale",&performanceScale,26.0f,281.0f,108.0f);
						performanceScaleEditing=ImGui::IsItemActive();
						if(ImGui::IsItemDeactivatedAfterEdit()) { performanceScale=ImClamp(((performanceScale+2)/5)*5,20,200); char v[16]; percentString(performanceScale,v,sizeof(v)); writeCoreValue("dosbox_pure_cycles_scale",v); performanceScaleEditing=false; }
						ImGui::SetCursorPos(ImVec2(143.0f,280.0f));
						if(ImGui::Button("-##PerformanceScale",ImVec2(22.0f,22.0f))) { performanceScale=ImClamp(performanceScale-5,20,200); char v[16]; percentString(performanceScale,v,sizeof(v)); writeCoreValue("dosbox_pure_cycles_scale",v); }
						ImGui::SetCursorPos(ImVec2(169.0f,280.0f));
						if(ImGui::Button("+##PerformanceScale",ImVec2(22.0f,22.0f))) { performanceScale=ImClamp(performanceScale+5,20,200); char v[16]; percentString(performanceScale,v,sizeof(v)); writeCoreValue("dosbox_pure_cycles_scale",v); }
						labelAt(SofiText("Límite de uso de CPU", "Limit CPU Usage"),26.0f,313.0f);
						inputAt("##HardwareCpuUsageLimit",&cpuUsageLimit,26.0f,332.0f,108.0f);
						cpuUsageLimitEditing=ImGui::IsItemActive();
						if(ImGui::IsItemDeactivatedAfterEdit()) { cpuUsageLimit=ImClamp(cpuUsageLimit,50,100); char v[16]; percentString(cpuUsageLimit,v,sizeof(v)); writeCoreValue("dosbox_pure_cycle_limit",v); cpuUsageLimitEditing=false; }
						ImGui::SetCursorPos(ImVec2(143.0f,331.0f));
						if(ImGui::Button("-##CpuUsageLimit",ImVec2(22.0f,22.0f))) { cpuUsageLimit=ImClamp(cpuUsageLimit-1,50,100); char v[16]; percentString(cpuUsageLimit,v,sizeof(v)); writeCoreValue("dosbox_pure_cycle_limit",v); }
						ImGui::SetCursorPos(ImVec2(169.0f,331.0f));
						if(ImGui::Button("+##CpuUsageLimit",ImVec2(22.0f,22.0f))) { cpuUsageLimit=ImClamp(cpuUsageLimit+1,50,100); char v[16]; percentString(cpuUsageLimit,v,sizeof(v)); writeCoreValue("dosbox_pure_cycle_limit",v); }

						// Reserve the same three-digit label width for every memory option.
						static const char* memoryLabels[] = { "4 MB", "8 MB", "16 MB", "32 MB", "64 MB", "128 MB", "256 MB", "512 MB" };
						static const int memoryValues[] = { 4, 8, 16, 32, 64, 128, 256, 512 };
						const float memorySlotWidth = 22.0f + ImGui::CalcTextSize("512 MB").x + 10.0f;
						const float memoryRowWidth = memorySlotWidth * IM_ARRAYSIZE(memoryLabels);
						const float memoryStartX = 26.0f + (671.0f - memoryRowWidth) * 0.5f;
						for (int memoryIndex = 0; memoryIndex < IM_ARRAYSIZE(memoryLabels); ++memoryIndex) { const int beforeMemory=memorySize; compactRadioAt(memoryLabels[memoryIndex],memoryValues[memoryIndex],&memorySize,memoryStartX+memoryIndex*memorySlotWidth,149.0f,memorySlotWidth); if(memorySize!=beforeMemory) writeCoreValue("dosbox_pure_memory_size",memoryCoreValues[memoryIndex]); }

						labelAt(SofiText("Tipo de CPU", "CPU Type"),26.0f,211.0f);
						if(comboAt("##HardwareCpuType",cpuTypeItems[cpuType],cpuTypeItems,IM_ARRAYSIZE(cpuTypeItems),&cpuType,26.0f,229.0f,280.0f)) writeCoreValue("dosbox_pure_cpu_type",cpuTypeCoreValues[cpuType]);
						{ int old=cpuCore; compactRadioAt("Auto##CpuCoreAuto",0,&cpuCore,418.0f,251.0f,80.0f); if(cpuCore!=old) writeCoreValue("dosbox_pure_cpu_core",cpuCoreCoreValues[cpuCore]); }
						{ int old=cpuCore; compactRadioAt(SofiText("Dinámico##CpuCoreDynamic","Dynamic##CpuCoreDynamic"),1,&cpuCore,506.0f,251.0f,100.0f); if(cpuCore!=old) writeCoreValue("dosbox_pure_cpu_core",cpuCoreCoreValues[cpuCore]); }
						{ int old=cpuCore; compactRadioAt("Normal##CpuCoreNormal",2,&cpuCore,418.0f,283.0f,80.0f); if(cpuCore!=old) writeCoreValue("dosbox_pure_cpu_core",cpuCoreCoreValues[cpuCore]); }
						{ int old=cpuCore; compactRadioAt("Simple##CpuCoreSimple",3,&cpuCore,506.0f,283.0f,100.0f); if(cpuCore!=old) writeCoreValue("dosbox_pure_cpu_core",cpuCoreCoreValues[cpuCore]); }
						if(checkAt("##HardwareStandardModem",SofiText("Módem estándar", "Standard modem"),&standardModem,387.0f,355.0f,220.0f)) writeCoreValue("dosbox_pure_modem",standardModem?"dial":"null");
					}
			

					// OTROS SO: visible junto a Estadísticas, en la misma cara del panel.
					frame(SofiText("Otros SO", "Other OS"),18.0f,400.0f,449.0f,264.0f);
					frame(SofiText("Modificaciones del disco del SO", "OS Disk Modifications"),28.0f,431.0f,275.0f,90.0f);
					labelAt(SofiText("Requiere reiniciar", "Requires restart"),48.0f,446.0f);
					{ int old=osDiskModifications; compactRadioAt(SofiText("Conservar", "Keep"),0,&osDiskModifications,38.0f,471.0f,115.0f); if(osDiskModifications!=old) writeCoreValue("dosbox_pure_bootos_ramdisk",diskCoreValues[osDiskModifications]); }
					{ int old=osDiskModifications; compactRadioAt(SofiText("Descartar", "Discard"),1,&osDiskModifications,198.0f,471.0f,95.0f); if(osDiskModifications!=old) writeCoreValue("dosbox_pure_bootos_ramdisk",diskCoreValues[osDiskModifications]); }
					{ int old=osDiskModifications; compactRadioAt(SofiText("Guardar diferencias por contenido", "Save content differences"),2,&osDiskModifications,38.0f,495.0f,255.0f); if(osDiskModifications!=old) writeCoreValue("dosbox_pure_bootos_ramdisk",diskCoreValues[osDiskModifications]); }

					labelAt(SofiText("Espacio libre en D: del SO", "Free Space on D: in OS"),31.0f,530.0f);
					labelAt(SofiText("Requiere reiniciar", "Requires restart"),31.0f,553.0f);
					if(comboAt("##FreeSpaceOnD",freeSpaceItems[freeSpaceOnD],freeSpaceItems,IM_ARRAYSIZE(freeSpaceItems),&freeSpaceOnD,31.0f,574.0f,427.0f)) writeCoreValue("dosbox_pure_bootos_dfreespace",freeSpaceCoreValues[freeSpaceOnD]);

					if(checkAt("##ForceNormalCoreOS",SofiText("Forzar núcleo normal en el SO", "Force Normal Core in OS"),&forceNormalCoreInOS,48.0f,628.0f,300.0f)) writeCoreValue("dosbox_pure_bootos_forcenormal",forceNormalCoreInOS?"true":"false");

					// ESTADÍSTICAS: visible simultáneamente a la derecha de Otros SO.
					frame(SofiText("Estadísticas", "Statistics"),473.0f,400.0f,231.0f,70.0f);
					if(checkAt("##ShowPerformanceStatistics",SofiText("Mostrar métricas", "Show metrics"),&showPerformanceStatistics,493.0f,424.0f,205.0f)) writeCoreValue("dosbox_pure_perfstats",showPerformanceStatistics?"simple":"none");

					ImGui::SetCursorPos(ImVec2(519.0f, 646.0f));
					if (SofiWin3xDrawBeveledButton("##TestPanelAccept", SofiText("ACEPTAR", "OK"), ImVec2(88.0f, 26.0f)))
						SofiWin3xTestPanelOpen = false;
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##TestPanelCancel", SofiText("CANCELAR", "CANCEL"), ImVec2(88.0f, 26.0f)))
						SofiWin3xTestPanelOpen = false;
				}
				ImGui::End();
				ImGui::PopStyleColor(18);
				ImGui::PopStyleVar(6);
			}


			// PANEL DE PRUEBA 2: prototipo visual e independiente del panel CORE.
			// Clon independiente: conserva estados locales propios y no comparte controles con PRUEBA.
			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiWin3xTestPanel2OldOpen)
			{
				static bool geometryInitialized = false;
				static bool dragging = false;
				static ImVec2 restorePos(0.0f, 0.0f);

				// HARDWARE: estados locales del prototipo.
				static int emulatedPerformance = 0;
				static int savedEmulatedPerformance = 0;
				static bool maximumMode = false;
				static int maximumPerformance = 0;
				static int performanceScale = 100;
				static int cpuUsageLimit = 100;
				static int memorySize = 16;
				static int cpuType = 0;
				static int cpuCore = 1;
				static bool standardModem = false;

				// OTROS SO: estados locales del prototipo.
				static int osDiskModifications = 0;
				static int freeSpaceOnD = 0;
				static bool forceNormalCoreInOS = false;

				// ESTADÍSTICAS: estado local del prototipo.
				static bool showPerformanceStatistics = false;

				const ImVec2 display = ImGui::GetIO().DisplaySize;
				const ImVec2 initialPanelSize(723.0f, 688.0f);
				if (!geometryInitialized)
				{
					restorePos = ImVec2((display.x - initialPanelSize.x) * 0.5f + 32.0f, (display.y - initialPanelSize.y) * 0.5f + 32.0f);
					ImGui::SetNextWindowSize(initialPanelSize, ImGuiCond_Always);
					geometryInitialized = true;
				}
				ImGui::SetNextWindowPos(restorePos, ImGuiCond_Always);
				const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(232,232,232,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(216,216,216,255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,96,255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128,128,128,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0,0,128,255));
				if (ImGui::Begin("##Win3xTestPanel2Old", NULL, flags))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					const ImVec2 ws = ImGui::GetWindowSize();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome("SOFI PANEL DE PRUEBA 2", "PANEL DE PRUEBA 2", false,
						minimizeRequested, maximizeRequested, closeRequested, true, false);

					// The custom title bar remains draggable exactly like the approved test window.
					const ImVec2 dragMin(wp.x + 32.0f, wp.y + 5.0f);
					const ImVec2 dragMax(wp.x + ws.x - 32.0f, wp.y + 32.0f);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
						ImGui::IsMouseHoveringRect(dragMin, dragMax, false))
					{
						dragging = true;
						ImGui::SetWindowFocus();
					}
					if (dragging && ImGui::IsMouseDown(ImGuiMouseButton_Left))
					{
						const ImVec2 delta = ImGui::GetIO().MouseDelta;
						restorePos = ImVec2(wp.x + delta.x, wp.y + delta.y);
						ImGui::SetWindowPos(restorePos, ImGuiCond_Always);
					}
					else dragging = false;
					if (minimizeRequested || closeRequested) SofiWin3xTestPanel2OldOpen = false;

					ImDrawList* dl = ImGui::GetWindowDrawList();
					auto frame = [&](const char* title, float x, float y, float w, float h)
					{
						const ImVec2 p(wp.x+x,wp.y+y), q(p.x+w,p.y+h);
						const ImVec2 ts=ImGui::CalcTextSize(title);
						dl->AddRect(p,q,IM_COL32(0,0,0,255),0.0f,0,1.0f);
						dl->AddRectFilled(ImVec2(p.x+8.0f,p.y-7.0f),ImVec2(p.x+ts.x+16.0f,p.y+7.0f),IM_COL32(255,255,255,255));
						dl->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(p.x+11.0f,p.y-7.0f),IM_COL32(0,0,0,255),title);
					};
					auto labelAt = [&](const char* label, float x, float y)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::TextUnformatted(label);
					};
					auto comboAt = [&](const char* id, const char* label, const char* const items[], int count, int* value, float x, float y, float width) -> bool
					{
						bool changed = false;
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::SetNextItemWidth(width);
						if (ImGui::BeginCombo(id, label))
						{
							for (int i = 0; i < count; ++i)
							{
								const bool selected = (*value == i);
								if (ImGui::Selectable(items[i], selected))
								{
									*value = i;
									changed = true;
								}
								if (selected) ImGui::SetItemDefaultFocus();
							}
							ImGui::EndCombo();
						}
						return changed;
					};
					auto inputAt = [&](const char* id, int* value, float x, float y, float width)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::SetNextItemWidth(width);
						ImGui::InputInt(id, value, 0, 0);
					};
					auto radioAt = [&](const char* label, int option, int* value, float x, float y)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::RadioButton(label, value, option);
					};
					auto checkAt = [&](const char* id, const char* title, bool* value, float x, float y, float width) -> bool
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						const bool pressed = ImGui::InvisibleButton(id, ImVec2(width, 22.0f));
						if (pressed) *value = !*value;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 b0(p.x, p.y + 3.0f), b1(p.x + 14.0f, p.y + 17.0f);
						dl->AddRectFilled(b0, b1, IM_COL32(255,255,255,255));
						dl->AddRect(b0, b1, IM_COL32(0,0,0,255));
						if (*value)
						{
							dl->AddLine(ImVec2(b0.x+3.0f,b0.y+3.0f),ImVec2(b1.x-3.0f,b1.y-3.0f),IM_COL32(0,0,0,255),1.5f);
							dl->AddLine(ImVec2(b0.x+3.0f,b1.y-3.0f),ImVec2(b1.x-3.0f,b0.y+3.0f),IM_COL32(0,0,0,255),1.5f);
						}
						dl->AddText(ImVec2(p.x+22.0f,p.y+2.0f),IM_COL32(0,0,0,255),title);
						return pressed;
					};
					auto compactRadioAt = [&](const char* label, int option, int* value, float x, float y, float width)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::PushID(label);
						if (ImGui::InvisibleButton("##CompactRadio", ImVec2(width, 22.0f))) *value = option;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 center(p.x + 7.0f, p.y + 10.0f);
						dl->AddCircle(center, 7.0f, IM_COL32(0,0,0,255), 0, 1.0f);
						if (*value == option)
							dl->AddCircleFilled(center, 4.0f, IM_COL32(0,0,0,255), 0);
						const char* labelEnd = strstr(label, "##");
						dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x+22.0f,p.y+2.0f),
							IM_COL32(0,0,0,255), label, labelEnd);
						ImGui::PopID();
					};

					static const char* emulatedPerformanceItems[] = {
						"Auto", "Max", "8086/8088 - 315 cps", "286 - 1320 cps", "286 - 2750 cps",
						"386 - 4720 cps", "386DX - 7800 cps", "486DX - 13400 cps", "486DX2 - 26800 cps",
						"Pentium - 77000 cps", "Pentium II - 200000 cps", "Pentium III - 500000 cps",
						"AMD Athlon - 1000000 cps"
					};
					static const char* maximumPerformanceItems[] = {
						"Unlimited", "8086/8088 - 315 cps", "286 - 1320 cps", "286 - 2750 cps",
						"386 - 4720 cps", "386DX - 7800 cps", "486DX - 13400 cps", "486DX2 - 26800 cps",
						"Pentium - 77000 cps", "Pentium II - 200000 cps", "Pentium III - 500000 cps",
						"AMD Athlon - 1000000 cps"
					};
					static const char* cpuTypeItems[] = {
						"Auto", "386", "386 (slow)", "386 (prefetch)", "486 (slow)",
						"Pentium (slow)", "Pentium MMX (slow)"
					};
					static const char* cpuCoreItems[] = { "Auto", "Dinámico", "Normal", "Simple" };
					static const char* freeSpaceItems[] = {
						"1 GB (predeterminado)", "2 GB", "4 GB", "8 GB",
						"Descartar cambios en D:", "Desactivar disco D: (usar solo CD-ROM)"
					};

					{
						frame("Hardware",18.0f,48.0f,687.0f,338.0f);
						frame("Memory Size",26.0f,112.0f,671.0f,74.0f);
						frame("CPU Core",387.0f,234.0f,226.0f,81.0f);

						labelAt("Emulated Performance",54.0f,57.0f);
						if (maximumMode)
						{
							ImGui::BeginDisabled();
							comboAt("##HardwarePerformance",emulatedPerformanceItems[emulatedPerformance],emulatedPerformanceItems,IM_ARRAYSIZE(emulatedPerformanceItems),&emulatedPerformance,54.0f,74.0f,218.0f);
							ImGui::EndDisabled();
						}
						else
						{
							const int beforeSelection = emulatedPerformance;
							if (comboAt("##HardwarePerformance",emulatedPerformanceItems[emulatedPerformance],emulatedPerformanceItems,IM_ARRAYSIZE(emulatedPerformanceItems),&emulatedPerformance,54.0f,74.0f,218.0f))
							{
								if (emulatedPerformance == 1)
								{
									savedEmulatedPerformance = beforeSelection;
									maximumMode = true;
								}
								else
									savedEmulatedPerformance = emulatedPerformance;
							}
						}
						if (checkAt("##HardwareMaximum", "Maximum", &maximumMode, 282.0f, 74.0f, 120.0f))
						{
							if (maximumMode)
							{
								if (emulatedPerformance != 1) savedEmulatedPerformance = emulatedPerformance;
								emulatedPerformance = 1;
							}
							else
							{
								emulatedPerformance = savedEmulatedPerformance;
							}
						}
						if (maximumMode && emulatedPerformance != 1) emulatedPerformance = 1;

						labelAt("Maximum Emulated Performance",375.0f,57.0f);
						comboAt("##HardwareMaximumPerformance",maximumPerformanceItems[maximumPerformance],maximumPerformanceItems,IM_ARRAYSIZE(maximumPerformanceItems),&maximumPerformance,375.0f,74.0f,300.0f);

						labelAt("Performance Scale",26.0f,263.0f);
						inputAt("##HardwarePerformanceScale",&performanceScale,26.0f,281.0f,108.0f);
						ImGui::SetCursorPos(ImVec2(143.0f,280.0f));
						if (ImGui::Button("-##PerformanceScale",ImVec2(22.0f,22.0f))) --performanceScale;
						ImGui::SetCursorPos(ImVec2(169.0f,280.0f));
						if (ImGui::Button("+##PerformanceScale",ImVec2(22.0f,22.0f))) ++performanceScale;
						performanceScale = ImClamp(performanceScale,20,200);

						labelAt("Limit CPU Usage",26.0f,313.0f);
						inputAt("##HardwareCpuUsageLimit",&cpuUsageLimit,26.0f,332.0f,108.0f);
						ImGui::SetCursorPos(ImVec2(143.0f,331.0f));
						if (ImGui::Button("-##CpuUsageLimit",ImVec2(22.0f,22.0f))) --cpuUsageLimit;
						ImGui::SetCursorPos(ImVec2(169.0f,331.0f));
						if (ImGui::Button("+##CpuUsageLimit",ImVec2(22.0f,22.0f))) ++cpuUsageLimit;
						cpuUsageLimit = ImClamp(cpuUsageLimit,50,100);

						// Reserve the same three-digit label width for every memory option.
						static const char* memoryLabels[] = { "4 MB", "8 MB", "16 MB", "32 MB", "64 MB", "128 MB", "256 MB", "512 MB" };
						static const int memoryValues[] = { 4, 8, 16, 32, 64, 128, 256, 512 };
						const float memorySlotWidth = 22.0f + ImGui::CalcTextSize("512 MB").x + 10.0f;
						const float memoryRowWidth = memorySlotWidth * IM_ARRAYSIZE(memoryLabels);
						const float memoryStartX = 26.0f + (671.0f - memoryRowWidth) * 0.5f;
						for (int memoryIndex = 0; memoryIndex < IM_ARRAYSIZE(memoryLabels); ++memoryIndex)
							compactRadioAt(memoryLabels[memoryIndex], memoryValues[memoryIndex], &memorySize,
								memoryStartX + memoryIndex * memorySlotWidth, 149.0f, memorySlotWidth);

						labelAt("CPU Type",26.0f,211.0f);
						comboAt("##HardwareCpuType",cpuTypeItems[cpuType],cpuTypeItems,IM_ARRAYSIZE(cpuTypeItems),&cpuType,26.0f,229.0f,280.0f);
						compactRadioAt("Auto##CpuCoreAuto",0,&cpuCore,418.0f,251.0f,80.0f);
						compactRadioAt("Dinámico##CpuCoreDynamic",1,&cpuCore,506.0f,251.0f,100.0f);
						compactRadioAt("Normal##CpuCoreNormal",2,&cpuCore,418.0f,283.0f,80.0f);
						compactRadioAt("Simple##CpuCoreSimple",3,&cpuCore,506.0f,283.0f,100.0f);

						checkAt("##HardwareStandardModem", "Módem estándar", &standardModem, 387.0f, 355.0f, 220.0f);
					}
			

					// OTROS SO: visible junto a Estadísticas, en la misma cara del panel.
					frame("Otros SO",18.0f,400.0f,449.0f,264.0f);
					frame("OS Disk Modifications",28.0f,431.0f,275.0f,90.0f);
					labelAt("Requiere reiniciar",48.0f,446.0f);
					compactRadioAt("Conservar",0,&osDiskModifications,38.0f,471.0f,115.0f);
					compactRadioAt("Descartar",1,&osDiskModifications,198.0f,471.0f,95.0f);
					compactRadioAt("Guardar diferencias por contenido",2,&osDiskModifications,38.0f,495.0f,255.0f);

					labelAt("Free Space on D: in OS",31.0f,530.0f);
					labelAt("Requiere reiniciar",31.0f,553.0f);
					comboAt("##FreeSpaceOnD",freeSpaceItems[freeSpaceOnD],freeSpaceItems,IM_ARRAYSIZE(freeSpaceItems),&freeSpaceOnD,31.0f,574.0f,427.0f);

					checkAt("##ForceNormalCoreOS", "Force Normal Core in OS", &forceNormalCoreInOS, 48.0f, 628.0f, 300.0f);

					// ESTADÍSTICAS: visible simultáneamente a la derecha de Otros SO.
					frame("Estadísticas",473.0f,400.0f,231.0f,70.0f);
					checkAt("##ShowPerformanceStatistics", "Show Performance Statistics", &showPerformanceStatistics, 493.0f, 424.0f, 205.0f);

					ImGui::SetCursorPos(ImVec2(519.0f, 646.0f));
					if (SofiWin3xDrawBeveledButton("##TestPanel2Accept", "ACEPTAR", ImVec2(88.0f, 26.0f)))
						SofiWin3xTestPanel2OldOpen = false;
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##TestPanel2Cancel", "CANCELAR", ImVec2(88.0f, 26.0f)))
						SofiWin3xTestPanel2OldOpen = false;
				}
				ImGui::End();
				ImGui::PopStyleColor(18);
				ImGui::PopStyleVar(6);
			}

			// PANEL PRUEBAV: clon visual independiente de PRUEBA 2 para diseñar VIDEO.
			// No contiene controles conectados ni estados heredados del panel CORE.
			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiWin3xTestPanelVOpen)
			{
				static bool geometryInitialized = false;
				static bool dragging = false;
				static ImVec2 restorePos(0.0f, 0.0f);

				const ImVec2 display = ImGui::GetIO().DisplaySize;
				const ImVec2 initialPanelSize(723.0f, 932.0f);
				if (!geometryInitialized)
				{
					restorePos = ImVec2((display.x - initialPanelSize.x) * 0.5f + 32.0f, (display.y - initialPanelSize.y) * 0.5f + 32.0f);
					geometryInitialized = true;
				}
				// These prototypes have fixed content layouts: preserve their exact dimensions.
				ImGui::SetNextWindowSizeConstraints(initialPanelSize, initialPanelSize);
				ImGui::SetNextWindowSize(initialPanelSize, ImGuiCond_Always);
				ImGui::SetNextWindowPos(restorePos, ImGuiCond_Always);
				const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(232,232,232,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(216,216,216,255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,96,255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128,128,128,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0,0,128,255));
				if (ImGui::Begin("##Win3xTestPanelV", NULL, flags))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					const ImVec2 ws = ImGui::GetWindowSize();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome(SofiText("SOFI PANEL DE VIDEO", "SOFI VIDEO PANEL"), SofiText("PANEL DE VIDEO", "VIDEO PANEL"), false,
						minimizeRequested, maximizeRequested, closeRequested, true, false);
					const ImVec2 dragMin(wp.x + 32.0f, wp.y + 5.0f);
					const ImVec2 dragMax(wp.x + ws.x - 32.0f, wp.y + 32.0f);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(dragMin, dragMax, false))
					{
						dragging = true;
						ImGui::SetWindowFocus();
					}
					if (dragging && ImGui::IsMouseDown(ImGuiMouseButton_Left))
					{
						const ImVec2 delta = ImGui::GetIO().MouseDelta;
						restorePos = ImVec2(wp.x + delta.x, wp.y + delta.y);
						ImGui::SetWindowPos(restorePos, ImGuiCond_Always);
					}
					else dragging = false;
					if (minimizeRequested || closeRequested) SofiWin3xTestPanelVOpen = false;

					ImDrawList* dl = ImGui::GetWindowDrawList();
					auto readVideoSetting = [&](const char* key, const char* fallback) -> std::string {
						std::string value; mtxCoreOptions.Lock(); const char* active = GetSetting(key, fallback);
						value = active ? active : fallback; mtxCoreOptions.Unlock(); return value;
					};
					auto videoOptionIndex = [&](const char* key) -> int {
						for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs()) if (!strcmp(def.key, key)) {
							const std::string active = readVideoSetting(key, def.defaultValue);
							for (int i = 0; i < def.count; ++i) if (active == def.values[i]) return i;
							return 0;
						} return 0;
					};
					auto setVideoOptionIndex = [&](const char* key, int index) {
						for (const SofiVideoOptionDef& def : SofiGetVideoOptionDefs()) if (!strcmp(def.key, key)) {
							SofiVideoSetSetting(key, def.values[ImClamp(index, 0, def.count - 1)]); return;
						}
					};
					auto setVideoSetting = [&](const char* key, const char* value) { SofiVideoSetSetting(key, value); };
					auto frame = [&](const char* title, float x, float y, float w, float h)
					{
						const ImVec2 p(wp.x+x,wp.y+y), q(p.x+w,p.y+h);
						const ImVec2 ts=ImGui::CalcTextSize(title);
						dl->AddRect(p,q,IM_COL32(0,0,0,255),0.0f,0,1.0f);
						dl->AddRectFilled(ImVec2(p.x+8.0f,p.y-7.0f),ImVec2(p.x+ts.x+16.0f,p.y+7.0f),IM_COL32(255,255,255,255));
						dl->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(p.x+11.0f,p.y-7.0f),IM_COL32(0,0,0,255),title);
					};

					// Checkbox compacto Win3x: reduce solo el tamaño del cuadro, no altera el resto de controles.
					auto checkAt = [&](const char* id, const char* title, bool* value, float x, float y, float width) -> bool
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						const bool pressed = ImGui::InvisibleButton(id, ImVec2(width, 22.0f));
						if (pressed) *value = !*value;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 b0(p.x, p.y + 3.0f), b1(p.x + 14.0f, p.y + 17.0f);
						dl->AddRectFilled(b0, b1, IM_COL32(255,255,255,255));
						dl->AddRect(b0, b1, IM_COL32(0,0,0,255));
						if (*value)
						{
							dl->AddLine(ImVec2(b0.x+3.0f,b0.y+3.0f),ImVec2(b1.x-3.0f,b1.y-3.0f),IM_COL32(0,0,0,255),1.5f);
							dl->AddLine(ImVec2(b0.x+3.0f,b1.y-3.0f),ImVec2(b1.x-3.0f,b0.y+3.0f),IM_COL32(0,0,0,255),1.5f);
						}
						dl->AddText(ImVec2(p.x+22.0f,p.y+2.0f),IM_COL32(0,0,0,255),title);
						return pressed;
					};
					auto drawCheckbox = [&](const char* label, bool* value)
					{
						const ImVec2 p = ImGui::GetCursorPos();
						return checkAt(label, label, value, p.x, p.y, ImGui::CalcTextSize(label).x + 30.0f);
					};
					auto compactRadioAt = [&](const char* label, int option, int* value, float x, float y, float width)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::PushID(label);
						if (ImGui::InvisibleButton("##CompactRadio", ImVec2(width, 22.0f))) *value = option;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 center(p.x + 7.0f, p.y + 10.0f);
						dl->AddCircle(center, 7.0f, IM_COL32(0,0,0,255), 0, 1.0f);
						if (*value == option)
							dl->AddCircleFilled(center, 4.0f, IM_COL32(0,0,0,255), 0);
						const char* labelEnd = strstr(label, "##");
						dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x+22.0f,p.y+2.0f),
							IM_COL32(0,0,0,255), label, labelEnd);
						ImGui::PopID();
					};
					auto drawRadioButton = [&](const char* label, bool active)
					{
						int selection = active ? 1 : 0;
						const ImVec2 p = ImGui::GetCursorPos();
						const float width = ImGui::CalcTextSize(label).x + 30.0f;
						compactRadioAt(label, 1, &selection, p.x, p.y, width);
						return selection != (active ? 1 : 0);
					};

					// Áreas independientes apiladas verticalmente para el futuro panel VIDEO.
					frame(SofiText("Adaptador", "Adapter"),18.0f,48.0f,687.0f,240.0f);
					frame("Voodoo 3D",18.0f,312.0f,687.0f,174.0f);
					frame(SofiText("Imagen", "Image"),18.0f,510.0f,687.0f,378.0f);

					// Adaptador: controles conectados a las opciones reales de DOSBox Pure.
					static const char* emulatedGraphicsChipItems[] = {
						"SVGA (Super Video Graphics Array)",
						"VGA (Video Graphics Array)",
						"EGA (Enhanced Graphics Adapter)",
						"CGA (Color Graphics Adapter)",
						"Tandy (Tandy Graphics Adapter)",
						"Hercules (Hercules Graphics Card)",
						"PCjr"
					};
					int emulatedGraphicsChip = videoOptionIndex("dosbox_pure_machine");
					ImGui::SetCursorPos(ImVec2(30.0f, 58.0f));
					ImGui::TextUnformatted(SofiText("Chip gráfico emulado (requiere reinicio)", "Emulated graphics chip (requires restart)"));
					ImGui::SetCursorPos(ImVec2(30.0f, 76.0f));
					ImGui::SetNextItemWidth(330.0f);
					if (ImGui::Combo("##VideoEmulatedGraphicsChip", &emulatedGraphicsChip,
						emulatedGraphicsChipItems, IM_ARRAYSIZE(emulatedGraphicsChipItems))) setVideoOptionIndex("dosbox_pure_machine", emulatedGraphicsChip);

					// Subgrupos en dos columnas: SVGA a la izquierda, CGA y Hércules a la derecha.
					frame("SVGA",28.0f,112.0f,320.0f,165.0f);
					frame("CGA",365.0f,112.0f,330.0f,48.0f);
					frame(SofiText("Hércules", "Hercules"),545.0f,188.0f,150.0f,88.0f);

					// SVGA: controles reales conectados al core.
					static const char* svgaModeLabels[] = {
						"S3 Trio64",
						"S3 Trio64 (no LFB)",
						"S3 Trio64 VESA 1.3",
						"Tseng Labs ET3000",
						"Tseng Labs ET4000",
						"Paradise PVGA1A"
					};
					int svgaModeSelection = videoOptionIndex("dosbox_pure_svga");
					static const char* svgaMemoryLabels[] = { "512KB", "1MB", "2MB", "3MB", "4MB", "8MB" };
					const int svgaMemoryIndex = videoOptionIndex("dosbox_pure_svgamem");

					ImGui::SetCursorPos(ImVec2(40.0f, 126.0f));
					ImGui::TextUnformatted(SofiText("Modo", "Mode"));
					for (int i = 0; i < IM_ARRAYSIZE(svgaModeLabels); ++i)
					{
						ImGui::SetCursorPos(ImVec2(40.0f, 141.0f + i * 21.0f));
						if (drawRadioButton(svgaModeLabels[i], svgaModeSelection == i)) { svgaModeSelection = i; setVideoOptionIndex("dosbox_pure_svga", i); }
					}

					frame(SofiText("Memoria", "Memory"),195.0f,132.0f,145.0f,110.0f);
					for (int i = 0; i < IM_ARRAYSIZE(svgaMemoryLabels); ++i)
					{
						const float x = 202.0f + (i % 2) * 67.0f;
						const float y = 151.0f + (i / 2) * 27.0f;
						ImGui::SetCursorPos(ImVec2(x, y));
						bool selectedMemory = (svgaMemoryIndex == i);
						if (drawCheckbox(svgaMemoryLabels[i], &selectedMemory) && selectedMemory) setVideoOptionIndex("dosbox_pure_svgamem", i);
					}

					// CGA: desplegable con los seis modos originales.
					static const char* cgaModeLabels[] = {
						SofiText("Modelo temprano, modo compuesto automático", "Early model, composite mode auto"),
						SofiText("Modelo temprano, modo compuesto activado", "Early model, composite mode on"),
						SofiText("Modelo temprano, modo compuesto desactivado", "Early model, composite mode off"),
						SofiText("Modelo tardío, modo compuesto automático", "Late model, composite mode auto"),
						SofiText("Modelo tardío, modo compuesto activado", "Late model, composite mode on"),
						SofiText("Modelo tardío, modo compuesto desactivado", "Late model, composite mode off")
					};
					int cgaModeSelection = videoOptionIndex("dosbox_pure_cga");
					ImGui::SetCursorPos(ImVec2(377.0f, 124.0f));
					ImGui::SetNextItemWidth(305.0f);
					if (ImGui::Combo("##VideoCgaMode", &cgaModeSelection, cgaModeLabels, IM_ARRAYSIZE(cgaModeLabels))) setVideoOptionIndex("dosbox_pure_cga", cgaModeSelection);

					// Hércules: selección exclusiva mediante botones de opción verticales.
					static const char* herculesModeLabels[] = { SofiText("Blanco y negro", "Black & white"), SofiText("Negro y ámbar", "Black & amber"), SofiText("Negro y verde", "Black & green") };
					int herculesModeSelection = videoOptionIndex("dosbox_pure_hercules");
					for (int i = 0; i < IM_ARRAYSIZE(herculesModeLabels); ++i)
					{
						ImGui::SetCursorPos(ImVec2(560.0f, 204.0f + i * 22.0f));
						if (drawRadioButton(herculesModeLabels[i], herculesModeSelection == i)) { herculesModeSelection = i; setVideoOptionIndex("dosbox_pure_hercules", i); }
					}
 
					// Voodoo 3D: prototipo visual local con los formatos acordados.
					int voodooMemoryIndex = videoOptionIndex("dosbox_pure_voodoo");
					bool voodooEmulationEnabled = (voodooMemoryIndex != 3);
					static const char* voodooMemoryLabels[] = { "8 MB", "12 MB", "4 MB" };
					int voodooMemorySelection = (voodooMemoryIndex < 3) ? voodooMemoryIndex : 0;
					static const char* voodooSoftwarePerfLabels[] = {
						SofiText("Software multinúcleo", "Software Multi Threaded"),
						SofiText("Software multinúcleo, baja calidad", "Software Multi Threaded, low quality"),
						SofiText("Software mononúcleo, baja calidad", "Software Single Threaded, low quality"),
						SofiText("Software mononúcleo", "Software Single Threaded")
					};
					int voodooPerformanceIndex = videoOptionIndex("dosbox_pure_voodoo_perf");
					int voodooRenderMode = voodooPerformanceIndex == 0 ? 0 : (voodooPerformanceIndex == 1 ? 1 : 2);
					int voodooSoftwarePerfSelection = voodooPerformanceIndex >= 2 ? voodooPerformanceIndex - 2 : 0;
					int voodooScaleSelection = atoi(readVideoSetting("dosbox_pure_voodoo_scale", "1").c_str());
					const std::string voodooGammaValue = readVideoSetting("dosbox_pure_voodoo_gamma", "-2");
					int voodooGammaSelection = voodooGammaValue == "999" ? -2 : atoi(voodooGammaValue.c_str());
					bool voodooGammaEnabled = voodooGammaValue != "999";

					ImGui::SetCursorPos(ImVec2(30.0f, 322.0f));
					if (drawCheckbox(SofiText("Emulación Voodoo", "Voodoo emulation"), &voodooEmulationEnabled)) setVideoOptionIndex("dosbox_pure_voodoo", voodooEmulationEnabled ? voodooMemorySelection : 3);
					ImGui::BeginDisabled(!voodooEmulationEnabled);
					ImGui::SameLine(205.0f);
					ImGui::BeginDisabled(!voodooEmulationEnabled);
					for (int i = 0; i < IM_ARRAYSIZE(voodooMemoryLabels); ++i)
					{
						if (i) ImGui::SameLine(0.0f, 18.0f);
						if (drawRadioButton(voodooMemoryLabels[i], voodooMemorySelection == i)) { voodooMemorySelection = i; setVideoOptionIndex("dosbox_pure_voodoo", i); }
					}
					ImGui::EndDisabled();

					frame("Render",28.0f,370.0f,440.0f,100.0f);
					const float renderRadioGap = 26.0f;
					const float renderAutoWidth = ImGui::CalcTextSize("Auto").x + 30.0f;
					const float renderOpenGLWidth = ImGui::CalcTextSize("OpenGL").x + 30.0f;
					const float renderSoftwareWidth = ImGui::CalcTextSize("Software").x + 30.0f;
					float renderRadioX = 28.0f + (440.0f - renderAutoWidth - renderOpenGLWidth - renderSoftwareWidth - 2.0f * renderRadioGap) * 0.5f;
					ImGui::SetCursorPos(ImVec2(renderRadioX, 384.0f));
					if (drawRadioButton("Auto", voodooRenderMode == 0)) { voodooRenderMode = 0; setVideoOptionIndex("dosbox_pure_voodoo_perf", 0); }
					renderRadioX += renderAutoWidth + renderRadioGap;
					ImGui::SetCursorPos(ImVec2(renderRadioX, 384.0f));
					if (drawRadioButton("OpenGL", voodooRenderMode == 1)) { voodooRenderMode = 1; setVideoOptionIndex("dosbox_pure_voodoo_perf", 1); }
					renderRadioX += renderOpenGLWidth + renderRadioGap;
					ImGui::SetCursorPos(ImVec2(renderRadioX, 384.0f));
					if (drawRadioButton("Software", voodooRenderMode == 2)) { voodooRenderMode = 2; setVideoOptionIndex("dosbox_pure_voodoo_perf", 2 + voodooSoftwarePerfSelection); }

					ImGui::SetCursorPos(ImVec2(40.0f, 419.0f));
					ImGui::TextUnformatted(SofiText("Escalado OpenGL", "OpenGL Scaling"));
					ImGui::SetCursorPos(ImVec2(40.0f, 437.0f));
					ImGui::SetNextItemWidth(170.0f);
					ImGui::BeginDisabled(voodooRenderMode == 2);
					if (ImGui::InputInt("##VideoVoodooScaling", &voodooScaleSelection, 1, 1)) { voodooScaleSelection = ImClamp(voodooScaleSelection, 1, 8); setVideoSetting("dosbox_pure_voodoo_scale", std::to_string(voodooScaleSelection).c_str()); }
					ImGui::EndDisabled();

					ImGui::SetCursorPos(ImVec2(240.0f, 419.0f));
					ImGui::TextUnformatted(SofiText("Modo Software", "Software Mode"));
					ImGui::SetCursorPos(ImVec2(240.0f, 437.0f));
					ImGui::SetNextItemWidth(210.0f);
					ImGui::BeginDisabled(voodooRenderMode != 2);
					ImGui::Combo("##VideoVoodooSoftwarePerformance", &voodooSoftwarePerfSelection,
						voodooSoftwarePerfLabels, IM_ARRAYSIZE(voodooSoftwarePerfLabels));
					ImGui::EndDisabled();

					ImGui::SetCursorPos(ImVec2(555.0f, 408.0f));
					if (drawCheckbox(SofiText("Corrección gamma", "Gamma correction"), &voodooGammaEnabled)) setVideoSetting("dosbox_pure_voodoo_gamma", voodooGammaEnabled ? "-2" : "999");
					ImGui::SetCursorPos(ImVec2(555.0f, 435.0f));
					ImGui::SetNextItemWidth(110.0f);
					ImGui::BeginDisabled(!voodooGammaEnabled);
					if (ImGui::InputInt("##VideoVoodooGamma", &voodooGammaSelection, 1, 1)) { voodooGammaSelection = ImClamp(voodooGammaSelection, -10, 10); setVideoSetting("dosbox_pure_voodoo_gamma", std::to_string(voodooGammaSelection).c_str()); }
					ImGui::EndDisabled();
					ImGui::EndDisabled();

					// Imagen: composición completa de las opciones de presentación.
					static const char* imageScalingItems[] = { SofiText("Escalado nítido (predeterminado)", "Sharp Scaling (default)"), SofiText("Escalado simple (vecino más cercano)", "Simple Scaling (nearest neighbor)"), "Bilinear Scaling", "Integer Scaling", "xBRZ 4x" };
					int imageScalingSelection = videoOptionIndex("interface_scaling");
					static const char* imageCrtItems[] = { SofiText("Solo líneas de barrido", "Only Scanlines"), SofiText("Fósforo estilo TV", "TV style phosphors"), SofiText("Fósforo de rejilla de apertura", "Aperture-grille phosphors"), SofiText("Fósforo VGA estirado", "Stretched VGA style phosphors"), SofiText("Fósforo estilo VGA", "VGA style phosphors") };
					int imageCrtOptionIndex = videoOptionIndex("interface_crtfilter");
					int imageCrtSelection = ImMax(0, imageCrtOptionIndex - 1);
					// Cada slider representa únicamente los niveles discretos disponibles.
					static const char* imageAspectItems[] = { SofiText("Desactivado", "Off"), SofiText("Activado (barrido simple)", "On (single-scan)"), SofiText("Activado (doble barrido cuando corresponda)", "On (double-scan when applicable)"), SofiText("Ajustado a 4:3 (barrido simple)", "Padded to 4:3 (single-scan)"), SofiText("Ajustado a 4:3 (doble barrido cuando corresponda)", "Padded to 4:3 (double-scan when applicable)"), SofiText("Estirar la imagen para llenar la ventana", "Stretch the display to fill the window") };
					static const char* imageOverscanItems[] = { SofiText("Desactivado", "Off"), SofiText("Pequeño", "Small"), SofiText("Mediano", "Medium"), SofiText("Grande", "Large") };

					const float imageColX[] = { 30.0f, 258.0f, 486.0f };
					auto drawImageCombo = [&](int column, float y, const char* label, int* selected, const char* const items[], int count) -> bool
					{
						const ImVec2 pos(imageColX[column], y);
						ImGui::SetCursorPos(pos);
						ImGui::TextUnformatted(label);
						ImGui::SetCursorPos(ImVec2(pos.x, pos.y + 17.0f));
						ImGui::SetNextItemWidth(205.0f);
						return ImGui::Combo(("##Image" + std::to_string(column) + "_" + std::to_string((int)y)).c_str(), selected, items, count);
					};
					auto drawImageSlider = [&](float x, float y, const char* label, int* value, int positions, int defaultPosition) -> bool
					{
						const ImVec2 pos(x, y);
						ImGui::SetCursorPos(pos);
						ImGui::TextUnformatted(label);
						ImGui::SetCursorPos(ImVec2(pos.x, pos.y + 17.0f));
						const float sliderWidth = 165.0f;
						ImGui::SetNextItemWidth(sliderWidth);
						const ImVec2 sliderPos = ImGui::GetCursorScreenPos();
						*value = ImClamp(*value, 0, positions - 1);
						defaultPosition = ImClamp(defaultPosition, 0, positions - 1);
						// Keep the CRT slider discrete while matching the Audio mixer track geometry.
						int mixerValue = 5 + (positions > 1 ? (int)((*value * 495.0f / (positions - 1)) + 0.5f) : 0);
						ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
						ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(61, 133, 224, 255));
						ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(26, 102, 191, 255));
						const bool changed = ImGui::SliderInt(("##ImageSlider" + std::to_string((int)x) + "_" + std::to_string((int)y)).c_str(),
							&mixerValue, 5, 500, "");
						if (changed)
						{
							*value = positions > 1 ? ImClamp((int)(((mixerValue - 5) * (positions - 1) / 495.0f) + 0.5f), 0, positions - 1) : 0;
						}
						const ImVec2 itemMin = ImGui::GetItemRectMin();
						const ImVec2 itemMax = ImGui::GetItemRectMax();
						const float trackY = itemMin.y + (itemMax.y - itemMin.y) * 0.5f;
						dl->AddLine(ImVec2(sliderPos.x + 4.0f, trackY), ImVec2(sliderPos.x + sliderWidth - 4.0f, trackY), IM_COL32(0, 0, 0, 255), 1.0f);
						const float grabHalf = ImGui::GetStyle().GrabMinSize * 0.5f;
						const float defaultT = positions > 1 ? (float)defaultPosition / (float)(positions - 1) : 0.0f;
						const float defaultCenter = sliderPos.x + grabHalf + defaultT * (sliderWidth - 2.0f * grabHalf);
						// Fixed reference tick marks the factory default; the live blue grab remains independent.
						dl->AddLine(ImVec2(defaultCenter, itemMin.y + 2.0f), ImVec2(defaultCenter, itemMax.y - 2.0f), IM_COL32(255, 255, 255, 255), 3.0f);
						dl->AddLine(ImVec2(defaultCenter, itemMin.y + 2.0f), ImVec2(defaultCenter, itemMax.y - 2.0f), IM_COL32(25, 65, 112, 255), 1.5f);
						const float t = ImClamp((mixerValue - 5.0f) / 495.0f, 0.0f, 1.0f);
						const float grabCenter = sliderPos.x + grabHalf + t * (sliderWidth - 2.0f * grabHalf);
						dl->AddRectFilled(ImVec2(grabCenter - grabHalf, itemMin.y + 2.0f), ImVec2(grabCenter + grabHalf, itemMax.y - 2.0f), ImGui::GetColorU32(ImGuiCol_SliderGrab));
						ImGui::PopStyleColor(2);
						ImGui::PopStyleVar();
						return changed;
					};

					// Imagen: Escalado y Relación de aspecto como grupos hermanos.
					frame(SofiText("Escalado", "Scaling"),28.0f,528.0f,320.0f,98.0f);
					frame(SofiText("Relación de aspecto", "Aspect Ratio"),460.0f,528.0f,235.0f,130.0f);

					static const char* imageScalingLabels[] = { "Sharp", "Simple", "Bilinear", "Integer", "xBRZ 4x" };
					// Alinear por columnas usando Bilinear (8 caracteres) como ancho de referencia.
					const float scalingColumnStep = ImGui::CalcTextSize("Bilinear").x + 28.0f;
					for (int i = 0; i < 3; ++i)
					{
						ImGui::SetCursorPos(ImVec2(38.0f + scalingColumnStep * i, 550.0f));
						if (drawRadioButton(imageScalingLabels[i], imageScalingSelection == i)) { imageScalingSelection = i; setVideoOptionIndex("interface_scaling", i); }
					}
					ImGui::SetCursorPos(ImVec2(38.0f, 579.0f));
					if (drawRadioButton(imageScalingLabels[3], imageScalingSelection == 3)) { imageScalingSelection = 3; setVideoOptionIndex("interface_scaling", 3); }
					ImGui::SetCursorPos(ImVec2(38.0f + scalingColumnStep, 579.0f));
					if (drawRadioButton(imageScalingLabels[4], imageScalingSelection == 4)) { imageScalingSelection = 4; setVideoOptionIndex("interface_scaling", 4); }

					const std::string aspectValue = readVideoSetting("dosbox_pure_aspect_correction", "false");
					bool imageAspectEnabled = aspectValue != "false";
					int imageAspectMode = aspectValue == "fill" ? 2 : ((aspectValue == "padded" || aspectValue == "padded-doublescan") ? 1 : 0);
					bool imageDoubleScan = aspectValue == "doublescan" || aspectValue == "padded-doublescan";
					auto applyAspectSetting = [&]() {
						const char* value = !imageAspectEnabled ? "false" : (imageAspectMode == 2 ? "fill" :
							(imageAspectMode == 1 ? (imageDoubleScan ? "padded-doublescan" : "padded") : (imageDoubleScan ? "doublescan" : "true")));
						setVideoSetting("dosbox_pure_aspect_correction", value);
					};
					ImGui::SetCursorPos(ImVec2(472.0f, 550.0f));
					if (drawCheckbox(SofiText("Activar", "Enable"), &imageAspectEnabled)) applyAspectSetting();
					ImGui::SetCursorPos(ImVec2(472.0f, 579.0f));
					ImGui::BeginDisabled(!imageAspectEnabled);
					if (drawRadioButton(SofiText("Activado", "On"), imageAspectMode == 0)) { imageAspectMode = 0; applyAspectSetting(); }
					ImGui::SameLine(547.0f);
					if (drawRadioButton("4:3", imageAspectMode == 1)) { imageAspectMode = 1; applyAspectSetting(); }
					ImGui::SameLine(617.0f);
					if (drawRadioButton(SofiText("Estirar", "Stretch"), imageAspectMode == 2)) { imageAspectMode = 2; applyAspectSetting(); }
					ImGui::SetCursorPos(ImVec2(472.0f, 605.0f));
					if (drawCheckbox(SofiText("Doble barrido", "Double Scan"), &imageDoubleScan)) applyAspectSetting();
					ImGui::EndDisabled();

					// Overscan queda debajo de los dos grupos superiores.
					int imageOverscanSelection = videoOptionIndex("dosbox_pure_overscan");
					if (drawImageCombo(0, 633.0f, SofiText("Borde overscan", "Overscan border"), &imageOverscanSelection, imageOverscanItems, IM_ARRAYSIZE(imageOverscanItems))) setVideoOptionIndex("dosbox_pure_overscan", imageOverscanSelection);

					// CRT: selector principal y cinco ajustes continuos con sliders sin valores numéricos.
					frame("CRT",28.0f,690.0f,667.0f,190.0f);
					bool imageCrtEnabled = imageCrtOptionIndex != 0;
					ImGui::SetCursorPos(ImVec2(38.0f, 700.0f));
					if (drawCheckbox(SofiText("Activar filtro CRT", "Enable CRT filter"), &imageCrtEnabled)) setVideoOptionIndex("interface_crtfilter", imageCrtEnabled ? imageCrtSelection + 1 : 0);
					if (imageCrtEnabled) {
						if (drawImageCombo(1, 700.0f, SofiText("Filtro CRT", "CRT Filter"), &imageCrtSelection, imageCrtItems, IM_ARRAYSIZE(imageCrtItems))) setVideoOptionIndex("interface_crtfilter", imageCrtSelection + 1);
					}
					else
					{
						static int imageCrtOffPreview = 0;
						static const char* imageCrtOffItems[] = { "Off" };
						ImGui::BeginDisabled();
						drawImageCombo(1, 700.0f, SofiText("Filtro CRT", "CRT Filter"), &imageCrtOffPreview, imageCrtOffItems, IM_ARRAYSIZE(imageCrtOffItems));
						ImGui::EndDisabled();
					}
					ImGui::BeginDisabled(!imageCrtEnabled);
					int imageScanlineValue = videoOptionIndex("interface_crtscanline");
					int imageBlurValue = videoOptionIndex("interface_crtblur");
					int imageMaskValue = videoOptionIndex("interface_crtmask");
					int imageCurveValue = videoOptionIndex("interface_crtcurvature");
					int imageCornerValue = videoOptionIndex("interface_crtcorner");
					if (drawImageSlider(60.0f, 754.0f, SofiText("Líneas de escaneo", "Scanlines"), &imageScanlineValue, 7, 2)) setVideoOptionIndex("interface_crtscanline", imageScanlineValue);
					if (drawImageSlider(275.0f, 754.0f, SofiText("Desenfoque / nitidez", "Blur / sharpness"), &imageBlurValue, 6, 2)) setVideoOptionIndex("interface_crtblur", imageBlurValue);
					if (drawImageSlider(490.0f, 754.0f, SofiText("Máscara de fósforo", "Phosphor mask"), &imageMaskValue, 5, 2)) setVideoOptionIndex("interface_crtmask", imageMaskValue);
					if (drawImageSlider(169.0f, 808.0f, SofiText("Curvatura", "Curvature"), &imageCurveValue, 5, 2)) setVideoOptionIndex("interface_crtcurvature", imageCurveValue);
					if (drawImageSlider(384.0f, 808.0f, SofiText("Esquinas redondeadas", "Rounded corners"), &imageCornerValue, 5, 2)) setVideoOptionIndex("interface_crtcorner", imageCornerValue);
					ImGui::EndDisabled();

					ImGui::SetCursorPos(ImVec2(519.0f, 894.0f));
					if (SofiWin3xDrawBeveledButton("##TestPanelVAccept", SofiText("ACEPTAR", "OK"), ImVec2(88.0f, 26.0f)))
						SofiWin3xTestPanelVOpen = false;
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##TestPanelVCancel", SofiText("CANCELAR", "CANCEL"), ImVec2(88.0f, 26.0f)))
						SofiWin3xTestPanelVOpen = false;
				}
				ImGui::End();
				ImGui::PopStyleColor(18);
				ImGui::PopStyleVar(6);
			}

						// MAQUETA: copia independiente de PRUEBAV; conserva el molde de diseño.
// PANEL MAQUETA: copia independiente del diseño de PRUEBAV para conservar el molde.
			// No comparte estado ni identificadores con PRUEBAV.
			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiWin3xMaquetaOldOpen)
			{
				static bool geometryInitialized = false;
				static bool dragging = false;
				static ImVec2 restorePos(0.0f, 0.0f);

				const ImVec2 display = ImGui::GetIO().DisplaySize;
				const ImVec2 initialPanelSize(723.0f, 932.0f);
				if (!geometryInitialized)
				{
					restorePos = ImVec2((display.x - initialPanelSize.x) * 0.5f + 32.0f, (display.y - initialPanelSize.y) * 0.5f + 32.0f);
					geometryInitialized = true;
				}
				// These prototypes have fixed content layouts: preserve their exact dimensions.
				ImGui::SetNextWindowSizeConstraints(initialPanelSize, initialPanelSize);
				ImGui::SetNextWindowSize(initialPanelSize, ImGuiCond_Always);
				ImGui::SetNextWindowPos(restorePos, ImGuiCond_Always);
				const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(232,232,232,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(216,216,216,255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,96,255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128,128,128,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0,0,128,255));
				if (ImGui::Begin("##Win3xMaquetaOld", NULL, flags))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					const ImVec2 ws = ImGui::GetWindowSize();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome("SOFI MAQUETA", "PANEL DE MAQUETA", false,
						minimizeRequested, maximizeRequested, closeRequested, true, false);
					const ImVec2 dragMin(wp.x + 32.0f, wp.y + 5.0f);
					const ImVec2 dragMax(wp.x + ws.x - 32.0f, wp.y + 32.0f);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(dragMin, dragMax, false))
					{
						dragging = true;
						ImGui::SetWindowFocus();
					}
					if (dragging && ImGui::IsMouseDown(ImGuiMouseButton_Left))
					{
						const ImVec2 delta = ImGui::GetIO().MouseDelta;
						restorePos = ImVec2(wp.x + delta.x, wp.y + delta.y);
						ImGui::SetWindowPos(restorePos, ImGuiCond_Always);
					}
					else dragging = false;
					if (minimizeRequested || closeRequested) SofiWin3xMaquetaOldOpen = false;

					ImDrawList* dl = ImGui::GetWindowDrawList();
					auto frame = [&](const char* title, float x, float y, float w, float h)
					{
						const ImVec2 p(wp.x+x,wp.y+y), q(p.x+w,p.y+h);
						const ImVec2 ts=ImGui::CalcTextSize(title);
						dl->AddRect(p,q,IM_COL32(0,0,0,255),0.0f,0,1.0f);
						dl->AddRectFilled(ImVec2(p.x+8.0f,p.y-7.0f),ImVec2(p.x+ts.x+16.0f,p.y+7.0f),IM_COL32(255,255,255,255));
						dl->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(p.x+11.0f,p.y-7.0f),IM_COL32(0,0,0,255),title);
					};

					// Checkbox compacto Win3x: reduce solo el tamaño del cuadro, no altera el resto de controles.
					auto checkAt = [&](const char* id, const char* title, bool* value, float x, float y, float width) -> bool
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						const bool pressed = ImGui::InvisibleButton(id, ImVec2(width, 22.0f));
						if (pressed) *value = !*value;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 b0(p.x, p.y + 3.0f), b1(p.x + 14.0f, p.y + 17.0f);
						dl->AddRectFilled(b0, b1, IM_COL32(255,255,255,255));
						dl->AddRect(b0, b1, IM_COL32(0,0,0,255));
						if (*value)
						{
							dl->AddLine(ImVec2(b0.x+3.0f,b0.y+3.0f),ImVec2(b1.x-3.0f,b1.y-3.0f),IM_COL32(0,0,0,255),1.5f);
							dl->AddLine(ImVec2(b0.x+3.0f,b1.y-3.0f),ImVec2(b1.x-3.0f,b0.y+3.0f),IM_COL32(0,0,0,255),1.5f);
						}
						dl->AddText(ImVec2(p.x+22.0f,p.y+2.0f),IM_COL32(0,0,0,255),title);
						return pressed;
					};
					auto drawCheckbox = [&](const char* label, bool* value)
					{
						const ImVec2 p = ImGui::GetCursorPos();
						return checkAt(label, label, value, p.x, p.y, ImGui::CalcTextSize(label).x + 30.0f);
					};
					auto compactRadioAt = [&](const char* label, int option, int* value, float x, float y, float width)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::PushID(label);
						if (ImGui::InvisibleButton("##CompactRadio", ImVec2(width, 22.0f))) *value = option;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 center(p.x + 7.0f, p.y + 10.0f);
						dl->AddCircle(center, 7.0f, IM_COL32(0,0,0,255), 0, 1.0f);
						if (*value == option)
							dl->AddCircleFilled(center, 4.0f, IM_COL32(0,0,0,255), 0);
						const char* labelEnd = strstr(label, "##");
						dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x+22.0f,p.y+2.0f),
							IM_COL32(0,0,0,255), label, labelEnd);
						ImGui::PopID();
					};
					auto drawRadioButton = [&](const char* label, bool active)
					{
						int selection = active ? 1 : 0;
						const ImVec2 p = ImGui::GetCursorPos();
						const float width = ImGui::CalcTextSize(label).x + 30.0f;
						compactRadioAt(label, 1, &selection, p.x, p.y, width);
						return selection != (active ? 1 : 0);
					};

					// Áreas independientes apiladas verticalmente para el futuro panel VIDEO.
					frame("Adaptador",18.0f,48.0f,687.0f,240.0f);
					frame("Voodoo 3D",18.0f,312.0f,687.0f,174.0f);
					frame("Imagen",18.0f,510.0f,687.0f,378.0f);

					// Adaptador: control principal independiente y tres subgrupos vacíos.
					static const char* emulatedGraphicsChipItems[] = {
						"SVGA (Super Video Graphics Array)",
						"VGA (Video Graphics Array)",
						"EGA (Enhanced Graphics Adapter)",
						"CGA (Color Graphics Adapter)",
						"Tandy (Tandy Graphics Adapter)",
						"Hercules (Hercules Graphics Card)",
						"PCjr"
					};
					static int emulatedGraphicsChip = 0;
					ImGui::SetCursorPos(ImVec2(30.0f, 58.0f));
					ImGui::TextUnformatted("Chip gráfico emulado (requiere reinicio)");
					ImGui::SetCursorPos(ImVec2(30.0f, 76.0f));
					ImGui::SetNextItemWidth(330.0f);
					ImGui::Combo("##VideoEmulatedGraphicsChip", &emulatedGraphicsChip,
						emulatedGraphicsChipItems, IM_ARRAYSIZE(emulatedGraphicsChipItems));

					// Subgrupos en dos columnas: SVGA a la izquierda, CGA y Hércules a la derecha.
					frame("SVGA",28.0f,112.0f,320.0f,165.0f);
					frame("CGA",365.0f,112.0f,330.0f,48.0f);
					frame("Hércules",545.0f,188.0f,150.0f,88.0f);

					// SVGA: prototipo visual con controles ImGui reales, aún sin conexión al core.
					static const char* svgaModeLabels[] = {
						"S3 Trio64",
						"S3 Trio64 (no LFB)",
						"S3 Trio64 VESA 1.3",
						"Tseng Labs ET3000",
						"Tseng Labs ET4000",
						"Paradise PVGA1A"
					};
					static int svgaModeSelection = 0;
					static const char* svgaMemoryLabels[] = { "512KB", "1MB", "2MB", "3MB", "4MB", "8MB" };
					static bool svgaMemorySelection[] = { false, false, true, false, false, false };

					ImGui::SetCursorPos(ImVec2(40.0f, 126.0f));
					ImGui::TextUnformatted("Modo");
					for (int i = 0; i < IM_ARRAYSIZE(svgaModeLabels); ++i)
					{
						ImGui::SetCursorPos(ImVec2(40.0f, 141.0f + i * 21.0f));
						if (drawRadioButton(svgaModeLabels[i], svgaModeSelection == i))
							svgaModeSelection = i;
					}

					frame("Memoria",195.0f,132.0f,145.0f,110.0f);
					for (int i = 0; i < IM_ARRAYSIZE(svgaMemoryLabels); ++i)
					{
						const float x = 202.0f + (i % 2) * 67.0f;
						const float y = 151.0f + (i / 2) * 27.0f;
						ImGui::SetCursorPos(ImVec2(x, y));
						if (drawCheckbox(svgaMemoryLabels[i], &svgaMemorySelection[i]) && svgaMemorySelection[i])
						{
							for (int j = 0; j < IM_ARRAYSIZE(svgaMemorySelection); ++j)
								if (j != i) svgaMemorySelection[j] = false;
						}
					}

					// CGA: desplegable con los seis modos originales.
					static const char* cgaModeLabels[] = {
						"Early model, composite mode auto",
						"Early model, composite mode on",
						"Early model, composite mode off",
						"Late model, composite mode auto",
						"Late model, composite mode on",
						"Late model, composite mode off"
					};
					static int cgaModeSelection = 0;
					ImGui::SetCursorPos(ImVec2(377.0f, 124.0f));
					ImGui::SetNextItemWidth(305.0f);
					ImGui::Combo("##VideoCgaMode", &cgaModeSelection, cgaModeLabels, IM_ARRAYSIZE(cgaModeLabels));

					// Hércules: selección exclusiva mediante botones de opción verticales.
					static const char* herculesModeLabels[] = { "Black & white", "Black & amber", "Black & green" };
					static int herculesModeSelection = 0;
					for (int i = 0; i < IM_ARRAYSIZE(herculesModeLabels); ++i)
					{
						ImGui::SetCursorPos(ImVec2(560.0f, 204.0f + i * 22.0f));
						if (drawRadioButton(herculesModeLabels[i], herculesModeSelection == i))
							herculesModeSelection = i;
					}
 
					// Voodoo 3D: prototipo visual local con los formatos acordados.
					static bool voodooEmulationEnabled = true;
					static const char* voodooMemoryLabels[] = { "8 MB", "12 MB", "4 MB" };
					static int voodooMemorySelection = 0;
					static const char* voodooSoftwarePerfLabels[] = {
						"Software Multi Threaded",
						"Software Multi Threaded, low quality",
						"Software Single Threaded, low quality",
						"Software Single Threaded"
					};
					static int voodooRenderMode = 0;
					static int voodooSoftwarePerfSelection = 0;
					static int voodooScaleSelection = 1;
					static int voodooGammaSelection = -2;
					static bool voodooGammaDisabled = false;

					ImGui::SetCursorPos(ImVec2(30.0f, 322.0f));
					drawCheckbox("Emulación Voodoo", &voodooEmulationEnabled);
					ImGui::SameLine(205.0f);
					ImGui::BeginDisabled(!voodooEmulationEnabled);
					for (int i = 0; i < IM_ARRAYSIZE(voodooMemoryLabels); ++i)
					{
						if (i) ImGui::SameLine(0.0f, 18.0f);
						if (drawRadioButton(voodooMemoryLabels[i], voodooMemorySelection == i))
							voodooMemorySelection = i;
					}
					ImGui::EndDisabled();

					frame("Render",28.0f,370.0f,440.0f,100.0f);
					const float renderRadioGap = 26.0f;
					const float renderAutoWidth = ImGui::CalcTextSize("Auto").x + 30.0f;
					const float renderOpenGLWidth = ImGui::CalcTextSize("OpenGL").x + 30.0f;
					const float renderSoftwareWidth = ImGui::CalcTextSize("Software").x + 30.0f;
					float renderRadioX = 28.0f + (440.0f - renderAutoWidth - renderOpenGLWidth - renderSoftwareWidth - 2.0f * renderRadioGap) * 0.5f;
					ImGui::SetCursorPos(ImVec2(renderRadioX, 384.0f));
					if (drawRadioButton("Auto", voodooRenderMode == 0)) voodooRenderMode = 0;
					renderRadioX += renderAutoWidth + renderRadioGap;
					ImGui::SetCursorPos(ImVec2(renderRadioX, 384.0f));
					if (drawRadioButton("OpenGL", voodooRenderMode == 1)) voodooRenderMode = 1;
					renderRadioX += renderOpenGLWidth + renderRadioGap;
					ImGui::SetCursorPos(ImVec2(renderRadioX, 384.0f));
					if (drawRadioButton("Software", voodooRenderMode == 2)) voodooRenderMode = 2;

					ImGui::SetCursorPos(ImVec2(40.0f, 419.0f));
					ImGui::TextUnformatted("Escalado OpenGL");
					ImGui::SetCursorPos(ImVec2(40.0f, 437.0f));
					ImGui::SetNextItemWidth(170.0f);
					ImGui::BeginDisabled(voodooRenderMode == 2);
					if (ImGui::InputInt("##VideoVoodooScaling", &voodooScaleSelection, 1, 1))
						voodooScaleSelection = ImClamp(voodooScaleSelection, 1, 8);
					ImGui::EndDisabled();

					ImGui::SetCursorPos(ImVec2(240.0f, 419.0f));
					ImGui::TextUnformatted("Modo Software");
					ImGui::SetCursorPos(ImVec2(240.0f, 437.0f));
					ImGui::SetNextItemWidth(210.0f);
					ImGui::BeginDisabled(voodooRenderMode != 2);
					ImGui::Combo("##VideoVoodooSoftwarePerformance", &voodooSoftwarePerfSelection,
						voodooSoftwarePerfLabels, IM_ARRAYSIZE(voodooSoftwarePerfLabels));
					ImGui::EndDisabled();

					ImGui::SetCursorPos(ImVec2(555.0f, 408.0f));
					drawCheckbox("Corrección gamma", &voodooGammaDisabled);
					ImGui::SetCursorPos(ImVec2(555.0f, 435.0f));
					ImGui::SetNextItemWidth(110.0f);
					ImGui::BeginDisabled(!voodooGammaDisabled);
					if (ImGui::InputInt("##VideoVoodooGamma", &voodooGammaSelection, 1, 1))
						voodooGammaSelection = ImClamp(voodooGammaSelection, -10, 10);
					ImGui::EndDisabled();

					// Imagen: composición completa de las opciones de presentación.
					static const char* imageScalingItems[] = { "Sharp Scaling (default)", "Simple Scaling (nearest neighbor)", "Bilinear Scaling", "Integer Scaling", "xBRZ 4x" };
					static int imageScalingSelection = 0;
					static const char* imageCrtItems[] = { "Only Scanlines", "TV style phosphors", "Aperture-grille phosphors", "Stretched VGA style phosphors", "VGA style phosphors" };
					static int imageCrtSelection = 0;
					// Cada slider representa únicamente los niveles discretos disponibles.
					static int imageScanlineValue = 2; // 7 posiciones
					static int imageBlurValue = 2;     // 6 posiciones
					static int imageMaskValue = 2;     // 5 posiciones
					static int imageCurveValue = 2;    // 5 posiciones
					static int imageCornerValue = 2;   // 5 posiciones
					static const char* imageAspectItems[] = { "Off", "On (single-scan)", "On (double-scan when applicable)", "Padded to 4:3 (single-scan)", "Padded to 4:3 (double-scan when applicable)", "Stretch the display to fill the window" };
					static int imageAspectSelection = 0;
					static const char* imageOverscanItems[] = { "Off", "Small", "Medium", "Large" };
					static int imageOverscanSelection = 0;

					const float imageColX[] = { 30.0f, 258.0f, 486.0f };
					auto drawImageCombo = [&](int column, float y, const char* label, int* selected, const char* const items[], int count)
					{
						const ImVec2 pos(imageColX[column], y);
						ImGui::SetCursorPos(pos);
						ImGui::TextUnformatted(label);
						ImGui::SetCursorPos(ImVec2(pos.x, pos.y + 17.0f));
						ImGui::SetNextItemWidth(205.0f);
						ImGui::Combo(("##Image" + std::to_string(column) + "_" + std::to_string((int)y)).c_str(), selected, items, count);
					};
					auto drawImageSlider = [&](float x, float y, const char* label, int* value, int positions)
					{
						const ImVec2 pos(x, y);
						ImGui::SetCursorPos(pos);
						ImGui::TextUnformatted(label);
						ImGui::SetCursorPos(ImVec2(pos.x, pos.y + 17.0f));
						const float sliderWidth = 165.0f;
						ImGui::SetNextItemWidth(sliderWidth);
						const ImVec2 sliderPos = ImGui::GetCursorScreenPos();
						*value = ImClamp(*value, 0, positions - 1);
						// Same slider range and track drawing as the Audio mixer.
						// The CRT value remains discrete; only its visual control uses the mixer's range.
						int mixerValue = 5 + (positions > 1 ? (int)((*value * 495.0f / (positions - 1)) + 0.5f) : 0);
						// Audio mixer sliders have no surrounding frame; apply that locally to CRT only.
						ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
						ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(61, 133, 224, 255));
						ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(26, 102, 191, 255));
						if (ImGui::SliderInt(("##ImageSlider" + std::to_string((int)x) + "_" + std::to_string((int)y)).c_str(),
							&mixerValue, 5, 500, ""))
						{
							*value = positions > 1 ? ImClamp((int)(((mixerValue - 5) * (positions - 1) / 495.0f) + 0.5f), 0, positions - 1) : 0;
						}
						const ImVec2 itemMin = ImGui::GetItemRectMin();
						const ImVec2 itemMax = ImGui::GetItemRectMax();
						const float trackY = itemMin.y + (itemMax.y - itemMin.y) * 0.5f;
						dl->AddLine(ImVec2(sliderPos.x + 4.0f, trackY), ImVec2(sliderPos.x + sliderWidth - 4.0f, trackY), IM_COL32(0, 0, 0, 255), 1.0f);
						const float grabHalf = ImGui::GetStyle().GrabMinSize * 0.5f;
						const float t = ImClamp((mixerValue - 5.0f) / 495.0f, 0.0f, 1.0f);
						const float grabCenter = sliderPos.x + grabHalf + t * (sliderWidth - 2.0f * grabHalf);
						// Draw the blue grab while the local Audio-matching color override is still active.
						dl->AddRectFilled(ImVec2(grabCenter - grabHalf, itemMin.y + 2.0f), ImVec2(grabCenter + grabHalf, itemMax.y - 2.0f), ImGui::GetColorU32(ImGuiCol_SliderGrab));
						ImGui::PopStyleColor(2);
						ImGui::PopStyleVar();
					};

					// Imagen: Escalado y Relación de aspecto como grupos hermanos.
					frame("Escalado",28.0f,528.0f,320.0f,98.0f);
					frame("Relación de aspecto",460.0f,528.0f,235.0f,130.0f);

					static const char* imageScalingLabels[] = { "Sharp", "Simple", "Bilinear", "Integer", "xBRZ 4x" };
					// Alinear por columnas usando Bilinear (8 caracteres) como ancho de referencia.
					const float scalingColumnStep = ImGui::CalcTextSize("Bilinear").x + 28.0f;
					for (int i = 0; i < 3; ++i)
					{
						ImGui::SetCursorPos(ImVec2(38.0f + scalingColumnStep * i, 550.0f));
						if (drawRadioButton(imageScalingLabels[i], imageScalingSelection == i))
							imageScalingSelection = i;
					}
					ImGui::SetCursorPos(ImVec2(38.0f, 579.0f));
					if (drawRadioButton(imageScalingLabels[3], imageScalingSelection == 3))
						imageScalingSelection = 3;
					ImGui::SetCursorPos(ImVec2(38.0f + scalingColumnStep, 579.0f));
					if (drawRadioButton(imageScalingLabels[4], imageScalingSelection == 4))
						imageScalingSelection = 4;

					static bool imageAspectEnabled = false;
					static int imageAspectMode = 0; // 0=On, 1=4:3, 2=Stretch
					static bool imageDoubleScan = false;
					ImGui::SetCursorPos(ImVec2(472.0f, 550.0f));
					drawCheckbox("Activar", &imageAspectEnabled);
					ImGui::SetCursorPos(ImVec2(472.0f, 579.0f));
					ImGui::BeginDisabled(!imageAspectEnabled);
					if (drawRadioButton("On", imageAspectMode == 0)) imageAspectMode = 0;
					ImGui::SameLine(547.0f);
					if (drawRadioButton("4:3", imageAspectMode == 1)) imageAspectMode = 1;
					ImGui::SameLine(617.0f);
					if (drawRadioButton("Estirar", imageAspectMode == 2)) imageAspectMode = 2;
					ImGui::SetCursorPos(ImVec2(472.0f, 605.0f));
					drawCheckbox("Double Scan", &imageDoubleScan);
					ImGui::EndDisabled();

					// Overscan queda debajo de los dos grupos superiores.
					drawImageCombo(0, 633.0f, "Borde overscan", &imageOverscanSelection, imageOverscanItems, IM_ARRAYSIZE(imageOverscanItems));

					// CRT: selector principal y cinco ajustes continuos con sliders sin valores numéricos.
					frame("CRT",28.0f,690.0f,667.0f,190.0f);
					static bool imageCrtEnabled = false;
					ImGui::SetCursorPos(ImVec2(38.0f, 700.0f));
					drawCheckbox("Activar filtro CRT", &imageCrtEnabled);
					if (imageCrtEnabled)
						drawImageCombo(1, 700.0f, "Filtro CRT", &imageCrtSelection, imageCrtItems, IM_ARRAYSIZE(imageCrtItems));
					else
					{
						static int imageCrtOffPreview = 0;
						static const char* imageCrtOffItems[] = { "Off" };
						ImGui::BeginDisabled();
						drawImageCombo(1, 700.0f, "Filtro CRT", &imageCrtOffPreview, imageCrtOffItems, IM_ARRAYSIZE(imageCrtOffItems));
						ImGui::EndDisabled();
					}
					ImGui::BeginDisabled(!imageCrtEnabled);
					drawImageSlider(60.0f, 754.0f, "Líneas de escaneo", &imageScanlineValue, 7);
					drawImageSlider(275.0f, 754.0f, "Desenfoque / nitidez", &imageBlurValue, 6);
					drawImageSlider(490.0f, 754.0f, "Máscara de fósforo", &imageMaskValue, 5);
					drawImageSlider(169.0f, 808.0f, "Curvatura", &imageCurveValue, 5);
					drawImageSlider(384.0f, 808.0f, "Esquinas redondeadas", &imageCornerValue, 5);
					ImGui::EndDisabled();

					ImGui::SetCursorPos(ImVec2(519.0f, 894.0f));
					if (SofiWin3xDrawBeveledButton("##MaquetaAccept", "ACEPTAR", ImVec2(88.0f, 26.0f)))
						SofiWin3xMaquetaOldOpen = false;
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##MaquetaCancel", "CANCELAR", ImVec2(88.0f, 26.0f)))
						SofiWin3xMaquetaOldOpen = false;
				}
				ImGui::End();
				ImGui::PopStyleColor(18);
				ImGui::PopStyleVar(6);
			}

			

						// MAQUETA OSD: copia independiente de MAQUETA; conserva el molde de diseño.

			// PANEL MAQUETA OSD: copia independiente de MAQUETA para diseñar OSD.
			// No comparte estado ni identificadores con MAQUETA.
			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiWin3xMaquetaOSDOpen)
			{
				static bool geometryInitialized = false;
				static bool dragging = false;
				static ImVec2 restorePos(0.0f, 0.0f);

				const ImVec2 display = ImGui::GetIO().DisplaySize;
				const ImVec2 initialPanelSize(723.0f, 500.0f);
				if (!geometryInitialized)
				{
					restorePos = ImVec2((display.x - initialPanelSize.x) * 0.5f + 32.0f, (display.y - initialPanelSize.y) * 0.5f + 32.0f);
					geometryInitialized = true;
				}
				// These prototypes have fixed content layouts: preserve their exact dimensions.
				ImGui::SetNextWindowSizeConstraints(initialPanelSize, initialPanelSize);
				ImGui::SetNextWindowSize(initialPanelSize, ImGuiCond_Always);
				ImGui::SetNextWindowPos(restorePos, ImGuiCond_Always);
				const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(232,232,232,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(216,216,216,255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,96,255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128,128,128,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0,0,128,255));
				if (ImGui::Begin("##Win3xMaquetaOSD", NULL, flags))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					const ImVec2 ws = ImGui::GetWindowSize();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome("SOFI OSD", "SOFI OSD", false,
						minimizeRequested, maximizeRequested, closeRequested, true, false);
					const ImVec2 dragMin(wp.x + 32.0f, wp.y + 5.0f);
					const ImVec2 dragMax(wp.x + ws.x - 32.0f, wp.y + 32.0f);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(dragMin, dragMax, false))
					{
						dragging = true;
						ImGui::SetWindowFocus();
					}
					if (dragging && ImGui::IsMouseDown(ImGuiMouseButton_Left))
					{
						const ImVec2 delta = ImGui::GetIO().MouseDelta;
						restorePos = ImVec2(wp.x + delta.x, wp.y + delta.y);
						ImGui::SetWindowPos(restorePos, ImGuiCond_Always);
					}
					else dragging = false;
					if (minimizeRequested || closeRequested) SofiWin3xMaquetaOSDOpen = false;

					ImDrawList* dl = ImGui::GetWindowDrawList();
					auto frame = [&](const char* title, float x, float y, float w, float h)
					{
						const ImVec2 p(wp.x+x,wp.y+y), q(p.x+w,p.y+h);
						const ImVec2 ts=ImGui::CalcTextSize(title);
						dl->AddRect(p,q,IM_COL32(0,0,0,255),0.0f,0,1.0f);
						dl->AddRectFilled(ImVec2(p.x+8.0f,p.y-7.0f),ImVec2(p.x+ts.x+16.0f,p.y+7.0f),IM_COL32(255,255,255,255));
						dl->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(p.x+11.0f,p.y-7.0f),IM_COL32(0,0,0,255),title);
					};

					// OSD: controles conectados a las opciones oficiales de SOFIA-Pure.
					// Se leen y escriben las mismas claves que utiliza el panel OSD existente.
					auto readOSDSetting = [](const char* key, const char* fallback) -> std::string {
						mtxCoreOptions.Lock();
						const char* value = GetSetting(key, fallback);
						std::string result = value ? value : fallback;
						mtxCoreOptions.Unlock();
						return result;
					};

					frame("HOTKEYS",18.0f,48.0f,400.0f,270.0f);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 34.0f, wp.y + 76.0f));
					ImGui::TextUnformatted(SofiText("Modificador de atajo", "Hotkey modifier"));
					static const char* osdHotkeyItems[] = {
						"CTRL", "ALT", "SHIFT", "CTRL+ALT", "CTRL+SHIFT",
						"ALT+SHIFT", "CTRL+ALT+SHIFT", "WIN", "MENU", "None"
					};
					static const char* osdHotkeyValues[] = { "1", "2", "4", "3", "5", "6", "7", "8", "16", "0" };
					const std::string hotkeyValue = readOSDSetting("interface_hotkeymod", "1");
					int hotkeyIndex = 0;
					for (int i = 0; i < IM_ARRAYSIZE(osdHotkeyValues); ++i)
						if (hotkeyValue == osdHotkeyValues[i]) { hotkeyIndex = i; break; }
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 34.0f, wp.y + 98.0f));
					ImGui::SetNextItemWidth(210.0f);
					if (ImGui::BeginCombo("##OSDMockupHotkeyModifier", osdHotkeyItems[hotkeyIndex]))
					{
						for (int i = 0; i < IM_ARRAYSIZE(osdHotkeyItems); ++i)
						{
							const bool selected = (hotkeyIndex == i);
							if (ImGui::Selectable(osdHotkeyItems[i], selected))
								SofiVideoSetSetting("interface_hotkeymod", osdHotkeyValues[i]);
							if (selected) ImGui::SetItemDefaultFocus();
						}
						ImGui::EndCombo();
					}

					const char* osdHotkeyLines[] = {
						SofiText("F1: Pausa", "F1: Pause"), SofiText("F2: Cámara lenta", "F2: Slow motion"), SofiText("F3: Avance rápido", "F3: Fast forward"),
						SofiText("F5: Guardado rápido", "F5: Quick save"), SofiText("F7: Pantalla completa", "F7: Fullscreen"), SofiText("F9: Carga rápida", "F9: Quick load"),
						SofiText("MIDI NEXT: Scroll Lock  |  Modificador de atajo + F12", "MIDI NEXT: Scroll Lock  |  Hotkey modifier + F12"),
						SofiText("Controller Mapper: Modificador de atajo + F11", "Controller Mapper: Hotkey modifier + F11")
					};
					for (int i = 0; i < IM_ARRAYSIZE(osdHotkeyLines); ++i)
					{
						ImGui::SetCursorScreenPos(ImVec2(wp.x + 34.0f, wp.y + 132.0f + i * 18.0f));
						ImGui::TextUnformatted(osdHotkeyLines[i]);
					}
					const char* osdHotkeyDosNote = SofiText("(F11 y F12 sin modificador se envían al programa DOS.)", "(F11 and F12 without a modifier are sent to the DOS program.)");
					const ImVec2 osdHotkeyDosNoteSize = ImGui::CalcTextSize(osdHotkeyDosNote);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 18.0f + (400.0f - osdHotkeyDosNoteSize.x) * 0.5f, wp.y + 291.0f));
					ImGui::TextDisabled("%s", osdHotkeyDosNote);

					frame("SPEED HACK",434.0f,48.0f,271.0f,220.0f);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 450.0f, wp.y + 78.0f));
					ImGui::TextUnformatted(SofiText("Modo de avance rápido / cámara lenta", "Fast forward / slow motion mode"));
					const std::string speedMode = readOSDSetting("interface_speedtoggle", "toggle");
					const bool speedHold = !speedMode.empty() && (speedMode[0] == 'h' || speedMode[0] == 'H');
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 450.0f, wp.y + 101.0f));
					if (SofiWin3xDrawBeveledButton("##OSDMockupSpeedToggle", "Toggle", ImVec2(82.0f, 25.0f)))
						SofiVideoSetSetting("interface_speedtoggle", "toggle");
					{
						const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
						if (!speedHold) ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x+3.0f,a.y+3.0f),ImVec2(b.x-3.0f,b.y-3.0f),IM_COL32(0,0,128,255));
					}
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##OSDMockupSpeedHold", "Hold", ImVec2(82.0f, 25.0f)))
						SofiVideoSetSetting("interface_speedtoggle", "hold");
					{
						const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
						if (speedHold) ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x+3.0f,a.y+3.0f),ImVec2(b.x-3.0f,b.y-3.0f),IM_COL32(0,0,128,255));
					}

					ImGui::SetCursorScreenPos(ImVec2(wp.x + 450.0f, wp.y + 145.0f));
					ImGui::TextUnformatted(SofiText("Límite de avance rápido", "Fast forward limit"));
					const std::string fastValue = readOSDSetting("interface_fastrate", "5");
					int fastRatePercent = fastValue.empty() ? 500 : (int)(atof(fastValue.c_str()) * 100.0f + 0.5f);
					if (fastRatePercent < 0 || fastRatePercent == 0) fastRatePercent = 0;
					else fastRatePercent = ImClamp(fastRatePercent, 110, 1000);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 450.0f, wp.y + 167.0f));
					ImGui::SetNextItemWidth(125.0f);
					if (ImGui::InputInt("##OSDMockupFastRate", &fastRatePercent, 10, 100))
					{
						if (fastRatePercent != 0) fastRatePercent = ImClamp(fastRatePercent, 110, 1000);
						char value[32];
						snprintf(value, sizeof(value), fastRatePercent == 0 ? "0" : "%.2f", fastRatePercent == 0 ? 0.0 : fastRatePercent / 100.0);
						SofiVideoSetSetting("interface_fastrate", value);
					}
					ImGui::SameLine(0.0f, 5.0f);
					ImGui::TextUnformatted(fastRatePercent == 0 ? SofiText("Velocidad máxima", "Maximum speed") : "%");

					ImGui::SetCursorScreenPos(ImVec2(wp.x + 450.0f, wp.y + 207.0f));
					ImGui::TextUnformatted(SofiText("Velocidad de cámara lenta", "Slow motion speed"));
					const std::string slowValue = readOSDSetting("interface_slowrate", "0.3");
					int slowRatePercent = slowValue.empty() ? 30 : (int)(atof(slowValue.c_str()) * 100.0f + 0.5f);
					slowRatePercent = ImClamp(slowRatePercent, 10, 95);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 450.0f, wp.y + 229.0f));
					ImGui::SetNextItemWidth(125.0f);
					if (ImGui::InputInt("##OSDMockupSlowRate", &slowRatePercent, 5, 10))
					{
						slowRatePercent = ImClamp(slowRatePercent, 10, 95);
						char value[32];
						snprintf(value, sizeof(value), "%.2f", slowRatePercent / 100.0);
						SofiVideoSetSetting("interface_slowrate", value);
					}
					ImGui::SameLine(0.0f, 5.0f);
					ImGui::TextUnformatted("%");

					frame(SofiText("ESTADÍSTICAS", "STATISTICS"),18.0f,334.0f,687.0f,100.0f);
					static const char* osdMockupFpsItems[] = {
						"Off", "10 FPS", "15 FPS", "20 FPS", "30 FPS", "35 FPS", "50 FPS",
						"60 FPS", "70 FPS", "90 FPS", "120 FPS", "144 FPS", "240 FPS", "360 FPS"
					};
					static const char* osdMockupFpsValues[] = {
						"false", "10", "15", "20", "30", "35", "50", "true",
						"70", "90", "120", "144", "240", "360"
					};
					const std::string fpsValue = readOSDSetting("dosbox_pure_force60fps", "false");
					int fpsIndex = 0;
					for (int i = 0; i < IM_ARRAYSIZE(osdMockupFpsValues); ++i)
						if (fpsValue == osdMockupFpsValues[i]) { fpsIndex = i; break; }
					const std::string strictValue = readOSDSetting("dosbox_pure_strict_mode", "false");
					bool strictMode = strictValue == "true" || strictValue == "1";
					const float osdFpsLabelWidth = ImGui::CalcTextSize(SofiText("Forzar FPS de salida", "Force output FPS")).x;
					const float osdStrictLabelWidth = ImGui::CalcTextSize(SofiText("Usar modo estricto", "Use strict mode")).x;
					const float osdStrictControlWidth = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + osdStrictLabelWidth;
					const float osdStatsRowWidth = osdFpsLabelWidth + 8.0f + 112.0f + 48.0f + osdStrictControlWidth;
					const float osdStatsGroupX = 18.0f;
					const float osdStatsGroupWidth = 687.0f;
					ImGui::SetCursorScreenPos(ImVec2(wp.x + osdStatsGroupX + (osdStatsGroupWidth - osdStatsRowWidth) * 0.5f, wp.y + 374.0f));
					ImGui::TextUnformatted(SofiText("Forzar FPS de salida", "Force output FPS"));
					ImGui::SameLine(0.0f, 8.0f);
					ImGui::SetNextItemWidth(112.0f);
					if (ImGui::Combo("##OSDMockupForceFPS", &fpsIndex, osdMockupFpsItems, IM_ARRAYSIZE(osdMockupFpsItems)))
						SofiVideoSetSetting("dosbox_pure_force60fps", osdMockupFpsValues[fpsIndex]);
					ImGui::SameLine(0.0f, 48.0f);
					if (ImGui::Checkbox(SofiText("Usar modo estricto", "Use strict mode"), &strictMode))
						SofiVideoSetSetting("dosbox_pure_strict_mode", strictMode ? "true" : "false");

					ImGui::SetCursorPos(ImVec2(519.0f, 462.0f));
					if (SofiWin3xDrawBeveledButton("##MaquetaOSDAccept", SofiText("ACEPTAR", "OK"), ImVec2(88.0f, 26.0f)))
						SofiWin3xMaquetaOSDOpen = false;
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##MaquetaOSDCancel", "CANCELAR", ImVec2(88.0f, 26.0f)))
						SofiWin3xMaquetaOSDOpen = false;
				}
				ImGui::End();
				ImGui::PopStyleColor(18);
				ImGui::PopStyleVar(6);
			}

			
						// MAQUETA INPUT: copia independiente de MAQUETA; conserva el molde de diseño.
// PANEL MAQUETA INPUT: copia independiente de MAQUETA para conservar el molde.
			// No comparte estado ni identificadores con PRUEBAV.
			if ((SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection)) && SofiInputPanelOpen)
			{
				static bool geometryInitialized = false;
				static bool dragging = false;
				static ImVec2 restorePos(0.0f, 0.0f);

				const ImVec2 display = ImGui::GetIO().DisplaySize;
				const ImVec2 initialPanelSize(500.0f, 550.0f);
				if (!geometryInitialized)
				{
					restorePos = ImVec2((display.x - initialPanelSize.x) * 0.5f + 32.0f, (display.y - initialPanelSize.y) * 0.5f + 32.0f);
					geometryInitialized = true;
				}
				// These prototypes have fixed content layouts: preserve their exact dimensions.
				ImGui::SetNextWindowSizeConstraints(initialPanelSize, initialPanelSize);
				ImGui::SetNextWindowSize(initialPanelSize, ImGuiCond_Always);
				ImGui::SetNextWindowPos(restorePos, ImGuiCond_Always);
				const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
					ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(232,232,232,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(216,216,216,255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,96,255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128,128,128,255));
				ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0,0,128,255));
				if (ImGui::Begin("##Win3xMaquetaInput", NULL, flags))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					const ImVec2 ws = ImGui::GetWindowSize();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome("SOFI INPUT", "INPUT", false,
						minimizeRequested, maximizeRequested, closeRequested, true, false);
					const ImVec2 dragMin(wp.x + 32.0f, wp.y + 5.0f);
					const ImVec2 dragMax(wp.x + ws.x - 32.0f, wp.y + 32.0f);
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(dragMin, dragMax, false))
					{
						dragging = true;
						ImGui::SetWindowFocus();
					}
					if (dragging && ImGui::IsMouseDown(ImGuiMouseButton_Left))
					{
						const ImVec2 delta = ImGui::GetIO().MouseDelta;
						restorePos = ImVec2(wp.x + delta.x, wp.y + delta.y);
						ImGui::SetWindowPos(restorePos, ImGuiCond_Always);
					}
					else dragging = false;
					if (minimizeRequested || closeRequested) SofiInputPanelOpen = false;

					ImDrawList* dl = ImGui::GetWindowDrawList();
					auto frame = [&](const char* title, float x, float y, float w, float h)
					{
						const ImVec2 p(wp.x+x,wp.y+y), q(p.x+w,p.y+h);
						const ImVec2 ts=ImGui::CalcTextSize(title);
						dl->AddRect(p,q,IM_COL32(0,0,0,255),0.0f,0,1.0f);
						dl->AddRectFilled(ImVec2(p.x+8.0f,p.y-7.0f),ImVec2(p.x+ts.x+16.0f,p.y+7.0f),IM_COL32(255,255,255,255));
						dl->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(p.x+11.0f,p.y-7.0f),IM_COL32(0,0,0,255),title);
					};

					// Checkbox compacto Win3x: reduce solo el tamaño del cuadro, no altera el resto de controles.
					auto checkAt = [&](const char* id, const char* title, bool* value, float x, float y, float width) -> bool
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						const bool pressed = ImGui::InvisibleButton(id, ImVec2(width, 22.0f));
						if (pressed) *value = !*value;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 b0(p.x, p.y + 3.0f), b1(p.x + 14.0f, p.y + 17.0f);
						dl->AddRectFilled(b0, b1, IM_COL32(255,255,255,255));
						dl->AddRect(b0, b1, IM_COL32(0,0,0,255));
						if (*value)
						{
							dl->AddLine(ImVec2(b0.x+3.0f,b0.y+3.0f),ImVec2(b1.x-3.0f,b1.y-3.0f),IM_COL32(0,0,0,255),1.5f);
							dl->AddLine(ImVec2(b0.x+3.0f,b1.y-3.0f),ImVec2(b1.x-3.0f,b0.y+3.0f),IM_COL32(0,0,0,255),1.5f);
						}
						dl->AddText(ImVec2(p.x+22.0f,p.y+2.0f),IM_COL32(0,0,0,255),title);
						return pressed;
					};
					auto drawCheckbox = [&](const char* label, bool* value)
					{
						const ImVec2 p = ImGui::GetCursorPos();
						return checkAt(label, label, value, p.x, p.y, ImGui::CalcTextSize(label).x + 30.0f);
					};
					auto compactRadioAt = [&](const char* label, int option, int* value, float x, float y, float width)
					{
						ImGui::SetCursorPos(ImVec2(x, y));
						ImGui::PushID(label);
						if (ImGui::InvisibleButton("##CompactRadio", ImVec2(width, 22.0f))) *value = option;
						const ImVec2 p = ImGui::GetItemRectMin();
						const ImVec2 center(p.x + 7.0f, p.y + 10.0f);
						dl->AddCircle(center, 7.0f, IM_COL32(0,0,0,255), 0, 1.0f);
						if (*value == option)
							dl->AddCircleFilled(center, 4.0f, IM_COL32(0,0,0,255), 0);
						const char* labelEnd = strstr(label, "##");
						dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x+22.0f,p.y+2.0f),
							IM_COL32(0,0,0,255), label, labelEnd);
						ImGui::PopID();
					};
					auto drawRadioButton = [&](const char* label, bool active)
					{
						int selection = active ? 1 : 0;
						const ImVec2 p = ImGui::GetCursorPos();
						const float width = ImGui::CalcTextSize(label).x + 30.0f;
						compactRadioAt(label, 1, &selection, p.x, p.y, width);
						return selection != (active ? 1 : 0);
					};

					// Helpers de opciones activas del core. La presentación del panel se conserva.
					auto optionFor = [&](const char* key) -> const retro_core_option_v2_definition* { for (const retro_core_option_v2_definition* it = SofiCoreOptionDefinitions; it && it->key; ++it) if (!strcmp(it->key, key)) return it; return NULL; };
					auto readOption = [&](const char* key) -> std::string { std::string value; mtxCoreOptions.Lock(); const retro_core_option_v2_definition* def = optionFor(key); const char* active = GetSetting(key, def ? def->default_value : ""); value = active ? active : ""; mtxCoreOptions.Unlock(); return value; };
					auto optionValue = [&](const char* key, int index) -> const char* { const retro_core_option_v2_definition* def = optionFor(key); if (!def || !def->values || !def->values[0].value) return ""; int count = 0; while (def->values[count].value) ++count; return def->values[ImClamp(index, 0, count - 1)].value; };
					auto optionLabel = [&](const char* key, int index) -> const char* { const retro_core_option_v2_definition* def = optionFor(key); if (!def || !def->values || !def->values[0].value) return ""; int count = 0; while (def->values[count].value) ++count; int safe = ImClamp(index, 0, count - 1); const char* label = def->values[safe].label; return label && label[0] ? label : def->values[safe].value; };
					auto closestPercentIndex = [&](const char* key, int percent) -> int { const retro_core_option_v2_definition* def = optionFor(key); if (!def || !def->values) return 0; int best = 0; float bestDelta = FLT_MAX; for (int i = 0; def->values[i].value; ++i) { char* e = NULL; float n = (float)strtod(def->values[i].value, &e); if (e == def->values[i].value || *e) continue; if (n <= 5.0f) n *= 100.0f; float d = fabsf(n - percent); if (d < bestDelta) { bestDelta = d; best = i; } } return best; };

					// General Input: controles originales conectados al core.
					frame(SofiText("ENTRADA GENERAL", "GENERAL INPUT"),18.0f,48.0f,460.0f,195.0f);
					static const char* generalKeyboardLayoutItems[] = {
						"US", "UK", "Bélgica", "Brasil", "Croacia", "República Checa", "Dinamarca",
						"Finlandia", "Francia", "Alemania", "Grecia", "Hungría", "Islandia", "Italia",
						"Países Bajos", "Noruega", "Polonia", "Portugal", "Rusia", "Eslovaquia",
						"Eslovenia", "España", "Suecia", "Suiza (alemán)", "Suiza (francés)", "Turquía"
					};
					const retro_core_option_v2_definition* autoMappingDef = optionFor("dosbox_pure_auto_mapping");
					const std::string autoMappingActive = readOption("dosbox_pure_auto_mapping");
					int autoMappingValueCount = 0;
					if (autoMappingDef && autoMappingDef->values)
						while (autoMappingDef->values[autoMappingValueCount].value) ++autoMappingValueCount;
					// Core values: "true" = enabled, "notify" = enabled with notice, "false" = disabled.
					const char* autoMappingDisabledValue = "false";
					const char* autoMappingEnabledValue = "true";
					const char* autoMappingNoticeValue = "notify";
					if (autoMappingDef && autoMappingDef->values)
						for (int i = 0; autoMappingDef->values[i].value; ++i)
						{
							const char* value = autoMappingDef->values[i].value;
							if (!strcmp(value, "false")) autoMappingDisabledValue = value;
							else if (!strcmp(value, "true")) autoMappingEnabledValue = value;
							else if (!strcmp(value, "notify")) autoMappingNoticeValue = value;
						}
					bool generalAutoMappingEnabled = autoMappingActive != autoMappingDisabledValue;
					bool generalAutoMappingNotice = autoMappingActive == autoMappingNoticeValue;
					int generalKeyboardLayoutSelection = 0;
					const std::string keyboardActive = readOption("dosbox_pure_keyboard_layout");
					const retro_core_option_v2_definition* keyboardDef = optionFor("dosbox_pure_keyboard_layout");
					if (keyboardDef && keyboardDef->values) for (int i = 0; keyboardDef->values[i].value; ++i) if (keyboardActive == keyboardDef->values[i].value) { generalKeyboardLayoutSelection = i; break; }
					const std::string deadzoneActive = readOption("dosbox_pure_joystick_analog_deadzone");
					int generalDeadzoneValue = deadzoneActive.empty() ? 15 : atoi(deadzoneActive.c_str());
					bool generalJoystickTimedEnabled = readOption("dosbox_pure_joystick_timed") != "false";

					// Las dos casillas representan los tres estados de dosbox_pure_auto_mapping.
					// Aviso solo se puede elegir cuando la asignación automática está activa.
					if (checkAt("##GeneralAutoMappingEnabled", SofiText("Asignación automática del control", "Automatic gamepad mapping"), &generalAutoMappingEnabled, 34.0f, 78.0f, 285.0f) && autoMappingValueCount >= 3)
						SofiVideoSetSetting("dosbox_pure_auto_mapping", generalAutoMappingEnabled ? autoMappingEnabledValue : autoMappingDisabledValue);
					ImGui::BeginDisabled(!generalAutoMappingEnabled || autoMappingValueCount < 3);
					if (checkAt("##GeneralAutoMappingNotice", SofiText("Aviso", "Notification"), &generalAutoMappingNotice, 280.0f, 78.0f, 90.0f))
						SofiVideoSetSetting("dosbox_pure_auto_mapping", generalAutoMappingNotice ? autoMappingNoticeValue : autoMappingEnabledValue);
					ImGui::EndDisabled();

					ImGui::SetCursorPos(ImVec2(34.0f, 124.0f));
					ImGui::TextUnformatted(SofiText("Distribución del teclado", "Keyboard layout"));
					ImGui::SetCursorPos(ImVec2(230.0f, 121.0f));
					ImGui::SetNextItemWidth(230.0f);
					const char* keyboardPreview = keyboardDef && keyboardDef->values ? SofiTranslate(optionLabel("dosbox_pure_keyboard_layout", generalKeyboardLayoutSelection)) : "Unavailable";
					if (ImGui::BeginCombo("##GeneralKeyboardLayout", keyboardPreview)) { if (keyboardDef && keyboardDef->values) for (int i = 0; keyboardDef->values[i].value; ++i) { bool selected = i == generalKeyboardLayoutSelection; if (SofiWin3xSoundSelectable(SofiTranslate(optionLabel("dosbox_pure_keyboard_layout", i)), selected)) SofiVideoSetSetting("dosbox_pure_keyboard_layout", optionValue("dosbox_pure_keyboard_layout", i)); if (selected) ImGui::SetItemDefaultFocus(); } ImGui::EndCombo(); }

					// Slider con la misma pista y el mismo indicador visual del grupo Imagen.
					ImGui::SetCursorPos(ImVec2(34.0f, 170.0f));
					ImGui::TextUnformatted(SofiText("Zona muerta analógica del joystick", "Joystick analog deadzone"));
					ImGui::SetCursorPos(ImVec2(230.0f, 167.0f));
					const float generalDeadzoneSliderWidth = 170.0f;
					ImGui::SetNextItemWidth(generalDeadzoneSliderWidth);
					const ImVec2 generalDeadzoneSliderPos = ImGui::GetCursorScreenPos();
					ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(61, 133, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(26, 102, 191, 255));
					const retro_core_option_v2_definition* deadzoneDef = optionFor("dosbox_pure_joystick_analog_deadzone"); int deadzoneMin = 0, deadzoneMax = 40;
					if (deadzoneDef && deadzoneDef->values && deadzoneDef->values[0].value) { deadzoneMin = 999999; deadzoneMax = -999999; for (int i = 0; deadzoneDef->values[i].value; ++i) { int v = atoi(deadzoneDef->values[i].value); deadzoneMin = ImMin(deadzoneMin, v); deadzoneMax = ImMax(deadzoneMax, v); } generalDeadzoneValue = ImClamp(generalDeadzoneValue, deadzoneMin, deadzoneMax); }
					if (ImGui::SliderInt("##GeneralDeadzone", &generalDeadzoneValue, deadzoneMin, deadzoneMax, "")) { int best = 0, delta = 999999; if (deadzoneDef && deadzoneDef->values) for (int i = 0; deadzoneDef->values[i].value; ++i) { int d = abs(atoi(deadzoneDef->values[i].value) - generalDeadzoneValue); if (d < delta) { delta = d; best = i; } } SofiVideoSetSetting("dosbox_pure_joystick_analog_deadzone", optionValue("dosbox_pure_joystick_analog_deadzone", best)); }
					const ImVec2 generalDeadzoneItemMin = ImGui::GetItemRectMin();
					const ImVec2 generalDeadzoneItemMax = ImGui::GetItemRectMax();
					const float generalDeadzoneTrackY = generalDeadzoneItemMin.y +
						(generalDeadzoneItemMax.y - generalDeadzoneItemMin.y) * 0.5f;
					dl->AddLine(ImVec2(generalDeadzoneSliderPos.x + 4.0f, generalDeadzoneTrackY),
						ImVec2(generalDeadzoneSliderPos.x + generalDeadzoneSliderWidth - 4.0f, generalDeadzoneTrackY),
						IM_COL32(0, 0, 0, 255), 1.0f);
					const float generalDeadzoneGrabHalf = ImGui::GetStyle().GrabMinSize * 0.5f;
					const float generalDeadzoneT = deadzoneMax > deadzoneMin ? ImClamp((generalDeadzoneValue - deadzoneMin) / (float)(deadzoneMax - deadzoneMin), 0.0f, 1.0f) : 0.0f;
					const float generalDeadzoneGrabCenter = generalDeadzoneSliderPos.x + generalDeadzoneGrabHalf +
						generalDeadzoneT * (generalDeadzoneSliderWidth - 2.0f * generalDeadzoneGrabHalf);
					dl->AddRectFilled(ImVec2(generalDeadzoneGrabCenter - generalDeadzoneGrabHalf, generalDeadzoneItemMin.y + 2.0f),
						ImVec2(generalDeadzoneGrabCenter + generalDeadzoneGrabHalf, generalDeadzoneItemMax.y - 2.0f),
						ImGui::GetColorU32(ImGuiCol_SliderGrab));
					ImGui::PopStyleColor(2);
					ImGui::PopStyleVar();
					ImGui::SetCursorPos(ImVec2(410.0f, 170.0f));
					ImGui::Text("%d%%", generalDeadzoneValue);

					ImGui::SetCursorPos(ImVec2(34.0f, 216.0f));
					if (checkAt("##GeneralJoystickTimed", SofiText("Intervalos temporizados del joystick", "Joystick timed intervals"), &generalJoystickTimedEnabled, 125.0f, 216.0f, 330.0f)) SofiVideoSetSetting("dosbox_pure_joystick_timed", generalJoystickTimedEnabled ? "true" : "false");
					frame("Mouse",18.0f,255.0f,460.0f,220.0f);

					// Mouse: controles visuales originales, ahora vinculados a las opciones reales.
					const std::string mouseModeActive = readOption("dosbox_pure_mouse_input"); bool mouseEnabled = mouseModeActive != "false";
					int mouseModeSelection = mouseModeActive == "virtual" ? 1 : mouseModeActive == "direct" ? 2 : mouseModeActive == "pad" ? 3 : 0;
					static const int mouseSensitivityValues[] = {
						20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80, 85, 90, 95,
						100, 110, 120, 130, 140, 150, 160, 170, 180, 190, 200,
						220, 240, 260, 280, 300, 320, 340, 360, 380, 400, 420, 440, 460, 480, 500
					};
					const std::string mouseSensitivityActive = readOption("dosbox_pure_mouse_speed_factor"), horizontalActive = readOption("dosbox_pure_mouse_speed_factor_x");
					char* pe = NULL; float pv = (float)strtod(mouseSensitivityActive.c_str(), &pe) * 100.0f; int mouseSensitivitySelection = 16; float pd = FLT_MAX;
					for (int i = 0; i < IM_ARRAYSIZE(mouseSensitivityValues); ++i) { float d = fabsf(mouseSensitivityValues[i] - pv); if (d < pd) { pd = d; mouseSensitivitySelection = i; } }
					char* he = NULL; float hv = (float)strtod(horizontalActive.c_str(), &he) * 100.0f; int mouseHorizontalSensitivitySelection = 16; float hd = FLT_MAX;
					for (int i = 0; i < IM_ARRAYSIZE(mouseSensitivityValues); ++i) { float d = fabsf(mouseSensitivityValues[i] - hv); if (d < hd) { hd = d; mouseHorizontalSensitivitySelection = i; } }
					bool mouseDisableX = horizontalActive == "0", mouseDisableY = horizontalActive == "only";

					// Entrada del mouse: habilitada por defecto; Auto es el modo inicial.
					if (checkAt("##MaquetaInputMouseEnabled", SofiText("Habilitado", "Enabled"), &mouseEnabled, 34.0f, 285.0f, 180.0f)) SofiVideoSetSetting("dosbox_pure_mouse_input", mouseEnabled ? "true" : "false");
					static const char* mouseModeLabels[] = { "Auto", "Virtual", SofiText("Directo", "Direct"), "Touchpad" };
					ImGui::BeginDisabled(!mouseEnabled);
					static const char* mouseModeValues[] = { "true", "virtual", "direct", "pad" };
					for (int i = 0; i < IM_ARRAYSIZE(mouseModeLabels); ++i) { int before = mouseModeSelection; compactRadioAt(mouseModeLabels[i], i, &mouseModeSelection, 155.0f + i * 72.0f, 285.0f, 72.0f); if (before != mouseModeSelection) SofiVideoSetSetting("dosbox_pure_mouse_input", mouseModeValues[mouseModeSelection]); }

					// Sensibilidad general: mismos colores, pista e indicador que Zona muerta del joystick.
					ImGui::SetCursorPos(ImVec2(34.0f, 335.0f));
					ImGui::TextUnformatted(SofiText("Sensibilidad del mouse", "Mouse sensitivity"));
					ImGui::SetCursorPos(ImVec2(220.0f, 332.0f));
					const float mouseSensitivitySliderWidth = 115.0f;
					ImGui::SetNextItemWidth(mouseSensitivitySliderWidth);
					const ImVec2 mouseSensitivitySliderPos = ImGui::GetCursorScreenPos();
					ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(61, 133, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(26, 102, 191, 255));
					if (ImGui::SliderInt("##MaquetaInputMouseSensitivity", &mouseSensitivitySelection, 0, IM_ARRAYSIZE(mouseSensitivityValues) - 1, "")) SofiVideoSetSetting("dosbox_pure_mouse_speed_factor", optionValue("dosbox_pure_mouse_speed_factor", closestPercentIndex("dosbox_pure_mouse_speed_factor", mouseSensitivityValues[mouseSensitivitySelection])));
					const ImVec2 mouseSensitivityItemMin = ImGui::GetItemRectMin();
					const ImVec2 mouseSensitivityItemMax = ImGui::GetItemRectMax();
					const float mouseSensitivityTrackY = mouseSensitivityItemMin.y +
						(mouseSensitivityItemMax.y - mouseSensitivityItemMin.y) * 0.5f;
					dl->AddLine(ImVec2(mouseSensitivitySliderPos.x + 4.0f, mouseSensitivityTrackY),
						ImVec2(mouseSensitivitySliderPos.x + mouseSensitivitySliderWidth - 4.0f, mouseSensitivityTrackY),
						IM_COL32(0, 0, 0, 255), 1.0f);
					const float mouseSensitivityGrabHalf = ImGui::GetStyle().GrabMinSize * 0.5f;
					const float mouseSensitivityT = ImClamp(mouseSensitivitySelection /
						(float)(IM_ARRAYSIZE(mouseSensitivityValues) - 1), 0.0f, 1.0f);
					const float mouseSensitivityGrabCenter = mouseSensitivitySliderPos.x + mouseSensitivityGrabHalf +
						mouseSensitivityT * (mouseSensitivitySliderWidth - 2.0f * mouseSensitivityGrabHalf);
					dl->AddRectFilled(ImVec2(mouseSensitivityGrabCenter - mouseSensitivityGrabHalf, mouseSensitivityItemMin.y + 2.0f),
						ImVec2(mouseSensitivityGrabCenter + mouseSensitivityGrabHalf, mouseSensitivityItemMax.y - 2.0f),
						ImGui::GetColorU32(ImGuiCol_SliderGrab));
					ImGui::PopStyleColor(2);
					ImGui::PopStyleVar();
					ImGui::SetCursorPos(ImVec2(345.0f, 335.0f));
					ImGui::Text("%d%%", mouseSensitivityValues[mouseSensitivitySelection]);

					// Sensibilidad horizontal: selector numérico; X o Y desactivados bloquean el selector.
					ImGui::SetCursorPos(ImVec2(34.0f, 395.0f));
					ImGui::TextUnformatted(SofiText("Sensibilidad horizontal", "Horizontal sensitivity"));
					ImGui::BeginDisabled(mouseDisableX || mouseDisableY);
					ImGui::SetCursorPos(ImVec2(220.0f, 391.0f));
					if (SofiWin3xDrawBeveledButton("##MaquetaInputMouseHorizontalMinus", "-", ImVec2(28.0f, 26.0f)) &&
						mouseHorizontalSensitivitySelection > 0)
						{ --mouseHorizontalSensitivitySelection; SofiVideoSetSetting("dosbox_pure_mouse_speed_factor_x", optionValue("dosbox_pure_mouse_speed_factor_x", closestPercentIndex("dosbox_pure_mouse_speed_factor_x", mouseSensitivityValues[mouseHorizontalSensitivitySelection]))); }
					ImGui::SameLine(0.0f, 6.0f);
					ImGui::SetCursorPosY(391.0f);
					ImGui::SetCursorPosX(260.0f);
					ImGui::Text("%d%%", mouseSensitivityValues[mouseHorizontalSensitivitySelection]);
					ImGui::SameLine(0.0f, 6.0f);
					ImGui::SetCursorPosY(391.0f);
					ImGui::SetCursorPosX(304.0f);
					if (SofiWin3xDrawBeveledButton("##MaquetaInputMouseHorizontalPlus", "+", ImVec2(28.0f, 26.0f)) &&
						mouseHorizontalSensitivitySelection < IM_ARRAYSIZE(mouseSensitivityValues) - 1)
						{ ++mouseHorizontalSensitivitySelection; SofiVideoSetSetting("dosbox_pure_mouse_speed_factor_x", optionValue("dosbox_pure_mouse_speed_factor_x", closestPercentIndex("dosbox_pure_mouse_speed_factor_x", mouseSensitivityValues[mouseHorizontalSensitivitySelection]))); }
					ImGui::EndDisabled();
					if (checkAt("##MaquetaInputMouseDisableX", SofiText("Desactivar X", "Disable X"), &mouseDisableX, 220.0f, 437.0f, 130.0f)) { mouseDisableY = false; SofiVideoSetSetting("dosbox_pure_mouse_speed_factor_x", mouseDisableX ? "0" : "1.0"); }
					if (checkAt("##MaquetaInputMouseDisableY", SofiText("Desactivar Y", "Disable Y"), &mouseDisableY, 350.0f, 437.0f, 130.0f)) { mouseDisableX = false; SofiVideoSetSetting("dosbox_pure_mouse_speed_factor_x", mouseDisableY ? "only" : "1.0"); }

					ImGui::EndDisabled();
					ImGui::SetCursorPos(ImVec2(298.0f, 510.0f));
					if (SofiWin3xDrawBeveledButton("##MaquetaInputAccept", SofiText("ACEPTAR", "OK"), ImVec2(88.0f, 26.0f)))
						SofiInputPanelOpen = false;
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##MaquetaInputCancel", SofiText("CANCELAR", "CANCEL"), ImVec2(88.0f, 26.0f)))
						SofiInputPanelOpen = false;
				}
				ImGui::End();
				ImGui::PopStyleColor(18);
				ImGui::PopStyleVar(6);
			}

			



			// VIDEO controls read the active DOSBox Pure settings and write changes back
			// through the same settings path used by the Libretro environment callbacks.
			if (SofiVideoPanelOpen)
			{
				if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
				{
					const ImVec2 display = ImGui::GetIO().DisplaySize;
					if (!SofiWin3xVideoGeometryInitialized)
					{
						SofiWin3xVideoRestorePos = ImVec2((display.x - 560.0f) * 0.5f, (display.y - 680.0f) * 0.5f);
						SofiWin3xVideoRestoreSize = ImVec2(560.0f, 680.0f);
						ImGui::SetNextWindowPos(SofiWin3xVideoRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(SofiWin3xVideoRestoreSize, ImGuiCond_Always);
						SofiWin3xVideoGeometryInitialized = true;
					}
					if (SofiWin3xVideoMaximized)
					{
						ImGui::SetNextWindowPos(ImVec2(4.0f, 4.0f), ImGuiCond_Always);
						ImGui::SetNextWindowSize(ImVec2(display.x - 8.0f, display.y - 8.0f), ImGuiCond_Always);
					}
					else if (SofiWin3xVideoApplyGeometry)
					{
						ImGui::SetNextWindowPos(SofiWin3xVideoRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(SofiWin3xVideoRestoreSize, ImGuiCond_Always);
						SofiWin3xVideoApplyGeometry = false;
					}
					ImGui::SetNextWindowSizeConstraints(ImVec2(360.0f, 240.0f), ImVec2(FLT_MAX, FLT_MAX));
					ImGuiWindowFlags videoFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
						ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
					if (SofiWin3xVideoMaximized)
						videoFlags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
					ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 20.0f);
					// Match CORE's classic Windows 3.x palette, scoped only to VIDEO.
					ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
					ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96, 96, 96, 255));
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(160, 160, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, IM_COL32(96, 96, 96, 255));
					if (ImGui::Begin("##Win3xVideoPanel", NULL, videoFlags))
					{
						const ImVec2 wp = ImGui::GetWindowPos();
						const ImVec2 ws = ImGui::GetWindowSize();
						if (!SofiWin3xVideoMaximized)
						{
							SofiWin3xVideoRestorePos = wp;
							SofiWin3xVideoRestoreSize = ws;
						}
						bool minimizeRequested = false;
						bool maximizeRequested = false;
						bool closeRequested = false;
						SofiWin3xDrawWindowChrome("SOFI VIDEO", "VIDEO", SofiWin3xVideoMaximized,
							minimizeRequested, maximizeRequested, closeRequested, true, true);
						if (minimizeRequested)
							SofiVideoPanelOpen = false;
						if (maximizeRequested)
						{
							if (!SofiWin3xVideoMaximized)
							{
								SofiWin3xVideoRestorePos = wp;
								SofiWin3xVideoRestoreSize = ws;
							}
							SofiWin3xVideoMaximized = !SofiWin3xVideoMaximized;
							SofiWin3xVideoApplyGeometry = true;
						}
						if (closeRequested)
							SofiVideoPanelOpen = false;
						ImGui::SetCursorScreenPos(ImVec2(wp.x + 14.0f, wp.y + 39.0f));
						if (ImGui::BeginChild("##SofiVideoOptions", ImVec2(ws.x - 23.6f, ws.y - 104.0f), false,
							0))
						{
							ImGui::TextDisabled(SofiTranslate("CONFIGURACIÓN ACTIVA  //  CAMBIOS APLICADOS AL EMULADOR"));
							ImGui::Separator();
							SofiDrawWin3xVideoGroup(0);
							ImGui::Spacing();
							ImGui::Separator();
							SofiDrawWin3xVideoGroup(1);
							ImGui::Spacing();
							ImGui::Separator();
							SofiDrawWin3xVideoGroup(2);
						}
						ImGui::EndChild();
						if (SofiWin3xDrawMainWindowButtons()) SofiVideoPanelOpen = false;
					}
					ImGui::End();
					ImGui::PopStyleColor(23);
					ImGui::PopStyleVar(4);
				}
				else
				{
					if (SofiSkinSelection != 1)
						ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
					else
						ImGui::SetNextWindowPos(ImVec2(116.0f, 104.0f), ImGuiCond_FirstUseEver);
					ImGui::SetNextWindowSize(ImVec2(560.0f, 680.0f), ImGuiCond_FirstUseEver);
					if (SofiBeginNeonWindow("SOFI VIDEO", &SofiVideoPanelOpen,
						ImGuiWindowFlags_NoCollapse))
					{
						SofiCenterWindowIfAtLegacyDefault(ImVec2(116.0f, 104.0f));
						ImGui::TextDisabled(SofiTranslate("CONFIGURACIÓN ACTIVA  //  CAMBIOS APLICADOS AL EMULADOR"));
						ImGui::Separator();
						ImGui::BeginChild("##SofiVideoOptions", ImVec2(0.0f, 0.0f), false,
							ImGuiWindowFlags_AlwaysVerticalScrollbar);
						SofiDrawGlobalVideoGroup(0);
						ImGui::Spacing();
						SofiDrawGlobalVideoGroup(1);
						ImGui::Spacing();
						SofiDrawGlobalVideoGroup(2);
						ImGui::EndChild();
					}
					ImGui::End();
				}
			}
			// SOFI OSD owns the approved GENERAL controls and writes through the
			// same settings/update path used by the DOSBox Pure core options.
			if (SofiOSDPanelOpen)
			{
				auto drawOSDControls = [&]()
				{
					if (SofiIsWin3xSkin(SofiSkinSelection))
					{
						static const char* win3xLanguages[] = { "Español", "English" };
						if (ImGui::Combo(SofiText("Idioma de SOFI Win3x", "SOFI Win3x Language"), &SofiWin3xLanguage, win3xLanguages, IM_ARRAYSIZE(win3xLanguages)))
						{
							ZL_Application::SettingsSet("sofi_win3x_language", SofiWin3xLanguage == 1 ? "english" : "spanish");
							DirtySettings();
						}
					}
					else
						ImGui::TextDisabled(SofiText("El idioma depende de la skin seleccionada.", "Language follows the selected skin."));

					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiText("ATAJOS", "HOTKEYS"));
					static const char* hotkeyItems[] = { "CTRL", "ALT", "SHIFT", "CTRL+ALT", "CTRL+SHIFT", "ALT+SHIFT", "CTRL+ALT+SHIFT", "WIN", "MENU", "None" };
					static const char* hotkeyValues[] = { "1", "2", "4", "3", "5", "6", "7", "8", "16", "0" };
					SofiVideoCombo(SofiText("Modificador de atajo", "Hotkey Modifier"), "interface_hotkeymod", hotkeyItems, hotkeyValues, IM_ARRAYSIZE(hotkeyItems), "1", true);

					static const char* speedModeItems[] = { "Toggle", "Hold" };
					static const char* speedModeValues[] = { "toggle", "hold" };
					SofiVideoCombo(SofiText("Modo avance rápido / cámara lenta", "Fast Forward / Slow Motion Mode"), "interface_speedtoggle", speedModeItems, speedModeValues, IM_ARRAYSIZE(speedModeItems), "toggle", true);

					static const char* fastItems[] = { "110%", "120%", "130%", "150%", "175%", "200%", "250%", "300%", "400%", "500%", "600%", "700%", "800%", "900%", "1000%", "Maximum speed" };
					static const char* fastValues[] = { "1.1", "1.2", "1.3", "1.5", "1.75", "2", "2.5", "3", "4", "5", "6", "7", "8", "9", "10", "0" };
					SofiVideoCombo(SofiText("Límite de avance rápido", "Fast Forward Limit"), "interface_fastrate", fastItems, fastValues, IM_ARRAYSIZE(fastItems), "5", true);

					static const char* slowItems[] = { "10%", "20%", "30%", "40%", "50%", "60%", "70%", "75%", "80%", "85%", "90%", "95%" };
					static const char* slowValues[] = { "0.1", "0.2", "0.3", "0.4", "0.5", "0.6", "0.7", "0.75", "0.8", "0.85", "0.9", "0.95" };
					SofiVideoCombo(SofiText("Velocidad de cámara lenta", "Slow Motion Rate"), "interface_slowrate", slowItems, slowValues, IM_ARRAYSIZE(slowItems), "0.3", true);

					static const char* fpsItems[] = { "Off", "10 FPS", "15 FPS", "20 FPS", "30 FPS", "35 FPS", "50 FPS", "60 FPS", "70 FPS", "90 FPS", "120 FPS", "144 FPS", "240 FPS", "360 FPS" };
					static const char* fpsValues[] = { "false", "10", "15", "20", "30", "35", "50", "true", "70", "90", "120", "144", "240", "360" };
					SofiVideoCombo(SofiText("Forzar FPS de salida", "Force Output FPS"), "dosbox_pure_force60fps", fpsItems, fpsValues, IM_ARRAYSIZE(fpsItems), "false", true);

					static const char* strictItems[] = { "Off", "On" };
					static const char* strictValues[] = { "false", "true" };
					SofiVideoCombo(SofiText("Usar modo estricto", "Use Strict Mode"), "dosbox_pure_strict_mode", strictItems, strictValues, IM_ARRAYSIZE(strictItems), "false", true);

					static const char* startMenuItems[] = {
						"Mostrar al iniciar y al terminar el juego (predeterminado)",
						"Mostrar al iniciar y salir del emulador 5 segundos después de terminar el juego iniciado automáticamente",
						"Mostrar al iniciar y salir del emulador 3 segundos después de terminar el juego iniciado automáticamente",
						"Mostrar al iniciar y salir del emulador inmediatamente después de terminar el juego iniciado automáticamente",
						"Ignorar el inicio automático y mostrar siempre el menú al iniciar y al terminar el juego"
					};
					static const char* startMenuValues[] = { "99", "5", "3", "0", "-1" };
					SofiVideoCombo(SofiText("Menú inicial", "Start Menu"), "dosbox_pure_menu_time",
						startMenuItems, startMenuValues, IM_ARRAYSIZE(startMenuItems), "99", true);

					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), "ATAJOS");
					ImGui::Text("%s", SofiText("F1  Pausa  |  F2  Cámara lenta  |  F3  Avance rápido", "F1  Pause  |  F2  Slow Motion  |  F3  Fast Forward"));
					ImGui::Text("%s", SofiText("F5  Guardado rápido  |  F7  Pantalla completa  |  F9  Carga rápida", "F5  Quick Save  |  F7  Fullscreen  |  F9  Quick Load"));
					ImGui::Text("%s", SofiText("MIDI SIGUIENTE: Scroll Lock  |  Modificador de atajo + F12", "MIDI NEXT: Scroll Lock  |  Hotkey Modifier + F12"));
					ImGui::TextDisabled(SofiText("F12 sin modificador se envía al programa DOS.", "F12 without a modifier is sent to the DOS program."));
				};
				if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
				{
					const ImVec2 display = ImGui::GetIO().DisplaySize;
					if (!SofiWin3xOSDGeometryInitialized)
					{
						SofiWin3xOSDRestorePos = ImVec2((display.x - 560.0f) * 0.5f, (display.y - 680.0f) * 0.5f);
						SofiWin3xOSDRestoreSize = ImVec2(560.0f, 680.0f);
						ImGui::SetNextWindowPos(SofiWin3xOSDRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(SofiWin3xOSDRestoreSize, ImGuiCond_Always);
						SofiWin3xOSDGeometryInitialized = true;
					}
					if (SofiWin3xOSDMaximized)
					{
						ImGui::SetNextWindowPos(ImVec2(4.0f, 4.0f), ImGuiCond_Always);
						ImGui::SetNextWindowSize(ImVec2(display.x - 8.0f, display.y - 8.0f), ImGuiCond_Always);
					}
					else if (SofiWin3xOSDApplyGeometry)
					{
						ImGui::SetNextWindowPos(SofiWin3xOSDRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(SofiWin3xOSDRestoreSize, ImGuiCond_Always);
						SofiWin3xOSDApplyGeometry = false;
					}
					ImGui::SetNextWindowSizeConstraints(ImVec2(360.0f, 240.0f), ImVec2(FLT_MAX, FLT_MAX));
					ImGuiWindowFlags osdFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
						ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
					if (SofiWin3xOSDMaximized)
						osdFlags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
					ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 20.0f);
					// Match the classic Windows 3.x palette, scoped only to SOFI OSD.
					ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
					ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96, 96, 96, 255));
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(160, 160, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, IM_COL32(96, 96, 96, 255));
					if (ImGui::Begin("##Win3xOSDPanel", NULL, osdFlags))
					{
						const ImVec2 wp = ImGui::GetWindowPos();
						const ImVec2 ws = ImGui::GetWindowSize();
						if (!SofiWin3xOSDMaximized)
						{
							SofiWin3xOSDRestorePos = wp;
							SofiWin3xOSDRestoreSize = ws;
						}
						bool minimizeRequested = false;
						bool maximizeRequested = false;
						bool closeRequested = false;
						SofiWin3xDrawWindowChrome("SOFI OSD", "OSD", SofiWin3xOSDMaximized,
							minimizeRequested, maximizeRequested, closeRequested, true, true);
						if (minimizeRequested)
							SofiOSDPanelOpen = false;
						if (maximizeRequested)
						{
							if (!SofiWin3xOSDMaximized)
							{
								SofiWin3xOSDRestorePos = wp;
								SofiWin3xOSDRestoreSize = ws;
							}
							SofiWin3xOSDMaximized = !SofiWin3xOSDMaximized;
							SofiWin3xOSDApplyGeometry = true;
						}
						if (closeRequested)
							SofiOSDPanelOpen = false;
						ImGui::SetCursorScreenPos(ImVec2(wp.x + 14.0f, wp.y + 39.0f));
						if (ImGui::BeginChild("##SofiOSDOptions", ImVec2(ws.x - 23.6f, ws.y - 104.0f), false))
						{
							ImGui::TextDisabled(SofiText("GENERAL  //  CONFIGURACIÓN", "GENERAL  //  SETTINGS"));
							ImGui::Separator();
							drawOSDControls();
						}
						ImGui::EndChild();
						if (SofiWin3xDrawMainWindowButtons()) SofiOSDPanelOpen = false;
					}
					ImGui::End();
					ImGui::PopStyleColor(23);
					ImGui::PopStyleVar(4);
				}
				else
				{
					if (SofiSkinSelection != 1)
						ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
					else
						ImGui::SetNextWindowPos(ImVec2(116.0f, 104.0f), ImGuiCond_FirstUseEver);
					ImGui::SetNextWindowSize(ImVec2(560.0f, 680.0f), ImGuiCond_FirstUseEver);
					if (SofiBeginNeonWindow("SOFI OSD", &SofiOSDPanelOpen,
						ImGuiWindowFlags_NoCollapse))
					{
						SofiCenterWindowIfAtLegacyDefault(ImVec2(116.0f, 104.0f));
						ImGui::TextDisabled(SofiText("GENERAL  //  CONFIGURACIÓN", "GENERAL  //  SETTINGS"));
						ImGui::Separator();
						ImGui::BeginChild("##SofiOSDOptions", ImVec2(0.0f, 0.0f), false,
							ImGuiWindowFlags_AlwaysVerticalScrollbar);
						drawOSDControls();
						ImGui::EndChild();
					}
					ImGui::End();
				}
			}
			if (SofiWin3xOSDVideoActive && !SofiOSDPanelOpen)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xOSDVideoActive = false;
			}

			// INPUT controls use DOSBox Pure's live core-option definitions.
			// Controller assignments use the existing frontend capture/binding API.
			if (SofiInputPanelOpen && !SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
			{
				auto drawInputControls = [&]()
				{

					ImGui::Text("%s", SofiTranslate("MOUSE"));

					// DOSBox Pure exposes mouse enablement and the active input mode through
					// one core option. The checkbox is the master switch; the radio choices
					// select one of the supported modes without changing the core.
					const char* mouseMode = "true";
					mtxCoreOptions.Lock();
					mouseMode = GetSetting("dosbox_pure_mouse_input", "true");
					mtxCoreOptions.Unlock();
					bool mouseEnabled = mouseMode && strcmp(mouseMode, "false") != 0;
					if (ImGui::Checkbox(SofiTranslate("Ratón"), &mouseEnabled))
						SofiVideoSetSetting("dosbox_pure_mouse_input", mouseEnabled ? "true" : "false");

					ImGui::BeginDisabled(!mouseEnabled);
					static const char* mouseModes[] = { "true", "virtual", "direct", "pad" };
					static const char* mouseModeLabels[] = { "Automático", "Virtual", "Directo", "Touchpad" };
					int selectedMouseMode = 0;
					for (int i = 0; i < IM_ARRAYSIZE(mouseModes); ++i)
						if (mouseMode && !strcmp(mouseMode, mouseModes[i])) selectedMouseMode = i;
					for (int i = 0; i < IM_ARRAYSIZE(mouseModes); ++i)
					{
						if (i) ImGui::SameLine();
						if (ImGui::RadioButton(SofiTranslate(mouseModeLabels[i]), selectedMouseMode == i))
							SofiVideoSetSetting("dosbox_pure_mouse_input", mouseModes[i]);
					}

					SofiWin3xCoreOptionCombo("Mouse Sensitivity", "dosbox_pure_mouse_speed_factor");

					const char* horizontalSensitivity = "1.0";
					mtxCoreOptions.Lock();
					horizontalSensitivity = GetSetting("dosbox_pure_mouse_speed_factor_x", "1.0");
					mtxCoreOptions.Unlock();
					bool disableMouseX = horizontalSensitivity && !strcmp(horizontalSensitivity, "0");
					bool disableMouseY = horizontalSensitivity && !strcmp(horizontalSensitivity, "only");
					ImGui::BeginDisabled(disableMouseX || disableMouseY);
					SofiWin3xCoreOptionCombo("Horizontal Mouse Sensitivity", "dosbox_pure_mouse_speed_factor_x");
					ImGui::EndDisabled();
					ImGui::BeginDisabled(!mouseEnabled);
					if (ImGui::Checkbox(SofiTranslate("Desactivar X"), &disableMouseX))
						SofiVideoSetSetting("dosbox_pure_mouse_speed_factor_x", disableMouseX ? "0" : "1.0");
					ImGui::SameLine();
					if (ImGui::Checkbox(SofiTranslate("Desactivar Y"), &disableMouseY))
						SofiVideoSetSetting("dosbox_pure_mouse_speed_factor_x", disableMouseY ? "only" : "1.0");
					ImGui::EndDisabled();
					ImGui::EndDisabled();

					ImGui::Spacing();
					ImGui::Text("%s", SofiTranslate("GENERAL INPUT"));
					SofiWin3xCoreOptionCombo("Automatic Game Pad Mappings", "dosbox_pure_auto_mapping");
					SofiWin3xCoreOptionCombo("Keyboard Layout", "dosbox_pure_keyboard_layout");
					SofiWin3xCoreOptionCombo("Joystick Analog Deadzone", "dosbox_pure_joystick_analog_deadzone");
					SofiWin3xCoreOptionCombo("Enable Joystick Timed Intervals", "dosbox_pure_joystick_timed");

					// Legacy INPUT MAPPING UI hidden: native DOSBox Pure OSD remains the L3 mapping entry point.
					// Keep the existing mapping implementation intact; this change only suppresses its presentation.
					if (false)
					{
					ImGui::Spacing();
					ImGui::Separator();
					ImGui::Text("%s", SofiTranslate("INPUT MAPPING"));
					static int inputMappingPort = 0;
					static const char* inputPortItems[] = { "Port 1", "Port 2", "Port 3", "Port 4" };
					ImGui::SetNextItemWidth(180.0f);
					ImGui::Combo(SofiTranslate("Controller Port"), &inputMappingPort, inputPortItems, IM_ARRAYSIZE(inputPortItems));
					if (!DBPS_HaveJoy())
						ImGui::TextDisabled(SofiTranslate("Connect a controller to configure its inputs."));
					else
						ImGui::TextDisabled(SofiTranslate("Select Assign, then press a controller input. Right-click cancels."));

					struct SofiInputBindEntry
					{
						const char* label;
						unsigned device, index, id;
						bool axispos;
					};
					static const SofiInputBindEntry inputBinds[] = {
						{ "D-Pad Up", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP, false },
						{ "D-Pad Down", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN, false },
						{ "D-Pad Left", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT, false },
						{ "D-Pad Right", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT, false },
						{ "A", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A, false },
						{ "B", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B, false },
						{ "X", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X, false },
						{ "Y", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_Y, false },
						{ "Select", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, false },
						{ "Start", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START, false },
						{ "L1", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L, false },
						{ "R1", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R, false },
						{ "L2", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L2, false },
						{ "R2", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R2, false },
						{ "L3", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L3, false },
						{ "R3", RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R3, false },
						{ "Left Stick Up", RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y, false },
						{ "Left Stick Down", RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y, true },
						{ "Left Stick Left", RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X, false },
						{ "Left Stick Right", RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X, true },
						{ "Right Stick Up", RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y, false },
						{ "Right Stick Down", RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_Y, true },
						{ "Right Stick Left", RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_X, false },
						{ "Right Stick Right", RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_RIGHT, RETRO_DEVICE_ID_ANALOG_X, true }
					};
					for (int i = 0; i < IM_ARRAYSIZE(inputBinds); ++i)
					{
						std::string joyName, bindName;
						const bool assigned = DBPS_GetJoyBind((unsigned)inputMappingPort, inputBinds[i].device,
							inputBinds[i].index, inputBinds[i].id, inputBinds[i].axispos, joyName, bindName, "");
						ImGui::Text("%s", SofiTranslate(inputBinds[i].label));
						ImGui::SameLine(150.0f);
						ImGui::TextDisabled("%s", (assigned ? bindName.c_str() : SofiTranslate("Unassigned")));
						ImGui::SameLine(350.0f);
						char assignLabel[32];
						snprintf(assignLabel, sizeof(assignLabel), "Assign##SofiInputBind%d", i);
						if (ImGui::SmallButton(assignLabel) && DBPS_HaveJoy())
							DBPS_StartCaptureJoyBind((unsigned)inputMappingPort, inputBinds[i].device,
								inputBinds[i].index, inputBinds[i].id, inputBinds[i].axispos);
					}

					}
				};
				if (SofiIsWin3xSkin(SofiSkinSelection))
				{
					const ImVec2 display = ImGui::GetIO().DisplaySize;
					if (!SofiWin3xInputGeometryInitialized)
					{
						SofiWin3xInputRestorePos = ImVec2((display.x - 560.0f) * 0.5f, (display.y - 680.0f) * 0.5f);
						SofiWin3xInputRestoreSize = ImVec2(560.0f, 680.0f);
						ImGui::SetNextWindowPos(SofiWin3xInputRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(SofiWin3xInputRestoreSize, ImGuiCond_Always);
						SofiWin3xInputGeometryInitialized = true;
					}
					if (SofiWin3xInputMaximized)
					{
						ImGui::SetNextWindowPos(ImVec2(4.0f, 4.0f), ImGuiCond_Always);
						ImGui::SetNextWindowSize(ImVec2(display.x - 8.0f, display.y - 8.0f), ImGuiCond_Always);
					}
					else if (SofiWin3xInputApplyGeometry)
					{
						ImGui::SetNextWindowPos(SofiWin3xInputRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(SofiWin3xInputRestoreSize, ImGuiCond_Always);
						SofiWin3xInputApplyGeometry = false;
					}
					ImGui::SetNextWindowSizeConstraints(ImVec2(360.0f, 240.0f), ImVec2(FLT_MAX, FLT_MAX));
					ImGuiWindowFlags inputFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
						ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
					if (SofiWin3xInputMaximized)
						inputFlags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
					ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 20.0f);
					// Classic Windows 3.x palette, scoped only to SOFI INPUT.
					ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
					ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96, 96, 96, 255));
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(160, 160, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, IM_COL32(96, 96, 96, 255));
					if (ImGui::Begin("##Win3xInputPanel", NULL, inputFlags))
					{
						const ImVec2 wp = ImGui::GetWindowPos();
						const ImVec2 ws = ImGui::GetWindowSize();
						if (!SofiWin3xInputMaximized)
						{
							SofiWin3xInputRestorePos = wp;
							SofiWin3xInputRestoreSize = ws;
						}
						bool minimizeRequested = false;
						bool maximizeRequested = false;
						bool closeRequested = false;
						SofiWin3xDrawWindowChrome(SofiText("SOFI ENTRADA", "SOFI INPUT"), SofiText("ENTRADA", "INPUT"), SofiWin3xInputMaximized,
							minimizeRequested, maximizeRequested, closeRequested, true, true);
						if (minimizeRequested)
							SofiInputPanelOpen = false;
						if (maximizeRequested)
						{
							if (!SofiWin3xInputMaximized)
							{
								SofiWin3xInputRestorePos = wp;
								SofiWin3xInputRestoreSize = ws;
							}
							SofiWin3xInputMaximized = !SofiWin3xInputMaximized;
							SofiWin3xInputApplyGeometry = true;
						}
						if (closeRequested)
							SofiInputPanelOpen = false;
						ImGui::SetCursorScreenPos(ImVec2(wp.x + 14.0f, wp.y + 39.0f));
						if (ImGui::BeginChild("##SofiInputOptions", ImVec2(ws.x - 23.6f, ws.y - 104.0f), false))
						{
							ImGui::TextDisabled(SofiText("ENTRADA  //  CONFIGURACIÓN DEL TECLADO, MOUSE Y CONTROLES", "INPUT  //  KEYBOARD, MOUSE AND CONTROLLER SETTINGS"));
							ImGui::Separator();
							drawInputControls();
						}
						ImGui::EndChild();
						if (SofiWin3xDrawMainWindowButtons()) SofiInputPanelOpen = false;
					}
					ImGui::End();
					ImGui::PopStyleColor(23);
					ImGui::PopStyleVar(4);
				}
				else
				{
					if (SofiSkinSelection != 1)
						ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
					else
						ImGui::SetNextWindowPos(ImVec2(116.0f, 104.0f), ImGuiCond_FirstUseEver);
					ImGui::SetNextWindowSize(ImVec2(560.0f, 680.0f), ImGuiCond_FirstUseEver);
					if (SofiBeginNeonWindow("SOFI INPUT", &SofiInputPanelOpen,
						ImGuiWindowFlags_NoCollapse))
					{
						SofiCenterWindowIfAtLegacyDefault(ImVec2(116.0f, 104.0f));
						ImGui::TextDisabled("INPUT  //  CONFIGURACIÓN DEL TECLADO, MOUSE Y CONTROLES");
						ImGui::Separator();
						ImGui::BeginChild("##SofiInputOptions", ImVec2(0.0f, 0.0f), false,
							ImGuiWindowFlags_AlwaysVerticalScrollbar);
						drawInputControls();
						ImGui::EndChild();
					}
					ImGui::End();
				}
			}

			// INPUT panel owns the Win3x entry animation while its window is visible.
			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiInputPanelOpen && !SofiWin3xInputVideoActive)
				SofiWin3xInputVideoActive = SofiWin3xChibiVideo.PlayAction(L"09_entrada.mp4");
			else if (SofiWin3xInputVideoActive && (!SofiIsWin3xSkin(SofiSkinSelection) || !SofiInputPanelOpen))
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xInputVideoActive = false;
			}

			if (SofiWin3xGamesVideoActive && (!SofiIsWin3xSkin(SofiSkinSelection) || !SofiWin3xGroupOpen[1] || SofiWin3xGroupMinimized[1]))
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xGamesVideoActive = false;
			}



			// CORE keeps its original options and live-setting path. Only SOFI Win3x
			// receives the isolated classic window frame used by MAIN/GAMES/INFO.
			if (SofiCorePanelOpen)
			{
				if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
				{
					const ImVec2 display = ImGui::GetIO().DisplaySize;
					if (!SofiWin3xCoreGeometryInitialized)
					{
						SofiWin3xCoreRestorePos = ImVec2((display.x - 560.0f) * 0.5f, (display.y - 680.0f) * 0.5f);
						SofiWin3xCoreRestoreSize = ImVec2(560.0f, 680.0f);
						ImGui::SetNextWindowPos(SofiWin3xCoreRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(SofiWin3xCoreRestoreSize, ImGuiCond_Always);
						SofiWin3xCoreGeometryInitialized = true;
					}
					if (SofiWin3xCoreMaximized)
					{
						ImGui::SetNextWindowPos(ImVec2(4.0f, 4.0f), ImGuiCond_Always);
						ImGui::SetNextWindowSize(ImVec2(display.x - 8.0f, display.y - 8.0f), ImGuiCond_Always);
					}
					else if (SofiWin3xCoreApplyGeometry)
					{
						ImGui::SetNextWindowPos(SofiWin3xCoreRestorePos, ImGuiCond_Always);
						ImGui::SetNextWindowSize(SofiWin3xCoreRestoreSize, ImGuiCond_Always);
						SofiWin3xCoreApplyGeometry = false;
					}
					ImGui::SetNextWindowSizeConstraints(ImVec2(360.0f, 240.0f), ImVec2(FLT_MAX, FLT_MAX));
					ImGuiWindowFlags coreFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
						ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings;
					if (SofiWin3xCoreMaximized)
						coreFlags |= ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
					ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 20.0f); // Wider classic Win3x scrollbar, CORE only.
					// Solid Windows 3.x palette, scoped only to the CORE dialog and its controls.
					ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
					ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96, 96, 96, 255));
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255, 255, 255, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224, 224, 224, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(0, 0, 128, 255));
					// Classic Windows 3.x gray scrollbars, scoped to CORE only.
					ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(128, 128, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(160, 160, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, IM_COL32(96, 96, 96, 255));
					if (ImGui::Begin("##Win3xCorePanelOld", NULL, coreFlags))
					{
						const ImVec2 wp = ImGui::GetWindowPos();
						const ImVec2 ws = ImGui::GetWindowSize();
						if (!SofiWin3xCoreMaximized)
						{
							SofiWin3xCoreRestorePos = wp;
							SofiWin3xCoreRestoreSize = ws;
						}
						bool minimizeRequested = false;
						bool maximizeRequested = false;
						bool closeRequested = false;
						SofiWin3xDrawWindowChrome(SofiText("PANEL DE CONTROL", "CONTROL PANEL"), SofiText("PANEL DE CONTROL", "CONTROL PANEL"), SofiWin3xCoreMaximized,
							minimizeRequested, maximizeRequested, closeRequested, true, true);
						if (minimizeRequested)
							SofiCorePanelOpen = false;
						if (maximizeRequested)
						{
							if (!SofiWin3xCoreMaximized)
							{
								SofiWin3xCoreRestorePos = wp;
								SofiWin3xCoreRestoreSize = ws;
							}
							SofiWin3xCoreMaximized = !SofiWin3xCoreMaximized;
							SofiWin3xCoreApplyGeometry = true;
						}
						if (closeRequested)
							SofiCorePanelOpen = false;

						ImGui::SetCursorScreenPos(ImVec2(wp.x + 14.0f, wp.y + 39.0f));
						if (ImGui::BeginChild("##SofiCoreOptions", ImVec2(ws.x - 23.6f, ws.y - 104.0f), false))
						{
					ImGui::TextDisabled(SofiTranslate("CORE  //  HARDWARE, OTROS SO Y ESTADÍSTICAS"));
					ImGui::Separator();


					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("HARDWARE"));
					SofiCoreOptionCombo("Emulated Performance", "dosbox_pure_cycles");
					SofiCoreOptionCombo("Maximum Emulated Performance", "dosbox_pure_cycles_max");
					SofiCoreOptionCombo("Performance Scale", "dosbox_pure_cycles_scale");
					SofiCoreOptionCombo("Limit CPU Usage", "dosbox_pure_cycle_limit");
					SofiCoreOptionCombo("Memory Size (restart required)", "dosbox_pure_memory_size");
					SofiCoreOptionCombo("CPU Type (restart required)", "dosbox_pure_cpu_type");
					SofiCoreOptionCombo("CPU Core", "dosbox_pure_cpu_core");
					SofiCoreOptionCombo("Modem Type", "dosbox_pure_modem");

					ImGui::Spacing();
					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("OTROS SO"));
					SofiCoreOptionCombo("OS Disk Modifications (restart required)", "dosbox_pure_bootos_ramdisk");
					SofiCoreOptionCombo("Free Space on D: in OS (restart required)", "dosbox_pure_bootos_dfreespace");
					SofiCoreOptionCombo("Force Normal Core in OS", "dosbox_pure_bootos_forcenormal");

					ImGui::Spacing();
					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("ESTADÍSTICAS"));
					SofiCoreOptionCombo("Show Performance Statistics", "dosbox_pure_perfstats");


						}
						ImGui::EndChild();
						if (SofiWin3xDrawMainWindowButtons()) SofiCorePanelOpen = false;
					}
					ImGui::End();
 					ImGui::PopStyleColor(23);
					ImGui::PopStyleVar(4);
				}
				else
				{
				if (SofiSkinSelection != 1)
					ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
				else
					ImGui::SetNextWindowPos(ImVec2(116.0f, 104.0f), ImGuiCond_FirstUseEver);
				ImGui::SetNextWindowSize(ImVec2(560.0f, 680.0f), ImGuiCond_FirstUseEver);
				if (SofiBeginNeonWindow("SOFI CORE", &SofiCorePanelOpen,
					ImGuiWindowFlags_NoCollapse))
				{
					SofiCenterWindowIfAtLegacyDefault(ImVec2(116.0f, 104.0f));
					ImGui::TextDisabled(SofiTranslate("CORE  //  HARDWARE, OTROS SO Y ESTADÍSTICAS"));
					ImGui::Separator();
					ImGui::BeginChild("##SofiCoreOptions", ImVec2(0.0f, 0.0f), false,
						ImGuiWindowFlags_AlwaysVerticalScrollbar);

					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("HARDWARE"));
					SofiCoreOptionCombo("Emulated Performance", "dosbox_pure_cycles");
					SofiCoreOptionCombo("Maximum Emulated Performance", "dosbox_pure_cycles_max");
					SofiCoreOptionCombo("Performance Scale", "dosbox_pure_cycles_scale");
					SofiCoreOptionCombo("Limit CPU Usage", "dosbox_pure_cycle_limit");
					SofiCoreOptionCombo("Memory Size (restart required)", "dosbox_pure_memory_size");
					SofiCoreOptionCombo("CPU Type (restart required)", "dosbox_pure_cpu_type");
					SofiCoreOptionCombo("CPU Core", "dosbox_pure_cpu_core");
					SofiCoreOptionCombo("Modem Type", "dosbox_pure_modem");

					ImGui::Spacing();
					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("OTROS SO"));
					SofiCoreOptionCombo("OS Disk Modifications (restart required)", "dosbox_pure_bootos_ramdisk");
					SofiCoreOptionCombo("Free Space on D: in OS (restart required)", "dosbox_pure_bootos_dfreespace");
					SofiCoreOptionCombo("Force Normal Core in OS", "dosbox_pure_bootos_forcenormal");

					ImGui::Spacing();
					ImGui::Separator();
					ImGui::TextColored(ImVec4(0.25f, 0.75f, 1.0f, 1.0f), SofiTranslate("ESTADÍSTICAS"));
					SofiCoreOptionCombo("Show Performance Statistics", "dosbox_pure_perfstats");

					ImGui::EndChild();
				}
				ImGui::End();
				}
			}
			// Explorer opens Commander at its saved normal size, restores it when minimized,
			// and minimizes it when already visible.
			SofiCommanderHovered = false;
			if (SofiCommanderOpen)
			{
				// A minimized Commander is not submitted to ImGui at all, so no title bar
				// or residual window remains over the SOFI Space interface.
				if (SofiCommanderMinimized)
				{
					SofiCommanderFocused = false;
				}
				else
				{
					// ImGui's ini file is the source of truth for Commander geometry.
					// Do not force temporary coordinates here: that would overwrite the
					// persisted position and size after a full application restart.
					if (SofiCommanderApplyMinimized)
						SofiCommanderApplyMinimized = false;
					if (SofiSkinSelection != 1)
					ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
					else
					ImGui::SetNextWindowPos(ImVec2(20.0f, 20.0f), ImGuiCond_FirstUseEver);
					ImGui::SetNextWindowSize(ImVec2(520.0f, 320.0f), ImGuiCond_FirstUseEver);
					if (SofiCommanderApplyGeometry)
					{
						if (SofiActiveCommanderMaximized)
						{
							const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
							const ImVec2 maxSize(735.0f, 980.0f);
							ImGui::SetNextWindowPos(ImVec2((displaySize.x - maxSize.x) * 0.5f,
								(displaySize.y - maxSize.y) * 0.5f), ImGuiCond_Always);
							ImGui::SetNextWindowSize(maxSize, ImGuiCond_Always);
						}
						else if (SofiActiveCommanderRestoreSize.x > 0.0f && SofiActiveCommanderRestoreSize.y > 0.0f)
						{
							ImGui::SetNextWindowPos(SofiActiveCommanderRestorePos, ImGuiCond_Always);
							ImGui::SetNextWindowSize(SofiActiveCommanderRestoreSize, ImGuiCond_Always);
						}
						SofiCommanderApplyGeometry = false;
					}
					if (SofiCommanderFocusRequested)
					{
						ImGui::SetNextWindowFocus();
						SofiCommanderFocusRequested = false;
					}

					const bool commanderVisible = SofiBeginNeonCommanderWindow("SOFI Commander", ImGuiWindowFlags_NoCollapse);
					SofiCenterWindowIfAtLegacyDefault(ImVec2(20.0f, 20.0f));
					bool commanderMinimizeClicked = false;
					bool commanderRestoreClicked = false;
					bool commanderCloseClicked = false;
					const ImVec2 windowPos = ImGui::GetWindowPos();
					const ImVec2 windowSize = ImGui::GetWindowSize();
					if (!SofiActiveCommanderMaximized)
					{
						SofiActiveCommanderRestoreSize = windowSize;
						SofiActiveCommanderRestorePos = windowPos;
					}

					if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
					{
						SofiWin3xDrawWindowChrome("SOFI Commander", "COMMANDER", SofiActiveCommanderMaximized,
							commanderMinimizeClicked, commanderRestoreClicked, commanderCloseClicked, false);
						// Extend the navy title bar downward to cover the gray seam below it.
						ImGui::GetWindowDrawList()->AddRectFilled(
							ImVec2(windowPos.x + 7.2f, windowPos.y + 31.2f),
							ImVec2(windowPos.x + windowSize.x - 7.2f, windowPos.y + 39.0f),
							IM_COL32(0, 0, 128, 255));
					}
					else
					{
						const float titleBarHeight = ImGui::GetFontSize() + 20.0f;
						const float buttonSize = 22.0f;
						const float buttonY = windowPos.y + (titleBarHeight - buttonSize) * 0.5f;
						const float closeRight = windowPos.x + windowSize.x - 4.0f;
						const ImVec2 closeMin(closeRight - buttonSize, buttonY);
						const ImVec2 closeMax(closeRight, buttonY + buttonSize);
						const ImVec2 restoreMin(closeRight - buttonSize * 2.0f - 2.0f, buttonY);
						const ImVec2 restoreMax(closeRight - buttonSize - 2.0f, buttonY + buttonSize);
						const ImVec2 minimizeMin(closeRight - buttonSize * 3.0f - 4.0f, buttonY);
						const ImVec2 minimizeMax(closeRight - buttonSize * 2.0f - 4.0f, buttonY + buttonSize);
						ImDrawList* titleDraw = ImGui::GetWindowDrawList();
						titleDraw->PushClipRect(windowPos, ImVec2(windowPos.x + windowSize.x, windowPos.y + titleBarHeight), false);
						const bool minimizeHovered = ImGui::IsMouseHoveringRect(minimizeMin, minimizeMax, false);
						const bool restoreHovered = ImGui::IsMouseHoveringRect(restoreMin, restoreMax, false);
						const bool closeHovered = ImGui::IsMouseHoveringRect(closeMin, closeMax, false);
						const float minCx = (minimizeMin.x + minimizeMax.x) * 0.5f;
						const float minCy = (minimizeMin.y + minimizeMax.y) * 0.5f;
						const float restoreCx = (restoreMin.x + restoreMax.x) * 0.5f;
						const float restoreCy = (restoreMin.y + restoreMax.y) * 0.5f;
						const float closeCx = (closeMin.x + closeMax.x) * 0.5f;
						const float closeCy = (closeMin.y + closeMax.y) * 0.5f;
						if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
						{
							const ImU32 face = IM_COL32(192, 192, 192, 255);
							const ImU32 light = IM_COL32(255, 255, 255, 255);
							const ImU32 shadow = IM_COL32(64, 64, 64, 255);
							const ImU32 ink = IM_COL32(0, 0, 0, 255);
						auto drawClassicButton = [&](const ImVec2& a, const ImVec2& b, bool pressed)
							{
								titleDraw->AddRectFilled(a, b, face);
								const ImU32 top = pressed ? shadow : light;
								const ImU32 bottom = pressed ? light : shadow;
								titleDraw->AddLine(a, ImVec2(b.x, a.y), top, 1.0f);
								titleDraw->AddLine(a, ImVec2(a.x, b.y), top, 1.0f);
								titleDraw->AddLine(ImVec2(a.x, b.y), b, bottom, 1.0f);
								titleDraw->AddLine(ImVec2(b.x, a.y), b, bottom, 1.0f);
							};
							drawClassicButton(minimizeMin, minimizeMax, minimizeHovered && ImGui::IsMouseDown(ImGuiMouseButton_Left));
							drawClassicButton(restoreMin, restoreMax, restoreHovered && ImGui::IsMouseDown(ImGuiMouseButton_Left));
							drawClassicButton(closeMin, closeMax, closeHovered && ImGui::IsMouseDown(ImGuiMouseButton_Left));
							titleDraw->AddLine(ImVec2(minCx - 5.0f, minCy + 4.0f), ImVec2(minCx + 5.0f, minCy + 4.0f), ink, 2.0f);
							if (SofiActiveCommanderMaximized)
							{
								titleDraw->AddRect(ImVec2(restoreCx - 3.0f, restoreCy - 5.0f), ImVec2(restoreCx + 5.0f, restoreCy + 3.0f), ink, 0.0f, 0, 1.0f);
								titleDraw->AddRect(ImVec2(restoreCx - 5.0f, restoreCy - 3.0f), ImVec2(restoreCx + 3.0f, restoreCy + 5.0f), ink, 0.0f, 0, 1.0f);
							}
							else
								titleDraw->AddRect(ImVec2(restoreCx - 4.0f, restoreCy - 4.0f), ImVec2(restoreCx + 4.0f, restoreCy + 4.0f), ink, 0.0f, 0, 1.0f);
							titleDraw->AddLine(ImVec2(closeCx - 4.0f, closeCy - 4.0f), ImVec2(closeCx + 4.0f, closeCy + 4.0f), ink, 1.5f);
							titleDraw->AddLine(ImVec2(closeCx + 4.0f, closeCy - 4.0f), ImVec2(closeCx - 4.0f, closeCy + 4.0f), ink, 1.5f);
						}
						else
						{
							titleDraw->AddRectFilled(minimizeMin, minimizeMax,
								minimizeHovered ? IM_COL32(25, 115, 160, 255) : IM_COL32(18, 48, 72, 230), 4.0f);
							titleDraw->AddRectFilled(restoreMin, restoreMax,
								restoreHovered ? IM_COL32(25, 115, 160, 255) : IM_COL32(18, 48, 72, 230), 4.0f);
							titleDraw->AddRectFilled(closeMin, closeMax,
								closeHovered ? IM_COL32(205, 38, 55, 255) : IM_COL32(110, 35, 48, 230), 4.0f);
							titleDraw->AddLine(ImVec2(minCx - 5.0f, minCy + 3.0f), ImVec2(minCx + 5.0f, minCy + 3.0f), IM_COL32(235, 248, 255, 255), 2.0f);
							if (SofiActiveCommanderMaximized)
							{
								titleDraw->AddRect(ImVec2(restoreCx - 3.0f, restoreCy - 5.0f), ImVec2(restoreCx + 5.0f, restoreCy + 3.0f), IM_COL32(235, 248, 255, 255), 0.0f, 0, 1.6f);
								titleDraw->AddRect(ImVec2(restoreCx - 5.0f, restoreCy - 3.0f), ImVec2(restoreCx + 3.0f, restoreCy + 5.0f), IM_COL32(235, 248, 255, 255), 0.0f, 0, 1.6f);
							}
							else
								titleDraw->AddRect(ImVec2(restoreCx - 4.5f, restoreCy - 4.5f), ImVec2(restoreCx + 4.5f, restoreCy + 4.5f), IM_COL32(235, 248, 255, 255), 0.0f, 0, 1.8f);
							titleDraw->AddLine(ImVec2(closeCx - 4.5f, closeCy - 4.5f), ImVec2(closeCx + 4.5f, closeCy + 4.5f), IM_COL32(255, 245, 245, 255), 2.0f);
							titleDraw->AddLine(ImVec2(closeCx + 4.5f, closeCy - 4.5f), ImVec2(closeCx - 4.5f, closeCy + 4.5f), IM_COL32(255, 245, 245, 255), 2.0f);
						}
						commanderMinimizeClicked = minimizeHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
						commanderRestoreClicked = restoreHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
						commanderCloseClicked = closeHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
						titleDraw->PopClipRect();
					}

					if (commanderVisible)
					{
						if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection))
							ImGui::SetCursorScreenPos(ImVec2(windowPos.x + 8.0f, windowPos.y + 39.0f));
						const ImVec2 imageSize = ImGui::GetContentRegionAvail();
						if (imageSize.x > 0.0f && imageSize.y > 0.0f)
						{
							ImGui::Image((ImTextureID)srfOSD.GetGLTexture(), imageSize,
								ImVec2(234.0f / 960.0f, 27.0f / 540.0f),
								ImVec2(917.0f / 960.0f, 432.0f / 540.0f));
							SofiCommanderHovered = ImGui::IsItemHovered();
							ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
								IM_COL32(70, 190, 255, 255), 0.0f, 0, 2.0f);
						}
					}

					if (commanderMinimizeClicked)
					{
						SofiCommanderMinimized = true;
						SofiCommanderFocused = false;
					}
					else if (commanderRestoreClicked)
					{
						// Toggle between the exact saved normal geometry and a centered 735x980 window.
						SofiActiveCommanderMaximized = !SofiActiveCommanderMaximized;
						SofiCommanderFocusRequested = true;
						SofiCommanderApplyGeometry = true;
						SofiCommanderApplyMinimized = true;
					}
					const bool commanderFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
					ImGui::End();

					if (commanderCloseClicked)
					{
						SofiCommanderOpen = false;
						SofiCommanderFocused = false;
						SofiCommanderMinimized = false;
						SofiCommanderApplyMinimized = false;
						SofiCommanderFocusRequested = false;
					}
					else if (commanderMinimizeClicked)
					{
						SofiCommanderFocused = false;
					}
					else SofiCommanderFocused = commanderFocused;
				}
			}
			else
			{
				SofiCommanderFocused = false;
				SofiCommanderMinimized = false;
				SofiCommanderApplyMinimized = false;
			}

			// The Commander action stays active only while its window is visible.
			// Minimize, close, or returning to the desktop restores the idle playlist.
			const bool commanderVisible = (SofiIsWin3xSkin(SofiSkinSelection) && SofiCommanderOpen && !SofiCommanderMinimized);
			if (commanderVisible && !SofiWin3xCommanderVideoActive)
				SofiWin3xCommanderVideoActive = SofiWin3xChibiVideo.PlayAction(L"08_MSDOS_commander.mp4");
			else if (!commanderVisible && SofiWin3xCommanderVideoActive)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xCommanderVideoActive = false;
			}

			// Modern host controls are hidden in the classic Win3x desktop and the clean OS/2 workspace.
			if (!SofiIsWin3xSkin(SofiSkinSelection) && !SofiIsOS2Skin(SofiSkinSelection))
			{
				// Native application controls are drawn last so Commander cannot cover their hit targets.
				ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 132.0f, 18.0f), ImGuiCond_Always);
				ImGui::SetNextWindowSize(ImVec2(120.0f, 40.0f), ImGuiCond_Always);
				ImGui::Begin("SOFI Window Controls", NULL,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
					ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
					ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
					ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, 5.0f));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(18, 48, 72, 230));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(30, 105, 150, 255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(40, 155, 210, 255));
				if (ImGui::Button("##SOFIMinimize", ImVec2(34.0f, 28.0f)))
				{
					if (SDL_Window* window = SDL_GetMouseFocus()) SDL_MinimizeWindow(window);
				}
				{
					const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
					const float cx = (a.x + b.x) * 0.5f, cy = (a.y + b.y) * 0.5f;
					ImGui::GetWindowDrawList()->AddLine(ImVec2(cx - 5.0f, cy + 3.0f), ImVec2(cx + 5.0f, cy + 3.0f), IM_COL32(225, 245, 255, 255), 2.0f);
				}
				ImGui::SameLine(0.0f, 4.0f);
				if (ImGui::Button("##SOFIMaximize", ImVec2(34.0f, 28.0f)))
				{
					if (SDL_Window* window = SDL_GetMouseFocus())
					{
						if (SDL_GetWindowFlags(window) & SOFI_SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(window);
						else SDL_MaximizeWindow(window);
					}
				}
				{
					const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
					const float cx = (a.x + b.x) * 0.5f, cy = (a.y + b.y) * 0.5f;
					ImGui::GetWindowDrawList()->AddRect(ImVec2(cx - 5.0f, cy - 5.0f), ImVec2(cx + 5.0f, cy + 5.0f), IM_COL32(225, 245, 255, 255), 0.0f, 0, 1.8f);
				}
				ImGui::PopStyleColor(3);
				ImGui::SameLine(0.0f, 4.0f);
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(115, 28, 42, 235));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(205, 38, 55, 255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(245, 55, 65, 255));
				if (ImGui::Button("##SOFIClose", ImVec2(34.0f, 28.0f))) ZL_Application::Quit();
				{
					const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
					const float cx = (a.x + b.x) * 0.5f, cy = (a.y + b.y) * 0.5f;
					ImDrawList* draw = ImGui::GetWindowDrawList();
					draw->AddLine(ImVec2(cx - 5.0f, cy - 5.0f), ImVec2(cx + 5.0f, cy + 5.0f), IM_COL32(255, 240, 240, 255), 2.0f);
					draw->AddLine(ImVec2(cx + 5.0f, cy - 5.0f), ImVec2(cx - 5.0f, cy + 5.0f), IM_COL32(255, 240, 240, 255), 2.0f);
				}
				ImGui::PopStyleColor(3);
				ImGui::PopStyleVar(2);
				ImGui::End();
			}


			}
			else
			{
				// Keep only a small return control so the original DOSBox Pure OSD
				// remains visible and interactive beneath SOFI Space.
				ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - 154.0f, 12.0f), ImGuiCond_Always);
				ImGui::SetNextWindowSize(ImVec2(146.0f, 42.0f), ImGuiCond_Always);
				ImGui::Begin("##SofiDOSBoxReturn", NULL,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
					ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
					ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
					ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
				if (ImGui::Button(SofiTranslate("VOLVER A SOFI UI"), ImVec2(138.0f, 32.0f)))
					SofiUIVisible = true;
				ImGui::End();
			}

			// Win3x-only zoom dock: collapsed to a small icon while idle.
			// The expanded slider auto-hides after the pointer leaves it.
			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiUIVisible)
			{
				static bool zoomExpanded = false;
				static double zoomLastInteraction = 0.0;
				const float controlScale = 1.0f / SofiWin3xZoom;
				const float visibleBottom = ((float)ZLHEIGHT - (float)SofiUIOffsetY) / SofiUIScale;
				const float visibleCenterX = ((float)ZLWIDTH * 0.5f - (float)SofiUIOffsetX) / SofiUIScale;
				const float dockWidth = zoomExpanded ? 380.0f * controlScale : 48.0f * controlScale;
				const float dockHeight = zoomExpanded ? 48.0f * controlScale : 38.0f * controlScale;
				ImGui::SetNextWindowPos(ImVec2(visibleCenterX, visibleBottom - 12.0f * controlScale), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
				ImGui::SetNextWindowSize(ImVec2(dockWidth, dockHeight), ImGuiCond_Always);
				ImGui::SetNextWindowBgAlpha(0.94f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, controlScale);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(zoomExpanded ? 10.0f * controlScale : 5.0f * controlScale, 5.0f * controlScale));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(192, 192, 192, 245));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64, 64, 64, 255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
				if (ImGui::Begin("##SofiWin3xZoomControl", NULL,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
					ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings |
					ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav))
				{
					ImGui::SetWindowFontScale(controlScale);
					if (!zoomExpanded)
					{
						const ImVec2 iconPos = ImGui::GetCursorScreenPos();
						if (ImGui::Button("##SofiWin3xZoomIcon", ImVec2(36.0f * controlScale, 27.0f * controlScale)))
						{
							zoomExpanded = true;
							zoomLastInteraction = ImGui::GetTime();
							SofiPlaySystemSound("SELECT");
						}
						const float iconScale = controlScale;
						const ImVec2 lens(iconPos.x + 14.0f * iconScale, iconPos.y + 10.0f * iconScale);
						ImDrawList* iconDraw = ImGui::GetWindowDrawList();
						iconDraw->AddCircle(lens, 5.0f * iconScale, IM_COL32(0, 0, 0, 255), 16, 2.0f * iconScale);
						iconDraw->AddLine(ImVec2(lens.x + 4.0f * iconScale, lens.y + 4.0f * iconScale),
							ImVec2(lens.x + 9.0f * iconScale, lens.y + 9.0f * iconScale), IM_COL32(0, 0, 0, 255), 2.5f * iconScale);
					}
					else
					{
						ImGui::AlignTextToFramePadding();
						ImGui::TextUnformatted("ZOOM");
						ImGui::SameLine(58.0f * controlScale);
						ImGui::SetNextItemWidth(250.0f * controlScale);
						int zoomPercent = (int)(SofiWin3xZoom * 100.0f + 0.5f);
						if (ImGui::SliderInt("##SofiWin3xZoom", &zoomPercent, 100, 150, "%d%%", ImGuiSliderFlags_AlwaysClamp))
						{
							SofiWin3xZoom = (float)zoomPercent / 100.0f;
							char zoomValue[16];
							snprintf(zoomValue, sizeof(zoomValue), "%.2f", (double)SofiWin3xZoom);
							ZL_Application::SettingsSet("sofi_win3x_zoom", zoomValue);
							DirtySettings();
							zoomLastInteraction = ImGui::GetTime();
						}
						if (ImGui::IsItemHovered() || ImGui::IsItemActive() || ImGui::IsWindowHovered())
							zoomLastInteraction = ImGui::GetTime();
						if (ImGui::GetTime() - zoomLastInteraction > 1.25)
							zoomExpanded = false;
					}
				}
				ImGui::End();
				ImGui::PopStyleColor(3);
				ImGui::PopStyleVar(3);
			}


			if ((SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection)) && SofiActiveBackgroundsPanelOpen)
			{
				ImGui::SetNextWindowPos(ImVec2(280.0f, 190.0f), ImGuiCond_FirstUseEver);
				ImGui::SetNextWindowSize(ImVec2(560.0f, 440.0f), ImGuiCond_Always);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(192, 192, 192, 255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64, 64, 64, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255, 255, 255, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224, 224, 224, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192, 192, 192, 255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0, 0, 128, 255));
				// Win3x combo popups use the same white, black-text palette as the window.
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255, 255, 255, 255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0, 0, 128, 255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0, 0, 160, 255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 96, 255));
				if (ImGui::Begin("##Win3xBackgroundsPanel", &SofiActiveBackgroundsPanelOpen,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome(SofiText("FONDOS", "BACKGROUNDS"), "BACKGROUNDS", false, minimizeRequested, maximizeRequested, closeRequested);
					if (closeRequested) SofiActiveBackgroundsPanelOpen = false;

					// Dos grupos Win3x: fondos disponibles y estilos de iconos.
					ImDrawList* backgroundDraw = ImGui::GetWindowDrawList();
					const ImU32 groupBorder = IM_COL32(96, 96, 96, 255);
					const ImU32 groupText = IM_COL32(0, 0, 0, 255);
					const char* backgroundsTitle = SofiText("Seleccionar fondos", "Select backgrounds");
					const char* stylesTitle = SofiText("Estilos", "Styles");
					const ImVec2 group1Min(wp.x + 12.0f, wp.y + 52.0f);
					const ImVec2 group1Max(wp.x + 548.0f, wp.y + 264.0f);
					const ImVec2 group2Min(wp.x + 12.0f, wp.y + 282.0f);
					const ImVec2 group2Max(wp.x + 548.0f, wp.y + 414.0f);
					backgroundDraw->AddRect(group1Min, group1Max, groupBorder, 0.0f, 0, 1.0f);
					backgroundDraw->AddRect(group2Min, group2Max, groupBorder, 0.0f, 0, 1.0f);
					const float title1Left = group1Min.x + 8.0f;
					const float title1Right = group1Min.x + ImGui::CalcTextSize(backgroundsTitle).x + 16.0f;
					const float title2Left = group2Min.x + 8.0f;
					const float title2Right = group2Min.x + ImGui::CalcTextSize(stylesTitle).x + 16.0f;
					backgroundDraw->AddRectFilled(ImVec2(group1Min.x + 8.0f, group1Min.y - 7.0f), ImVec2(title1Right, group1Min.y + 7.0f), IM_COL32(255,255,255,255));
					backgroundDraw->AddRectFilled(ImVec2(group2Min.x + 8.0f, group2Min.y - 7.0f), ImVec2(title2Right, group2Min.y + 7.0f), IM_COL32(255,255,255,255));
					backgroundDraw->AddText(ImVec2(group1Min.x + 11.0f, group1Min.y - 7.0f), groupText, backgroundsTitle);
					backgroundDraw->AddText(ImVec2(group2Min.x + 11.0f, group2Min.y - 7.0f), groupText, stylesTitle);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, wp.y + 58.0f));

					const bool os2Backgrounds = SofiIsOS2Skin(SofiSkinSelection);
					const int backgroundIds[3] = { os2Backgrounds ? 6 : 3, os2Backgrounds ? 6 : 4, os2Backgrounds ? 6 : 5 };
					const char* backgroundLabels[3] = {
						os2Backgrounds ? "OS/2 WARP 4" : SofiText("SOFI CHIBI", "SOFI CHIBI"),
						SofiText("WIN3X MODERNO", "WIN3X MODERN"),
						SofiText("WIN3X CLÁSICO", "WIN3X CLASSIC")
					};
					const char* backgroundImageIds[3] = {
						"##Win3xBackgroundChibi",
						"##Win3xBackgroundModern",
						"##Win3xBackgroundClassic"
					};
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 22.0f, wp.y + 94.0f));
					for (int i = 0; i < (os2Backgrounds ? 1 : 3); ++i)
					{
						ImGui::BeginGroup();
						const unsigned int texture = os2Backgrounds ? SofiLoadOS2WallpaperTexture() : SofiLoadWin3xPresetBackgroundTexture(backgroundIds[i]);
						bool clicked = false;
						if (texture)
						{
							clicked = ImGui::ImageButton(backgroundImageIds[i],
								(ImTextureID)(intptr_t)texture, ImVec2(148.0f, 83.0f));
							if (SofiBackgroundSelection == backgroundIds[i])
							{
								const ImVec2 imageMin = ImGui::GetItemRectMin();
								const ImVec2 imageMax = ImGui::GetItemRectMax();
								ImGui::GetWindowDrawList()->AddRect(imageMin, imageMax, IM_COL32(0, 0, 128, 255), 0.0f, 0, 3.0f);
							}
						}
						else
							clicked = ImGui::Button(backgroundLabels[i], ImVec2(148.0f, 83.0f));
						if (clicked)
						{
							SofiBackgroundSelection = backgroundIds[i];
							SofiSaveBackgroundForSkin(SofiSkinSelection);
							SofiPlaySystemSound("ENTER");
							DirtySettings();
						}
						ImGui::TextUnformatted(backgroundLabels[i]);
						ImGui::EndGroup();
						if (i < 2) ImGui::SameLine(0.0f, 16.0f);
					}

					ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, wp.y + 232.0f));
					if (SofiWin3xDrawBeveledButton("##Win3xBrowseBackground",
						SofiText("BUSCAR IMAGEN...", "BROWSE IMAGE..."), ImVec2(188.0f, 27.0f)))
					{
						SofiSelectCustomBackground();
						SofiPlaySystemSound("ENTER");
					}
					if (SofiBackgroundSelection == 2 && !SofiCustomBackgroundPath.empty())
					{
						ImGui::SameLine(0.0f, 12.0f);
						ImGui::TextDisabled("%s", SofiCustomBackgroundPath.c_str());
					}

					// Icon artwork is independent from the selected desktop background.
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, wp.y + 310.0f));
					ImGui::TextUnformatted(SofiText("Estilo de iconos", "Icon style"));
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 190.0f, wp.y + 304.0f));
					const std::string iconStyleKey = std::string(SofiCurrentSkinSettingsPrefix()) + "icon_style";
					ZL_String savedIconStyle = ZL_Application::SettingsGet(iconStyleKey.c_str());
					const char* iconStyle = savedIconStyle.c_str();
					if (!iconStyle[0]) iconStyle = "classic";
					const char* iconStylePreview = !strcmp(iconStyle, "modern") ? "Modern" :
						(!strcmp(iconStyle, "chibi") ? "Chibi" : "Classic");
					ImGui::SetNextItemWidth(180.0f);
					if (ImGui::BeginCombo("##Win3xIconStyle", iconStylePreview))
					{
						if (ImGui::Selectable("Classic", !strcmp(iconStyle, "classic")))
						{
							ZL_Application::SettingsSet(iconStyleKey.c_str(), "classic");
							DirtySettings();
						}
						if (ImGui::Selectable("Modern", !strcmp(iconStyle, "modern")))
						{
							ZL_Application::SettingsSet(iconStyleKey.c_str(), "modern");
							DirtySettings();
						}
						if (ImGui::Selectable("Chibi", !strcmp(iconStyle, "chibi")))
						{
							ZL_Application::SettingsSet(iconStyleKey.c_str(), "chibi");
							DirtySettings();
						}
						ImGui::EndCombo();
					}

					// Each Win3x icon edition keeps its own desktop scale.
					ZL_String activeIconStyle = ZL_Application::SettingsGet(iconStyleKey.c_str());
					const char* activeStyle = activeIconStyle.c_str();
					if (!activeStyle[0]) activeStyle = "classic";
					const std::string activeSizeKey = std::string(SofiCurrentSkinSettingsPrefix()) + "icon_size_" + activeStyle;
					ZL_String savedIconSize = ZL_Application::SettingsGet(activeSizeKey.c_str());
					if (savedIconSize.c_str()[0] != '\0') SofiCurrentWin3xIconDisplaySize() = (float)atof(savedIconSize.c_str());
					else SofiCurrentWin3xIconDisplaySize() = !strcmp(activeStyle, "chibi") ? 72.0f : (!strcmp(activeStyle, "modern") ? 64.0f : 36.0f);
					if (SofiCurrentWin3xIconDisplaySize() < 36.0f || SofiCurrentWin3xIconDisplaySize() > 96.0f) SofiCurrentWin3xIconDisplaySize() = 36.0f;
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, wp.y + 354.0f));
					ImGui::TextUnformatted(SofiText("Tamaño de iconos", "Icon size"));
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 190.0f, wp.y + 348.0f));
					ImGui::SetNextItemWidth(300.0f);
					const ImVec2 iconSliderPos = ImGui::GetCursorScreenPos();
					const float iconSliderWidth = 300.0f;
					int iconSize = (int)(SofiCurrentWin3xIconDisplaySize() + 0.5f);
					ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 10.0f);
					ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,0));
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(255,255,255,0));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(255,255,255,0));
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(61,133,224,255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(26,102,191,255));
					if (ImGui::SliderInt("##Win3xIconSize", &iconSize, 36, 96, " ", ImGuiSliderFlags_AlwaysClamp))
					{
						SofiCurrentWin3xIconDisplaySize() = (float)iconSize;
						char iconSizeValue[16];
						snprintf(iconSizeValue, sizeof(iconSizeValue), "%d", iconSize);
						ZL_Application::SettingsSet(activeSizeKey.c_str(), iconSizeValue);
						DirtySettings();
					}
					const ImVec2 sliderMin = ImGui::GetItemRectMin();
					const ImVec2 sliderMax = ImGui::GetItemRectMax();
					const float trackY = sliderMin.y + (sliderMax.y - sliderMin.y) * 0.5f;
					backgroundDraw->AddLine(ImVec2(iconSliderPos.x + 4.0f, trackY), ImVec2(iconSliderPos.x + iconSliderWidth - 4.0f, trackY), IM_COL32(0,0,0,255), 1.0f);
					const float grabHalf = 5.0f;
					const float t = ImClamp((iconSize - 36.0f) / 60.0f, 0.0f, 1.0f);
					const float grabCenter = iconSliderPos.x + grabHalf + t * (iconSliderWidth - 2.0f * grabHalf);
					backgroundDraw->AddRectFilled(ImVec2(grabCenter-grabHalf, sliderMin.y+2.0f), ImVec2(grabCenter+grabHalf, sliderMax.y-2.0f), IM_COL32(61,133,224,255));
					char iconSizeLabel[24]; snprintf(iconSizeLabel, sizeof(iconSizeLabel), "%d px", iconSize);
					const ImVec2 iconLabelSize = ImGui::CalcTextSize(iconSizeLabel);
					const float iconLabelX = grabCenter + 12.0f + iconLabelSize.x < sliderMax.x ? grabCenter + 12.0f : grabCenter - iconLabelSize.x - 12.0f;
					backgroundDraw->AddText(ImVec2(iconLabelX, trackY - iconLabelSize.y * 0.5f), IM_COL32(0,0,0,255), iconSizeLabel);
					ImGui::PopStyleColor(5);
					ImGui::PopStyleVar(2);
				}
				ImGui::End();
				ImGui::PopStyleColor(11);
				ImGui::PopStyleVar(3);
			}

			if (SofiIsOS2Skin(SofiSkinSelection) && SofiWinOS2Session.themePanelOpen)
			{
				if (!SofiWinOS2ThemeWindow.geometryLoaded)
				{
					ZL_String sx = ZL_Application::SettingsGet("winos2_theme_x");
					ZL_String sy = ZL_Application::SettingsGet("winos2_theme_y");
					ZL_String sw = ZL_Application::SettingsGet("winos2_theme_width");
					ZL_String sh = ZL_Application::SettingsGet("winos2_theme_height");
					ZL_String sm = ZL_Application::SettingsGet("winos2_theme_maximized");
					ZL_String savedThemeSkin = ZL_Application::SettingsGet("winos2_theme_skin");
					if (savedThemeSkin.c_str()[0])
					{
						const int savedSkin = atoi(savedThemeSkin.c_str());
						if (savedSkin == 0 || savedSkin == 2) SofiWinOS2Session.themePendingSkin = savedSkin;
					}
					if (sx.c_str()[0] && sy.c_str()[0])
						SofiWinOS2ThemeWindow.pos = ImVec2((float)atof(sx.c_str()), (float)atof(sy.c_str()));
					else
						SofiWinOS2ThemeWindow.pos = ImVec2((ImGui::GetIO().DisplaySize.x - 430.0f) * 0.5f,
							(ImGui::GetIO().DisplaySize.y - 270.0f) * 0.5f);
					if (sw.c_str()[0] && sh.c_str()[0])
						SofiWinOS2ThemeWindow.size = ImVec2((float)atof(sw.c_str()), (float)atof(sh.c_str()));
					SofiWinOS2ThemeWindow.restoredPos = SofiWinOS2ThemeWindow.pos;
					SofiWinOS2ThemeWindow.restoredSize = SofiWinOS2ThemeWindow.size;
					SofiWinOS2ThemeWindow.maximized = sm.c_str()[0] == '1';
					SofiWinOS2ThemeWindow.geometryLoaded = true;
				}

				const ImVec2 display = ImGui::GetIO().DisplaySize;
				ImGui::SetNextWindowPos(SofiWinOS2ThemeWindow.maximized ? ImVec2(4.0f, 4.0f) : SofiWinOS2ThemeWindow.pos, ImGuiCond_Always);
				ImGui::SetNextWindowSize(SofiWinOS2ThemeWindow.maximized ? ImVec2(display.x - 8.0f, display.y - 8.0f) : SofiWinOS2ThemeWindow.size, ImGuiCond_Always);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(206,206,206,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96,96,96,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64,64,64,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(206,206,206,255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(206,206,206,255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(206,206,206,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160,160,160,255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0,0,128,255));
				if (ImGui::Begin("##WinOS2ThemePanel", &SofiWinOS2Session.themePanelOpen,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWinOS2DrawWindowChrome(SofiText("TEMAS", "THEMES"), "OS2Themes", 7,
						SofiWinOS2ThemeWindow.maximized, minimizeRequested, maximizeRequested, closeRequested);

					if (minimizeRequested || closeRequested)
						SofiWinOS2Session.themePanelOpen = false;
					else if (maximizeRequested)
					{
						if (!SofiWinOS2ThemeWindow.maximized)
						{
							SofiWinOS2ThemeWindow.restoredPos = ImGui::GetWindowPos();
							SofiWinOS2ThemeWindow.restoredSize = ImGui::GetWindowSize();
							SofiWinOS2ThemeWindow.maximized = true;
						}
						else
						{
							SofiWinOS2ThemeWindow.maximized = false;
							SofiWinOS2ThemeWindow.pos = SofiWinOS2ThemeWindow.restoredPos;
							SofiWinOS2ThemeWindow.size = SofiWinOS2ThemeWindow.restoredSize;
						}
						ZL_Application::SettingsSet("winos2_theme_maximized", SofiWinOS2ThemeWindow.maximized ? "1" : "0");
						DirtySettings();
					}

					if (!SofiWinOS2ThemeWindow.maximized)
					{
						const ImVec2 themePos = ImGui::GetWindowPos();
						if (fabsf(themePos.x - SofiWinOS2ThemeWindow.pos.x) > 0.5f || fabsf(themePos.y - SofiWinOS2ThemeWindow.pos.y) > 0.5f)
						{
							SofiWinOS2ThemeWindow.pos = themePos;
							SofiWinOS2ThemeWindow.restoredPos = themePos;
							ZL_Application::SettingsSet("winos2_theme_x", std::to_string(themePos.x).c_str());
							ZL_Application::SettingsSet("winos2_theme_y", std::to_string(themePos.y).c_str());
							DirtySettings();
						}
					}

					ImDrawList* themeDraw = ImGui::GetWindowDrawList();
					const ImU32 groupBorder = IM_COL32(96,96,96,255);
					const char* groupTitle = SofiText("Seleccionar skin", "Select skin");
					const ImVec2 groupMin(wp.x + 18.0f, wp.y + 62.0f);
					const ImVec2 groupMax(wp.x + 412.0f, wp.y + 166.0f);
					const ImVec2 groupTitleSize = SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_GROUP, groupTitle);
					themeDraw->AddLine(groupMin, ImVec2(groupMin.x + 8.0f, groupMin.y), groupBorder, 1.0f);
					themeDraw->AddLine(ImVec2(groupMin.x + groupTitleSize.x + 18.0f, groupMin.y), ImVec2(groupMax.x, groupMin.y), groupBorder, 1.0f);
					themeDraw->AddLine(groupMin, ImVec2(groupMin.x, groupMax.y), groupBorder, 1.0f);
					themeDraw->AddLine(ImVec2(groupMin.x, groupMax.y), groupMax, groupBorder, 1.0f);
					themeDraw->AddLine(ImVec2(groupMax.x, groupMin.y), groupMax, groupBorder, 1.0f);
					SofiWinOS2DrawRoleText(themeDraw, SOFI_WIN3X_FONT_GROUP,
						ImVec2(groupMin.x + 12.0f, groupMin.y - 7.0f), IM_COL32(0,0,0,255), groupTitle);

					ImGui::SetCursorScreenPos(ImVec2(wp.x + 34.0f, wp.y + 91.0f));
					if (ImGui::RadioButton("Neon Blue", &SofiWinOS2Session.themePendingSkin, 0))
					{
						ZL_Application::SettingsSet("winos2_theme_skin", "0");
						DirtySettings();
						SofiPlaySystemSound("ENTER");
						SofiWinOS2Session.themePanelOpen = false;
						SofiRequestSkinSelection(0);
					}
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 34.0f, wp.y + 124.0f));
					if (ImGui::RadioButton("Neon Blue ENG", &SofiWinOS2Session.themePendingSkin, 2))
					{
						ZL_Application::SettingsSet("winos2_theme_skin", "2");
						DirtySettings();
						SofiPlaySystemSound("ENTER");
						SofiWinOS2Session.themePanelOpen = false;
						SofiRequestSkinSelection(2);
					}

					const char* scopeText = SofiText("El cambio se aplica inmediatamente.", "The skin changes immediately.");
					SofiWinOS2DrawRoleText(themeDraw, SOFI_WIN3X_FONT_TEXT,
						ImVec2(wp.x + 34.0f, wp.y + 187.0f), IM_COL32(64,64,64,255), scopeText);
				}
				ImGui::End();
				ImGui::PopStyleColor(15);
				ImGui::PopStyleVar(3);
			}

			// OS/2 Panel Maestro: por ahora solo se construye la ventana exterior.
			// Marcos interiores, fondo gris y pestañas se incorporarán en etapas posteriores.
			if (SofiIsOS2Skin(SofiSkinSelection) && SofiWinOS2MasterPanelOpen && SofiUIVisible)
			{
				const ImVec2 display = ImGui::GetIO().DisplaySize;
				if (!SofiWinOS2MasterPanelWindow.geometryLoaded)
				{
					ZL_String sx = ZL_Application::SettingsGet("winos2_master_panel_x");
					ZL_String sy = ZL_Application::SettingsGet("winos2_master_panel_y");
					ZL_String sw = ZL_Application::SettingsGet("winos2_master_panel_width");
					ZL_String sh = ZL_Application::SettingsGet("winos2_master_panel_height");
					ZL_String sm = ZL_Application::SettingsGet("winos2_master_panel_maximized");
					if (sx.c_str()[0] && sy.c_str()[0])
						SofiWinOS2MasterPanelWindow.pos = ImVec2((float)atof(sx.c_str()), (float)atof(sy.c_str()));
					else
						SofiWinOS2MasterPanelWindow.pos = ImVec2((display.x - 560.0f) * 0.5f, (display.y - 680.0f) * 0.5f);
					if (sw.c_str()[0] && sh.c_str()[0])
					{
						const float savedWidth = (float)atof(sw.c_str());
						const float savedHeight = (float)atof(sh.c_str());
						if (savedWidth >= 360.0f && savedHeight >= 420.0f)
							SofiWinOS2MasterPanelWindow.size = ImVec2(savedWidth, savedHeight);
					}
					SofiWinOS2MasterPanelWindow.pos.x = ImMax(4.0f, ImMin(SofiWinOS2MasterPanelWindow.pos.x, display.x - SofiWinOS2MasterPanelWindow.size.x - 4.0f));
					SofiWinOS2MasterPanelWindow.pos.y = ImMax(SofiOS2WorkAreaTop(display), ImMin(SofiWinOS2MasterPanelWindow.pos.y, display.y - SofiWinOS2MasterPanelWindow.size.y - 4.0f));
					SofiWinOS2MasterPanelWindow.size.x = ImMax(360.0f, ImMin(SofiWinOS2MasterPanelWindow.size.x, display.x - 8.0f));
					SofiWinOS2MasterPanelWindow.size.y = ImMax(420.0f, ImMin(SofiWinOS2MasterPanelWindow.size.y, display.y - SofiOS2WorkAreaTop(display) - 4.0f));
					SofiWinOS2MasterPanelWindow.restoredPos = SofiWinOS2MasterPanelWindow.pos;
					SofiWinOS2MasterPanelWindow.restoredSize = SofiWinOS2MasterPanelWindow.size;
					SofiWinOS2MasterPanelWindow.maximized = sm.c_str()[0] == '1';
					SofiWinOS2MasterPanelWindow.geometryLoaded = true;
					SofiWinOS2MasterPanelWindow.applyGeometry = true;
				}

				if (SofiWinOS2MasterPanelFocusPending)
				{
					ImGui::SetNextWindowFocus();
					SofiWinOS2MasterPanelFocusPending = false;
				}

				if (SofiWinOS2MasterPanelWindow.maximized)
				{
					const float masterWorkTop = SofiOS2WorkAreaTop(display);
					ImGui::SetNextWindowPos(ImVec2(4.0f, masterWorkTop), ImGuiCond_Always);
					ImGui::SetNextWindowSize(ImVec2(display.x - 8.0f, display.y - masterWorkTop - 4.0f), ImGuiCond_Always);
				}
				else if (SofiWinOS2MasterPanelWindow.applyGeometry)
				{
					ImGui::SetNextWindowPos(SofiWinOS2MasterPanelWindow.pos, ImGuiCond_Always);
					ImGui::SetNextWindowSize(SofiWinOS2MasterPanelWindow.size, ImGuiCond_Always);
					SofiWinOS2MasterPanelWindow.applyGeometry = false;
				}

				ImGui::SetNextWindowSizeConstraints(ImVec2(360.0f, 420.0f), ImVec2(display.x - 8.0f, display.y - SofiOS2WorkAreaTop(display) - 4.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64,64,64,255));
				const ImGuiWindowFlags masterPanelFlags = ImGuiWindowFlags_NoTitleBar |
					ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
					ImGuiWindowFlags_NoSavedSettings;
				if (ImGui::Begin("##WinOS2MasterPanel", &SofiWinOS2MasterPanelOpen, masterPanelFlags))
				{
					const ImVec2 p = ImGui::GetWindowPos();
					const ImVec2 z = ImGui::GetWindowSize();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWinOS2DrawWindowChrome(SofiText("PANEL MAESTRO", "MASTER PANEL"),
						"OS2MasterPanel", 7, SofiWinOS2MasterPanelWindow.maximized,
						minimizeRequested, maximizeRequested, closeRequested);

					// Etapa 1: fondo gris OS/2 idéntico al gris de la barra de título.
					// Etapa 2: primer marco interior y una pestaña de muestra sin color.
					// La unión pestaña/marco se resuelve con biseles 3D, no con una línea plana.
					ImDrawList* masterDraw = ImGui::GetWindowDrawList();
					const ImU32 os2Gray = IM_COL32(206,206,206,255);
					const ImU32 bevelLight = IM_COL32(255,255,255,255);
					const ImU32 bevelMid = IM_COL32(160,160,160,255);
					const ImU32 bevelDark = IM_COL32(96,96,96,255);

					const ImVec2 pageMin(p.x + 12.0f, p.y + 57.0f);
					const ImVec2 pageMax(p.x + z.x - 12.0f, p.y + z.y - 25.0f);
				masterDraw->AddRectFilled(ImVec2(p.x + 7.0f, p.y + 55.0f),
					ImVec2(p.x + z.x - 7.0f, p.y + z.y - 7.0f), os2Gray);

					// Marco interior ancho: bisel clásico de tres niveles, sin trazo negro.
					// La arista superior queda interrumpida debajo de la pestaña activa.
					// Tres pestañas de prueba con geometría proporcional al texto.
					// Cada etiqueta conserva dos espacios de carácter a izquierda y derecha.
					static int os2MasterActiveTab = 0;
					const int os2MasterTabCount = 3;
					os2MasterActiveTab = ImClamp(os2MasterActiveTab, 0, os2MasterTabCount - 1);
					const char* masterTabLabels[3] = { "Sonido", "Icono", "Habla" };
					const char* masterTabButtonIds[3] = {
						"##OS2MasterTab0", "##OS2MasterTab1", "##OS2MasterTab2"
					};
					const float tabBase = pageMin.y;
					const float tabLeftShoulder = 10.0f;
					const float tabRightShoulder = 12.0f;
					const float tabTwoSpaces = SofiWinOS2RoleTextSize(
						SOFI_WIN3X_FONT_MENU, "  ").x;
					const ImVec2 tabTextSizes[3] = {
						SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_MENU, masterTabLabels[0]),
						SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_MENU, masterTabLabels[1]),
						SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_MENU, masterTabLabels[2])
					};
					// Altura compacta: altura real de la tipografía más 6 px de aire.
					// La pestaña acompaña al texto, sin el exceso vertical de la versión anterior.
					const float tabTextHeight = ImMax(tabTextSizes[0].y,
						ImMax(tabTextSizes[1].y, tabTextSizes[2].y));
					const float tabTop = tabBase - tabTextHeight - 6.0f;
					float tabWidths[3] = {};
					float tabX[3] = {};
					const float tabOverlap = 10.0f;
					const float tabStart = pageMin.x + 7.0f;
					for (int i = 0; i < os2MasterTabCount; ++i)
					{
						// Dos espacios antes + dos después, más las dos diagonales del perfil.
						tabWidths[i] = tabTextSizes[i].x + tabTwoSpaces * 2.0f +
							tabLeftShoulder + tabRightShoulder;
						tabX[i] = (i == 0) ? tabStart :
							tabX[i - 1] + tabWidths[i - 1] - tabOverlap;
					}

					// Dos marcos independientes. La pestaña activa se dibujará al final
					// para quedar por delante de las otras, como en OS/2 Warp.
					const ImU32 frameDark = IM_COL32(128,128,128,255);
					const ImU32 frameLight = IM_COL32(238,238,238,255);
					const float frameSeparation = 15.0f;

					// El marco exterior queda elevado: luz arriba/izquierda y sombra
					// abajo/derecha. El interior invierte exactamente ese relieve.
					const ImU32 outerLight = frameLight;
					const ImU32 outerShadow = frameDark;
					const ImU32 innerLight = frameDark;
					const ImU32 innerShadow = frameLight;

					auto drawEdge = [&](const ImVec2& a, const ImVec2& b, ImU32 shade, float ox, float oy)
					{
						// La línea base es idéntica al fondo: solo se percibe su luz/sombra.
						masterDraw->AddLine(a, b, os2Gray, 1.0f);
						masterDraw->AddLine(ImVec2(a.x + ox, a.y + oy),
							ImVec2(b.x + ox, b.y + oy), shade, 2.0f);
					};

					// Tramo izquierdo y derecho del borde superior maestro.
					// Entre pestañas no hay huecos: sus perfiles se montan entre sí.
					drawEdge(ImVec2(pageMin.x, pageMin.y), ImVec2(tabX[0], tabBase),
						outerLight, 0.0f, 1.0f);
					const float lastTabEnd = tabX[os2MasterTabCount - 1] +
						tabWidths[os2MasterTabCount - 1];
					drawEdge(ImVec2(lastTabEnd, tabBase), ImVec2(pageMax.x, pageMin.y),
						outerShadow, 0.0f, 1.0f);

					// Laterales y base del marco exterior.
					drawEdge(ImVec2(pageMax.x, pageMin.y), ImVec2(pageMax.x, pageMax.y),
						outerShadow, -1.0f, 0.0f);
					drawEdge(ImVec2(pageMax.x, pageMax.y), ImVec2(pageMin.x, pageMax.y),
						outerShadow, 0.0f, -1.0f);
					drawEdge(ImVec2(pageMin.x, pageMax.y), ImVec2(pageMin.x, pageMin.y),
						outerLight, 1.0f, 0.0f);

					// Marco interior independiente: rectángulo simple, con relieve inverso.
					const ImVec2 innerFrameMin(pageMin.x + frameSeparation, pageMin.y + frameSeparation);
					const ImVec2 innerFrameMax(pageMax.x - frameSeparation, pageMax.y - frameSeparation);
					drawEdge(ImVec2(innerFrameMin.x, innerFrameMin.y),
						ImVec2(innerFrameMax.x, innerFrameMin.y), innerLight, 0.0f, 1.0f);
					drawEdge(ImVec2(innerFrameMax.x, innerFrameMin.y),
						ImVec2(innerFrameMax.x, innerFrameMax.y), innerShadow, -1.0f, 0.0f);
					drawEdge(ImVec2(innerFrameMax.x, innerFrameMax.y),
						ImVec2(innerFrameMin.x, innerFrameMax.y), innerShadow, 0.0f, -1.0f);
					drawEdge(ImVec2(innerFrameMin.x, innerFrameMax.y),
						ImVec2(innerFrameMin.x, innerFrameMin.y), innerLight, 1.0f, 0.0f);

					// Hoja interior: solo borde superior y derecho, negros y de 1 px,
					// colocados muy cerca del marco interior.
					const float sheetInset = 8.0f;
					const ImVec2 sheetMin(innerFrameMin.x + sheetInset, innerFrameMin.y + sheetInset);
					const ImVec2 sheetMax(innerFrameMax.x - sheetInset, innerFrameMax.y - sheetInset);
					const ImU32 sheetBlack = IM_COL32(0,0,0,255);
					const float foldSize = 32.0f;
					const ImVec2 foldA(sheetMax.x - foldSize, sheetMin.y);
					const ImVec2 foldB(sheetMax.x, sheetMin.y + foldSize);
					const ImVec2 foldC(sheetMax.x - foldSize, sheetMin.y + foldSize);

					// La sombra negra de 3 px queda debajo/detrás del triángulo gris.
					const ImVec2 foldShadow[3] = {
						ImVec2(foldA.x + 3.0f, foldA.y + 3.0f),
						ImVec2(foldB.x + 3.0f, foldB.y + 3.0f),
						ImVec2(foldC.x + 3.0f, foldC.y + 3.0f)
					};
					masterDraw->AddConvexPolyFilled(foldShadow, 3, sheetBlack);

					// Triángulo pegado a la esquina: mismo gris de la hoja, contorno de 1 px.
					const ImVec2 foldTriangle[3] = { foldA, foldB, foldC };
					masterDraw->AddConvexPolyFilled(foldTriangle, 3, os2Gray);
					masterDraw->AddLine(foldA, foldB, sheetBlack, 1.0f);
					masterDraw->AddLine(foldB, foldC, sheetBlack, 1.0f);
					masterDraw->AddLine(foldC, foldA, sheetBlack, 1.0f);

					// Los dos bordes de la hoja se interrumpen donde comienza el pliegue.
					masterDraw->AddLine(sheetMin, ImVec2(foldA.x, sheetMin.y), sheetBlack, 1.0f);
					masterDraw->AddLine(ImVec2(sheetMax.x, foldB.y), sheetMax, sheetBlack, 1.0f);

					// Navegador integrado en el pliegue: + al avanzar, - al retroceder.
					// Los símbolos son pequeños relieves, no caracteres de texto planos.
					const bool masterCanGoNext = os2MasterActiveTab < os2MasterTabCount - 1;
					const bool masterCanGoPrevious = os2MasterActiveTab > 0;
					const ImU32 markLight = IM_COL32(255,255,255,255);
					const ImU32 markShadow = IM_COL32(96,96,96,255);
					auto drawNavigatorMark = [&](float cx, float cy, bool plus)
					{
						masterDraw->AddLine(ImVec2(cx - 2.5f + 1.0f, cy + 1.0f),
							ImVec2(cx + 2.5f + 1.0f, cy + 1.0f), markShadow, 1.0f);
						masterDraw->AddLine(ImVec2(cx - 2.5f, cy),
							ImVec2(cx + 2.5f, cy), markLight, 1.0f);
						if (plus)
						{
							masterDraw->AddLine(ImVec2(cx + 1.0f, cy - 2.5f + 1.0f),
								ImVec2(cx + 1.0f, cy + 2.5f + 1.0f), markShadow, 1.0f);
							masterDraw->AddLine(ImVec2(cx, cy - 2.5f),
								ImVec2(cx, cy + 2.5f), markLight, 1.0f);
						}
					};

					if (masterCanGoNext)
					{
						drawNavigatorMark(foldA.x + 24.0f, foldA.y + 7.0f, true);
						ImGui::SetCursorScreenPos(ImVec2(foldA.x + 19.0f, foldA.y + 2.0f));
						if (ImGui::InvisibleButton("##OS2MasterNextTab", ImVec2(10.0f, 10.0f)))
							os2MasterActiveTab = ImMin(os2MasterActiveTab + 1, os2MasterTabCount - 1);
					}
					if (masterCanGoPrevious)
					{
						drawNavigatorMark(foldA.x + 7.0f, foldA.y + 25.0f, false);
						ImGui::SetCursorScreenPos(ImVec2(foldA.x + 2.0f, foldA.y + 20.0f));
						if (ImGui::InvisibleButton("##OS2MasterPreviousTab", ImVec2(10.0f, 10.0f)))
							os2MasterActiveTab = ImMax(os2MasterActiveTab - 1, 0);
					}

					// Colores clásicos OS/2 por posición: turquesa, verde y azul violáceo.
					// Solo la pestaña activa prolonga su color 4 px bajo la línea base.
					const ImU32 os2TabColors[3] = {
						IM_COL32(65,198,220,255),
						IM_COL32(143,218,177,255),
						IM_COL32(138,137,225,255)
					};

					auto drawMasterTab = [&](int i)
					{
						const bool isActive = (i == os2MasterActiveTab);
						// El cuerpo de la pestaña termina en tabBase. La prolongación
						// activa se construye en franjas escalonadas: cada línea baja
						// un píxel y se retrae un píxel por cada lado.
						const float fillBaseY = tabBase;
						const ImVec2 tabFill[4] = {
							ImVec2(tabX[i], fillBaseY),
							ImVec2(tabX[i] + tabLeftShoulder, tabTop),
							ImVec2(tabX[i] + tabWidths[i] - tabRightShoulder, tabTop),
							ImVec2(tabX[i] + tabWidths[i], fillBaseY)
						};
						const ImVec2 tabOutline[4] = {
							ImVec2(tabX[i], tabBase),
							ImVec2(tabX[i] + tabLeftShoulder, tabTop),
							ImVec2(tabX[i] + tabWidths[i] - tabRightShoulder, tabTop),
							ImVec2(tabX[i] + tabWidths[i], tabBase)
						};
						masterDraw->AddConvexPolyFilled(tabFill, 4, os2TabColors[i]);

						if (isActive)
						{
							const int overhangPixels = 7;
							for (int step = 0; step < overhangPixels; ++step)
							{
								const float inset = (float)step;
								masterDraw->AddRectFilled(
									ImVec2(tabX[i] + inset, tabBase + (float)step),
									ImVec2(tabX[i] + tabWidths[i] - inset, tabBase + (float)step + 1.0f),
									os2TabColors[i]);
							}
						}

						// El marco horizontal pasa por encima de las pestañas inactivas.
						// La pestaña activa queda abierta, integrada con el interior del panel.
						if (!isActive)
							masterDraw->AddLine(ImVec2(tabX[i], tabBase),
								ImVec2(tabX[i] + tabWidths[i], tabBase), outerShadow, 1.0f);

						// El perfil conserva su altura original: solo el relleno activo baja.
						drawEdge(tabOutline[0], tabOutline[1], outerLight, 0.0f, 1.0f);
						drawEdge(tabOutline[1], tabOutline[2], outerLight, 0.0f, 1.0f);
						drawEdge(tabOutline[2], tabOutline[3], outerShadow, 0.0f, 1.0f);

						const ImVec2 tabLabelPos(
							tabX[i] + (tabWidths[i] - tabTextSizes[i].x) * 0.5f,
							tabTop + (tabBase - tabTop - tabTextSizes[i].y) * 0.5f - 1.0f);
						SofiWinOS2DrawRoleText(masterDraw, SOFI_WIN3X_FONT_MENU,
							tabLabelPos, IM_COL32(0,0,0,255), masterTabLabels[i]);
						// OS/2 resalta la pestaña activa en negrita; duplicación subpíxel
						// muy leve para simular el peso sin cambiar la fuente del sistema.
						if (isActive)
							SofiWinOS2DrawRoleText(masterDraw, SOFI_WIN3X_FONT_MENU,
								ImVec2(tabLabelPos.x + 0.45f, tabLabelPos.y),
								IM_COL32(0,0,0,255), masterTabLabels[i]);
					};
					// Pintar de derecha a izquierda: el borde derecho de cada pestaña
					// queda por encima del borde izquierdo de la siguiente. La activa
					// se repinta al final para conservar siempre el primer plano.
					for (int i = os2MasterTabCount - 1; i >= 0; --i)
						if (i != os2MasterActiveTab) drawMasterTab(i);
					drawMasterTab(os2MasterActiveTab);

					// Nombre y contador comparten una misma línea vertical, centrada
					// entre la referencia superior (a) y la nueva regla inferior (b).
					const float headerLineA = sheetMin.y;
					const float headerLineB = foldB.y;
					const ImVec2 activeTitleSize = SofiWinOS2RoleTextSize(
						SOFI_WIN3X_FONT_MENU, masterTabLabels[os2MasterActiveTab]);
					const float headerTextY = (headerLineA + headerLineB - activeTitleSize.y) * 0.5f;
					const ImVec2 contentTitlePos(pageMin.x + 18.0f, headerTextY);
					SofiWinOS2DrawRoleText(masterDraw, SOFI_WIN3X_FONT_MENU,
						contentTitlePos, IM_COL32(0,0,0,255), masterTabLabels[os2MasterActiveTab]);
					SofiWinOS2DrawRoleText(masterDraw, SOFI_WIN3X_FONT_MENU,
						ImVec2(contentTitlePos.x + 0.45f, contentTitlePos.y),
						IM_COL32(0,0,0,255), masterTabLabels[os2MasterActiveTab]);

					// Indicador de página: índice y cantidad total de pestañas.
					char pageIndicator[48];
					snprintf(pageIndicator, sizeof(pageIndicator), "Página %d de %d",
						os2MasterActiveTab + 1, os2MasterTabCount);
					const ImVec2 pageIndicatorSize = SofiWinOS2RoleTextSize(
						SOFI_WIN3X_FONT_MENU, pageIndicator);
					const ImVec2 pageIndicatorPos(
						foldA.x - pageIndicatorSize.x - 12.0f, contentTitlePos.y);
					SofiWinOS2DrawRoleText(masterDraw, SOFI_WIN3X_FONT_MENU,
						pageIndicatorPos, IM_COL32(0,0,0,255), pageIndicator);

					// Regla de 1 px gris con sombra blanca de 1 px debajo.
					// Termina alineada con el comienzo del pliegue triangular.
					const float headerRuleY = headerLineB;
					const ImVec2 headerRuleStart(pageMin.x + 18.0f, headerRuleY);
					const ImVec2 headerRuleEnd(foldA.x, headerRuleY);
					masterDraw->AddLine(headerRuleStart, headerRuleEnd,
						IM_COL32(128,128,128,255), 1.0f);
					masterDraw->AddLine(ImVec2(headerRuleStart.x, headerRuleStart.y + 1.0f),
						ImVec2(headerRuleEnd.x, headerRuleEnd.y + 1.0f),
						IM_COL32(255,255,255,255), 1.0f);

					// Las áreas de clic siguen el mismo orden de profundidad que el dibujo.
					// Al pulsar una pestaña, esa pasa al frente en el siguiente fotograma.
					auto addMasterTabButton = [&](int i)
					{
						ImGui::SetCursorScreenPos(ImVec2(tabX[i], tabTop));
						if (ImGui::InvisibleButton(masterTabButtonIds[i],
							ImVec2(tabWidths[i], tabBase - tabTop)))
							os2MasterActiveTab = i;
					};
					for (int i = os2MasterTabCount - 1; i >= 0; --i)
						if (i != os2MasterActiveTab) addMasterTabButton(i);
					addMasterTabButton(os2MasterActiveTab);

					// Mantener el foco visual al seleccionar una pestaña, pero
					// ocultar el punteado cuando el usuario hace clic fuera de ellas.
					if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
					{
						const ImVec2 clickPos = ImGui::GetIO().MousePos;
						bool clickedMasterTab = false;
						for (int i = 0; i < os2MasterTabCount; ++i)
						{
							const ImRect tabRect(ImVec2(tabX[i], tabTop),
								ImVec2(tabX[i] + tabWidths[i], tabBase));
							if (tabRect.Contains(clickPos)) { clickedMasterTab = true; break; }
						}
						if (!clickedMasterTab) GImGui->NavCursorVisible = false;
					}
					if (closeRequested)
						SofiWinOS2MasterPanelOpen = false;
					else if (minimizeRequested)
					{
						// OS/2 Minimize/Restore control: when maximized, restore
						// the saved window geometry; otherwise minimize the window.
						if (SofiWinOS2MasterPanelWindow.maximized)
						{
							SofiWinOS2MasterPanelWindow.maximized = false;
							SofiWinOS2MasterPanelWindow.pos = SofiWinOS2MasterPanelWindow.restoredPos;
							SofiWinOS2MasterPanelWindow.size = SofiWinOS2MasterPanelWindow.restoredSize;
							SofiWinOS2MasterPanelWindow.applyGeometry = true;
							ZL_Application::SettingsSet("winos2_master_panel_maximized", "0");
							SofiWinOS2MasterPanelFocusPending = true;
							DirtySettings();
						}
						else
							SofiWinOS2MasterPanelOpen = false;
					}
					else if (maximizeRequested)
					{
						if (!SofiWinOS2MasterPanelWindow.maximized)
						{
							SofiWinOS2MasterPanelWindow.restoredPos = ImGui::GetWindowPos();
							SofiWinOS2MasterPanelWindow.restoredSize = ImGui::GetWindowSize();
							SofiWinOS2MasterPanelWindow.maximized = true;
						}
						else
						{
							SofiWinOS2MasterPanelWindow.maximized = false;
							SofiWinOS2MasterPanelWindow.pos = SofiWinOS2MasterPanelWindow.restoredPos;
							SofiWinOS2MasterPanelWindow.size = SofiWinOS2MasterPanelWindow.restoredSize;
							SofiWinOS2MasterPanelWindow.applyGeometry = true;
						}
						ZL_Application::SettingsSet("winos2_master_panel_maximized",
							SofiWinOS2MasterPanelWindow.maximized ? "1" : "0");
						DirtySettings();
					}

					// Do not overwrite the saved restore geometry with the still-maximized
					// ImGui geometry on the frame in which Restore was requested.
					if (!SofiWinOS2MasterPanelWindow.maximized && !SofiWinOS2MasterPanelWindow.applyGeometry)
					{
						const ImVec2 currentPos = ImGui::GetWindowPos();
						const ImVec2 currentSize = ImGui::GetWindowSize();
						const bool positionChanged =
							fabsf(currentPos.x - SofiWinOS2MasterPanelWindow.pos.x) > 0.5f ||
							fabsf(currentPos.y - SofiWinOS2MasterPanelWindow.pos.y) > 0.5f;
						const bool sizeChanged =
							fabsf(currentSize.x - SofiWinOS2MasterPanelWindow.size.x) > 0.5f ||
							fabsf(currentSize.y - SofiWinOS2MasterPanelWindow.size.y) > 0.5f;
						if (positionChanged || sizeChanged)
						{
							SofiWinOS2MasterPanelWindow.pos = currentPos;
							SofiWinOS2MasterPanelWindow.size = currentSize;
							SofiWinOS2MasterPanelWindow.restoredPos = currentPos;
							SofiWinOS2MasterPanelWindow.restoredSize = currentSize;
							ZL_Application::SettingsSet("winos2_master_panel_x", std::to_string(currentPos.x).c_str());
							ZL_Application::SettingsSet("winos2_master_panel_y", std::to_string(currentPos.y).c_str());
							ZL_Application::SettingsSet("winos2_master_panel_width", std::to_string(currentSize.x).c_str());
							ZL_Application::SettingsSet("winos2_master_panel_height", std::to_string(currentSize.y).c_str());
							DirtySettings();
						}
					}
				}
				ImGui::End();
				ImGui::PopStyleColor(3);
				ImGui::PopStyleVar(3);
			}

			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiActiveThemePanelOpen)
			{
				ImGui::SetNextWindowPos(ImVec2(250.0f, 170.0f), ImGuiCond_FirstUseEver);
				ImGui::SetNextWindowSize(ImVec2(430.0f, 250.0f), ImGuiCond_FirstUseEver);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(192, 192, 192, 255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64, 64, 64, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255, 255, 255, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224, 224, 224, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192, 192, 192, 255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0, 0, 128, 255));
				if (ImGui::Begin("##Win3xThemePanel", &SofiActiveThemePanelOpen,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome(SofiText("TEMA", "THEME"), "THEME", false, minimizeRequested, maximizeRequested, closeRequested);
					if (closeRequested)
					{
						SofiActiveThemePanelOpen = false;
						if (SofiWin3xThemeVideoActive) { SofiWin3xChibiVideo.ReturnToRest(); SofiWin3xThemeVideoActive = false; }
					}
					// Grupo Win3x para las opciones de tema, siguiendo el marco usado en MAQUETA.
					ImDrawList* themeDraw = ImGui::GetWindowDrawList();
					const ImVec2 themeGroupMin(wp.x + 18.0f, wp.y + 58.0f);
					const ImVec2 themeGroupMax(wp.x + 412.0f, wp.y + 166.0f);
					const char* themeGroupTitle = SofiText("Seleccionar tema", "Select skin");
					const ImVec2 themeTitleSize = ImGui::CalcTextSize(themeGroupTitle);
					const float themeLabelLeft = themeGroupMin.x + 8.0f;
					const float themeLabelRight = themeGroupMin.x + themeTitleSize.x + 16.0f;
					themeDraw->AddLine(themeGroupMin, ImVec2(themeLabelLeft, themeGroupMin.y), IM_COL32(64,64,64,255), 1.0f);
					themeDraw->AddLine(ImVec2(themeLabelRight, themeGroupMin.y), ImVec2(themeGroupMax.x, themeGroupMin.y), IM_COL32(64,64,64,255), 1.0f);
					themeDraw->AddLine(themeGroupMin, ImVec2(themeGroupMin.x, themeGroupMax.y), IM_COL32(64,64,64,255), 1.0f);
					themeDraw->AddLine(ImVec2(themeGroupMin.x, themeGroupMax.y), themeGroupMax, IM_COL32(64,64,64,255), 1.0f);
					themeDraw->AddLine(ImVec2(themeGroupMax.x, themeGroupMin.y), themeGroupMax, IM_COL32(64,64,64,255), 1.0f);
					themeDraw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(themeGroupMin.x + 11.0f, themeGroupMin.y - 7.0f), IM_COL32(0,0,0,255), themeGroupTitle);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 34.0f, wp.y + 91.0f));
					if (ImGui::RadioButton("Neon Blue", &SofiActiveThemePendingSkin, 0)) SofiPlaySystemSound("ENTER");
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 34.0f, wp.y + 124.0f));
					if (ImGui::RadioButton("Neon Blue ENG", &SofiActiveThemePendingSkin, 2)) SofiPlaySystemSound("ENTER");
					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(208, 208, 208, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
					const ImVec2 themeWindowSize = ImGui::GetWindowSize();
					ImGui::SetCursorPos(ImVec2(themeWindowSize.x - 204.0f, themeWindowSize.y - 42.0f));
					if (SofiWin3xDrawBeveledButton("##ThemeAccept", SofiText("ACEPTAR", "OK"), ImVec2(88.0f, 26.0f)))
					{
						SofiActiveThemePanelOpen = false;
						if (SofiWin3xThemeVideoActive) { SofiWin3xChibiVideo.ReturnToRest(); SofiWin3xThemeVideoActive = false; }
						SofiRequestSkinSelection(SofiActiveThemePendingSkin);
					}
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##ThemeCancel", SofiText("CANCELAR", "CANCEL"), ImVec2(88.0f, 26.0f)))
					{
						SofiActiveThemePanelOpen = false;
						if (SofiWin3xThemeVideoActive) { SofiWin3xChibiVideo.ReturnToRest(); SofiWin3xThemeVideoActive = false; }
					}
					ImGui::PopStyleColor(3);
				}
				ImGui::End();
				ImGui::PopStyleColor(7);
				ImGui::PopStyleVar(3);
			}

			if (SofiWin3xControlPanelVideoActive && !SofiCorePanelOpen && !SofiWin3xTestPanelOpen)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xControlPanelVideoActive = false;
			}

			if (SofiWin3xIconsVideoActive && (!SofiIsWin3xSkin(SofiSkinSelection) || !SofiActiveIconsPanelOpen))
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xIconsVideoActive = false;
			}

			if ((SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection)) && SofiActiveIconsPanelOpen)
			{
				const char* iconNames[18] = {
					SofiText("PANEL DE CONTROL", "CONTROL PANEL"), "AUDIO", "VIDEO", SofiText("ENTRADA", "INPUT"), "OSD",
					"MS-DOS COMMANDER", SofiText("FUENTES", "FONTS"), SofiText("TEMA", "THEME"), SofiText("FONDOS", "BACKGROUNDS"), SofiText("ICONOS", "ICONS"),
					SofiText("SONIDOS", "SYSTEM SOUNDS"), SofiText("GRUPO PRINCIPAL", "MAIN GROUP"), SofiText("GRUPO JUEGOS", "GAMES GROUP"), SofiText("GRUPO AYUDA", "HELP GROUP"),
					"INFO", SofiText("ACERCA DE", "ABOUT"), "SOLITARIO", "BUSCAMINAS"
				};
				if (SofiActiveSelectedCustomIcon < 0 || SofiActiveSelectedCustomIcon >= 18) SofiActiveSelectedCustomIcon = 0;
				ImGui::SetNextWindowSize(ImVec2(520.0f, 410.0f), ImGuiCond_Always);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0,0,0,255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64,64,64,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224,224,224,255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192,192,192,255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0,0,128,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(64,64,160,255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0,0,128,255));
				if (ImGui::Begin("##Win3xIconsPanel", &SofiActiveIconsPanelOpen,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome(SofiText("ICONOS", "ICONS"), "ICONS", false, minimizeRequested, maximizeRequested, closeRequested);
					if (minimizeRequested || closeRequested) SofiActiveIconsPanelOpen = false;

					ImDrawList* draw = ImGui::GetWindowDrawList();
					const ImVec2 previewMin(wp.x + 18.0f, wp.y + 72.0f);
					const ImVec2 previewMax(wp.x + 208.0f, wp.y + 262.0f);
					const ImVec2 listMin(wp.x + 224.0f, wp.y + 72.0f);
					const ImVec2 listMax(wp.x + 502.0f, wp.y + 262.0f);
					draw->AddRectFilled(previewMin, previewMax, IM_COL32(255,255,255,255));
					draw->AddRect(previewMin, previewMax, IM_COL32(96,96,96,255));
					draw->AddRectFilled(listMin, listMax, IM_COL32(255,255,255,255));
				draw->AddRect(listMin, listMax, IM_COL32(96,96,96,255));

					ImGui::SetCursorScreenPos(ImVec2(wp.x + 18.0f, wp.y + 48.0f));
					ImGui::TextUnformatted(SofiText("VISTA PREVIA", "PREVIEW"));
					const unsigned int texture = SofiWin3xLoadCustomIconTexture(SofiActiveSelectedCustomIcon);
					if (texture)
						draw->AddImage((ImTextureID)(intptr_t)texture, ImVec2(wp.x + 65.0f, wp.y + 88.0f), ImVec2(wp.x + 161.0f, wp.y + 184.0f));
					else
						SofiWin3xDrawMainProgramIcon(draw, SofiActiveSelectedCustomIcon, ImVec2(wp.x + 94.0f, wp.y + 112.0f));
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 28.0f, wp.y + 210.0f));
					ImGui::TextWrapped("%s", iconNames[SofiActiveSelectedCustomIcon]);

					ImGui::SetCursorScreenPos(ImVec2(wp.x + 224.0f, wp.y + 48.0f));
					ImGui::TextUnformatted(SofiText("ICONOS PERSONALIZABLES", "CUSTOMIZABLE ICONS"));
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 224.0f, wp.y + 72.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 6.0f));
					ImGui::BeginChild("##Win3xCustomIconList", ImVec2(278.0f, 190.0f), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
					ImGui::PopStyleVar();
					ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0, 0, 128, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(32, 64, 160, 255));
					ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 128, 255));
					for (int icon = 0; icon < 18; ++icon)
					{
						ImGui::SetCursorPosX(16.0f); // Margen interior visible, equivalente a dos espacios.
						const bool selected = SofiActiveSelectedCustomIcon == icon;
						if (selected) ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
						const bool activated = SofiWin3xSoundSelectable(iconNames[icon], selected);
						if (selected) ImGui::PopStyleColor();
						if (activated) SofiActiveSelectedCustomIcon = icon;
					}
					ImGui::PopStyleColor(3);
					ImGui::EndChild();

					ImGui::SetCursorScreenPos(ImVec2(wp.x + 224.0f, wp.y + 278.0f));
					ImGui::TextUnformatted(SofiText("TAMAÑO DE CARÁTULAS", "GAME COVER SIZE"));
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 224.0f, wp.y + 300.0f));
					ImGui::SetNextItemWidth(278.0f);
					const ImVec2 coverSliderPos = ImGui::GetCursorScreenPos();
					const float coverSliderWidth = 278.0f;
					const std::string coverSizeKey = std::string(SofiCurrentSkinSettingsPrefix()) + "game_cover_size";
					ZL_String savedCoverSize = ZL_Application::SettingsGet(coverSizeKey.c_str());
					int gameCoverSize = savedCoverSize.c_str()[0] ? atoi(savedCoverSize.c_str()) : 44;
					if (gameCoverSize < 44 || gameCoverSize > 110) gameCoverSize = 44;
					ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 10.0f);
					ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255,255,255,0));
					ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(255,255,255,0));
					ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(255,255,255,0));
					ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(61,133,224,255));
					ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(26,102,191,255));
					if (ImGui::SliderInt("##Win3xGameCoverSize", &gameCoverSize, 44, 110, " ", ImGuiSliderFlags_AlwaysClamp))
					{
						char coverSizeValue[16];
						snprintf(coverSizeValue, sizeof(coverSizeValue), "%d", gameCoverSize);
						ZL_Application::SettingsSet(coverSizeKey.c_str(), coverSizeValue);
						DirtySettings();
					}
					const ImVec2 coverSliderMin = ImGui::GetItemRectMin();
					const ImVec2 coverSliderMax = ImGui::GetItemRectMax();
					const float coverTrackY = coverSliderMin.y + (coverSliderMax.y - coverSliderMin.y) * 0.5f;
					draw->AddLine(ImVec2(coverSliderPos.x + 4.0f, coverTrackY), ImVec2(coverSliderPos.x + coverSliderWidth - 4.0f, coverTrackY), IM_COL32(0,0,0,255), 1.0f);
					const float coverGrabHalf = 5.0f;
					const float coverT = ImClamp((gameCoverSize - 44.0f) / 66.0f, 0.0f, 1.0f);
					const float coverGrabCenter = coverSliderPos.x + coverGrabHalf + coverT * (coverSliderWidth - 2.0f * coverGrabHalf);
					draw->AddRectFilled(ImVec2(coverGrabCenter-coverGrabHalf, coverSliderMin.y+2.0f), ImVec2(coverGrabCenter+coverGrabHalf, coverSliderMax.y-2.0f), IM_COL32(61,133,224,255));
					char coverSizeLabel[24]; snprintf(coverSizeLabel, sizeof(coverSizeLabel), "%d px", gameCoverSize);
					const ImVec2 coverLabelSize = ImGui::CalcTextSize(coverSizeLabel);
					const float coverLabelX = coverGrabCenter + 12.0f + coverLabelSize.x < coverSliderMax.x ? coverGrabCenter + 12.0f : coverGrabCenter - coverLabelSize.x - 12.0f;
					draw->AddText(ImVec2(coverLabelX, coverTrackY - coverLabelSize.y * 0.5f), IM_COL32(0,0,0,255), coverSizeLabel);
					ImGui::PopStyleColor(5);
					ImGui::PopStyleVar(2);
					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(208, 208, 208, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
					const ImVec2 iconsWindowSize = ImGui::GetWindowSize();
					const float iconsButtonY = iconsWindowSize.y - 42.0f;
					ImGui::SetCursorPos(ImVec2(18.0f, iconsButtonY));
					if (SofiWin3xDrawBeveledButton("##IconsChange", SofiText("CAMBIAR...", "CHANGE..."), ImVec2(112.0f, 26.0f)))
					{
						if (SofiWin3xSelectCustomIcon(SofiActiveSelectedCustomIcon))
							SofiActiveIconsPanelOpen = false;
					}
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##IconsRestore", SofiText("RESTAURAR", "RESTORE"), ImVec2(112.0f, 26.0f)))
					{
						const std::string key = std::string(SofiCurrentSkinSettingsPrefix()) + "custom_icon_" + std::to_string(SofiActiveSelectedCustomIcon);
						ZL_Application::SettingsSet(key.c_str(), "");
						DirtySettings();
					}
					ImGui::SetCursorPos(ImVec2(iconsWindowSize.x - 128.0f, iconsButtonY));
					if (SofiWin3xDrawBeveledButton("##IconsClose", SofiText("CERRAR", "CLOSE"), ImVec2(110.0f, 26.0f))) SofiActiveIconsPanelOpen = false;
					ImGui::PopStyleColor(3);
				}
				ImGui::End();
				ImGui::PopStyleColor(9);
				ImGui::PopStyleVar(3);
			}

			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiWin3xFontsPanelOpen)
			{
				if (!SofiCurrentWin3xTypography().libraryLoaded) SofiWin3xLoadFontLibrary();
				if (!SofiActiveFontsSnapshotValid) SofiWin3xBeginTypographyEdit();
				const char* familyNames[SOFI_WIN3X_FONT_FAMILY_COUNT] = {
					"IBM Plex Sans", "Work Sans", "VT323", SofiText("PERSONALIZADA", "CUSTOM")
				};
				if (SofiCurrentWin3xTypography().selectedFamily < 0 ||
					SofiCurrentWin3xTypography().selectedFamily >= SOFI_WIN3X_FONT_FAMILY_COUNT)
					SofiCurrentWin3xTypography().selectedFamily = SOFI_WIN3X_FONT_IBM_PLEX;

				ImGui::SetNextWindowSize(ImVec2(520.0f, 400.0f), ImGuiCond_Always);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255, 255, 255, 255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96, 96, 96, 255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64, 64, 64, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255, 255, 255, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224, 224, 224, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(192, 192, 192, 255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(255, 255, 255, 255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192, 192, 192, 255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224, 224, 224, 255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224, 224, 224, 255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192, 192, 192, 255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 128, 255));
				ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128, 128, 128, 255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0, 0, 128, 255));
				if (ImGui::Begin("##Win3xFontsPanel", &SofiActiveFontsPanelOpen,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					SofiWin3xDrawWindowChrome(SofiText("FUENTES", "FONTS"), "FONTS", false, minimizeRequested, maximizeRequested, closeRequested);
					if (minimizeRequested || closeRequested)
					{
						SofiWin3xCancelTypographyEdit();
						SofiActiveFontsPanelOpen = false;
					}
					// Dos grupos Win3x: selección de familia y ajustes tipográficos.
					ImDrawList* fontsDraw = ImGui::GetWindowDrawList();
					const ImU32 groupBorder = IM_COL32(96, 96, 96, 255);
					const ImU32 groupText = IM_COL32(0, 0, 0, 255);
					const char* familyGroupTitle = SofiText("Familia tipográfica", "Font family");
					const char* sectionGroupTitle = SofiText("Ajustes por sección", "Section settings");
					fontsDraw->AddRect(ImVec2(wp.x + 12.0f, wp.y + 52.0f), ImVec2(wp.x + 508.0f, wp.y + 126.0f), groupBorder, 0.0f, 0, 1.0f);
					fontsDraw->AddRectFilled(ImVec2(wp.x + 20.0f, wp.y + 45.0f), ImVec2(wp.x + 20.0f + ImGui::CalcTextSize(familyGroupTitle).x + 8.0f, wp.y + 59.0f), IM_COL32(255,255,255,255));
					fontsDraw->AddText(ImVec2(wp.x + 24.0f, wp.y + 45.0f), groupText, familyGroupTitle);
					fontsDraw->AddRect(ImVec2(wp.x + 12.0f, wp.y + 142.0f), ImVec2(wp.x + 508.0f, wp.y + 348.0f), groupBorder, 0.0f, 0, 1.0f);
					fontsDraw->AddRectFilled(ImVec2(wp.x + 20.0f, wp.y + 135.0f), ImVec2(wp.x + 20.0f + ImGui::CalcTextSize(sectionGroupTitle).x + 8.0f, wp.y + 149.0f), IM_COL32(255,255,255,255));
					fontsDraw->AddText(ImVec2(wp.x + 24.0f, wp.y + 135.0f), groupText, sectionGroupTitle);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, wp.y + 63.0f));
					const int selected = SofiCurrentWin3xTypography().selectedFamily;
					ImGui::SetNextItemWidth(280.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 255));
					if (ImGui::BeginCombo(SofiText("Familia", "Family"), familyNames[selected]))
					{
						SofiWin3xComboOpened();
						for (int family = 0; family < SOFI_WIN3X_FONT_FAMILY_COUNT; ++family)
						{
							const bool available = SofiCurrentWin3xTypography().library[family][SOFI_WIN3X_FONT_REGULAR] != NULL;
							if (!available) ImGui::BeginDisabled();
							if (SofiWin3xSoundSelectable(familyNames[family], selected == family))
							{
								SofiCurrentWin3xTypography().selectedFamily = family;
								for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role) SofiCurrentWin3xTypography().roles[role].family = family;
								
							}
							if (!available) ImGui::EndDisabled();
							if (selected == family) ImGui::SetItemDefaultFocus();
						}
						ImGui::EndCombo();
					}
					ImGui::PopStyleColor();
					ImGui::PopStyleVar();
					ImGui::SameLine(0.0f, 8.0f);
					if (ImGui::Button(SofiText("CARGAR TTF...", "LOAD TTF..."), ImVec2(128.0f, 0.0f)))
						SofiWin3xSelectCustomFont();
					const bool selectedAvailable =
						SofiCurrentWin3xTypography().library[SofiCurrentWin3xTypography().selectedFamily][SOFI_WIN3X_FONT_REGULAR] != NULL;
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, wp.y + 88.0f));
					ImGui::Text(SofiText("Estado: %s", "Status: %s"), selectedAvailable ? SofiText("FUENTE CARGADA", "FONT LOADED") : SofiText("FUENTE NO ENCONTRADA", "FONT NOT FOUND"));
					
					const char* roleNames[SOFI_WIN3X_FONT_ROLE_COUNT] = { SofiText("TÍTULOS", "TITLES"), SofiText("ICONOS", "ICONS"), SofiText("MENÚS", "MENUS"), SofiText("GRUPOS", "GROUPS"), SofiText("TEXTO", "TEXT") };
					for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role)
					{
						SofiWin3xFontRoleSettings& settings = SofiCurrentWin3xTypography().roles[role];
						ImGui::PushID(role);
						const float rowY = wp.y + 174.0f + (float)role * 30.0f;
						ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, rowY));
						ImGui::TextUnformatted(roleNames[role]);
						int sizeValue = (int)(settings.size + 0.5f);
						ImGui::SetCursorScreenPos(ImVec2(wp.x + 126.0f, rowY - 2.0f));
						ImGui::SetNextItemWidth(76.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
						ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 255));
						if (ImGui::InputInt("##FontRoleSize", &sizeValue, 1, 2))
						{
							sizeValue = (sizeValue < 8) ? 8 : ((sizeValue > 72) ? 72 : sizeValue);
							settings.size = (float)sizeValue;
						}
						ImGui::PopStyleColor();
						ImGui::PopStyleVar();
						bool bold = settings.style == SOFI_WIN3X_FONT_BOLD;
						auto drawFontCheck = [&](const char* id, const char* label, bool* checked, float x)
						{
							ImGui::SetCursorScreenPos(ImVec2(wp.x + x, rowY));
							if (ImGui::InvisibleButton(id, ImVec2(88.0f, 20.0f)))
							{
								*checked = !*checked;
								SofiPlaySystemSound("ENTER");
							}
							const ImVec2 p = ImGui::GetItemRectMin();
							const ImVec2 boxMin(p.x, p.y + 2.0f);
							const ImVec2 boxMax(p.x + 14.0f, p.y + 16.0f);
							ImDrawList* draw = ImGui::GetWindowDrawList();
							draw->AddRectFilled(boxMin, boxMax, IM_COL32(255, 255, 255, 255));
							draw->AddRect(boxMin, boxMax, IM_COL32(0, 0, 0, 255), 0.0f, 0, 1.0f);
							if (*checked)
							{
								draw->AddLine(ImVec2(p.x + 3.0f, p.y + 9.0f), ImVec2(p.x + 6.0f, p.y + 13.0f), IM_COL32(0, 0, 128, 255), 1.8f);
								draw->AddLine(ImVec2(p.x + 6.0f, p.y + 13.0f), ImVec2(p.x + 12.0f, p.y + 4.0f), IM_COL32(0, 0, 128, 255), 1.8f);
							}
							draw->AddText(ImVec2(p.x + 22.0f, p.y + 2.0f), IM_COL32(0, 0, 0, 255), label);
						};
						drawFontCheck("##FontBold", SofiText("Negrita", "Bold"), &bold, 222.0f);
						settings.style = bold ? SOFI_WIN3X_FONT_BOLD : SOFI_WIN3X_FONT_REGULAR;
						drawFontCheck("##FontUppercase", SofiText("Mayúsculas", "Uppercase"), &settings.uppercase, 318.0f);
						ImGui::PopID();
					}

					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(192, 192, 192, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(208, 208, 208, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
					const float buttonY = ImGui::GetWindowHeight() - 42.0f;
					ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - 204.0f, buttonY));
					if (SofiWin3xDrawBeveledButton("##FontsAccept", SofiText("ACEPTAR", "OK"), ImVec2(88.0f, 26.0f)))
					{
						SofiWin3xCommitTypographyEdit();
						SofiActiveFontsPanelOpen = false;
					}
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWin3xDrawBeveledButton("##FontsCancel", SofiText("CANCELAR", "CANCEL"), ImVec2(88.0f, 26.0f)))
					{
						SofiWin3xCancelTypographyEdit();
						SofiActiveFontsPanelOpen = false;
					}
					ImGui::PopStyleColor(3);
				}
				ImGui::End();
				ImGui::PopStyleColor(16);
				ImGui::PopStyleVar(3);
			}

			if (SofiIsOS2Skin(SofiSkinSelection) && SofiWinOS2Session.fontsPanelOpen)
			{
				if (!SofiWinOS2Typography.libraryLoaded) SofiWinOS2LoadFontLibrary();
				if (!SofiWinOS2Session.fontsSnapshotValid) SofiWinOS2BeginTypographyEdit();
				const char* familyNames[SOFI_WINOS2_FONT_FAMILY_COUNT] = {
					"Workplace Gothic", "Workplace Sans"
				};
				if ((SofiWinOS2Typography.selectedFamily < 0 ||
					 SofiWinOS2Typography.selectedFamily >= SOFI_WINOS2_FONT_FAMILY_COUNT) &&
					SofiWinOS2Typography.selectedFamily != SOFI_WIN3X_FONT_CUSTOM)
					SofiWinOS2Typography.selectedFamily = SOFI_WINOS2_FONT_WORKPLACE_GOTHIC;

				if(!SofiWinOS2FontsWindow.geometryLoaded)
				{
					ZL_String sx=ZL_Application::SettingsGet("winos2_fonts_x"),sy=ZL_Application::SettingsGet("winos2_fonts_y");
					ZL_String sw=ZL_Application::SettingsGet("winos2_fonts_width"),sh=ZL_Application::SettingsGet("winos2_fonts_height");
					ZL_String sm=ZL_Application::SettingsGet("winos2_fonts_maximized");
					if(sx.c_str()[0]&&sy.c_str()[0]) SofiWinOS2FontsWindow.pos=ImVec2((float)atof(sx.c_str()),(float)atof(sy.c_str()));
					else SofiWinOS2FontsWindow.pos=ImVec2((ImGui::GetIO().DisplaySize.x-520.0f)*0.5f,(ImGui::GetIO().DisplaySize.y-400.0f)*0.5f);
					if(sw.c_str()[0]&&sh.c_str()[0]) SofiWinOS2FontsWindow.size=ImVec2((float)atof(sw.c_str()),(float)atof(sh.c_str()));
					SofiWinOS2FontsWindow.restoredPos=SofiWinOS2FontsWindow.pos;
					SofiWinOS2FontsWindow.restoredSize=SofiWinOS2FontsWindow.size;
					SofiWinOS2FontsWindow.maximized=sm.c_str()[0]=='1';
					SofiWinOS2FontsWindow.geometryLoaded=true;
				}
				const ImVec2 os2FontsDisplay=ImGui::GetIO().DisplaySize;
				ImGui::SetNextWindowPos(SofiWinOS2FontsWindow.maximized?ImVec2(4.0f,4.0f):SofiWinOS2FontsWindow.pos,ImGuiCond_Always);
				ImGui::SetNextWindowSize(SofiWinOS2FontsWindow.maximized?ImVec2(os2FontsDisplay.x-8.0f,os2FontsDisplay.y-8.0f):SofiWinOS2FontsWindow.size,ImGuiCond_Always);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
				ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(255, 255, 255, 255));
				ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 255));
				ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(96, 96, 96, 255));
				ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(64, 64, 64, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(255, 255, 255, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(224, 224, 224, 255));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(206, 206, 206, 255));
				ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(206, 206, 206, 255));
				ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(206, 206, 206, 255));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(224, 224, 224, 255));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
				ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(224, 224, 224, 255));
				ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(192, 192, 192, 255));
				ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 128, 255));
				ImGui::PushStyleColor(ImGuiCol_Separator, IM_COL32(128, 128, 128, 255));
				ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(0, 0, 128, 255));
				if (ImGui::Begin("##WinOS2FontsPanel", &SofiWinOS2Session.fontsPanelOpen,
					ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
				{
					const ImVec2 wp = ImGui::GetWindowPos();
					bool minimizeRequested = false, maximizeRequested = false, closeRequested = false;
					bool& os2FontsMaximized=SofiWinOS2FontsWindow.maximized;
					SofiWinOS2DrawWindowChrome(SofiText("FUENTES", "FONTS"), "OS2Fonts", 6,
						os2FontsMaximized, minimizeRequested, maximizeRequested, closeRequested);
					if (minimizeRequested || closeRequested)
					{
						SofiWinOS2CancelTypographyEdit();
						SofiWinOS2Session.fontsPanelOpen = false;
					}
					else if(maximizeRequested)
					{
						if(!SofiWinOS2FontsWindow.maximized)
						{
							SofiWinOS2FontsWindow.restoredPos=ImGui::GetWindowPos();
							SofiWinOS2FontsWindow.restoredSize=ImGui::GetWindowSize();
							SofiWinOS2FontsWindow.maximized=true;
						}
						else
						{
							SofiWinOS2FontsWindow.maximized=false;
							SofiWinOS2FontsWindow.pos=SofiWinOS2FontsWindow.restoredPos;
							SofiWinOS2FontsWindow.size=SofiWinOS2FontsWindow.restoredSize;
						}
						ZL_Application::SettingsSet("winos2_fonts_maximized",SofiWinOS2FontsWindow.maximized?"1":"0");
						DirtySettings();
					}
					if(!SofiWinOS2FontsWindow.maximized)
					{
						const ImVec2 os2FontsPos=ImGui::GetWindowPos();
						if(fabsf(os2FontsPos.x-SofiWinOS2FontsWindow.pos.x)>0.5f || fabsf(os2FontsPos.y-SofiWinOS2FontsWindow.pos.y)>0.5f)
						{
							SofiWinOS2FontsWindow.pos=os2FontsPos;
							SofiWinOS2FontsWindow.restoredPos=os2FontsPos;
							ZL_Application::SettingsSet("winos2_fonts_x",std::to_string(os2FontsPos.x).c_str());
							ZL_Application::SettingsSet("winos2_fonts_y",std::to_string(os2FontsPos.y).c_str());
							DirtySettings();
						}
					}
					// Dos grupos Win3x: selección de familia y ajustes tipográficos.
					ImDrawList* fontsDraw = ImGui::GetWindowDrawList();
					const ImU32 groupBorder = IM_COL32(96, 96, 96, 255);
					const ImU32 groupText = IM_COL32(0, 0, 0, 255);
					const char* familyGroupTitle = SofiText("Familia tipográfica", "Font family");
					const char* sectionGroupTitle = SofiText("Ajustes por sección", "Section settings");
					fontsDraw->AddRect(ImVec2(wp.x + 12.0f, wp.y + 52.0f), ImVec2(wp.x + 508.0f, wp.y + 126.0f), groupBorder, 0.0f, 0, 1.0f);
					fontsDraw->AddRectFilled(ImVec2(wp.x + 20.0f, wp.y + 45.0f), ImVec2(wp.x + 20.0f + SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_GROUP,familyGroupTitle).x + 8.0f, wp.y + 59.0f), IM_COL32(255,255,255,255));
					SofiWinOS2DrawRoleText(fontsDraw,SOFI_WIN3X_FONT_GROUP,ImVec2(wp.x+24.0f,wp.y+45.0f),groupText,familyGroupTitle);
					fontsDraw->AddRect(ImVec2(wp.x + 12.0f, wp.y + 142.0f), ImVec2(wp.x + 508.0f, wp.y + 348.0f), groupBorder, 0.0f, 0, 1.0f);
					fontsDraw->AddRectFilled(ImVec2(wp.x + 20.0f, wp.y + 135.0f), ImVec2(wp.x + 20.0f + SofiWinOS2RoleTextSize(SOFI_WIN3X_FONT_GROUP,sectionGroupTitle).x + 8.0f, wp.y + 149.0f), IM_COL32(255,255,255,255));
					SofiWinOS2DrawRoleText(fontsDraw,SOFI_WIN3X_FONT_GROUP,ImVec2(wp.x+24.0f,wp.y+135.0f),groupText,sectionGroupTitle);
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, wp.y + 63.0f));
					const int selected = SofiWinOS2Typography.selectedFamily;
					const char* selectedFamilyName = selected == SOFI_WIN3X_FONT_CUSTOM
						? SofiText("PERSONALIZADA", "CUSTOM")
						: familyNames[selected];
					ImGui::SetNextItemWidth(280.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 255));
					if (ImGui::BeginCombo(SofiText("Familia", "Family"), selectedFamilyName))
					{
						SofiWinOS2ComboOpened();
						for (int family = 0; family < SOFI_WINOS2_FONT_FAMILY_COUNT; ++family)
						{
							const bool available = SofiWinOS2Typography.library[family][SOFI_WIN3X_FONT_REGULAR] != NULL;
							if (!available) ImGui::BeginDisabled();
							if (SofiWinOS2SoundSelectable(familyNames[family], selected == family))
							{
								SofiWinOS2Typography.selectedFamily = family;
								for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role) SofiWinOS2Typography.roles[role].family = family;
								
							}
							if (!available) ImGui::EndDisabled();
							if (selected == family) ImGui::SetItemDefaultFocus();
						}
						ImGui::EndCombo();
					}
					ImGui::PopStyleColor();
					ImGui::PopStyleVar();
					ImGui::SameLine(0.0f, 8.0f);
					if (ImGui::Button(SofiText("CARGAR TTF...", "LOAD TTF..."), ImVec2(128.0f, 0.0f)))
						SofiWinOS2SelectCustomFont();
					const bool selectedAvailable =
						SofiWinOS2Typography.library[SofiWinOS2Typography.selectedFamily][SOFI_WIN3X_FONT_REGULAR] != NULL;
					ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, wp.y + 88.0f));
					ImGui::Text(SofiText("Estado: %s", "Status: %s"), selectedAvailable ? SofiText("FUENTE CARGADA", "FONT LOADED") : SofiText("FUENTE NO ENCONTRADA", "FONT NOT FOUND"));
					
					const char* roleNames[SOFI_WIN3X_FONT_ROLE_COUNT] = { SofiText("TÍTULOS", "TITLES"), SofiText("ICONOS", "ICONS"), SofiText("MENÚS", "MENUS"), SofiText("GRUPOS", "GROUPS"), SofiText("TEXTO", "TEXT") };
					for (int role = 0; role < SOFI_WIN3X_FONT_ROLE_COUNT; ++role)
					{
						SofiWin3xFontRoleSettings& settings = SofiWinOS2Typography.roles[role];
						ImGui::PushID(role);
						const float rowY = wp.y + 174.0f + (float)role * 30.0f;
						ImGui::SetCursorScreenPos(ImVec2(wp.x + 24.0f, rowY));
						SofiWinOS2DrawRoleText(ImGui::GetWindowDrawList(),SOFI_WIN3X_FONT_GROUP,ImGui::GetCursorScreenPos(),IM_COL32(0,0,0,255),roleNames[role]);
						int sizeValue = (int)(settings.size + 0.5f);
						ImGui::SetCursorScreenPos(ImVec2(wp.x + 126.0f, rowY - 2.0f));
						ImGui::SetNextItemWidth(76.0f);
						ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
						ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 255));
						if (ImGui::InputInt("##OS2FontRoleSize", &sizeValue, 1, 2))
						{
							sizeValue = (sizeValue < 8) ? 8 : ((sizeValue > 72) ? 72 : sizeValue);
							settings.size = (float)sizeValue;
						}
						ImGui::PopStyleColor();
						ImGui::PopStyleVar();
						bool bold = settings.style == SOFI_WIN3X_FONT_BOLD;
						auto drawFontCheck = [&](const char* id, const char* label, bool* checked, float x)
						{
							ImGui::SetCursorScreenPos(ImVec2(wp.x + x, rowY));
							if (ImGui::InvisibleButton(id, ImVec2(88.0f, 20.0f)))
							{
								*checked = !*checked;
								SofiPlaySystemSound("ENTER");
							}
							const ImVec2 p = ImGui::GetItemRectMin();
							const ImVec2 boxMin(p.x, p.y + 2.0f);
							const ImVec2 boxMax(p.x + 14.0f, p.y + 16.0f);
							ImDrawList* draw = ImGui::GetWindowDrawList();
							draw->AddRectFilled(boxMin, boxMax, IM_COL32(255, 255, 255, 255));
							draw->AddRect(boxMin, boxMax, IM_COL32(0, 0, 0, 255), 0.0f, 0, 1.0f);
							if (*checked)
							{
								draw->AddLine(ImVec2(p.x + 3.0f, p.y + 9.0f), ImVec2(p.x + 6.0f, p.y + 13.0f), IM_COL32(0, 0, 128, 255), 1.8f);
								draw->AddLine(ImVec2(p.x + 6.0f, p.y + 13.0f), ImVec2(p.x + 12.0f, p.y + 4.0f), IM_COL32(0, 0, 128, 255), 1.8f);
							}
							SofiWinOS2DrawRoleText(draw,SOFI_WIN3X_FONT_TEXT,ImVec2(p.x+22.0f,p.y+2.0f),IM_COL32(0,0,0,255),label);
						};
						drawFontCheck("##OS2FontBold", SofiText("Negrita", "Bold"), &bold, 222.0f);
						settings.style = bold ? SOFI_WIN3X_FONT_BOLD : SOFI_WIN3X_FONT_REGULAR;
						drawFontCheck("##OS2FontUppercase", SofiText("Mayúsculas", "Uppercase"), &settings.uppercase, 318.0f);
						ImGui::PopID();
					}

					ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(206, 206, 206, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(208, 208, 208, 255));
					ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(160, 160, 160, 255));
					const float buttonY = ImGui::GetWindowHeight() - 42.0f;
					ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - 204.0f, buttonY));
					if (SofiWinOS2DrawBeveledButton("##OS2FontsAccept", SofiText("ACEPTAR", "OK"), ImVec2(88.0f, 26.0f)))
					{
						SofiWinOS2CommitTypographyEdit();
						SofiWinOS2Session.fontsPanelOpen = false;
					}
					ImGui::SameLine(0.0f, 8.0f);
					if (SofiWinOS2DrawBeveledButton("##OS2FontsCancel", SofiText("CANCELAR", "CANCEL"), ImVec2(88.0f, 26.0f)))
					{
						SofiWinOS2CancelTypographyEdit();
						SofiWinOS2Session.fontsPanelOpen = false;
					}
					ImGui::PopStyleColor(3);
				}
				ImGui::End();
				ImGui::PopStyleColor(16);
				ImGui::PopStyleVar(3);
			}
			if (SofiWin3xFontsVideoActive && !SofiActiveFontsPanelOpen)
			{
				SofiWin3xChibiVideo.ReturnToRest();
				SofiWin3xFontsVideoActive = false;
			}

			// Sofi Chibi desktop window. This block is rendered only in the
			// private Win3x ImGui context and does not affect legacy skins.
			if (SofiIsWin3xSkin(SofiSkinSelection))
			{
				const ImVec2 chibiDisplay = ImGui::GetIO().DisplaySize;
				if (!SofiWin3xChibiGeometryLoaded)
				{
					ZL_String sx = ZL_Application::SettingsGet("win3x_chibi_x");
					ZL_String sy = ZL_Application::SettingsGet("win3x_chibi_y");
					ZL_String sw = ZL_Application::SettingsGet("win3x_chibi_width");
					ZL_String sh = ZL_Application::SettingsGet("win3x_chibi_height");
					ZL_String visible = ZL_Application::SettingsGet("win3x_chibi_visible");
					ZL_String minimized = ZL_Application::SettingsGet("win3x_chibi_minimized");
					if (sx.c_str()[0] && sy.c_str()[0])
						SofiWin3xChibiPosition = ImVec2((float)atof(sx.c_str()), (float)atof(sy.c_str()));
				else
					SofiWin3xChibiPosition = ImVec2(16.0f, chibiDisplay.y - 342.0f);
					if (sw.c_str()[0] && sh.c_str()[0])
						SofiWin3xChibiSize = ImVec2((float)atof(sw.c_str()), (float)atof(sh.c_str()));
					// Migrate the former right-bottom default to the intended lower-left anchor.
					if (sx.c_str()[0] && sy.c_str()[0] &&
						fabsf(SofiWin3xChibiPosition.x - (chibiDisplay.x - 402.0f)) < 2.0f &&
						fabsf(SofiWin3xChibiPosition.y - (chibiDisplay.y - 342.0f)) < 2.0f)
						SofiWin3xChibiPosition = ImVec2(16.0f, chibiDisplay.y - SofiWin3xChibiSize.y - 16.0f);
					if (visible.c_str()[0]) SofiWin3xChibiVisible = visible.c_str()[0] == '1';
					if (minimized.c_str()[0]) SofiWin3xChibiMinimized = minimized.c_str()[0] == '1';
					SofiWin3xChibiGeometryLoaded = true;
				}
				if (SofiWin3xChibiVisible)
				{
					SofiWin3xChibiSize.x = ImMax(300.0f, ImMin(SofiWin3xChibiSize.x, chibiDisplay.x - 24.0f));
					SofiWin3xChibiSize.y = ImMax(190.0f, ImMin(SofiWin3xChibiSize.y, chibiDisplay.y - 24.0f));
					SofiWin3xChibiPosition.x = ImMax(0.0f, ImMin(SofiWin3xChibiPosition.x, chibiDisplay.x - SofiWin3xChibiSize.x));
					SofiWin3xChibiPosition.y = ImMax(0.0f, ImMin(SofiWin3xChibiPosition.y, chibiDisplay.y - (SofiWin3xChibiMinimized ? 34.0f : SofiWin3xChibiSize.y)));
					ImGui::SetNextWindowPos(SofiWin3xChibiPosition, ImGuiCond_Always);
					ImGui::SetNextWindowSize(SofiWin3xChibiMinimized ? ImVec2(SofiWin3xChibiSize.x, 34.0f) : SofiWin3xChibiSize, ImGuiCond_Always);
					ImGui::SetNextWindowSizeConstraints(ImVec2(300.0f, 190.0f), ImVec2(chibiDisplay.x - 16.0f, chibiDisplay.y - 16.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(5.0f, 5.0f));
					ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(192,192,192,255));
					ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0,0,0,255));
					const ImGuiWindowFlags chibiFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
						ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar;
					if (ImGui::Begin("##Win3xSofiChibiWindow", NULL, chibiFlags))
					{
						const ImVec2 wp = ImGui::GetWindowPos();
						const ImVec2 ws = ImGui::GetWindowSize();
						ImDrawList* draw = ImGui::GetWindowDrawList();
						bool minimizeRequested = false;
						bool maximizeRequested = false;
						bool closeRequested = false;
						// Reuse the exact Win3x window chrome used by Video in Main.
						SofiWin3xDrawWindowChrome("SOFI CHIBI", "SofiWin3xChibi", false,
							minimizeRequested, maximizeRequested, closeRequested, true, false);
						if (minimizeRequested) SofiWin3xChibiMinimized = true;
						if (closeRequested) SofiWin3xChibiVisible = false;
					if (!SofiWin3xChibiMinimized)
					{
						const ImVec2 contentMin(wp.x + 6.0f, wp.y + 31.0f);
						const ImVec2 contentMax(wp.x + ws.x - 6.0f, wp.y + ws.y - 6.0f);
						// libVLC decodes the MP4; this ImGui draw list owns presentation.
						draw->AddRectFilled(contentMin, contentMax, IM_COL32(8,12,24,255));
						SofiWin3xChibiVideo.Start();
						const unsigned int videoTexture = SofiWin3xChibiVideo.UpdateTexture();
						const unsigned int videoWidth = SofiWin3xChibiVideo.GetWidth();
						const unsigned int videoHeight = SofiWin3xChibiVideo.GetHeight();
						if (videoTexture && videoWidth && videoHeight)
						{
							// Fill the complete client area; intentional non-uniform scaling.
							draw->AddImage((ImTextureID)(intptr_t)videoTexture, contentMin, contentMax,
								ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f));
						}
						else
						{
							draw->AddText(ImVec2(contentMin.x + 12.0f, contentMin.y + 12.0f),
								IM_COL32(220,220,232,255), SofiWin3xChibiVideo.GetStatus());
						}
						// Show the volume control only while the pointer is moving over the video.
						static int chibiVolume = 70;
						static bool chibiVolumeLoaded = false;
						static bool chibiVolumeVisible = false;
						static unsigned int chibiVolumeLastActivity = 0;
						if (!chibiVolumeLoaded)
						{
							ZL_String savedChibiVolume = ZL_Application::SettingsGet("win3x_chibi_volume");
							if (savedChibiVolume.c_str()[0])
								chibiVolume = (std::max)(0, (std::min)(100, atoi(savedChibiVolume.c_str())));
							SofiWin3xChibiVideo.SetVolume(chibiVolume);
							chibiVolumeLoaded = true;
						}
						const ImGuiIO& chibiIO = ImGui::GetIO();
						const bool chibiMouseOverVideo = ImGui::IsMouseHoveringRect(contentMin, contentMax, true);
						const bool chibiMouseMoved = (chibiIO.MouseDelta.x != 0.0f || chibiIO.MouseDelta.y != 0.0f);
						const unsigned int chibiNow = SDL_GetTicks();
						if (chibiMouseOverVideo && chibiMouseMoved)
						{
							chibiVolumeVisible = true;
							chibiVolumeLastActivity = chibiNow;
						}
						if (chibiVolumeVisible)
						{
							const ImVec2 volumeMin(contentMin.x + 8.0f, contentMax.y - 30.0f);
							const ImVec2 volumeMax(contentMin.x + 218.0f, contentMax.y - 4.0f);
							draw->AddRectFilled(volumeMin, volumeMax, IM_COL32(8,12,24,190), 3.0f);
							ImGui::SetCursorScreenPos(ImVec2(contentMin.x + 14.0f, contentMax.y - 27.0f));
							ImGui::SetNextItemWidth(194.0f);
							if (ImGui::SliderInt("##ChibiVolume", &chibiVolume, 0, 100, SofiText("Volumen %d%%", "Volume %d%%")))
							{
								SofiWin3xChibiVideo.SetVolume(chibiVolume);
								ZL_Application::SettingsSet("win3x_chibi_volume", std::to_string(chibiVolume).c_str());
							}
							if (ImGui::IsItemActive())
								chibiVolumeLastActivity = chibiNow;
							else if (chibiNow - chibiVolumeLastActivity >= 2200u)
								chibiVolumeVisible = false;
						}
						draw->AddRect(contentMin, contentMax, IM_COL32(64,64,96,255));
					}
					SofiWin3xChibiPosition = ImGui::GetWindowPos();
					if (!SofiWin3xChibiMinimized) SofiWin3xChibiSize = ImGui::GetWindowSize();
				}
				ImGui::End();
				if (!SofiWin3xChibiVisible && SofiWin3xChibiVideo.IsActive())
					SofiWin3xChibiVideo.Stop();
				ImGui::PopStyleColor(2);
				ImGui::PopStyleVar(3);
			}
			else if (SofiWin3xChibiVideo.IsActive())
				SofiWin3xChibiVideo.Stop();
			}
			else if (SofiWin3xChibiVideo.IsActive())
				SofiWin3xChibiVideo.Stop();
			SofiDrawWin3xSystemVolumeControl();
			SofiWin3xDrawMainChildWindowTransitions(SofiCorePanelOpen, SofiAudioPanelOpen, SofiVideoPanelOpen, SofiInputPanelOpen, SofiOSDPanelOpen, SofiCommanderOpen && !SofiCommanderMinimized, SofiActiveFontsPanelOpen, SofiActiveThemePanelOpen, SofiActiveIconsPanelOpen, SofiActiveSoundSelectorOpen, SofiActiveBackgroundsPanelOpen);
			#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
			if (drawWin3xStartupSplash)
			{
				// Paint last on the foreground layer so every Win3x window, including video panels, stays behind the splash.
				ImDrawList* splashDraw = ImGui::GetForegroundDrawList();
				const ImVec2 viewport(0.0f, 0.0f);
				const ImVec2 viewportEnd(io.DisplaySize.x, io.DisplaySize.y);
				splashDraw->AddRectFilled(viewport, viewportEnd, IM_COL32(0, 0, 0, 255));
				const unsigned int splashTexture = SofiLoadWin3xSplashTexture();
				if (splashTexture)
					splashDraw->AddImage((ImTextureID)(intptr_t)splashTexture, viewport, viewportEnd);
			}
			#endif
			if (os2FrameFont) ImGui::PopFont();
			if (win3xFrameFont) ImGui::PopFont();
			#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__WIN32__) || defined(WIN32) || defined(_WIN32)
			if (drawWin3xStartupSplash && SofiWin3xSplashStartTime >= 0.0 &&
				ImGui::GetTime() - SofiWin3xSplashStartTime >= 2.0)
			{
				SofiWin3xSplashActive = false;
				SofiWin3xSplashStartTime = -1.0;
				if (SofiWin3xSplashConfirmPending)
				{
					SofiWin3xSplashConfirmPending = false;
					SofiPlaySystemSound("confirm");
				}
			}
			#endif
			ImGui::Render();
			ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
			if (SofiIsWin3xSkin(SofiSkinSelection) && SofiWin3xFontAtlasRebuildPending)
			{
				ImGui_ImplOpenGL3_DestroyFontsTexture();
				ImGui::GetIO().Fonts->Build();
				ImGui_ImplOpenGL3_CreateFontsTexture();
				SofiWin3xFontAtlasRebuildPending = false;
			}
			if (SofiIsOS2Skin(SofiSkinSelection) && SofiOS2FontAtlasRebuildPending)
			{
				ImGui_ImplOpenGL3_DestroyFontsTexture();
				ImGui::GetIO().Fonts->Build();
				ImGui_ImplOpenGL3_CreateFontsTexture();
				SofiOS2FontAtlasRebuildPending = false;
			}
			SofiApplyPendingSkinSelection();
		}
		if (npcb && (server.IsOpened() || my_client_id)) npcb->poll();
	}

	virtual void OnQuit()
	{
#if defined(_WIN32)
		SofiPlayWin3xExitSound();
		SofiSystemSounds().Shutdown();
#endif
		if (ImGuiReady)
		{
			// Persist skin-specific state and each context's independent ImGui layout.
			SofiCommanderSaveGeometry();
			if (SofiIsWin3xSkin(SofiSkinSelection) || SofiIsOS2Skin(SofiSkinSelection)) SofiWin3xSaveSession();

			ImGui::SetCurrentContext(SofiLegacyImGuiContext);
			if (ImGui::GetIO().IniFilename) ImGui::SaveIniSettingsToDisk(ImGui::GetIO().IniFilename);
			ImGui::SetCurrentContext(SofiWin3xImGuiContext);
			if (ImGui::GetIO().IniFilename) ImGui::SaveIniSettingsToDisk(ImGui::GetIO().IniFilename);
			if (SofiOS2ImGuiContext)
			{
				ImGui::SetCurrentContext(SofiOS2ImGuiContext);
				if (ImGui::GetIO().IniFilename) ImGui::SaveIniSettingsToDisk(ImGui::GetIO().IniFilename);
			}

			ImGui::SetCurrentContext(SofiLegacyImGuiContext);
			SofiReleaseNeonBlueTexture();
			if (SofiOS2ImGuiContext)
			{
				ImGui::SetCurrentContext(SofiOS2ImGuiContext);
				ImGui_ImplOpenGL3_Shutdown();
				ImGui::DestroyContext(SofiOS2ImGuiContext);
				SofiOS2ImGuiContext = NULL;
			}
			ImGui::SetCurrentContext(SofiWin3xImGuiContext);
			ImGui_ImplOpenGL3_Shutdown();
			ImGui::DestroyContext(SofiWin3xImGuiContext);
			SofiWin3xImGuiContext = NULL;

			ImGui::SetCurrentContext(SofiLegacyImGuiContext);
			ImGui_ImplOpenGL3_Shutdown();
			ImGui::DestroyContext(SofiLegacyImGuiContext);
			SofiLegacyImGuiContext = NULL;
			ImGuiReady = false;
		}
		SynchronizeSettings(true);
		retro_unload_game();
	}
} DOSBoxPure;

const unsigned char* typomodernottfzlib = (const unsigned char*)"x\1l\221\3\260\34K\24\206\277\356\231\331\235\330\266m\333\266\235\254\256\315\330\266m\333\266\223\302\263Ux\266\315y\323\267\243M\355\277\365\357A\37\17\2\310\307,\f\6v\357>\264_\324\357\367\252@\337\241@\331\1C\32\64\336\177\263Ia\20#\1_0\311\237\272\364\364\230e`\236\2\261(\306\237\221Jw\32B\337\256@\301\230\304\311\321\237\36\372y\36x/A\333\212\261Q\376\220\363\307\233*\367\3\240y\254\353(0\314\23\3\242(P56)s\322/q\265\276\7q\t\344\37\tQ\351\311T\376\67\n\272\274\3\326\310\304\224\240?\177\340\277m\340i\tbF\222\177R*w\351\2\302\265\251\230\354O\212\232\261\352\245L\350\325\20\344\217\251)\31\231Nm6@\337\252\352\35\1\210\263MR\3I\367'\24h\373+yl\24^\314\377u\301\307\322)\364_\252\367\260\275\t\201\215DC\200\275\351\277T\260q\n9-\275\207\21\204\343\6B\375\323\5\223\310\60\214_\345\65,lk\213\325\4D\31-\215W\211\226\205\355\2RX\272\21\263\340\344@|\177\3\25\1z\366\255X\21\365s\254I\356\f/\332\233\304*_yJ\255\372\25\214/\254Iz3\33\r%\345H\20\253\b\311$\332Y\313ig\336\245\235\347\212\253\327\246\235\350B;\345wY\313\330B;Eq\227\356\362\25%\335\234W\234w\315\240\233\343\23\321\246\217\266J\217L\35o\374\253k(\351\306\267\267~\326}T\317'\364\241\251\364\207n\336*\235\247t3\250g\324\71\332\367$\347\261\355\323\61\336\217Q\266\216\365\351=\324\274J\252\31\314\276\220\243\377\33\201-\320r\213\356/::\205\214\267\335\374\334\272\266\253\207\305\313\327\321{5\247\266\222fP\337P\327\320T\271.w\273T\376'{Y\265h\223s\213\332\372]\305\272\366.u\33=\237\316W\266\232\371\271z:f\213\236Kzh\355\372Rt\36j\206\335\217\371\270G$z\347\252\373E\370f\253\234\226jN\231\333\71\350\352\333\254U\272F\330\367Z\0J\32[\"\327P\361J\352[E\246\347Jd\377\363\375]_\23}\373\b\334\362X\206\61\314\17\30h\226E\240\60\7\3\201\262M\242\201\334\330H$\255\231\301\5\34\307\1*\322\226]\\r\215\217\235\217\300\271\201\316\365\240`\340'@\220\20QD\23C,q\304\223@\"\5I\"\231\24RI#\235\f2\311\2\341q\211\206\220\200$\34\2\f\323\362x\355\\\271\363\344\315\227\277@"
	"\301B\205\213\24-V\274D\311R\245\313\224-G\371\n\25+U\256R\265Z\365\32\65k\325\256S\267^\375\6\r\33\65n\322\264Y\363\26-[\265n\323\266]\373\16\35;u\356\322\265[\367\36={\365\356\323\267_\377\1\3\7\r\36\62t\330\360\21#G\215\36\63v\334\370\t>\346\314\235\277p\345\272-;w\354\332\263{\357\376\203\7\16\35>z\344\330\361\223\247O\235\71w\366\322\305\313WH\t\4c\310\332\236\24GF,\363\66\220\nQ\231(\304Ob\337\205\351\376D\200\204\311\30\63f\257\5\215\363\\\347\31\314Z4s\361\202\245\313\226/Y\275\206U\233\66o\4\222\201l\302P\222\206\304rB\344\25\335\305p\221,\26\210c\342\236xC|$\276\23\377\311\206\262\243L\227\307\344=\371\223Q\327\350h,0\356\30o\31\337\230\230\305\315\336\346*\363\230\371?A\360\f@U\24\0\0\364\206k>\363\277\354\226l\267ds\311\306\232\261ec\311\266m\333\266m\267\304s^B\37\326\206\355\341@\270\24\356\205\247\341K\224\37\271\250<j\214F\242\245\350.&\270!\356\210\207\342\251x#\276\210_\22@\\R\224T%MIg\322\237\314'\227)\240\25i_:\236\236\244o\351_\226\262\272\254#\233\316\66\263\347\334\347\215yW>\227o\347\327\371[ADq\321Z\364\25\263\305RqQ\274\225yeu\331_\256\225\327\345kUTUV3\325Q\365R\375\324Mug=V/\326G\365{\375\333d\246\246ioz\233\231f\267yl\371V{k\262\265\325\272m\3\273\274\335\331\236k\37v\200S\330i\350\364w\246;+\235\375\316M\347\243[\330m\351NvO{\310k\352M\364Vz\357}\337\257\353\17\366\347\373\373\375\257A\311\240g\260\70x\34\26\17{\206;#\25\65\217&Ggc\26\67\216\273\307C\343\231\361\372\370cR4\351\232\314O\356\247E\323\236\351\350\364p\372\66\347\346\352\347\6\347\226\347ng\6\0\220\27\364\4 OYT\27@@\1\370\317\272\227@7u\235\t\277\357-\22\16nA\310\262\rd\261x\261\25\7eAB\270\305YhN\226.pJ\3m\374\227\343t\323t\240[\224\tf\334\216\273s&\335\353\241E\263d%\vuwgO\246>\35\222n7\vY\235.\304\63C\326CM\366\270\v\262\336e\276\357\273\367IW\212\204\311\177J\254\247\247\247\253o\273\337\376\335@\314\361\235X<\341\347 }\374\67\216\27\"\262\246\274_\26`\324\351*}E\bZ\177\246;n\257\340\365\363q}\"\352\247rI\276\202\227\311g`\6/\221\65B\377\243\365\30\203\337\203\361f\251"
	"u\2\256\217's\311\276l\224^\331\204\357$\23\311\250\337G/\304\350$\343\260\354d\371\n,Y$\26\301(^\366={2,\220\317\341\235,\320G\370\335\311\60\212\177\366@\261\204\377\212\301\230z\267\7\202\61{@\331\314\231\207\337\342~\25\351\243h\231\315\264'\374\225=~rY$\321\326\236M\342\307\266\310r@\366\374e=\271,?Z\225\243\5\370q\345\252~\310e\355\337dvO\213\241\rrr\303\320\320\6H\357\236\236\336\235\21\364\214>\321\63\71\251\236y\303\323\273\351\363\206\241\351\335\370\265\250\371D\264\270\304{\344\263\310\373\2\344\375\64\353\34\244hY\344\70hk\357\207\314\252\63\1\361z\204\64\323\216\317\220,\244\241\376\373d\345+\374\270*\233\4\37\334\27z\373\373{\363t\221\205\361\221\374\310\70_\202\261\312c8v\241~\356\34(\7\317\332;a\206\277\341\v=\327_n\257>=-\27>/}\205\262\62\265o\356\vH\373<\253\233\351f\1\306\274\225}=\v\211f\26\354\362\360y\302\217\241\ba/\313l\264\274\377\272\302\364n\301\62\23\364\310~Q\4c\273\247\355\1\222\17\214\212\373\206\267\302\333\247C\201\341w\323z\357\334q\360X\267,\250\352\224R'\265\267W\332\347ySV\224>,\4\37_\366yr\17\254\231\222\223\220\366\246\344\256\362?\313\177\207w8\267\303\333hI/\256_Q\273\36<H\313\311)X#\367\340\372\377*\277S\336\1\177\357|\6>\300\360\355\tg\20y\356\300\17\271l\342l$\"\321\221\70\215\24f\1\344\372r\251\\\7l\21yQ,\342\205\337\334\317\225J\371L1\303\257\352-\301\202\264\63\350\256e+A5\217\241\204r\311X\326^A\370\5\321+\234.\365\16i\\\177>F\270\213\255\22\305\244\356\230\27\207\213\345\201\343K\362\272<\334\243ec\17\330;\235.\372\36\22\311\234\275\63\30\303\337\v\376\216l8\374-\331\356\305d\25\26\34\376\3\362\177\b\371\307\347Q\310B\312~\327\343\301m\371\310\232C{\254\312\36wk\375\264hOcZ\17c\250l\240\367\67\246\364\21\61\222\336\v\272\300(o,_\310\f\202\61zj\17\354\236\226\5z\34\214\321\225\351\6\214\245\366\237\21\7\355\251\217\22\360\355S\5\252\200;.J_!\332\317\320\64$\225\226\371l\21l\247d\f$:\347,\350\7e\247\244aB\23\201\270\235\256r'\0\335\":w|h\3>G\353\33\272\360^D\201\357\250\\Jv\32G/~\320\240\331\374\65\330\345\270\331"
	"\352\306\240`\241\363\345\353j\224X\24\351Zd\2\212\250\314\217\16\337\267\273\252\303ta\374\362N\313\304\251\274j\226\266\37\262\216\63(Dy?\234\372\360+\366\0\271T\30E\23\335o\256\247\235H\22u\206\27 \363\"\25J*O\201R\250R%\v\202@\300(\321\242\250\311o\30\312\263jM\357\316\357\236\66\367\271\323:\211\241\363\376\"D\22\60\61\253\301\206(\265 \b\r\356\365\214l\335\60\364\377.a\231\313Bu\343y\303\211\216\225+YN0\252\277\30\272\320\344'B\372\n>$sn\267\274\364\61\370v\371\240\67,f\327\243\2p\316\24\256\213\243\6\234f\356O\305\323,\364\214\335ikw\24\231\372A\270K\327\25\230[\331\232\327\"\30\372^\225\324p\257\330\357\320\26\365\320v\321K\351+\276\254z9\205\366\340\243\331\222P\252^X\313\7ef\32\206l\205\31\222S\23\3\61%%\v\206\244\302\30|\261s\300r\330S\241\5\307C+v\16\224J\301\242R)\324)\341\334\355\216\223L\343\220hA\271\236\351l\17.\267?]\36q\272`t\237|N>\267\17F\25/p\217\63\350\334\36\302L\346\350\345\f\226\367;]\370\272\275X\224\327\25\213\265\60[ \207\177\340\334]\36\261?\35\\\356l\267\7da\37,\201%\373d\201`\236\205\362\351A\377\354X\335\312\323\70\370\252\206\60\237\204B\17\262U-\262\213B(\213\35\37\351\355\27ta\326\205@\275\315\347\331\220G\306\373{\205\272\322N\330\24\303\275\333\274)\324\210\345\226E\"\367zRh\6\312\31e\23\313,T`\vc\267\225\210%\303\250\311\341\t\366\242\354\277\266\360\234\201\21Y\240\200\366\220|\2\272\37\202\321\207\240\233\266@\251(\214\332\23\273\247S\357=g`|$8wd\\\340\22{\2\227\310'\36*\217T6\317>\275&\16\332X\21X\340$=\307\207,\370\216\275\363\26\370\250\334\370\215\307`F\300\314c\337p\337\37H!\v\336\60Y\265\326\353\257\262o]l-\263,\22Oh\301\321\366\216v\240\17,\245\270NAb\356W\177\362\271\362~{b\307\3\205\216v\324L\324\250{6\f]\324\275\374\255h\346\255\220\376\334O\274\341\7vd\256\333\32k\37\262?C\246\230=\353\242r\347[\227\337\201\213I?4N\366!\335\b5K8Ck7R!\22\242}\210\35\231Jf m\344<x\243\274\71]Co\256\364\64\204\337b\305\311\253y\210#\206\60O\201.k1\264Y~7x0z\351\317\36\272\233\214\1\332\340\\\371\360/\203\61wWy\325\202\237]\n\351\273"
	"\37\272\265MN\310\347\345\344/\345\303m\206\217\300\30\31'\7\247_g\222G\243\234\216\374\273\67\214R\245?\323\247\32\353\375\312j\241\226\6c5\262\360\361C\35\357,x\212\306\251\252|\354C5i\37y\6{\340\232\315_U\2\"\33\256\6\266\274\b\316]\277^\211\310\304\305|dcIv\367D\231\260'\4\256E\302(?-}\205\250\f\343u\32\327;\274\336\317\vAjS\211\33\316\335\370]\254&\16\344\20f\325\363\347y\357\24I\310}'\221a\322\321\312p\263\220l\201$\370D\310\31\366\233\240%\270\315\376\254\374K\360\332\247\64A\301\207\202\224\"\311\220\255\307\277\245]\20J\374\263\353)\367\322y<\303\6d\17|\272f[\300{\217\220\267L\313[\304\37a\27\354\">\334\345\301\343\366\362\331\307\21\311;\355\333U\336v\230m\350\30\202\235\240p\30\305_\23\2\n\207H\r\314\356sSh8\356)\263\223\206\236-\b59f\354^w\235V\223&\207\33gO\324\251\264=\20n\233\250*u\235.',\253\22ic\f\35\71\63 \267:\333\311\275\v\362\32\366\4K\37?Q\254!\265 X\\sp\f\363\265\245\243\257\365\r\32\241\216\7\367\253\344f\202}\305\220TY\250\62A\261\\\210\220\330\362~\203\v\303\16/b\332\27\327\322\36\215D\343\276S\241\177\247\312\20\234\256\241e=/\355{\\\16\n\202i\360\60\264\254\63x\4f4'\246\16\221\347M6*\222\360S\203\242\212\64\323,\221\64_\365\225\224Y#\231\367\6^\212V\311\34[6\34\226g\271k\345Y\224,b\306P\233W\305Q\227\310(\f\363\340\b-Tx\321)\tYG\325J\246\r=\216 \177\200\372\233\5{\205l\235\204\333\341\366I\222\303\354[\\a\330b\364\373J\347\311\222\262q\\\35G\263r^\223\237\227\177\225\217=\360\32\214>\b\243\257= \37\223\177uW\317\376\32\177\376]\367\23\364B\20\65~\1\21\361\237\217\177\360\242|\367A\350\207\376\203r=\214\37\224\277\222\277:hO\330\23\322\6\31\234\33\234\vR\332\204\337\250\301\254\70\375\234L\356\314\347\341\23\360\211\347e+\31\361\177\332\347\227\367\353\332\327\364\247Z\206~\7\220&:+\203\26\347\200\3A\253\375\347r'\t\23\312\213\205\320\277\251\326H\361\320\377\302\f\325%(\215)\24\273Zg\326\22\36\t\355\304\340\266\307\355wq1Q\17\307#\337\212/\22,U;0\223\27\234\356\231\65\26\345\205*\224\302\336;\376\0\313\357\203\345\177p\277(\373\355\211"
	"\340\\Zg\241M\255=\374 \343C\36\334\265\263\267f\212E\r\303\331\216\270\332\350;\222\n\274M\226_\2\317\331\16\243\262\240\354\361y\347n\314\247\26R/\274\273R\322\240\246t\344\262\61\250(\215N!\347m\32\21\224-\210\255\33\321[c\26\322{\315\65x\351\337\264i|\4FG\306\327\255+\273\366\303\262\300\305\365(^+8\310G\21\16\210\325\26K\260,\25\215\365\305\b\243J\"\355CU\260rrd\323]b\343V\306\ti\206\330\313\320e\260\351\22\357\375\31\351\257\33\347\4F\357)\363rB\303\70V\23\343\355\235\230\314 \250I&4\315\351\26\"\343F\300\370H\5K/=!\276,\203\217F\262B\16\336\270\254\340\207\231\322\326:i1\36\315G\202*\275\356d\302t\341\304\3e\366\211\212\247\211\300\26rKJBt\225\205\376~\206\306\354\tA\330\350\371\310\70\266/P\301\372{\31\23\313\313>\244\374\3d\23\224\222\352\362\333\317e\321}\331+\4R\313\65\70\2\361\206Q^yAI\261\300\346\7\323)\vHg\331Z@5@=\373(\224>\243&0\212e\257*\nH\343\376\"\305\230\3\365\366\353m\266'\f\201\200\263\351\222\331ky\257nZ\27n\205\246\235m\243M\305\330P\247\374P\225\234A\"\267\367\32\201\332\203\344\222\251\330\23\4\66\70\327;\237\325\206em\344\27Q\206\244;z\224s\227\313.\332\311\f\367\362pj5\t\36\257[\240\352\216\305@\354\251z\30<\222\62I\v\245\204.\321\331>\\v\211\350*\255\337\326r\326\264F\23D)9J$\365\333H\352\235\273\205\200/B\213\274\375\370\221q\222\71)\345\275\277AZ\313W\301c\330\276Rp`\257\316\235\360\327$\357\204\217~\234\70\315\323\257\334%\231\331[I\227\65^\362\337\270?=\270\236\265\264\275cU\237\66\64Cd\306\335\237\67\215dF\6\332\26$\332\6\360\206\244\236A\21\252\253\363\315M\3m\355\355mT\nhYV\337\21\213\346\23\357(\336\30h\f\340E\206YT\320L8N\331\320{\325c\211\325&/N\254\326\234\235\273C\213\205t\235-\223\6\205\206;\36\314\30^\303\262L\275e;\326\224\252\230\230B2\353\35\324\237\r3\266'\252\272\313\34\20\242u\322\367\276\21\234n\242\61m\243\253\211m\370\261#\330\204hf\f\245\255\360\337UCP6\274\23\361\314W\234$\374\212\254\205Pb\26\65\373\63\210\362Ma<\367\227\245ras\200\311P~,\21\266\16tg\311^\221\27\370\217\233\237L\20\265\362\252\37\217\27\307"
	"\223\67!\337b\334\22]'#]%\367\227(c\253\33}\v\361\351C\2\335\v\212\302\316P\t;\5\67\220\236+\7\65\3\67L\t\331\332\313~\211\374,\321\31\257zY3{\261o\330D\355Wm\337\344M\311\272\211${\242\354\206\261\335\71`\344-p\205\274n\22\272\240kR^\207\371\315\217\234\215\345Nm#\324w\306\265\255\210\213\362\225\371d\223K!\353\376\354\225G\344$\272\276{\345o\345c\217\274\362\312\276_9~\271\323\276\"\370;\4\360\277N\322\210\67*gY\312\71\313|\360\341ry\373\313\217>\372\262\274\35\336I\357\310\334\214\274\7\316\222\255\262\25\257\367(\274\262\300<\36[\237\233\325\267Q4\233\244j\244\4\354\315 ]\345x\366\326\320;\206\374\60\334\26\235\327pVco\b\246\235\256\340\240\235`\367-\260\0\24*\17A\177\62\305\64\240\22&X\347\243\355\272s\320\303ix\16\251\332E\21\361;\337\241hH[\354\216k{\333\272q\343V\262:$\216\314\16\237)\231\356B\270[(\377\321\365\317\26\341M\35\332\203\315\220Z\234\300h\bg\204\320 \272>\215\223\312\200-\204\252\212\330\331\316\b\310\342\5Y9\341\326q;\354\371\342^l'\357\254;\223YO\307|\330R%\221t\205\300\345\351\302\376\37{\311\344\377y\246\323\21\213g\343\61\7\373\331y\36\351`\325EyRy?\271\365\312\314\204{@)\212\231\270\60\333\70\321\320\223\23\266n\330\202S\221\327\247\33\374p\334\71 Dm\302!\204\31\347\320 \334\203\252O\1\312\21r\337H#\324Yh.K!\33\34\365C\241`QR\340taR*\204\273\226M7\257r\2\252\374\251\257l\251>\225p{\334q\324\341\345\225\331\5;\205\263!\233@]h\213v$|,\376\61K\363s}\324jL\345\262\35\330\266\262\63\272\35xsJ\374\362\203\37\374\245H}\352_\377\365S\306\275\263=\354\34n6\277\64\356\315\274\275=\314\373Ia\23\341\24\200\376\303\350\367\61\235\310\177\f2d\5H\277z\263_\264\277F\211}\260\255X,R\310\304\67\313\66\364/\312\326\265\330\366c\273p3/\304\325\333\344d\260\315\376\32\361N\272\350\f\342\272EV7a\217\1\71Ac^\3u\355o\\\1\236=P\336\217\301\200\304L\336\332\36\60>P\33\306\35\227\353\344_\354s\207I\344(\360\331\227\364M/\334\2-\301\4\342\275\26+\214=\356S\325\36f\22_\360\37%ls\273O\361<\302\341\330}\33\357\373i\326\331:\237\255k\246f\215qW\312P?2!\b\233~m\26j\212"
	"\205\335\314\220F\276\b&\32u\360\306\203\7o\204\64]\313?\201s\236\201\364\63p\216\374\371\63r\362\31\371sw\255\242[(\275\344\237\24\17\336('\303\37\311\202\261\32\177\315\62u\16\360\314\363M\244\261\232Z\335\343<\33b\251\323\243\21_\223\234\351\70\35\372\22\307\35\227\300\327\277l\334\330\222\333\274y\307\216\315\233s\336\360q\211<=\307\313\266\v\203\261\v[\336\261cs~\363\216w\350^m\32\355o\255\25A\fV\213\235\200\34x-@o\366\nU\211\1\6\374\360\316\71@><\17\27\323_\365\226\364\16\277\34D\177\341)?\31\363\365\224\310\236@\335\262\334\212\374[\255\4jG\216\274\25\366\vR~\202\373\5Q\332\212\4e~s\310\335\275h\313\25\317\376\303CB\333\245\340\232\346HBw\272.\37\224/\223\347\341&p?\34<\262\304\271\376\363~\340\256\345^\263\5\272\376\213\254\341\2\320f\277\70\310\71c\7~\346\372A\365&\22\206\255\333\227M\233m\6\356\303\253\371\220\bmX\325%\302\31d_\261\240vRGX\315i\35\244\61\316lW\26\211\367?!Z\270\26\355b\337\337F5:\376$\276\n%\246\235u\246\275-\372\347\337\311\302\363o&\205(\22\312\323\251\365\16\375\213zP\27\220\210\253\373L\30K\325\214\f]TG\310T6d\307\317\245\240\363\tl\257\36\267d5\1*\262\216%>\353\235_\374\327\261\67/\356g\226\224\346\301\206\332\32\231\332\26g\202\367\222,\353\22\331\210\325Dw\267\316\22_\237\220\344N\23\225\214d\241\374\240\67l\244$F/\205$\207z\261\322\352\243Q\25\377g\257xXN\301\211\17Sd&\307\f'>\364\20\234h\363\340\7[9`\255Fow\237%\350\267\35\232A=\366\313]\35\332f\36\221\263]\243\236\21\276KPNW\240\234H\277\271\242\203+\212Eo\n3\356\236b\255\235.\255\267S\217\267\3\37\260T+6*_\331A\26\212/\323B3\364(O\27\253\201}\222a\266@\267z\203\275\24\222HKd!\274s\327\342\334\26\377 \r\351|\365\226`9\344\307#\213\211\7\344<^\341\3\343j\f\343nL%v\207\213E\334\326R1_\304n\352\227\376<\373y\315\343\241=%\270\30\25\61\70\67\234\341\232\360\226X\307W\340\65\322\304\20\264{I\235J\226\356\64\221\224\336W\253\240\362[\204\314\304\305g9z\217\254\253\16\5\275\nW0\322@s\337\305X\335/2\243\r\325x\366TB\255x\346\270\216=\241\36\256W\273\325\204>\216/#`\320V\323\3\277\32P"
	"\340\301\306\363'\352\202\225;\33\17\240\230W\216\341\321\207y\356\363\346\232\311\17\311\261~\372#\377\211[P5C w\234\215\355\215\303\272\236m\365(`\305LX\363\1]y\324\217\327\203\333Yz\371S\227\274T\252\1\27Y#\v?\370\1\214V\340}\202\341-\251\241-L9;t\312\371z:U\314\345k\rx\257\315HG-W\343\230\247\371_T\213E\247\n\257\203~)\205\255Z\260\303\344KBxx\332\226\340\265[\313j\340Y\34\bTS)f\206\203z\370_G\7\23f1\370\252\23\67}G/\30\245o\351\245j\371\350y<\vl#\234Y\304\231\342\220Qy9\37x\366Yy\363KO\333\316\62\347\271\362S\366\373\202\37\70\307\227\227\310\233\61h\27\356\220\37\0\357\37\365\70\v\205\37\372a\356\21\237\252gv\324\303'\342\315C\tG\30\341\r]tY<\314\202\363\rgyC\27\265gV\243\3%\36\352\307z\341\314\33\365\211{@\244\216\236\301\20\334\310j\35\214\231\23\271\310\32\316V\303\261\334\234\60\366\262:\7_8:\30\21\322\17\255\312\246lm\255\307\262`\302\211>\254\24\71\30\253\200\262\34\rk\36\347\242q#\33\65\251\272\202\324+\330V\3l\236\20\212$\r\212zdtf<\315\274E\325\264\216<[^\210\223X2\244.\212\27\335w\263\7\314\265\61\265\226\5`,%\270\337\303\313Gx\355\61j\355R`\236w!\t\212S\372A\310\37\373\244\303W\"-3\232\257\371\32\203\346\r\261\b{\200\347\210\212\r=\257\367.\364\206u<\214u\207cZ\214\20\275\200r\b\7\270\36D\214y-\252&Q\251'\271\223N\227}\256\61\266\265\317E\21}^\317s\27\260\214B\37\302\36\304\234\360\325y\220\352\304\17f\f\327\341}\332\34\377E\256\67}\207\236\243\263\234h\272\306\332\25\257\233\246\201\66\216\260\271\6\277\343\275\311TGj\262\240\fCM\7\325.\224\276b\16\326\234.\372V\35d\232\3o\323I$\34\346\215>\246\331<2\304\333t,i\342\215\240g\353\t-a)\314\301\262\375\33\245\63\245f<\207\212\364\327\277\66\345\332!\2\334\265\270\217|^q\356\311\353\353\2\304D3\316\203m\306~7\33\313\232M\fW\311A\353z\207\225\252Zql\256\335\337K\226\335T\16l\34\207\366\64\337\373\332\263{-l\225\270\373\35}Y\373|\350x\365\352\253_\205\16\371Gz\247>\346\323O\223\265<\375\264\332;}\366\264C\347G\355\35\212,:\340\332\223\322\202\353\243\216\32\323\216P\231\227T\217\363\313\345\335CH\340}k"
	"\177\373!\276\203Uk\177\33\364\300'\246\361\34\312\66\371]|[\35\361\316Y\322=\304d\nIw$5Q\272\303\271\213\271p\316-_\300L\365{V\255O\356\320]\210\6\323\322\212\177\67\246\246ZMg\327\327\317N\217\26f\350\357\337\30\314\b\371\16\355\367\33\201\255\372\177\23n\250\326\207\366\324C\256\217\3K\253\32\324\220j\35\17\f\340ZWJ_\251\3m\372<\222E\253\216y\341\204\326^\241\4pleR\253\243\235\61\256\65\317^&U\327\60i\350\65\220\322\350\222L\333\232w\r\365\330\324\374\353\32*\244\251UI\203 \232\24\300L\245\237\336\253\272\367\330^\223\7\261\247n\236)a\177R\223[\370\71\325\245\64\306&\372\360\343\tx\254.\237'\256;\227\320\65\303B\311\350s\217\252\204v\34]I\227;\235\3\352\350\243\243\346\211h\3\64\207\70\361(\246\257T\234\66\235*^\313\352\331t\16\v\367\353p\372\267\306\233\347\35|Cxi&\222j0\25\251\247C\253\270\71\34\261\35\203\fy\235\322\363\232!I\260\315 %\262Q\351\274\201\337\233b\276O?\32\276\353\234vS\31\24\r\227\335T\22\366i\206\317\66f\342\264\7'\35\215\64\264I6\25G0Fv\331\\\30\336\67\310FC\334h\353$\207\264\365\226\243\220\304\242&\225BS\211|\256\266b8\202z4\250\36x\257\364\\\246\333ZA\367l\365\t\264\363H\345l\r\242\347IIGu0\36\63\246\342N\216\274C8+Dt\330qP\3\v\302G\330\250AHO\302\251\271\61\63g\n\331\211\320K\254[\247\247\347\372\16\322j\210./P\357\252\66\341Y\320\251\64[kR\205$\33\26-\260\67\337p\212)\6V\277\263M\327+Jz5s\202\201\325m\331~]\253(y\221m\341\335b\356f\223\311\316}r\340\62v\32\245#\235\37P\345t\271\263\331\61\202\206\270[`n\334W\260\343\220\377\363\377\217\334\304\35\301\211\322I\225\250\70\67\353\366G\224\357\310\34\t}X\373\227\276\322\204\0W\341\327\347\7\216\263z\315\nj\356s\33\334m\236<\22\5\252\216\237]\337\4\277\256\271X\366\372\374\2\325\\\220\326\65\227>\303\220\16}\260\256\273\214\365\213A\255\347\315\60\227\207u\27\257=F\301\326u\27\22\256\353.\365\3{B\211\251Rwiy\314\327\30B\211\244\251\356\62\316U\b\241h\312j\31.`\371\325\317\371=\235\30\206\16*\25\315\365\245\222\35}x\346\320\64\227\353`\321@x\"\340\262\367?\271\346'\260l\360\351\232#C\316W\313"
	"\372\260\63\313r\343\306\307;\257\177\357\306I\246A\237\321\230\242\n\246\361\351\205\372\f\276\346\64\3\274\323\210\0\257;\332\0\235U\317o\352,\325\16\376\334'\35\330\226\233\237v\220?\342\255n~\350\301\371\61\355\347\337\36o\201u\346\r\342\355\231\33\257\243m\270\71\352\242\322\276\346\250\275\63\215\270\257mtJ\327js\342\257\337\351#\311\340:c\337\233\223\343\306\f\5\250\372\f\265\17\251\271)\n-\350\210\273\301\301\277\71\tC\241\275\71a\315\246m\224gF\372\377\244\340\377\353\201M\223\272\17\64O\245\321*\377F\317\275)k8\211\316t\250\344 \5qU\240\205\5\334r\250\26p\375\200\205\240\265\263\267\277{\236\374\350\3\370n\267dz\321H\237\70\177\362\335+\324\315c\202\23\201\356Hp\257}\1\221\332g\357k\357Uf*\236\244;bE\373\t>\27\302\376\250Cw\31\32\234\16\321'\34/3\317\210\250\60\62\373\303\372\243\"G\rs\v\253\372\273\336\30\314\332:\255\1X{\205\322c\350\67\1W\202\316\322z\320:\207\245y^}\235\326\220\352>R\211\267\231\260U8)=]\17\231\317+i9t\351\b~\244S)Z \301\63\215N\247\350\240=\322\344\214\212>\33e\324sF\246I\365\\u\304\206\32\244\353\71=\270\276\306\236P\271\246:\37\5\351\372Z\316\217\316\343#\241,+\302\23\312\352\304\252\254\216\314\31\v-\330\327\210\61\35\214om\302\30Ob7\376\37\307\364\0,\331\25\204q\274\303\365\336\231h\315\330\276\17k\214\326\272\373\356l\254\342+\307\30\307N\212\271\245\330Z\243\20\253\20\333\266\261\356/\377:\203_\235\352\323\325\307\370\345^f\3\366,\332\301\26\373\333\330\355?b\217\377\202S\374qLu\bV\265\17\236\246M\230\371]\274\253h\367|\314\357>\26\17\366\215v\234\215\366\255\30\373m\330\355u\234\342\227a\252\4O\323\16\314\374\3;\311\"\377\1\363\376%\36\254\310N\261\330\206`\267\326a\217\336\305)\272\26O\263\261\364E\252`N\313\60\257\243q\\\360`\177\27O\324O8G{c\301\377\305\242\nX\322\1X\321\0\234o{\342bE\270D\5\\\352\237\342\62\215\307\345\376\7\256\b\365\23\337\205}\376-\246*`\325\337\307UJ\360\64\377\25O\17\355\373\203\17\250\203\17\352||(\264\37V\206O)\301\247\25\343\352\20_\243{q\255\36\305\365\272\20\67\350\65\334\250\2n\322s\270Y\333\254"
	"\233\365N\300\274&\341\b-\302qz\37\17\366\v\361\30\215\300\23\365\6\226\324\301\371\372\3W\350!Lt%\256\f\361>]\217\247\5\317\325\205x\241Vc\315_\305\272?\202\r\377\1\233\241\335\362\255\330\366/\260\343o\342\26m\266\36\213\364\22\346,\207y\275\202\343\354\2<X\207\340\61\272\23\347h5\226\364(r3p\251^\303\25\372\21\373\364\b\236\246\325X\323\31XW?6\202M%\330\322\371\330\326\205\330Q\301\246\60n\31s\332\37\363:\nG(\306\203\375\22<\306\267\342\234\320[\322\336\70_?\342R\r\305\345\376-\246\352`M#\260\356?`\303\267bS\21\262^l\7Y\257\225\371\216\266\25\214;\3s\206\306)`\301Fb\321&`I\333\261\242\37q\236\r\304\245!\262\\o\342\212\220\263\322z\261\317\272\60\265AX\325O\270*DN\v\325N\267\211\364\215V?\36\254\303\60\326\205\330\253Gp\212\62\254)\306\272\246cC\5l*\301V\210\264u\6v\24c\306J\253\66B\253q\264\nx\260\372\221\323\301X\t\366\206\366\224\20\257\351J\254\207xC\35l\352Fl\351^l\207\314\216\310\t\225O\263\310Fb\336FY\315\272\375U\354\321\0\234\342\67b\252\205XU\1\63\177\326\352\344\334\203=\212pJ\210\244\32\200U\305\230\371\323\326\60\352`\217\377\201SB;U\214\324\301\214\23iZ\267\6`\217\216\303)!\222j:\222\203\31\365[\324\371\0\31\v\251\203\314\7\253J0\243\267M\316V\244\16N\361/0U\202\324\301\214\273\221\331\b]\210\7\373V<F\3\220\373\203\334\37\254\7\271?\330taK\21\266\65\0;\254\302l\370\377\205\217\65\264\325J\24@w\4wo\220S\341\311\272I\360\n\247{\rNu\355<\315\315\274\65\271O{\264_\364%\25=}\211K_\242\35\322\341\263\6\377\360'\266\63Gf\37n\22\0\0G\271\346\71`\21\317<\207\304|\360\34\261#\270\340\71fyp\303\363\34\66\4\357<\317eYX\20\21\304\v\200+\340\71`-\367=\207\314\347\215\347\210\63A\350\71F\202K\236\347p \270\345y.\33\303U\234b\206q\224AZtP\204\255t\330\206p\202\342\217h\215\220 \234g\202\312\345\30*fi\261\205\22e\226\24!\247AF\356\370\20%%\202e\204!\206\351\273\36\326\365R,\223(]R853\256\203\255\216\312\326\316\66\71Q\370_\255%\221\363\23\225\234\60\325lkK\251\263\251\344\215,O\345PY\212\35\31\32\356\327b\265V;\251\335\24/l\350a\350\242X*\214knz\246\253\266\62\320"
	"\306P\322\205\266)\273p\34CE\337}-C(\342\334\33\b\7\220\277\264\24|\33\237\265\207\204\214\304\317^\300qS\365\217\33;\244\222\247\r9 ?)\310\327\203\345\200\354I\262\344\313\60\5\377{\6\277W\303\31\227V3\342\364\205\214\224\275\b\3\30&Qz\264]\206\220\223\263\23\361j\2g\324\326#\246\222,\335+\3fR{m\265\222\347;\345\213\214\374M\346\277T\234\t@\4\0\237\266p\235\377Z\201\313X\306q\226}\372\304\62 \0\270\263\316v\334\367\341\340\23\200\273K_\276\372\f\357\327D\333";

const unsigned char* dbplogopng = (const unsigned char*)"\211PNG\r\n\32\n\0\0\0\rIHDR\0\0\1\0\0\0\1\0\b\2\0\0\0\323\20?1\0\0\61\344IDATx\1\354]\205\177\344F\322\65\r3\263\332\270\314\273^fffffffffN\262\314La\274\273\357\230\231\357\217\370^\300m\331\361\214g<\245\35e\267\337\257\16\222\334\311+\253\237T]]\357U\32\23\20x\213!\b  \b   \b   \b   \b   \b   \b   \b   \b   \b   \b   \b   \b\360\35\352\207B\315\2\1\265E\243`\260v(\224\37\211\60Ib)\204\224\223\27\251V9TX=\320\262\226\277c]_\367\372\336><\352y{\343\357\324\366w\252\21hU%\330(?\\3[\312c\22\23\370!\21`\237\301\360*=]\235\361\62=\375^f\346\71\255v\247\321\270\300f\33\342v\203\30\331\312P\"7R\271F\240M#\367\260\326\216\71\235-\233z\31\17\17\324\275;Lso\204\346Q\374\61\\\363`\210\366F_\303\351\356\246=\35\254\253[:f4\364\f\255\351o\17nP\23C\252Z9\322\272Y``O\357\264Q\256e3\34\333\226Y\17o0\237\337e\274r\320p\373\270\376\356I=\342\366\t\375\365#\6\374\235s\273L\307\267\230\366\256\266l\\h[2\315\61y\204kHoo\307\326\201\272\265\302\71\71\312SV\20\200\226\22\273\214\306\61Ng\275P(\271%\224]-\330\254\211kL'\353\272\376\372\363X\273\t\255\365\4\211\361p\260\366zO\323\201v\266\245\215\335#\360=\301\267\202\305\215\354l\251q\203\320\210~\236\65s\355gv\232\236_\322\376\341e\306\177\277H\373\337\227\4\361\367\217\323~t'\353\326q\375\376\265\226y\23\235}\272\370j\327\b3\360U\20@\375d8\251\323\215v:+#S\212\33y\221\252\205\236A\235\254k\7\351\256\214\320<\304\352LI\f\323\334\355e<\324\332>\17d`e\241j\225\310\240\236\336M\213lwN\350c/w\362\300\317\372\351\203\314\313\373\215\313g\332\273\265\367\347\345J\202\0\252\216\7\31\31K\254\326Z\341\60\213\216\234H\245\206\236\301\335\314;\207i\356c\375\245<\206j\356t\264\256\256\355\357\214\17\221\374M\217\264d\355<\333\223\363\272\177|\202\265\250\212\370\323\373\351W"
	"\17\33\346Or6\252\37\22\4Po<\312\310\30\344v\263R\220X\265`\363\366\266eC\264\267\260\354\324\20\203tW\233\71'\342C$\377S\342E\213\4\375\377\356gb\301\251\66\376\363y\332\253w\264+g\331\353\327\t\t\2\250\356#0\336\351\314\221$\371\322\257\343\353\322\303\264\27\371\267J\226\376\20\355\315\346\316)\370\26\261\"T\253\22Y4\305\361\361\65\215\362\31\16e\374\373\263\264\233\307\364#\372{\260\201\26\4H}\34\324\353Kl\210%\206\322$2l\365,}\374I:[6\26\204k\263\"\24\326\r\355Zi\375\363\7\351XO?\334\370\361\335\254\271\23\234\5\371\222 @j\342Ez\372\f\273]^\30\255\22*\354j\336\256\236\245\217\30\254\275V\337\333\217\227UjU\17\357^e\371\373\307\251_\372T\361\213G\231\263\307;_\367^Y\20\340~FFO\257\267x\7)\345\242\356\216\352\n\326\234z\242\267\361X\345P}\276\307E\235\361w\317\63\260h\336\274\370\354\206f@\17\357k\252\237\n\2\274\247\321\64\r\4\370]\240\242\337\327p\22\vNU\321\325\274-\267(\343o\324 \364\360\214\216\347\372od\374\347\213\64\34\267U\257\32\21\4P6\316\350t5y\321SbM\\\243\325\366\342Gt\264\256\315\226r\330\67\30\71\300\363\307W<\347y\303\3\265\254\236\235|\202\0J\305\t\235\256j$RT\335\317\307\71.u\306O\20\330\362\262\357V\277\264b\226\375\337\237ce\274E\361\317O\323P\335\302\275\v\2\320\257\376*E\253\37\r6\350\330\301jS[\240\345\241\250\323A\332\262\330\252\376\264G\241\343\344}k-9\331\222 \200\"\357\376J\241z\375\365\347T\270\372\7\350/\201\231\354\33\254\235g\177;W?\347\300\351\355\246\\\222\263\2A\200\263Z-_\375U\202\r\261\316T\270\372\207k\356\327\362\267g\337`\354`\367\177x\346\363\26\307\311m&\224\277\4\1\222\212+YY\274\325\247R\250\356@\335;*\\\375\210\266\366E\354\33\240y\363\333]\257\b|\7\266,\261\n\2T<\356dfB\6P\224\367W\357g8\253\316\325\217\366\322\334H\25\306\0\351\346Q\375\353l\321\371\331\303\314G\347t\227\366\32\217l2\357Ym\331\272"
	"\304\272~\201m\305L;t\2\210\325s\355X\202\350v>\277\333x\353\230\376\223k\32\364\267\275\346\366\322\361C\334\202\0\25\211\247\351\351\355\374~~\324\325\303\264/\205\375\233P\272\240\264\217\327|s\347dHg\352\372z\326\362w\250\21h]5\330\4\212\60\236\372\17\357\347Qzy\375\346Y\306\205=\306\271\23\235\35[\373+W\212\260\204!\325\251\31F\353\377\342i\16\244\351_\335\316R\372\17\214\357a\223\302\304[\350\204\"l\250\313\305\353\375P\223\274\336\226\375\373=\215\7\321\262\337\300\333\37\353\33e\315\70\327\326\213\313Z\205\226\21\32(\316\356\64\r\354\341\245\336YJhu\236\63\301\t\355\201r\373\26\\<\233I\202\0\t\254~\310 Y\21\240by=\365~H\267:Z\327\324\363\366\202H\222%\16\64\66+\361\66\375\353\207\351\20=\342\265\35C\276\214\312\30T\235P*7t\17m\352\32\207\317TK\307\314V\216Y-\234\323\352\372z\260\370\320\244\60\270c\271\365\317\357\247\247\70\21\22\4\70`0\360.\267\312\241\6\350%V\272a\23\371U\3o?.V\254\30\366\256\261\220\257\233\253\207\fe\210Q\244l\250\311p\n\16\272\366\61\234D\206\26\273<\5J\263\270\1U\344\301\365f\264=\323\336\v\264\227\371y\322\33K\0t\344\67\f\6\251\242 \22\341O\272\247i\277\242K\277\213e3\227&&\3|\342\321!Ly\244\372I\32\372\215\31+\241s\250\31h\333\336\266\34{\356\304\366\60\332\333\211\336c\257\316>l\257i\311<c\214\353\215%\300\0\b\262\24@\23\367h%\273\65\217`\27[:5\225$t\332\315\265\331\220\203%\344\313\322\260~\210\60\207\206Z\0\246\17%t\16\276.\311\350\34\6\350/\243\214\306\22Aa\275\320\27\267()\375\301{\232\4Z$\4\1PZ\201\321\210BU\35$\312rI.\0MY\177\217\347\230^\377\262h\37\62\n\273\360\270\61\270\227\227j\241\374\353\323\64\70\227\310\64\315\5\35\254\253\222\337\5u3\357Ht\371\341L\343\327O3\b?\2]\332\371\5\1\342\203\304:\330V*\261\372\341\203\202\16j&\3\366\33C\335\356w5\232\357K\215\221\217\261\370\200t\205j\225\240\205N\356"
	"d\321\313x\204*\337\203/\vK\20c\6\271\tw\366\330d\v\2\304\205\252\301\306J\330\365\364\60\355\317\vWc2\264\361\373O\353t\321\356\353\210^\37\247\33\27\216\237H\226\310GW5\305r[)\33f\26\264\322\344\202p\35\226\b\320\313\0\63\"*\2|r=\236,H\20@bph#_\375\310\1r\244\374bC8I\232o\263=/\257 ;2\276Dh\347\n+\311\22\271q\324\300\257\t9%y\375\267\223e\3K\20\20=\222ew\237\245\325\251\25\26\4(\7\70^\305\353\237\274Q\31\22\202\342b_8|\234\277\370c\306\255\314\314x\354\267\316\355\62R\211\315\371;\22\306\243\344\277\7\\\20'\6\t\356\4(\367\367\375\273{\5\1\312\1|\243\250\363\376\vp\272-~\242\301\340\325\254\254\370\357n6*B\345\341\376i\232\26 \bh\32\324\r\361/a'\353z\362/aw\363\356\204\322\20t\366\303\240\216\212\0\370\236\b\2\304BA\270\26\255\312\21W\253\36h\305\257\217*'z\354\22\325\340WCGjL<\277H\226(\317\32[\274D\320\210Anh\207\264\n\365_\226\b\340\263\vc,\222\230:\312%\b\20\v0\220\242}\336\270 \277x\335P\350F\"\357~\36\260`a1q\357\24Y\23\350\203\63:&\3\64\226\n\350\66\67\60\65B\20@\312F\272B\370\244\373\32N\361\6\207<I:\31\63\357\217\275\23\310\217\271\23@\277\61\241\373Z\323\206A~e\244\354xg\223\237\204\360s1\25A\20\0\242*\302\207\215Ka\214\5\277\70j>\311\334#\216\311Xtl^l#<4\335.\257\227K\254\267\361(\371G\240\211k,S\33\4\1\320\350B\370\214\321;\300w{M\202\301g\311\335#~],:F\r\360\20\22\340\367/2`\36\312/\216\3,\5\216D\366\61uA\20@\312\201\177\62\341\63\256\347\355\311\257\275\303hL^\240S#\34\216\321D\371OR[\363\245\323\35\262\363\340jHZ\250\65\17\367pY\246\36\b\2@cE\230\377@;\17\35\31\373\6\350hxAq\233#b\36\212a0\21!\1~\376\60\263RA\361G\240\213e\v\371G\0\303\316\230z \b\320\332>\227\360\351B\21R\234Y\371|$\267\211\317\b\213\216\361C)\333f\20\213\247:\344\252 \5\204\374\v\231z \b\0m\7\341\366\267j\260)\277r\7\"\2\334\315\314\314\215\336\32\224\227'}u'\213"
	"\326{\271J%\356\5V\3I\v\371\351\70S\t\4\1\320\374Lx\354\337O\177V~\330\331\25\4 \322j\266\200/otL\34F\374\21\300l<Y-\350\b\271{;\227;\247\30\202\0\320\263\222\273\364p\364\366x\250\356t\254\323\31\273w\22\2p\332)]\350\214 O\21y_\20\316\335\231\32 \b\320\306\276\220t{\327\267\204Z\305\355\246\272\323\265f3\213\t\254WB\21\t\342\330fs\321;\242'\371\66\240\246\277\35S\3\4\1P\263W\356\305\206\327\66\241Ki\371\233\231\256\276\277\177LF\0\f\215\304h\231o\215\361\260\267Q\256\20\204J.\241\223\241 @\2@\275\22\302m\252\207\n\373\304RrGt\362P\335\351\355\314LHd\342\21RA\331H\305\201\1h!\6\244l\332s\22\204\\#\6\341\313\237^\245?\273\250=\274\321\f\201[\247\66~\356\343\240,\4\1\340}B\363n\343\342\327\222Xa\261P\335)\216\223\271Sol`\224\",}H\b0e\344w\347\17\250\333\320\22\240\231kB\214~>|\307\236^\320ad7\232\370\371\241\4=\4\1\320\357\245hy{\273\321Hh\332\25\277P\270K[?\6\257'O\0\314\27+RJ\254Q\256U\366\332aC,\177\256\217\322\61 u\301d\7\375\320lA\200:\276n\224m^\356\321\254$N\361&P\212\300\251\2\213\33\65\253\207/\355\63\242\66JB\0\230\275\321\22\240\245s:+\302\345}\306\70\35y\361Y\300!\35\366\f\214\4\202\0(\332\20>T\320\251\224\325\317M\256\1\240\b>\240\62nHh\225K\346S0y\304w)PS\327X\352/\300\344\nwt\243\367\t\234\351\333\325\227\254\316]\20\240\320\63\220\360\241BR\314d\300`%\336\7J\22}\321\27\235\70\340\344\f\277\223\212MJ\355\327\355\273oNC\317\20\345\232\242A\200\n;^\341\4\220\304\265W\20\200\240\6\232WR\352\321*\20xIJ\200AI\334l\325\312\221ES\35\60%O\310)\210\353c``JK\0\60\212\25\341\275\3\206d\362\264O\257k0\22\223\376k \b\220\240\17\346\255R\36\267C\210N\301x\364\303\27 9\240\334\16\347\303\363\273\214\260@\214\307&\21\345H%\316\313\21r\301\320\255\343\372\344]\275\356\237\326\265j\32d\tB\354\1\372\320\35\2\274\313\337Ar!\30\361\36\200\b\250-b"
	"\240\30FL\377\374Qf\264\215\362\207W\212\315\244\32x\6\320\22@n\232\373\344\202\216h\224A\332\312Y\366\324L\211\24U \210\200\225v\201\357\210*\20=\244\226M\202\63\307:A\206\217\257i\376%s'?\272\251\270\371\242\221{\4m/\20\237m\3||UCh\3\nuD\335\70=\260\4\1\340\372Mh~X\312\362\26&(\264\303;`+\304\24\6\276\f\355[\5\260\263\334\270\310\206\62\213\314\62c\22u7h6\267w\377\305cJ?t\4\n_m[\4\4\1\312G\225P!\325Ip\27\363V&\3\26+\355\16\30V\212\334#\350\365\3]\256\304\232i^\244*\210\374\375c\372\331\60\277\177\231\321\275\203_\20\240\34`\304\"\225\30\240\203u5\223\1\"F\332\374\347\36\357\5J\5\272\232\267\23\22\0\26\4\362\371H\362M\b\255\300\37_3A\200r\354\200`\\\254D\37\304\26\223\211\226\0g\320\r\232*H\f#\362\25\352\204\33$\237o@\35\30\66S\257vX\20 \266\36\362\4\311Cm\341\234*\337\0\334\"\335\0 \326C\17\220\"\340;I\250\212D\316Y-\330\234_|\345l\273\242\303R\261'\216\325k-\b\0\3@\362\267Z[\277\237v\3\200\230\350p\260\24\241\266\277\23\351\254\200\33\334\65\3@\243\233\322\23\263\321b-\b\20\25-\35\63h\274\200|=\371\65\27Z\255\344\363[A*\226\"\300\347\202\220\0\230\373\315\257\\\275j\204wn+\27\277}\236\201\37\304\242@h\202{\221<\327j\301\246<\377\271B\332\3\207x\220\221\1\207\320Tm\0z\221\212\342\61%\255x\3\320\323\213y\356J\23\0\261v\236M\20\240l`\324\63\262\322\344\235\320\371\214\353\316>\37e\376\303\335\21S\0\376\373\271O\270\1\200\361:\223\1\335\26#\373{0\237\6\335\316\n\356\206\37d\346\346J\202\0\321J\34\27\222>\6>\311\373 6S\327\177\20\343`\t\221\"4#=\2\353g\340\266\61\245\321\246y\340\312!\203B%Q\\VL\210\211\2\n\271\23\364\"\337\365V\204BO\251W?\216\300\32\204B)\312\177\262\373\31\316\20\22\0\16+\261\177\36\276\6\277y\226\241\4\7\60LM\20\240\24h\334\377P\326@\236\300\276\301\"\352\355/\2\63\305X\212\216\300\320+E\353\32\217\221\71\361\214\6\373\354"
	"\206\206\234\0\217\317\351\4\1\312\6\372\370\61\16\250\302}]h\25\376\316d7\34~\230\221AL\200(\343\"kT\v\243\335\205$\220{\224\335A)\261\36\246\275\270GZ\333\274x\200\323\253\37\337\313\242%\0L\223\320w$\bP6\272\233\366T\354\225&\227\366\255\344\36\20\244\365\237\62gEN\36\356\242Z\31\30\217\7\225\255\262\246\331\374\254\60ntn\343\377\7\251\355\373\337>J/\310\217\b\2\224BR\355\276\350i\341\357\24xw\22\n y,\267XXY@\253&\341\6\261\214\236\31)\247\227\361\60\351X\200\373\225\22\234\225}`\235\205\220\0\240S\225\312\202\0\321O\373\23\235\4\321\321\272\26\253\204\317\276\246\65\200\340^@\205\301`4#D\302\272\341\354q\316\357\275\21\206\215 }\375wE\267l\202h\331\64Hx\217\20\270\345\345\212\24(::XW\305\237\371t\260\256\314\226\371\33\317%\25\177\361\330`6\307\20\67\302\304\234jq@O\310\230$w\314\246\265\202\303o\254\266\257\vK\30\22\27\61'\37\237\337\314bb\17\20\3\325\2-\360\234\342y\226\255\34\263\345\26\210\60kx\241\300\352\177\312_\377\312\317\207\374\317\27i\275\273\370\370\225[8\247\361\373%\223\313\341\67\226\70\336\345z\371\244\343\326\61\275\250\2\225\203n\346\235\345I\231\256\327\367\366c2\264\363\373\225\250\374 PQe11m4\331>\30\361\321U\r7!\314\211\24t3\357\242#\300\303\206\236\241\254B8\267\313Du\203\260\22\22\4(\7\230c\36\355#\200\277\217..\370$3\31\320\240v_\231\325\17G\255r\235@k\327\f\23zA#.\354\61\346\344H\334\66\270\275m\31\356\232\302.\340\62\374\62*f\345\362\353'd\207b\7\327\233\5\1\312\203TFw4\26\1\254a\321\22\\\"\201\224\244\201n\367ceV\377K\334W|\16(\357\35\64\320\26\313\221V\25\344K\374\267\1\327\f\270]$\335(>\262b\17\203\266\n\264d\232C\20 .\277h\344\71h\377\202p\33\353\276\225cf\265`\263R{'\274\233WY,\344\35o<\266\232Lq\36\375\16\350\341%o\236\201Yy\363FAY}\254\22\332\241q\332]\261\325\217>\253\n\274\376qb\265a\201\215\360\326"
	"p\251>]|\202\0\361AB\224}h\230'Ic\234N\271\332\213<\256ee\305/~G-\b\366\200\344]\3\177\371 \35\63\302\340\251(\243A\345&\256\61\275\215\307\22J\212\360?F\233\tK\20\70\6\306\336\227\226\330\230\370\4\365\275 @E!I\315\3\201y6\333\215\322\215\376\364\225\237v\t\n_F\17\364(\324A\371\313\307\231\313g\332KHI$\6\37\r4\364cx\360 \335\225r\311\0\302$T\374A\177\7\32\367\377\360\222\276\31\356\322^\343\233\251\7\300A)\34\b\225\210\341.\327\4\247s\201\315\266\307`\300+\237\60\341\211\221\372\217v\271*\340v\370\350\254N\271Nz(\266Nn5!\327*\355A+\261\202p\355Z\376\216\250\360\240\307\241\265}^;\333\262\366\266\25\337\304rL^C\342\304EB\261\201N$\24a\217l2\343=\255P/\364\360\276\36U\23@\4V\377BY\335\223\347\337H\240\313}\211vh\35\370\347\247\212\213\252\320\245|j\233i\352(\27\272\65\223?QB\271\251u\263\300\254q\316s\273\214\277U\246\377\231\7zK\301^U\23@\304&\223\251\224\355O-\177{x1 \315\300\277c\17\212j\f\274I\340a\1W\251\356\346\335\235-\233\345\3\371\66/\266)M\0\371\v\25v#H\323\327\317\267\215\33\342\356\320*P\255J$\n%$\254<\30\25\302\266\26\315KSG\272\260\265\0\213\236_\324\376\205K\201\225\377\323b\222\276\252E\361\" \"\203\222\270d1\252~\271\315\b\350\256\341\37\7t\271`\310\34\365\352I`\221\375\341e:z\r>\271\256A\340\215\373\343\273Yh?\206\336\367\337\334l4Eq\347\204\272mQD\346\263\316l\346\253\237\267\342\364\323\237\213\247\306\322T6f\242a\275\320/K\232l\212\300~\32\t\233\212\215\261D\336o\263\225*\371\347E\252\366\61\34\217\273\307\370\36\266\241\305\6\206\355\375<\265\20\201\217\317\60\272\275\257 \0}\305\23\205\246\357k\323z\33\217&\352\264,\367Y@\271\6\312\17\261\372\321G=\207\324\17K\20\200\62`\34\324FV\357\347\231O\305|\32\7\350/\311\233\224\340\266\211\332\345[\376\356\237?\211f\365\v\2\320\247=\330\362\312\33\335\270Q{\177\375\371d\344\266\5"
	"\62\275\25\234\301\261\7};W?>\200\70\34d\200 \200\332\2\7j\375=\36y\322\317+\236\311\vP\320u\203\332\221\334[\341\375w\265o\333\352G%\252}K\2KtA\0zo\237\25\26K\31\35\316\22k\354\36E\345\275<P\367\16Z\367\370\265\241\1?\264\301\214\32\345[\222\364\343f\tT\277\202\0\344\71\317\36\243\261i\240\214\327RN\244\22\204\305\264\316\v\30wP\327\327\203\311\60\244\267\227\317\312~#\3\f\307<\277^\235i\232=\5\1\310\2:\311\335Fck\277\277\314\336\346\352\201\26\264S'\344VE\315\235S\344\r\24\350\353\334\276\334\312\325\63oR\300>h\312H\27\367\65\22\4PE<\312\310Xm\261\64\211\242\350E{\17\254\24\251\322\236\30\63\313\362\"\325J9\256\235\336nJ\371\321,U|q+\v\303-I\214\36\4\1\310^\371G\365z\30\271\301\312*\306\260\tTlh\327z\214\362(\27\262q4o\34\304\374\323\37\356Y\1\354}\320\206\204R/U\203\203 \0\301\221\326a\275~\202\303Q7\24\212\255\65\353l\331\224@\306O\224\16\265\263-\301f\243t\335\251Fx\305L;^\242?\240=\356\323\v\272\5\223\35r\23;A\200T.\372\23:\335R\253\25\323\333\371\373>\32\320\266\t\201\71a\316\223\370\247\340b]\f\260\221\312P\36\342\304`\317j\v\272;\325\271\356\321Nw\345\240\1\276]\r\352\204X\252 \b\200\"\346\325\254\254\3\6\3\364\67\243\235N\354k\v\22\231\327\2\v-\244\"m\354\v\220\374\274\326/@iW\213\355UB\r\243\251j:\266\16@\215\365\360\254\16{\345\324\226t~\367\"\343\352a\303\252\71v\220\223`\252\205\n\t0\326\351DQ\\\205\261\314b\201*e\226\335>\311\341@*\337\313\353\205@\21\211M.\235;9\316k!\223\205\261\34\274\242\210F\24'\20\320\373c$\24\213\211\374|\251GG\337\262\31vHU\276\274\235\365/\205\67\315\270>~\n\354-\266,\261\216\33\354n\332\60H\236\334\323\23@\200\312\220\24\16\314M]\343\61\241\3\362\331\241\332\333\344o}\34\v\300\343\266\235m)\274>!P\344f\246\361\3nY\220\274\214\31\344\206\226\345\310F\363\365#\6\24\335\177\365$\3\32\64\274\255\343\317\340"
	"\377\364*\35\"\201\307\347u\227\366\31w\255\264.\232\342\300,\f8\263\343\372\214\0\202\0o\0\244l\250lk\372\333\27z\6\242\220\217\315+6\315=L\373\372\30N\16\320]\306R\306$2|4\260\254\213\342\1\366\25C\265\267\240O\207~\0\v\35\326]\370\266@\214\v\235.\332+p5\246\330\313\24\232F\b\301 B\300\"\356\334\326\337\263\223\17\63\210\320\213\312\3\177\247Sk\177\213\306\301\272\265\303\30\4\226\264\212R\20@@b\330N\300\263\215\7{s\326\225 \300\377\263O\7R\0D!\0\300lR\311$\217,\202\310 \200\257u\36\367\66\207\201\0 \0\b\0\2\200\0 \0\b\0\2\200\0\277\26\21\231YU\335=3\273{w\357}\354\234\203\266\\K\20\206\37\245b\35\237\254\330\266m\257\330\266m[+\266m\336\330\311\211m\247\237\340~\327\354\32\365\236\243\375-\17\367\364\356\352\256\377\257\352\371\351\306\215\33w\357\336MII\271w\357\336\315\233\67/^\274x\364\350Q\236\345\65#G\216l\323\246M\251R\245\262f\315*>i<\0\270a)\36\300\264\270u\353\326\225+W\316\234\71s\340\300\201\215\33\67.X\260`\324\250Q\314\244\312\225+\347\316\235[\322\60\205\n\25\352\321\243\307\252U\253\256]\273\366\355\333\67\23.\37>|8q\342\304\214\31\63\32\66l\230#G\16\361\214\n\25*\334\276}[\271\35\334\205|\371\362I\24\251_\277>s \305\2KF\331\262e\323D\0l\332\264\311D\235\357\337\277\63\4k\327\256\355\335\273w\221\"E$m\300\232=i\322$\202\366\307\217\37\306\65o\337\276e\25h\321\242E\266l\331\304\3\206\r\33\246_6\337.\321\242@\201\2\317\236=3\26\270\316\276}\373\nd\252\0P\206\343\362\345\313$\30\371\363\347\227\324 {\366\354\235;w>u\352\224\303y\257\360\350\321\243q\343\306\305\307\307\213k\326\257_o\300\373i\247\303^w\372\364icg\311\222%\2~\0\374\213/_\276\254[\267\256d\311\222\321\234\372\375\373\367\277\177\377\276\211:\357\336\275\233\66mZLL\214\270\203\304\362\322\245K\306\316\307\217\37I\226\304c\26/^l\354\240\224\30v?\0\254|\375\372u\336\274"
	"yy\362\344\21\217!\33!o6\251\ny\2bC\334Q\264h\321\227/_\32;h\367\274y\363\212gt\355\332U\331H\311\376\23\23\23\5\374\0\320A@G(\222\24\270\7[\266l\t5\341\341\365\17\37><~\374\70\311\64\316\1\322v\362\344\311h\206\351\323\247\243\357\321\63\7\17\36D\330|\376\374\71\324\217\345\215$\315\342\210&M\232\350\302\235K\365N\213\243\373\215\205\367\357\337W\254XQ\202\301\17\0x\363\346M\215\32\65\304\65\30\62O\236<\t>+\303\364\34;vl\335\272u\203tQ\320\270\345\312\225\353\325\253\327\232\65k\236>}j\202\343\305\213\27M\233\66\25G \250\224\360\346\251\236={\212kbcc\357\334\271\243\330\36\30\200\2~\0\4\317\253W\257\212\27/.\356\30:t()V0\253\362\331\263gq\250\342\342\342$|\370\177\207,u\352\324Y\271r%\213\237\t\4\313\366\360\341\303\305\21T$\214\35\256\307\355\6\313/\335\263g\217\261\203\340\21\360\3 T0\260\31\\'wh\376\374\371\1\323\36^\260o\337\276\232\65k\212S\b\244\211\23'\262\247\5\374\366\71s\346\210\vH\364)b\30;W\257^uX\215\231\60a\202\62\266\273v\355\n\263&\350\7\0\303\332\251S\247\310g\377\212\25+L \20\210$H\342\31h\217\325\253W\353A\310\263(\nqA\211\22%^\277~m\354P\351\23\27\220\274)\252\343\372\365\353z\366\230\376\2\340\301\203\7\365\376\17fO\313\226-\273u\353F\305w\371\362\345\230\301A*B\35>G\"\3[)`a\216\245\67g\316\234\342=\315\233\67\177\376\374\271\36\3,\250\256\234.~\232\362E\230\66\236\372N$\261\304\241@F\n\0\274\216\340\235\351\266m\333\342r0\326\221\224\215\223\222\222$\\\6\16\34\250\177;5\332V\255ZI\24)\\\270\60\31\210\1\357%#\251\227^\216(]\272t$\215R\27.\\PT\r\226\224@\346\t\0\305\233\323-\21\235\260\307\221l\36'\307\330\341\252\234{sAz&\310\33=,\251\t:\21?\244\340\306\16ex\346\261\204\5\31\235\262\275\214\30\61B\0\374\0\0V\32E\5\352\340*\206'\4i\330\324g?\375?\222J\20\3\364\35\351\271\237\23\355H\275\231[f\354,[\266LB\247_\277~\312\326J"
	"Q_\300\17\200\277C\237\260\t\v\306ZB\7\65\251\357\376\364\71K\252B# \25\0c\207\374M\\P\246L\31\266\24\207NC\365\352\325?}\372d,\234?\177\376\177v\25?\0\n\26,\250h2\205\60\22b\252QX\376\312-\357\320\241\203\244\1Z\267n\255\254\243\204\7\33\205\270\0\61\246\f>\233\63j5x;\v#\304X\240\316\370\377\205m?\0\330\320Yw\303pB\313\227//!\262s\347Nc\7WT\322\f\233\67o6v\350\266\20GP\215\62v\220\263\370`\301\224\272\17\35:d,\340\373Y\253(~\0\60vJMTYQBM\205\t\30e\265{\374\370\261\336\206\31\375DHI'\360L]U\254\30F\312|\306\16\215\234\22\b\232\240\224\245JSk~\0\24+V,\f?\224\21\227\20a\201w)\251\275g\351\322\245\306N\367\356\335\35\326\244\365\216\235\366\355\333\207\235G-\\\270P\334\342\213`*)d\234\241\232?\212\340\303\27b#\222\64\6\26\231\62\261\16\37>\354\266gS\331\207)\36\263N\331N\314)>\36]\203\332\300\372\1\220\234\234\254W@]\225*Q\314\306\16\375p\222&9y\362\244\322\224\232\220\220 \356\350\330\261\243\262\25\237;w\356\277'\230YV\224\342\35\307\177\265+\364\3\200\235\227\272O\250\263\177\356\334\271\22:\33\66lP$\232r\237R\227!C\206\270\365\301th\375\60vh\36\t~\236\260\237h\7\315\374\0h\320\240\201-\357T\240y3<\235\247\264\373\357\337\277_\322*\324}#\224\247\241\32\22dV\212\30\370\373\371\204\1\3\6\330v\f^\331\256];\1?\0\376\273\352w\351\322\205\63\240\241\n_\326i\216\352\206=\215\224\257c\225\225\264\n=\v\330S\306\2\347\23\274\350N\345\214\242\261\300\361\67J\20\277\245\376\312\71\257)S\246\bd\252\0\240:3\311\2N3k\325\216\35;h-\326k^J\21Qw\375u\250h\32;\374%\221\244a\224\63%hS/$f\225*U8)\257\374}\3;*\177md,p\243\211[q\202\177\36\200\325\210\243z\21v\277L\235:\325X\370\231\275\373F\270\32\t\202\0|\224\71\300\237r\2\262\365\336\234`\275\217 \304C\304\237\343\211\327{\33\223q\30\235`\277\365V%\351\315\350=\355\62\225\340~\236\221\324\63\323]\325\325j\355"
	"\201\237\337\2\216\217\217CF\264\222m\214\32\253\27\37\223sjg\v-5\r\204\376=\0l\24\216I\352\22MV8\35\353\351\344\266m\220<\35d\373R\277\37\26B\17@U\267j\17\0W\320\6\352\254\337V7\22\366k\4~\331\66\264%\f\343x\361\305\27\327\363G\342v\261\310\272\246\366\303\364\0`\220\206:\321\70v\352\324)\356\17\255\314\222\344\36\311\33p\333x\362\311'\207q0\334-\253\1K#\353\35\346\201\rci\213\236\3\250%\177\372\351\247\\\242*m\233\304\325\306\5p\1\344\331kS\1\1\226!i\322\60\205\273w\357\26\350\1\260\236g \333)\376\314e'\4y=\275M\331\66\224\277\206qP\351\254\355\351\311\344}\230\202\322v\17\200\325a)\242\201\333A\5)\265\370\357\356\0\232\63\207q\350p/k\302\322>\4\4\336\267\7\300z\6\211K\33v\3\rL\"Q\266\rJ\372a\34<\266\312j`X=d\354_\371\323\3\0p\220z\246\312l\210\231a\4\314)\312\266a\215\37\306\21\354\33*!\273X\312Z\222Q([?\240\1@\23{7\202Q='\2\354=\367c$K\275_\364\374\30`\363\37|\257\312\266\361\336{\357\5\213\21\302\204\225r_\253\314\330J\37\346\\\314\62\360\352b8\226>\304R\234b\235\35k\366\1\tb\345\327\301\371\207\226\277-@\332\23\f,\326\20\35hF\363\312c\334\63\17\257\323\247O\7rZ\325\256\7\300\2\27\20J\241\235\275\342\214~\260\347\326H!`\v\331[\200Bp\230+QZC_h\220\370\263\327\375\205#\363\63\241V\301\36\242\7\300\62\365U\320<f\314\61\365\346\365\320\336ed\3jP\362\375\346rh\342\360\320\210|\342\304\211\337o\231\7=\20\232DJ=\0\226\31\226\344\343P\330\4\346\354\351!\237\223\231\224\255B\216\273O\32\230\322\63$]/\274\360\302|\17,\6^8\204\36\0\vp\341\302\205\335\234\242'\5X\326Q]\277!\227\330\224\37\304\314\206i\347\306\266C\365\364\205\16\343\340m\\\376\1se\206q\20\215\366\0X\0\233f0\324\256\244!\21\311\303\70TZ\312&\21\\f\211\246J;p\360\16\27\237I\321\277f\333\246\266\61rls\274\354\1\0\273\315f\234\343\33n\234Q\330\257\335E7\270l\f\17?\374p\370\314\r\307\233\"\26"
	"\203\67\231|7h\261\264\206\5\273\r\235\373,\362{\0\314\5S\342a9\264\214\314i\vF\207\265\24\325\254\17C\373\202\70\252\25\3 \257\r\222OMg\32J'k\f\2\65\244\316\234\337{\0\324\312\66\353GM\345\63\256\351\250\233\"\4\224Y$\356k\267\303;\303\334\273w/\20m\216F\365\323F\310\351\246\25\\=\0\254\23\341\226\327\273\372\330\307\3\205\tf\233\226m\300~\305\60&\244\277F\260\64\251\261j?j\342@\212\31\b\26F\263\372.z\0\260\22\30\2Z(\"\363&`\301{\366\331g\313\6p\366\354\331a\34\22\372=\270\0\251\16\213\220E.\337a}qFRG*\1\235\7\b6\33\371\251\325\270\64_\335\236\307\20\271\205\25\213k\263\241\305\212\356\341\23\66\251~*|\205\203\273|)\344\30\341\223\273\35\341N\261\25\352\1\360\357\223\32\202\265\374\244c\312R\231\227\307+'\3\7d1\365\177\311;\303:\312(\240T\3\245\345\"\204\f\333z\264\263\202\332\207\234\233R\367\0\300\275+\25O\316\7h[iV6\235l9@\36\37\244\356\31zw\200|\260\311`\230\20c\322\60U\235\6\303\261\363\200\324\36\0\350[\303\373ik\207\n8\17\250c\354\220b:\340N\316\37\260W\224=\202<6\213A\220b\276l\275\361[\276\346W\257^-upB\v\336r`L\211\70\371\277\5\200'\346\255\b\304\rb\237\265\255\207O\341\271\276%\300+\274\373\356\273;\317Lwv\232\64c4\322p\17\4\231\22\241\274\66_\20\24a\275U\214:oh\215\0\355A\366\344&[\31\251\\\270q\n\36\275#\254\26\237\177\376y\315\323\251\177o\16\357F\324\345\\\276\352\70\260\311m\20=\322d\262\264\376\317l\302\327\252\247\61K\345\32\270\347\366\0\270\177\377>\237\335\372\315Z\207\332\34\233:\217\216\274\260\255\316\31\307$\272&wB\36\332\206S\224j\\\271r%\274\227\22\\s\223\71CQ\263\323G\356g\352\1\220\22)\4~+*\364\203\17>\230y\342\322\363JxW\231\303\235<y\22\301\64\63\371\341i\347\324^\252\341c\207\247\337?\275\361\306\33k\34\355\262TNl/.\351\366\0pN\265\366\267]\214\21O\312\202\363\215\332\31*\252\367)&z:\347\344\33\316\304\352\356\267o"
	"\337v\314\230\231\374\330v\344K\30\326&\336r\341D\276\352\30/EOR\271fYG\367\5R8\252q\212\316C\236m,\303r()\312%\204\204vA\372x\355\377\266~\277wki`vs\0\20'\242\253\264\200j\33\71Z\336d*\303,\203\312\60_\1q\336\3`\372\370\241\65vm\16\5Ol]W\213<l\220\223$9\230\265\32\377\310\366\"\247\327\201Go\205,\225K\7\260\36\0\370s\202\255}\226\344\321\300\216\4aB\304Jp\262\272~\375:\373\307\206\366\316\222\226\374\216\373\271\260>I.\277\272\332N\211=\0\376\262*h\366=w\356\34\211U9\4\30\267\\\272t\t_\261\37Ol%\232\346\372\v\35\211\371\n\207\226\232\346@bd).-\214\275\350\201\16\0i(\245\332\235;w\30=X\b7\"K\346y\357I\n7/#S\207\234I\275\376\32Y\r\351\245G|S\r\273Y*\7\4\325N\241\233\b\0\213\337\17\253\301\276\214\303\322\356\344\366;\357rYB\6\251\262o\331\240J\245H\231\34\61\254f\212\224\r\317V.\354(\374\351\257\245\312\326\205\270\36\307L\355\243c8\334\2\v\234\253}\220\251\257\371\331h1\376^\0\254\214\216\243\243\243G\36y\344\345\227_\376E\334\241\362\363\341\207\37~\365\325W\337\177\377\275\273\350\341\373\342\213/\24\202\324=\217\217\177d\307\16\b\0\0 \30\200\305{\251\207\20\231\b\2l\35\340\237\266\327\204$\371G[\f\0\30\0\60\0`\0\300\0\200\1\0\3\0\6\0\f\0,\373f\301\334\66\272\205\341\377p\371.\344\210m\31$3\311T;\206\200\35\330\244\314\354`1)3\303\66efn\246\260Pf^..3o\272\371\21W\227)\255\216*\307\361x\362\316S\356w\216\374\332\217\343P\366\5\330$\b;EQ\v;Dq\213 \264\231\315KL\246V\203a\214^\237fY\33I\202\346\324r\34\362\32R\f\3\232\63N\257G\256\223(\np1\23\4j&\242\341uf\363r\223i\226\321X\257\327\367\345\270\0E\321\220\315\260\0\362\256\334\340\247\250|\21\340K\267\273\303\353\355\16>w\273\337\264\331d+\252X\226\202\347I\213\301\200\334\225\311\306\227\36\254\27\4\344\272r\264o.\212R_\35\226\37<\236[\16\307\66A\220o\276U\363\63\216\201 \220{\265\223f\331\2\22"
	"\0\301gn\367fA\210\321t\257\0\335\304\317\36\317Y\233M\356\201\1\365\351\25 7\374\342\361\234\264Z\243\64\335+@\367\361\310\345j\344y\2T\247W\200\34\361\243\307\263\330d\"{\5\350NN\333lj\337\r\353\25 \247\234\260Zu\4\321+@\367q\337\351\364\342\337\327\354\25 \367\234\262Z\251^\1\272\223w\235N\203\302\263L\257\0\222\247#\340\355)V\210\346g\t`4t\370\275\30\62|6\4\20\5\344\272rV\215\0\1o\17\262\325*\342\5\310\331U\245\271\374\21 \346\353HJ\212|\25\363\355t[\376\207}\36\353q\237\375F\310\365\65jH\27\374\230\220\242\34\363T\1,\306\216\270\204!c\346\263 \200SD\256+\327\261X\1h\nY\305\365\220\253\316\314\377\17\365f~\262`Xl3\357\365X\337\355\343\376%\241\272\341\237\22\222\237\245Q\2\220\4r\246v\322\372\374\21\240\322\337\361JP\221\367\312\274\360\364\20\0\21\35\63\333e~\257\324\373\217#h\16E\354O\25\300a\352\250\n`\310X\rY\20\300oA\256+7\240\5`)d\17G#\16PJ\220\243\327K\226\37\253\2\252\32^!\211X\1p\3/%\334\36\206\322\2C@\336\b00\330\61$\254\310{5\22 B\2L\361\230\276\35\24\222\217 \371ap\310\302\220]\v\340\65w\f\16c\310\70\215Y\20 bC\256+7qX\1\70\n\331\303\321R'\340Rf\342>\355\37\300\67|\263\332\207\22\200\"\220\3\317\244\334\240\65\371#\300\350p\307\370\210\"\357\r\r\0:\325V\335\367c\373\310\247\220\324\371L]\v\20\24:\306F0d\274\246,\b\220\264#\327\225\213h\1t4\262\204\243Un@\247\237M\377\v\272\336\37\307Eh\2!\0M \7\236\351\353-\34\1\276\232Z\374dF\\\221\367\33\303\240&\v\313l\362)$[j]\320UZ\213\305'Sc\30\62!3h\316\206*'r]\271M\207\25\200\247\221%\34\33\342\3\65\271\60:\200\234\334\61#\356\320\323\312\2\60$r\340\231Q\376\302\21\340\353\345\311'me\212|0/\6jb\346\250\357W\226\310\7\61\234\233\22\356Z\200\224\365\311\312R\fuq!\v\2\fq#\327\225\273\365\200\213\333\304 K8\326\20P\367\24\323\327!\237B\261\246\314'\260\312\2\260$r\340\331\311\341\302\21\340"
	"\233\355\345\277\356\253P\344\203\266$\250\314\345E\305\362A\f\357\256Nt-@_\373\257\273\322\30\352\322\26\320\234\215\343}\310u)\211\307\n 0\310\22\332\247\253{T5UY\345SH\254\6\304[\0\216DN;7?Z@\2\34Lu\36\257T\344\336\326\22P\231\3\63\203\362A\f\217v\224v-\300 Gg{%\206\272jk\26\4h\226\220\353RA\3V\0\221A\226\320>O\235\0S\7\331\221\223\277=\224\"\0\60\2 \7\236[^H\2\234Lu\236\253T\344\336~\325\2\354_\20\224\17b\370`_\327\303[\207;:OWb\250\353\233\r\1Z$\344\272T\30-\200\225A\226\320\276L\235\0;\347\4\220\223\337x5\2\210\30t$r\340\271\265\205$\300\371T\347\215JE\356\265\253\26\340\374\266\250|\20\303\245\35\305]\v0\332\321y\265\22C\335\300l\b0SB\256KE\321\2\330\30d\t\355kT\b \30\251\257\317\225#'7\r\265!\5@\16<\267\265\220\4\270\226\352|\247R\221{\257\253\23@\307\221\337^GM\226\331\276\304\337\265\0\343\35\235w+1\324\r\311\206\0\363$\344\272T1Z\0;\203,\241}\203\n\1\366\255\16\"\307~|\276\214c\t\224\0z\22\71\363\334\356B\22\340n\252\363A\245\"\367\316\251\23`\342\70\233|\nIf\230\245k\1\352\35\235\367*1\324\r\317\206\0\213%\344\272T\34-\200\203A\226\320\276\25%\0E\302\306%\322\257\17*\220c\307\17\375G\267\30\1\220\63\257\34\213y\234\354\363a\267\322y&\300\7\251\316O+\25\271wU\205\0\222\227\375\342\275r\371\24\206\37\36\246\315F\252k\1\232\34\235\37Wb\250\33\231\r\1\226K\310u\251\244\n\1\220=\264\357R\26\240$\306_>Y\214\34(\263\177S\20\320\61\360$b\246Vn\237\211\347\227\0\217\356\225}\365YZ\221\233\327\22\200K\"\311\337\275U\"\37A\262~\215\4OI\313D\307\317_T`\310\214\266\200\346\254[%!\327\225\227\360\200\213\323\311 {\330\267;\324\305\363=\5\242\205N\226\362\23'9N\236\210~\371i\32_\354\361\243\21\226%\0\35\236'\21c\265r\341l,\277\4x\363v\362\362\375\62E\16+]7A@$\311/h\223.~P*\377\177$\247\357\224Xm\f<%\231F\333\273\217\313\61\f\35!\202\346,X\352E\256"
	"\213%\260\2X\355\f\276\215,\262|\275\237Q\371\25g:=\231\203\v\333}\"\222_\2l\274\30\333q;\241H\333\231\342\322\301\346\377!5\\\250\251\263\216\230\351l\331(\255;_,\377\67\265T?\363\201;(c=\366v\t\206\352\241\2hN\363|7r]0\246\7\\\314\66\32\337FV\330t)V;J\4\365a\365d\16.o\321\241p~\t\320\362zd\346\305\342\36\241\337\f'<3\251\321\342\212\253\61\f\361\201f\320\234\301\63\235\310u\356\250\16p\341\255t\316\372\234~6:p\266\223\27(x\256\60:2\7\27Y\267\63\220_\2\364=\22\32x\252O\356\211Ms\200\322\233\350\320p!s:\212\301\327\327\4\232S\332bG\256\23\303X\1X\v\235\203\62kv\7\372\324[9\221\2\r\241tD\16.\265b\243\224_\2\270w\371=\207\202\71\345@@\30f\6D\254\203\314\311\366\20\6\241\332\b\232\343\232`E\256\323\7\71\300\205\22\250\356k\322\271\306+\216\26u\1\26\262\21\202#rp\357\333W{\362K\200?o\360\375y\207?g\274\270\314\r~\26p\241\372\31u{\374\30\250\64\17\232C\327Y\220\353\b\364M(2S\335W\346\237\266J\177j\261\277\30\344\212 \v)b\211\34<\0^X\344\312/\1\376\330V\372\307M\251\\\260*\371B\215\245\210R#\347+\302o\267D0\274Pn\2\315\371\323\30;r\335K^\16-\0\223\203n_h\16\27\361\264f\1H\354\306\225\311?\327y\237\217\27\6;\362K\0X=\34\326\217\356V\212f\327\26\245=E4\t*\363r\332\371\302\306\376\30^\256p\201\346\274\64\246\17r]\221]\17\310\230t\332\vD\261l(\370,\240%,\205\335\325R]8_\n\241[1U\327\66\63\373\254je&\217\240j\23`5\301\363\206H\370\250uM\30\210\376q\320\34\262\241\6\271\16\f\34\340B\230xdcL\343P\370\317\360\34Q\354c\246\214P\321\371\352iTqH\203\0\fr\21;eT\341\b ,])\276\272N\231Um\346y\v\376\37\323\334\371\246\231\263\215-\255|S\223~\324(\256o-\35\217\221v\33\220\4h\16\351\367\32\326,\306\300\215\33\16\232\243\237\66\1\265n\345|\240(\264\0&\271=\f\206\372&\350*L<&,[\205\34\"\256Z\313\306K\236W\0\26\271\305\70ij\341\b\340^\274\337\263\262]\21\347\254\315\220"
	"\363\220f\321\276z\7\6\313\354\25\240\61\24e[\276\5\265k\326r@\207\62\212r{\30,\231\271\360\224\320\16\257k\301n\344\34\317\362\243\272P\31\250\17\301p\310\25\266\346e\205#@x\301\305\310\262[\212\4\246\37\207\334\207 \244\305'\374+N+\263\374M\306\342\1\r\321\371K0\213dlc\27\2:\264\321&\267\207\301=\256\r\236\36\326\21B\336S2\341\205W8GD\275\0z\344|o\343\366\302\21\240d\356\243\262\305_)\22k\271\t=\21\177\343\376\370\322\17\60\70\7.\2\r\361\216\336\204\\$\226\327\3:\214\321)\267\207!0z/<3\306`\277\262\205\237#\247%f\274K\363vP\23\222\341\221\303\303\365\307\vG\200\352\326\317kg\377\254H\252\371]\350\211\270\252\346W,\374\21Cj\336\327\234\20\204\347\no/\251X\360\3n\321\17\234\30\2tX\203Kn\17C\361\260#\240\24Oj>r\232L\351\270\213\4\311\250\21\300\200\234\234\30\363f\341\b0(\363pX\343\227\212\364\35y\3z\"\274X<\240\365{$\351\61\227)\232\7\225\241YSe\346\16v\305xu=pz\247\334\36\206\322\232\275\240\34\242\254\337A\344@\231D\305F@G\256\16\71\66=\240\200\336\2\214\36\370vf\350cE\206\326^\200\36J\355\240\263#\307\177\206\244\246\337)\216\263\1::\235\263\357\200\63\370\371\376\320D\225\337\32\352\220\333\303PU\272\35\20ah\323\320\276\227\220\63e\302\336&\300\205\246\364\310\231}\323\207\nG\200\246\362k\223*\336Qd\\\362u\350\241H\316\221\r\3\356\343\31Ws+\342n\244I\235\302\375M\352\243\356\346q\265w\360\223\307\326\334\244)\36\324D\317\330\345\366\60\364\17o\0\\D>\322\234\276\205\34;1\375\226\313\230\2D\344B\220\63\207Dw\27\216\0\255\301\263\263\303\327\24i\226\216A\17\205\0j\\\361\361\226\322\273\252\230\224\274:Pj\213[\306{\370\224\310\372\r\264CF\376\215\374G\371/\7Im\223\222\327\324\316,\266g@e\f\224Mn\17\303\60\347j@'j\36>+$\237B\321\22\70m\242\235\240\24\206\320!\7\66\371\16G\371\201\32q\263\361\274\20`\276p|\251xF\221i\246\275\320s\361\350J\346\372.\315"
	"\223.\367 \365\316\35\262\212\240\62F\302\"\267\207a\254a\t\250\311\60\303\34\371\24\222\26\343\16\6t\n\2\200\16?P;\243\370\5y!\300\n\342`\33q\\\221y\304V\350\321\364\347&\254\60\276\321S,0\34\65\223\16P\37\23\210r{\30\32\211y\240&403\211\365\362A$M0\237(\"\376\302~9(\311\22DQ\360O\362v\365<\333\266m\333\66\327\266m[\37\271\67\264x\254Q\357\240\62N\240\215S\331\220\277\263\\V\350j\201\345\215\344$\204\0\65\214\64\63\363\337\24\321!K\212'F+lb&\370\324\62\266W\16KD\254c\243\315\355\325| _\302d#[\253\31\266\334\177\23\323wy\365/\1X\241\253\5\226\267d;\1\302\303'\364\201\374 K\322T3\264\227\303\242$\236\0\312Q\316\66\61m\357\300\t.8\1\222U\0\305\303\323\307X#S\301\224\224C\203>eEIT\1\224\373\274\261\277\242:\306\266\263\307\t\220\300\2X\260\207Cy4\307\265\236ZF\257\363\330\340\213\222\330\2x\230\357T\330_Z\t]\253Y\353\4Hb\1\24\17\357\64W\363\343\240A\25C\367x3?D\22^\0e5\353\312\350\265\277\306\37T\32|'@\342\v`\365\66x\312\27\213\372\377\23\275\17\357\311;\301\305\20!\261'\376\2\330\337\207\6&\355\257\367\31_\305\t\240\234\342\322\31\256\376\67\307\70'\211\315\26v\234\343\206\312\360\223\252rz\233\230\372\367\357`%\3\231\324\276\344\347e\356\355b\277\301H\34X\306r\233\333\253\331\307Q\211\16\335\203\356\307>+X)\v0\30\235\31X\366r8\216\2\70\214\230\65\254W+v\262_\237\216\373\70\262\207\303:\320\267\260s-\33||q$>\1\b0\333>}\b\0\0\0A\0\362\267>\213\237\345\20\b\0\2\200\0 \0\b\0\2\200\0 \0\b\0\2\200\0 \0\364\ng\377uYDd\274\317\0\0\0\0IEND\256B`\202";
// OS/2 Main branch autobuild trigger.
