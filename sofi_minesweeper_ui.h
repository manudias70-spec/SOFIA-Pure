#pragma once
#include "imgui.h"
#include "sofi_minesweeper.h"
#include <fstream>
#include <string>

namespace SofiMinesweeperUI
{
using WindowChromeFn = void(*)(const char*, const char*, bool, bool&, bool&, bool&, bool, bool);
using RoleTextFn = void(*)(ImDrawList*, int, const ImVec2&, ImU32, const char*);
using RoleFontFn = ImFont*(*)(int);
using ChibiAnimationTextureFn = unsigned int(*)(int, int);
using SystemSoundFn = bool(*)(const char*);
inline std::string GetMinesweeperStatePath() {
    const char* iniPath = ImGui::GetIO().IniFilename;
    return iniPath && iniPath[0] ? std::string(iniPath) + ".minesweeper" : std::string("SofiMinesweeper.state");
}
inline void LoadMinesweeperUiState(bool& chibiMode, SofiMinesweeper::Difficulty& difficulty) {
    std::ifstream file(GetMinesweeperStatePath().c_str());
    int chibi = chibiMode ? 1 : 0;
    int savedDifficulty = static_cast<int>(difficulty);
    if (file >> chibi >> savedDifficulty) {
        chibiMode = chibi != 0;
        if (savedDifficulty >= static_cast<int>(SofiMinesweeper::Difficulty::Beginner) && savedDifficulty <= static_cast<int>(SofiMinesweeper::Difficulty::Expert))
            difficulty = static_cast<SofiMinesweeper::Difficulty>(savedDifficulty);
    }
}
inline void SaveMinesweeperUiState(bool chibiMode, SofiMinesweeper::Difficulty difficulty) {
    std::ofstream file(GetMinesweeperStatePath().c_str(), std::ios::out | std::ios::trunc);
    if (file) file << (chibiMode ? 1 : 0) << " " << static_cast<int>(difficulty) << "\n";
}

inline void DrawRaisedFrame(ImDrawList* dl, ImVec2 a, ImVec2 b, float thickness = 3.0f, bool chibi = false)
{
    const ImU32 white = chibi ? IM_COL32(250,246,255,255) : IM_COL32(255,255,255,255);
    const ImU32 light = chibi ? IM_COL32(231,218,246,255) : IM_COL32(223,223,223,255);
    const ImU32 dark = chibi ? IM_COL32(174,148,199,255) : IM_COL32(128,128,128,255);
    const ImU32 black = chibi ? IM_COL32(126,99,153,255) : IM_COL32(64,64,64,255);
    dl->AddLine(a, ImVec2(b.x,a.y), white, thickness);
    dl->AddLine(a, ImVec2(a.x,b.y), white, thickness);
    dl->AddLine(ImVec2(a.x,b.y), b, dark, thickness);
    dl->AddLine(ImVec2(b.x,a.y), b, dark, thickness);
    dl->AddLine(ImVec2(a.x+thickness,a.y+thickness), ImVec2(b.x-thickness,a.y+thickness), light, 1.0f);
    dl->AddLine(ImVec2(a.x+thickness,a.y+thickness), ImVec2(a.x+thickness,b.y-thickness), light, 1.0f);
    dl->AddLine(ImVec2(a.x+thickness,b.y-thickness), ImVec2(b.x-thickness,b.y-thickness), black, 1.0f);
    dl->AddLine(ImVec2(b.x-thickness,a.y+thickness), ImVec2(b.x-thickness,b.y-thickness), black, 1.0f);
}

inline void DrawSunkenFrame(ImDrawList* dl, ImVec2 a, ImVec2 b, float thickness = 3.0f, bool chibi = false)
{
    // Continuous Win3x sunken bevel: dark outer top/left, bright outer
    // bottom/right, then a fine inner black/light edge. Filled strips avoid
    // the gaps and uneven joins produced by independent diagonal line caps.
    const ImU32 white = chibi ? IM_COL32(244,236,252,255) : IM_COL32(208,208,208,255);
    const ImU32 light = chibi ? IM_COL32(226,212,242,255) : IM_COL32(192,192,192,255);
    const ImU32 dark = chibi ? IM_COL32(169,142,195,255) : IM_COL32(128,128,128,255);
    const ImU32 black = chibi ? IM_COL32(126,99,153,255) : IM_COL32(96,96,96,255);
    const float t = thickness > 1.0f ? thickness : 1.0f;
    const float inner = t > 2.0f ? 1.0f : 0.75f;

    dl->AddRectFilled(a, ImVec2(b.x,a.y+t), dark);
    dl->AddRectFilled(a, ImVec2(a.x+t,b.y), dark);
    dl->AddRectFilled(ImVec2(a.x+t,b.y-t), b, white);
    dl->AddRectFilled(ImVec2(b.x-t,a.y+t), ImVec2(b.x,b.y), white);

    const float ix=a.x+t, iy=a.y+t, ir=b.x-t, ib=b.y-t;
    dl->AddRectFilled(ImVec2(ix,iy), ImVec2(ir,iy+inner), black);
    dl->AddRectFilled(ImVec2(ix,iy), ImVec2(ix+inner,ib), black);
    dl->AddRectFilled(ImVec2(ix,ib-inner), ImVec2(ir,ib), light);
    dl->AddRectFilled(ImVec2(ir-inner,iy), ImVec2(ir,ib), light);
}

inline void DrawDigit(ImDrawList* dl, ImVec2 p, int digit, float s=1.0f, ImU32 onColor=IM_COL32(255,0,0,255))
{
    // Correct seven-segment geometry. Each segment spans the full LED stroke.
    static const unsigned char segments[10] = {
        0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f
    };
    const float w=14.0f*s, h=24.0f*s, t=3.0f*s;
    const ImU32 red=onColor, off=IM_COL32(165,142,181,255);
    const unsigned char mask=segments[(digit<0?0:(digit>9?9:digit))];
    const float x=p.x, y=p.y, mid=y+h*0.5f;
    const ImVec2 a[7] = {
        ImVec2(x+t,y+t*0.5f), ImVec2(x+w-t,y+t), ImVec2(x+w-t,mid+t*0.5f),
        ImVec2(x+t,y+h-t*0.5f), ImVec2(x+t*0.5f,mid+t*0.5f),
        ImVec2(x+t*0.5f,y+t), ImVec2(x+t,mid)
    };
    const ImVec2 b[7] = {
        ImVec2(x+w-t,y+t*0.5f), ImVec2(x+w-t,mid-t*0.5f), ImVec2(x+w-t,y+h-t),
        ImVec2(x+w-t,y+h-t*0.5f), ImVec2(x+t*0.5f,y+h-t),
        ImVec2(x+t*0.5f,mid-t*0.5f), ImVec2(x+w-t,mid)
    };
    for(int i=0;i<7;++i)
        dl->AddLine(a[i],b[i],(mask&(1<<i))?red:off,t);
}

inline void DrawCounter(ImDrawList* dl, ImVec2 p, int value, float s=1.0f, bool chibi=false)
{
    const int v=value<0?0:(value>999?999:value);
    dl->AddRectFilled(p,ImVec2(p.x+64*s,p.y+36*s),chibi?IM_COL32(91,68,112,255):IM_COL32(0,0,0,255));
    if(chibi) {
        const ImU32 digit=IM_COL32(239,222,252,255);
        DrawDigit(dl,ImVec2(p.x+3*s,p.y+6*s),v/100,s,digit);
        DrawDigit(dl,ImVec2(p.x+24*s,p.y+6*s),(v/10)%10,s,digit);
        DrawDigit(dl,ImVec2(p.x+45*s,p.y+6*s),v%10,s,digit);
    } else {
        DrawDigit(dl,ImVec2(p.x+3*s,p.y+6*s),v/100,s);
        DrawDigit(dl,ImVec2(p.x+24*s,p.y+6*s),(v/10)%10,s);
        DrawDigit(dl,ImVec2(p.x+45*s,p.y+6*s),v%10,s);
    }
}

inline void DrawFace(ImDrawList* dl, ImVec2 center, int state, float s=1.0f)
{
    const ImU32 yellow=IM_COL32(255,255,0,255), black=IM_COL32(0,0,0,255);
    dl->AddCircleFilled(center,14.0f*s,yellow,24);
    dl->AddCircle(center,14.0f*s,black,24,1.5f*s);
    dl->AddCircleFilled(ImVec2(center.x-5*s,center.y-4*s),1.7f*s,black);
    dl->AddCircleFilled(ImVec2(center.x+5*s,center.y-4*s),1.7f*s,black);
    if(state==2) {
        dl->AddLine(ImVec2(center.x-6,center.y+5),ImVec2(center.x+6,center.y+5),black,2.0f);
    } else if(state==1) {
        dl->AddLine(ImVec2(center.x-6,center.y+6),ImVec2(center.x+6,center.y+6),black,2.0f);
        dl->AddLine(ImVec2(center.x-6,center.y+6),ImVec2(center.x-8,center.y+2),black,2.0f);
        dl->AddLine(ImVec2(center.x+6,center.y+6),ImVec2(center.x+8,center.y+2),black,2.0f);
    } else {
        dl->PathArcTo(ImVec2(center.x,center.y+1),7.0f,0.25f*3.14159f,0.75f*3.14159f,12);
        dl->PathStroke(black,false,2.0f);
    }
}

inline void KeepWindowAspect(ImGuiSizeCallbackData* data)
{
    const float aspect = data->UserData ? *static_cast<const float*>(data->UserData) : (540.0f / 610.0f);
    const float dx = fabsf(data->DesiredSize.x - data->CurrentSize.x);
    const float dy = fabsf(data->DesiredSize.y - data->CurrentSize.y);
    if(dx > dy * aspect) data->DesiredSize.y = data->DesiredSize.x / aspect;
    else data->DesiredSize.x = data->DesiredSize.y * aspect;
}

inline void Render(bool* open, bool english, WindowChromeFn drawChrome, RoleTextFn drawRoleText, RoleFontFn getRoleFont, int menuFontRole, float menuFontSize, unsigned int chibiTvTexture, ChibiAnimationTextureFn getChibiAnimationTexture, SystemSoundFn playSystemSound)
{
    static SofiMinesweeper::Game game;
    static bool chibiMode=false;
    static bool uiStateLoaded=false;
    static bool maximized=false;
    static float zoomLevel=1.0f;
    static bool applyZoom=false;
    static double startedAt=0.0;
    static int elapsed=0;
    static double newGameAnimationStartedAt=-1.0;
    static bool chibiGameStarted=false;
    static int specialAnimation=-1;
    static double specialAnimationStartedAt=0.0;
    static SofiMinesweeper::GameStatus previousGameStatus=SofiMinesweeper::GameStatus::Ready;
    if(!uiStateLoaded) { SofiMinesweeper::Difficulty savedDifficulty=game.GetDifficulty(); LoadMinesweeperUiState(chibiMode,savedDifficulty); game.Reset(savedDifficulty); uiStateLoaded=true; }
    if(!open||!*open) return;

    ImGuiIO& io=ImGui::GetIO();
    const float boardCellBase=(game.GetColumns()==9?32.0f:(game.GetColumns()==16?22.0f:15.0f));
    const float boardWidthBase=boardCellBase*game.GetColumns();
    const float boardHeightBase=boardCellBase*game.GetRows();
    const float chibiTvWidth=boardWidthBase;
    const float chibiTvGap=16.0f;
    const float baseWindowWidth=boardWidthBase+48.0f+(chibiMode?(chibiTvWidth+chibiTvGap):0.0f);
    const float baseWindowHeight=boardHeightBase+203.0f;
    const float aspect=baseWindowWidth/baseWindowHeight;
    const float zoomScale=zoomLevel;
    if(applyZoom && !maximized) {
        const ImVec2 targetSize(baseWindowWidth*zoomScale,baseWindowHeight*zoomScale);
        ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x-targetSize.x)*0.5f,(io.DisplaySize.y-targetSize.y)*0.5f),ImGuiCond_Always);
        ImGui::SetNextWindowSize(targetSize,ImGuiCond_Always);
        applyZoom=false;
    } else if(maximized) {
        const float fitX=(io.DisplaySize.x-16.0f)/baseWindowWidth;
        const float fitY=(io.DisplaySize.y-16.0f)/baseWindowHeight;
        const float fitScale=fitX<fitY?fitX:fitY;
        const ImVec2 fitSize(baseWindowWidth*fitScale,baseWindowHeight*fitScale);
        ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x-fitSize.x)*0.5f,(io.DisplaySize.y-fitSize.y)*0.5f),ImGuiCond_Always);
        ImGui::SetNextWindowSize(fitSize,ImGuiCond_Always);
    } else ImGui::SetNextWindowSize(ImVec2(baseWindowWidth*zoomScale,baseWindowHeight*zoomScale),ImGuiCond_FirstUseEver);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(192,192,192,255));
    ImGui::PushStyleColor(ImGuiCol_Border,IM_COL32(0,0,0,0));

    if(ImGui::Begin("##SofiMinesweeper",open,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoResize)) {
        bool minimize=false,maximize=false,close=false;
        drawChrome(english?"Minesweeper":"Buscaminas","SofiMinesweeper",maximized,minimize,maximize,close,true,true);
        if(minimize||close) *open=false;
        if(maximize) maximized=!maximized;

        ImDrawList* dl=ImGui::GetWindowDrawList();
        const ImVec2 wp=ImGui::GetWindowPos(), ws=ImGui::GetWindowSize();
        const ImU32 black=IM_COL32(0,0,0,255), white=IM_COL32(255,255,255,255);
        const float uiScale=ws.x/baseWindowWidth;
        // Win3x menu strip follows the same custom-drawn interaction pattern as
        // the Program Manager: white face, black labels, blue active item,
        // and square white popups with black text.
        const ImVec2 menuA(wp.x+7.2f,wp.y+31.2f), menuB(wp.x+ws.x-7.2f,wp.y+56.0f);
        dl->AddRectFilled(menuA,menuB,IM_COL32(255,255,255,255));
        dl->AddLine(menuA,ImVec2(menuB.x,menuA.y),white,1.0f);
        // Uniform Win3x gray client surface around the complete game panels.
        dl->AddRectFilled(ImVec2(wp.x+7.2f,menuB.y),ImVec2(wp.x+ws.x-7.2f,wp.y+ws.y-7.2f),chibiMode?IM_COL32(234,222,246,255):IM_COL32(192,192,192,255));

        ImGui::SetCursorScreenPos(ImVec2(wp.x+9,wp.y+32));
        const bool gameMenuClicked=ImGui::InvisibleButton("##MinesGameMenu",ImVec2(58,23));
        const ImVec2 gameMenuMin=ImGui::GetItemRectMin(), gameMenuMax=ImGui::GetItemRectMax();
        ImGui::SetCursorScreenPos(ImVec2(wp.x+70,wp.y+32));
        const bool zoomMenuClicked=ImGui::InvisibleButton("##MinesZoomMenu",ImVec2(58,23));
        const ImVec2 zoomMenuMin=ImGui::GetItemRectMin(), zoomMenuMax=ImGui::GetItemRectMax();
        ImGui::SetCursorScreenPos(ImVec2(wp.x+132,wp.y+32));
        const bool helpMenuClicked=ImGui::InvisibleButton("##MinesHelpMenu",ImVec2(54,23));
        const ImVec2 helpMenuMin=ImGui::GetItemRectMin(), helpMenuMax=ImGui::GetItemRectMax();
        if(gameMenuClicked) { if(playSystemSound) playSystemSound("select"); ImGui::OpenPopup("##MinesGamePopup"); }
        if(zoomMenuClicked) { if(playSystemSound) playSystemSound("select"); ImGui::OpenPopup("##MinesZoomPopup"); }
        if(helpMenuClicked) { if(playSystemSound) playSystemSound("select"); ImGui::OpenPopup("##MinesHelpPopup"); }

        const bool gameMenuActive=ImGui::IsPopupOpen("##MinesGamePopup");
        const bool zoomMenuActive=ImGui::IsPopupOpen("##MinesZoomPopup");
        const bool helpMenuActive=ImGui::IsPopupOpen("##MinesHelpPopup");
        const ImU32 menuSelectedBg=IM_COL32(0,0,128,255);
        const ImU32 menuSelectedText=IM_COL32(255,255,255,255);
        if(gameMenuActive) dl->AddRectFilled(ImVec2(wp.x+9,wp.y+32),ImVec2(wp.x+67,wp.y+55),menuSelectedBg);
        if(zoomMenuActive) dl->AddRectFilled(ImVec2(wp.x+70,wp.y+32),ImVec2(wp.x+128,wp.y+55),menuSelectedBg);
        if(helpMenuActive) dl->AddRectFilled(ImVec2(wp.x+132,wp.y+32),ImVec2(wp.x+186,wp.y+55),menuSelectedBg);
        drawRoleText(dl,menuFontRole,ImVec2(wp.x+15,wp.y+36),gameMenuActive?menuSelectedText:black,english?"Game":"Juego");
        drawRoleText(dl,menuFontRole,ImVec2(wp.x+76,wp.y+36),zoomMenuActive?menuSelectedText:black,english?"Zoom":"Zoom");
        drawRoleText(dl,menuFontRole,ImVec2(wp.x+138,wp.y+36),helpMenuActive?menuSelectedText:black,english?"Help":"Ayuda");

        ImFont* menuFont=getRoleFont?getRoleFont(menuFontRole):nullptr;
        const float menuBaseSize=menuFont?menuFont->FontSize:ImGui::GetFontSize();
        if(menuFont) ImGui::PushFont(menuFont);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(5.0f,4.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1.0f);
        ImGui::PushStyleColor(ImGuiCol_PopupBg,IM_COL32(255,255,255,255));
        ImGui::PushStyleColor(ImGuiCol_Border,IM_COL32(64,64,64,255));
        ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(0,0,0,255));
        ImGui::PushStyleColor(ImGuiCol_Header,IM_COL32(0,0,128,255));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,IM_COL32(0,0,128,255));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,IM_COL32(0,0,96,255));
        ImGui::PushStyleColor(ImGuiCol_Separator,IM_COL32(128,128,128,255));

        ImGui::SetNextWindowPos(ImVec2(gameMenuMin.x,gameMenuMax.y),ImGuiCond_Always);
        if(ImGui::BeginPopup("##MinesGamePopup")) {
            ImGui::SetWindowFontScale(menuBaseSize>0.0f?menuFontSize/menuBaseSize:1.0f);
            if(ImGui::MenuItem(english?"New game":"Nuevo juego")) { if(playSystemSound) playSystemSound("enter"); game.Reset(game.GetDifficulty()); startedAt=0; elapsed=0; newGameAnimationStartedAt=ImGui::GetTime(); chibiGameStarted=true; specialAnimation=-1; }
            ImGui::Separator();
            if(ImGui::MenuItem(english?"Beginner":"Principiante")) { if(playSystemSound) playSystemSound("enter"); game.Reset(SofiMinesweeper::Difficulty::Beginner); startedAt=0; elapsed=0; newGameAnimationStartedAt=ImGui::GetTime(); chibiGameStarted=true; specialAnimation=-1; SaveMinesweeperUiState(chibiMode,game.GetDifficulty()); }
            if(ImGui::MenuItem(english?"Intermediate":"Intermedio")) { if(playSystemSound) playSystemSound("enter"); game.Reset(SofiMinesweeper::Difficulty::Intermediate); startedAt=0; elapsed=0; newGameAnimationStartedAt=ImGui::GetTime(); chibiGameStarted=true; specialAnimation=-1; SaveMinesweeperUiState(chibiMode,game.GetDifficulty()); }
            if(ImGui::MenuItem(english?"Expert":"Experto")) { if(playSystemSound) playSystemSound("enter"); game.Reset(SofiMinesweeper::Difficulty::Expert); startedAt=0; elapsed=0; newGameAnimationStartedAt=ImGui::GetTime(); chibiGameStarted=true; specialAnimation=-1; SaveMinesweeperUiState(chibiMode,game.GetDifficulty()); }
            ImGui::Separator();
            if(ImGui::MenuItem(english?"Exit":"Salir")) { if(playSystemSound) playSystemSound("enter"); *open=false; }
            ImGui::EndPopup();
        }
        ImGui::SetNextWindowPos(ImVec2(zoomMenuMin.x,zoomMenuMax.y),ImGuiCond_Always);
        if(ImGui::BeginPopup("##MinesZoomPopup")) {
            ImGui::SetWindowFontScale(menuBaseSize>0.0f?menuFontSize/menuBaseSize:1.0f);
            if(ImGui::MenuItem("1x",nullptr,zoomLevel==1.0f)) { if(playSystemSound) playSystemSound("enter"); zoomLevel=1.0f; maximized=false; applyZoom=true; }
            if(ImGui::MenuItem("1.5x",nullptr,zoomLevel==1.5f)) { if(playSystemSound) playSystemSound("enter"); zoomLevel=1.5f; maximized=false; applyZoom=true; }
            if(ImGui::MenuItem("2x",nullptr,zoomLevel==2.0f)) { if(playSystemSound) playSystemSound("enter"); zoomLevel=2.0f; maximized=false; applyZoom=true; }
            ImGui::EndPopup();
        }
        ImGui::SetNextWindowPos(ImVec2(helpMenuMin.x,helpMenuMax.y),ImGuiCond_Always);
        if(ImGui::BeginPopup("##MinesHelpPopup")) {
            ImGui::SetWindowFontScale(menuBaseSize>0.0f?menuFontSize/menuBaseSize:1.0f);
            ImGui::TextUnformatted(english?"Left click: reveal":"Clic izquierdo: descubrir");
            ImGui::TextUnformatted(english?"Right click: flag":"Clic derecho: bandera");
            ImGui::Separator();
            ImGui::TextUnformatted(english?"About Minesweeper":"Acerca de Buscaminas");
            ImGui::TextUnformatted("SOFI Win3x");
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(7);
        if(menuFont) ImGui::PopFont();
        ImGui::PopStyleVar(4);

        // The counter panel and the board share one exact outer width,
        // matching the original Windows 3.1 Minesweeper proportions.
        const float cell=(game.GetColumns()==9?32.0f:(game.GetColumns()==16?22.0f:15.0f))*uiScale;
        const float boardW=cell*game.GetColumns(), boardH=cell*game.GetRows();
        const float sharedWidth=boardW+16.0f*uiScale;
        const float sharedLeft=wp.x+16.0f*uiScale;
        const ImVec2 panelA(sharedLeft,wp.y+72*uiScale), panelB(sharedLeft+sharedWidth,wp.y+155*uiScale);
        const ImVec2 boardA(sharedLeft,wp.y+171.0f*uiScale);
        const ImVec2 boardB(sharedLeft+sharedWidth,boardA.y+boardH+16.0f*uiScale);
        // Shared surround from the validated Build #1310 layout. In Chibi,
        // extend this same surface under the TV bay and tint it pastel violet;
        // classic mode keeps the original Win3x gray.
        const ImVec2 surroundA(sharedLeft-8.0f*uiScale,wp.y+64.0f*uiScale);
        const ImVec2 surroundB(chibiMode?wp.x+ws.x-7.2f*uiScale:sharedLeft+sharedWidth+8.0f*uiScale,boardB.y+8.0f*uiScale);
        dl->AddRectFilled(surroundA,surroundB,chibiMode?IM_COL32(234,222,246,255):IM_COL32(192,192,192,255));
        dl->AddRectFilled(panelA,panelB,chibiMode?IM_COL32(234,222,246,255):IM_COL32(192,192,192,255));
        DrawSunkenFrame(dl,panelA,panelB,2.0f*uiScale,chibiMode);
        const ImVec2 leftCounter(panelA.x+15*uiScale,panelA.y+23*uiScale);
        const ImVec2 rightCounter(panelB.x-77*uiScale,panelA.y+23*uiScale);
        DrawCounter(dl,leftCounter,game.GetMinesRemaining(),uiScale,chibiMode);
        if(game.GetStatus()==SofiMinesweeper::GameStatus::Playing)
            elapsed=static_cast<int>(ImGui::GetTime()-startedAt);
        DrawCounter(dl,rightCounter,elapsed>999?999:elapsed,uiScale,chibiMode);
        const ImVec2 faceCenter(chibiMode?(sharedLeft+sharedWidth*.5f):(wp.x+ws.x*.5f),panelA.y+41*uiScale);
        const ImVec2 faceButtonA(faceCenter.x-22*uiScale,faceCenter.y-22*uiScale),faceButtonB(faceCenter.x+22*uiScale,faceCenter.y+22*uiScale);
        DrawRaisedFrame(dl,faceButtonA,faceButtonB,3.0f*uiScale,chibiMode);
        DrawFace(dl,faceCenter,game.GetStatus()==SofiMinesweeper::GameStatus::Lost?2:(game.GetStatus()==SofiMinesweeper::GameStatus::Won?1:0),uiScale);
        ImGui::SetCursorScreenPos(faceButtonA);
        if(ImGui::InvisibleButton("##NewGameFace",ImVec2(44*uiScale,44*uiScale))) { chibiMode=!chibiMode; applyZoom=true; if(!chibiMode) { specialAnimation=-1; newGameAnimationStartedAt=-1.0; } SaveMinesweeperUiState(chibiMode,game.GetDifficulty()); }

        dl->AddRectFilled(boardA,boardB,chibiMode?IM_COL32(226,211,242,255):IM_COL32(192,192,192,255));
        DrawSunkenFrame(dl,boardA,boardB,4.0f*uiScale,chibiMode);
        const ImVec2 origin(boardA.x+8.0f*uiScale,boardA.y+8.0f*uiScale);
        const ImU32 classicNumberColors[]={black,IM_COL32(0,0,220,255),IM_COL32(0,128,0,255),IM_COL32(220,0,0,255),IM_COL32(0,0,128,255),IM_COL32(128,0,0,255),IM_COL32(0,128,128,255),black,IM_COL32(96,96,96,255)};
        const ImU32 chibiNumberColors[]={black,IM_COL32(105,75,145,255),IM_COL32(132,101,170,255),IM_COL32(158,126,190,255),IM_COL32(88,61,124,255),IM_COL32(119,87,151,255),IM_COL32(177,151,204,255),black,IM_COL32(126,99,153,255)};
        const ImU32* numberColors=chibiMode?chibiNumberColors:classicNumberColors;
        for(int y=0;y<game.GetRows();++y) for(int x=0;x<game.GetColumns();++x) {
            const SofiMinesweeper::Cell* c=game.GetCell(x,y);
            ImVec2 a(origin.x+x*cell,origin.y+y*cell),b(a.x+cell,a.y+cell);
            const bool hover=ImGui::IsMouseHoveringRect(a,b,true);
            if(!c->revealed) {
                dl->AddRectFilled(a,b,chibiMode?IM_COL32(218,199,236,255):IM_COL32(192,192,192,255));
                DrawRaisedFrame(dl,a,b,2.0f*uiScale,chibiMode);
            } else {
                dl->AddRectFilled(a,b,chibiMode?IM_COL32(246,239,251,255):IM_COL32(192,192,192,255));
                dl->AddRect(a,b,chibiMode?IM_COL32(174,148,199,255):IM_COL32(128,128,128,255));
                if(c->flagged) {
                    dl->AddLine(ImVec2(a.x+cell*.5f,a.y+cell*.78f),ImVec2(a.x+cell*.5f,a.y+cell*.2f),black,2.0f);
                    dl->AddTriangleFilled(ImVec2(a.x+cell*.5f,a.y+cell*.2f),ImVec2(a.x+cell*.82f,a.y+cell*.34f),ImVec2(a.x+cell*.5f,a.y+cell*.47f),IM_COL32(255,0,0,255));
                } else if(c->mine) {
                    dl->AddCircleFilled(ImVec2(a.x+cell*.5f,a.y+cell*.5f),cell*.22f,black,12);
                    dl->AddLine(ImVec2(a.x+cell*.2f,a.y+cell*.5f),ImVec2(a.x+cell*.8f,a.y+cell*.5f),black,1.5f);
                    dl->AddLine(ImVec2(a.x+cell*.5f,a.y+cell*.2f),ImVec2(a.x+cell*.5f,a.y+cell*.8f),black,1.5f);
                } else if(c->adjacentMines>0) {
                    char n[2]={static_cast<char>('0'+c->adjacentMines),0};
                    ImVec2 ts=ImGui::CalcTextSize(n);
                    dl->AddText(ImVec2(a.x+(cell-ts.x)*.5f,a.y+(cell-ts.y)*.5f),numberColors[c->adjacentMines],n);
                }
            }
            if(hover&&ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                if(playSystemSound) playSystemSound("select");
                const int before=game.GetRevealedSafeCells();
                game.Chord(x,y);
                if(game.GetRevealedSafeCells()-before>=6) { specialAnimation=2; specialAnimationStartedAt=ImGui::GetTime(); }
            } else if(hover&&ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                if(playSystemSound) playSystemSound("select");
                if(game.GetStatus()==SofiMinesweeper::GameStatus::Ready) startedAt=ImGui::GetTime();
                const int before=game.GetRevealedSafeCells();
                game.Reveal(x,y);
                if(game.GetRevealedSafeCells()-before>=6) { specialAnimation=2; specialAnimationStartedAt=ImGui::GetTime(); }
            }
            if(hover&&ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                if(playSystemSound) playSystemSound("select");
                game.ToggleFlag(x,y);
            }
        }
        if(chibiMode) {
            // Extend the pastel-violet Chibi client surface across the entire
            // reserved right-hand column, from below the menu strip to the
            // bottom client inset. Keep the TV's own recessed frame aligned
            // with the game panels; classic mode remains the original gray.
            const ImVec2 chibiAreaA(boardB.x+chibiTvGap*uiScale,menuB.y);
            const ImVec2 chibiAreaB(wp.x+ws.x-7.2f,wp.y+ws.y-7.2f);
            dl->AddRectFilled(chibiAreaA,chibiAreaB,IM_COL32(234,222,246,255));
            const ImVec2 tvAreaA(boardB.x+chibiTvGap*uiScale,panelA.y);
            const ImVec2 tvAreaB(wp.x+ws.x-7.2f,boardB.y);
            dl->AddRectFilled(tvAreaA,tvAreaB,IM_COL32(234,222,246,255));
            DrawSunkenFrame(dl,tvAreaA,tvAreaB,3.0f*uiScale,true);
        }
        if(chibiMode && chibiTvTexture) {
            // Fill the reserved right-hand bay with the approved SOFI TV art.
            // Keep a small inset so the violet recessed surround remains visible.
            const ImVec2 tvAreaA(boardB.x+chibiTvGap*uiScale,panelA.y);
            const ImVec2 tvAreaB(wp.x+ws.x-7.2f*uiScale,boardB.y);
            const float inset=4.0f*uiScale;
            const ImVec2 tvA(tvAreaA.x+inset,tvAreaA.y+inset);
            const ImVec2 tvB(tvAreaB.x-inset,tvAreaB.y-inset);
            dl->AddImage((ImTextureID)(intptr_t)chibiTvTexture,tvA,tvB);
            if(chibiMode && getChibiAnimationTexture) {
                const double now=ImGui::GetTime();
                const SofiMinesweeper::GameStatus status=game.GetStatus();
                if(status!=previousGameStatus) {
                    if(status==SofiMinesweeper::GameStatus::Lost) { specialAnimation=3; specialAnimationStartedAt=now; }
                    else if(status==SofiMinesweeper::GameStatus::Won) { specialAnimation=4; specialAnimationStartedAt=now; }
                    else if(status==SofiMinesweeper::GameStatus::Ready && previousGameStatus!=SofiMinesweeper::GameStatus::Ready) { specialAnimation=-1; }
                    previousGameStatus=status;
                }
                int animation=-1, frame=0;
                if(newGameAnimationStartedAt>=0.0) {
                    const double welcomeElapsed=now-newGameAnimationStartedAt;
                    if(welcomeElapsed<4.4) {
                        animation=1;
                        // Play the four entrance frames, then hold the final pose for 3 seconds.
                        const double entrancePlayback=welcomeElapsed<1.4?welcomeElapsed:1.05;
                        frame=static_cast<int>(entrancePlayback/0.35);
                        if(frame>3) frame=3;
                    } else newGameAnimationStartedAt=-1.0;
                }
                if(animation<0 && specialAnimation>=0) {
                    const double playbackDuration=(specialAnimation==4)?1.75:1.4;
                    const double holdDuration=(specialAnimation==1 || specialAnimation==2)?3.0:0.0;
                    const double specialDuration=playbackDuration+holdDuration;
                    const double specialElapsed=now-specialAnimationStartedAt;
                    if((specialAnimation==1 || specialAnimation==2) && specialElapsed>=specialDuration) specialAnimation=-1;
                    else {
                        animation=specialAnimation;
                        const double playbackElapsed=specialElapsed<playbackDuration?specialElapsed:playbackDuration-0.35;
                        frame=static_cast<int>(playbackElapsed/0.35);
                        if(frame>3) frame=3;
                    }
                }
                if(animation<0 && game.GetStatus()==SofiMinesweeper::GameStatus::Ready && !chibiGameStarted && newGameAnimationStartedAt<0.0) {
                    animation=0;
                    frame=static_cast<int>((now*1000.0/350.0))%4;
                }
                if(animation<0) {
                    animation=5;
                    frame=static_cast<int>((now*1000.0/350.0))%4;
                }
                const unsigned int animationTexture=getChibiAnimationTexture(animation,frame);
                if(animationTexture) {
                    const float screenLeft=tvA.x+(tvB.x-tvA.x)*0.08f;
                    const float screenRight=tvA.x+(tvB.x-tvA.x)*0.92f;
                    const float screenTop=tvA.y+(tvB.y-tvA.y)*0.16f;
                    const float screenBottom=tvA.y+(tvB.y-tvA.y)*0.80f;
                    const float screenW=screenRight-screenLeft, screenH=screenBottom-screenTop;
                    const float sourceAspect=(animation==5)?1.0f:(animation==0?547.0f/724.0f:(animation==1?573.0f/725.0f:(animation==2?543.0f/724.0f:(animation==3?568.0f/724.0f:564.0f/724.0f))));
                    float drawW=screenW, drawH=drawW/sourceAspect;
                    if(drawH>screenH) { drawH=screenH; drawW=drawH*sourceAspect; }
                    drawW*=0.90f;
                    drawH*=0.90f;
                    const float animationYOffset=(animation==0)?72.0f*uiScale:0.0f; // Lower the running kitten by about 2 cm at 96 DPI.
                    const ImVec2 imageA(screenLeft+(screenW-drawW)*0.5f,screenTop+(screenH-drawH)*0.5f+animationYOffset);
                    const ImVec2 imageB(imageA.x+drawW,imageA.y+drawH);
                    dl->AddImage((ImTextureID)(intptr_t)animationTexture,imageA,imageB);
                }
            }
        }
        // Draw the end-of-game message directly. An ImGui text item here
        // extends the window content past its fixed client height and can
        // make Dear ImGui show a vertical scrollbar only after win/loss.
        const ImVec2 footer(wp.x+12*uiScale,boardB.y+10*uiScale);
        if(game.GetStatus()==SofiMinesweeper::GameStatus::Won)
            dl->AddText(footer,IM_COL32(0,128,0,255),english?"You win!":"¡Ganaste!");
        else if(game.GetStatus()==SofiMinesweeper::GameStatus::Lost)
            dl->AddText(footer,IM_COL32(191,0,0,255),english?"Game over":"Fin del juego");
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
}
}
