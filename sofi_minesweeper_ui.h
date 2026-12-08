#pragma once
#include "imgui.h"
#include "sofi_minesweeper.h"

namespace SofiMinesweeperUI
{
using WindowChromeFn = void(*)(const char*, const char*, bool, bool&, bool&, bool&, bool, bool);

inline void Render(bool* open, bool english, WindowChromeFn drawChrome)
{
    static SofiMinesweeper::Game game;
    static bool maximized = false;
    static double startedAt = 0.0;
    static int elapsed = 0;
    if (!open || !*open) return;

    ImGuiIO& io = ImGui::GetIO();
    if (maximized) {
        ImGui::SetNextWindowPos(ImVec2(4,4), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x-8,io.DisplaySize.y-8), ImGuiCond_Always);
    } else ImGui::SetNextWindowSize(ImVec2(540,590),ImGuiCond_FirstUseEver);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(192,192,192,255));
    ImGui::PushStyleColor(ImGuiCol_Border,IM_COL32(0,0,0,255));

    if(ImGui::Begin("##SofiMinesweeper",open,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)) {
        bool minimize=false,maximize=false,close=false;
        drawChrome(english?"SOFI MINESWEEPER":"SOFI BUSCAMINAS","SofiMinesweeper",maximized,minimize,maximize,close,true,true);
        if(minimize||close) *open=false;
        if(maximize) maximized=!maximized;

        ImGui::SetCursorPos(ImVec2(12,42));
        int level=static_cast<int>(game.GetDifficulty());
        const char* es[]={"Principiante","Intermedio","Experto"};
        const char* en[]={"Beginner","Intermediate","Expert"};
        if(ImGui::Combo("##Difficulty",&level,english?en:es,3)) {
            game.Reset(static_cast<SofiMinesweeper::Difficulty>(level));
            startedAt=0; elapsed=0;
        }
        ImGui::SameLine();
        if(ImGui::Button(english?"New game":"Nueva partida")) {
            game.Reset(game.GetDifficulty()); startedAt=0; elapsed=0;
        }
        ImGui::SameLine();
        ImGui::Text(english?"Mines: %d":"Minas: %d",game.GetMinesRemaining());
        if(game.GetStatus()==SofiMinesweeper::GameStatus::Playing)
            elapsed=static_cast<int>(ImGui::GetTime()-startedAt);
        ImGui::SameLine();
        ImGui::Text("%02d:%02d",elapsed/60,elapsed%60);

        const float cell=game.GetColumns()==9?38.0f:(game.GetColumns()==16?27.0f:16.0f);
        const float boardW=cell*game.GetColumns(), boardH=cell*game.GetRows();
        const ImVec2 wp=ImGui::GetWindowPos(), ws=ImGui::GetWindowSize();
        const ImVec2 origin(wp.x+(ws.x-boardW)*0.5f,wp.y+112.0f);
        ImDrawList* dl=ImGui::GetWindowDrawList();
        const ImU32 colors[]={IM_COL32(0,0,0,255),IM_COL32(0,0,220,255),IM_COL32(0,128,0,255),IM_COL32(220,0,0,255),IM_COL32(0,0,128,255),IM_COL32(128,0,0,255),IM_COL32(0,128,128,255),IM_COL32(0,0,0,255),IM_COL32(96,96,96,255)};
        for(int y=0;y<game.GetRows();++y) for(int x=0;x<game.GetColumns();++x) {
            const auto* c=game.GetCell(x,y);
            ImVec2 a(origin.x+x*cell,origin.y+y*cell),b(a.x+cell,a.y+cell);
            const bool hover=ImGui::IsMouseHoveringRect(a,b,true);
            dl->AddRectFilled(a,b,c->revealed?IM_COL32(190,190,190,255):IM_COL32(192,192,192,255));
            if(!c->revealed) {
                dl->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(b.x-1,a.y+1),IM_COL32(255,255,255,255),2);
                dl->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(a.x+1,b.y-1),IM_COL32(255,255,255,255),2);
                dl->AddLine(ImVec2(a.x+1,b.y-1),ImVec2(b.x-1,b.y-1),IM_COL32(96,96,96,255),2);
                dl->AddLine(ImVec2(b.x-1,a.y+1),ImVec2(b.x-1,b.y-1),IM_COL32(96,96,96,255),2);
            } else dl->AddRect(a,b,IM_COL32(128,128,128,255));
            if(c->flagged) dl->AddText(ImVec2(a.x+cell*.28f,a.y+cell*.08f),IM_COL32(30,70,190,255),"*");
            else if(c->revealed&&c->mine) dl->AddText(ImVec2(a.x+cell*.25f,a.y+cell*.08f),IM_COL32(20,20,20,255),game.GetExplodedIndex()==y*game.GetColumns()+x?"X":"@");
            else if(c->revealed&&c->adjacentMines>0) {
                char n[2]={static_cast<char>('0'+c->adjacentMines),0};
                ImVec2 ts=ImGui::CalcTextSize(n);
                dl->AddText(ImVec2(a.x+(cell-ts.x)*.5f,a.y+(cell-ts.y)*.5f),colors[c->adjacentMines],n);
            }
            if(hover&&ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                if(game.GetStatus()==SofiMinesweeper::GameStatus::Ready) startedAt=ImGui::GetTime();
                game.Reveal(x,y);
            }
            if(hover&&ImGui::IsMouseClicked(ImGuiMouseButton_Right)) game.ToggleFlag(x,y);
            if(hover&&ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) game.Chord(x,y);
        }
        ImGui::SetCursorScreenPos(ImVec2(wp.x+12,origin.y+boardH+10));
        if(game.GetStatus()==SofiMinesweeper::GameStatus::Won)
            ImGui::TextColored(ImVec4(0,0.5f,0,1),english?"You win!":"¡Ganaste!");
        else if(game.GetStatus()==SofiMinesweeper::GameStatus::Lost)
            ImGui::TextColored(ImVec4(0.75f,0,0,1),english?"Boom! Try again.":"¡Bum! Probá otra vez.");
        else ImGui::TextDisabled(english?"Left: reveal  Right: flag  Double: chord":"Izquierdo: descubrir  Derecho: bandera  Doble: vecinos");
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
}
}
