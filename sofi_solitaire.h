#pragma once
#include "imgui.h"
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <string>
#include <cstdio>
namespace SofiSolitaire {
struct Card { int suit,rank; bool faceUp; };
struct State { std::vector<Card> stock,waste; std::vector<Card> tableau[7],foundation[4]; int moves; bool won; };
static bool Red(const Card& c){return c.suit==1||c.suit==2;}
static void NewGame(State& s){s=State();std::vector<Card>d;for(int u=0;u<4;++u)for(int r=1;r<=13;++r){Card c={u,r,false};d.push_back(c);}for(int i=51;i>0;--i){int j=std::rand()%(i+1);std::swap(d[i],d[j]);}int n=0;for(int col=0;col<7;++col)for(int row=0;row<=col;++row){Card c=d[n++];c.faceUp=row==col;s.tableau[col].push_back(c);}while(n<52)s.stock.push_back(d[n++]);s.moves=0;s.won=false;}
static bool ValidTableau(const Card& c,const std::vector<Card>& p){if(p.empty())return c.rank==13;const Card&t=p.back();return t.faceUp&&Red(t)!=Red(c)&&t.rank==c.rank+1;}
static bool ValidFoundation(const Card& c,const std::vector<Card>& p){return p.empty()?c.rank==1:(p.back().suit==c.suit&&p.back().rank+1==c.rank);}
static void CheckWin(State&s){int n=0;for(int i=0;i<4;++i)n+=(int)s.foundation[i].size();s.won=n==52;}
using WindowChromeFn = void(*)(const char*,const char*,bool,bool&,bool&,bool&,bool,bool);
using CardTextureFn = unsigned int(*)(bool,int,int,bool);
using SoundFn = bool(*)(const char*);
inline void Render(bool* open,bool english,WindowChromeFn drawChrome,CardTextureFn getCardTexture,SoundFn playSound){
 static ImVec2 restoredPos(0,0),restoredSize(760,560);
 static State game;static bool initialized=false;static std::vector<State>undo;static double started=0;static bool timerRunning=false;static bool maximized=false;static bool chibiSkin=false;
 static bool wasOpen=false;static bool victorySoundPlayed=false;
 if(!initialized){
  std::srand((unsigned int)std::time(NULL));NewGame(game);
  ZL_String savedDeck=ZL_Application::SettingsGet("solitaire_deck_mode");
  chibiSkin=!strcmp(savedDeck.c_str(),"chibi");
  ZL_String sx=ZL_Application::SettingsGet("solitaire_window_x"),sy=ZL_Application::SettingsGet("solitaire_window_y");
  ZL_String sw=ZL_Application::SettingsGet("solitaire_window_width"),sh=ZL_Application::SettingsGet("solitaire_window_height");
  if(sx.c_str()[0]&&sy.c_str()[0])restoredPos=ImVec2((float)atof(sx.c_str()),(float)atof(sy.c_str()));
  if(sw.c_str()[0]&&sh.c_str()[0])restoredSize=ImVec2((float)atof(sw.c_str()),(float)atof(sh.c_str()));
  initialized=true;
 }
 if(open&&*open)wasOpen=true;
 const char*title=english?"SOFI SOLITAIRE":"SOFI SOLITARIO";
 ImGuiIO& io=ImGui::GetIO();
 if(maximized){ImGui::SetNextWindowPos(ImVec2(4,4),ImGuiCond_Always);ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x-8,io.DisplaySize.y-8),ImGuiCond_Always);}
 else {if(restoredPos.x==0&&restoredPos.y==0)restoredPos=ImVec2(io.DisplaySize.x*.5f-380,io.DisplaySize.y*.5f-280);ImGui::SetNextWindowPos(restoredPos,ImGuiCond_FirstUseEver);ImGui::SetNextWindowSize(restoredSize,ImGuiCond_FirstUseEver);}
 ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0);ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1);ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,0);ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,1);
 ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(255,255,255,255));
 ImGui::PushStyleColor(ImGuiCol_Border,IM_COL32(64,64,64,255));
 ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(192,192,192,255));
 ImGui::PushStyleColor(ImGuiCol_ButtonHovered,IM_COL32(208,208,208,255));
 ImGui::PushStyleColor(ImGuiCol_ButtonActive,IM_COL32(160,160,160,255));
 ImGui::PushStyleColor(ImGuiCol_BorderShadow,IM_COL32(255,255,255,255));
 if(ImGui::Begin("##SofiSolitaireWindow",open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoTitleBar)){
  ImDrawList*dl=ImGui::GetWindowDrawList();ImVec2 p=ImGui::GetWindowPos(),z=ImGui::GetWindowSize();
  if(!maximized){restoredPos=p;restoredSize=z;}
  const float scale=(std::max)(0.55f,(std::min)((z.x-24.0f)/736.0f,(z.y-104.0f)/456.0f));
  const float offsetX=(z.x-736.0f*scale)*0.5f,offsetY=40.0f;
  auto X=[&](float v){return p.x+offsetX+(v-12.0f)*scale;};
  auto Y=[&](float v){return p.y+offsetY+(v-44.0f)*scale;};
  const ImU32 winGray=IM_COL32(192,192,192,255),winWhite=IM_COL32(255,255,255,255),winMid=IM_COL32(128,128,128,255);
   bool minimizeRequested=false,maximizeRequested=false,closeRequested=false;
   drawChrome(title,"SofiSolitaire",maximized,minimizeRequested,maximizeRequested,closeRequested,true,true);
   if(minimizeRequested||closeRequested)*open=false;
   if(maximizeRequested)maximized=!maximized;
   auto drawClassicButton=[&](const char* id,const char* label,ImVec2 pos,ImVec2 size,bool enabled,bool selected=false)->bool{
   size.x*=0.75f; size.y*=0.75f;
   ImGui::SetCursorScreenPos(pos);ImGui::InvisibleButton(id,size);
   const bool clicked=ImGui::IsItemClicked(ImGuiMouseButton_Left)&&enabled;
   const bool pressed=ImGui::IsItemActive()&&ImGui::IsMouseDown(ImGuiMouseButton_Left);
   const ImVec2 a=pos,b(pos.x+size.x,pos.y+size.y);
   const ImU32 black=IM_COL32(0,0,0,255),dark=IM_COL32(64,64,64,255),shadow=IM_COL32(128,128,128,255),face=winGray,white=winWhite;
   dl->AddRectFilled(a,b,face);
   dl->AddRect(a,b,black,0.0f,0,1.0f);
   if(pressed||selected){
    dl->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(b.x-2,a.y+1),dark);
    dl->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(a.x+1,b.y-2),dark);
    dl->AddLine(ImVec2(a.x+1,b.y-2),ImVec2(b.x-2,b.y-2),white);
    dl->AddLine(ImVec2(b.x-2,a.y+1),ImVec2(b.x-2,b.y-2),white);
    dl->AddLine(ImVec2(a.x+2,a.y+2),ImVec2(b.x-3,a.y+2),shadow);
    dl->AddLine(ImVec2(a.x+2,a.y+2),ImVec2(a.x+2,b.y-3),shadow);
   }else{
    dl->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(b.x-2,a.y+1),white);
    dl->AddLine(ImVec2(a.x+1,a.y+1),ImVec2(a.x+1,b.y-2),white);
    dl->AddLine(ImVec2(a.x+1,b.y-2),ImVec2(b.x-2,b.y-2),dark);
    dl->AddLine(ImVec2(b.x-2,a.y+1),ImVec2(b.x-2,b.y-2),dark);
    dl->AddLine(ImVec2(a.x+2,b.y-3),ImVec2(b.x-3,b.y-3),shadow);
    dl->AddLine(ImVec2(b.x-3,a.y+2),ImVec2(b.x-3,b.y-3),shadow);
   }
   if(label&&label[0]){const float fs=ImGui::GetFontSize()*scale;const ImVec2 ts=ImGui::GetFont()->CalcTextSizeA(fs,1000.0f,0.0f,label);dl->AddText(ImGui::GetFont(),fs,ImVec2(a.x+(size.x-ts.x)*.5f+(pressed?1:0)*scale,a.y+(size.y-ts.y)*.5f+(pressed?1:0)*scale),enabled?black:winMid,label);}
   return clicked;
  };
  if(drawClassicButton("##SolNewGame",english?"New game":"Nueva partida",ImVec2(X(12),Y(44)),ImVec2(148*scale,34*scale),true)){
   undo.clear();NewGame(game);started=ImGui::GetTime();timerRunning=true;victorySoundPlayed=false;if(playSound)playSound("SOLITAIRE_NEW_GAME");
  }
  if(drawClassicButton("##SolUndo",english?"Undo":"Deshacer",ImVec2(X(132),Y(44)),ImVec2(112*scale,34*scale),!undo.empty())&&!undo.empty()){game=undo.back();undo.pop_back();}
  if(drawClassicButton("##SolClassic","Classic",ImVec2(X(520),Y(44)),ImVec2(80*scale,34*scale),true,!chibiSkin))chibiSkin=false;
  if(drawClassicButton("##SolChibi","Chibi",ImVec2(X(608),Y(44)),ImVec2(80*scale,34*scale),true,chibiSkin))chibiSkin=true;
  int secs=timerRunning?(int)(ImGui::GetTime()-started):0;char status[96];sprintf_s(status,sizeof(status),english?"Moves: %d    Time: %02d:%02d":"Movimientos: %d    Tiempo: %02d:%02d",game.moves,secs/60,secs%60);dl->AddText(ImGui::GetFont(),ImGui::GetFontSize()*scale,ImVec2(X(296),Y(51)),IM_COL32(0,0,0,255),status);
  const float top=Y(82), cw=72*scale,ch=94*scale;const ImU32 green=IM_COL32(0,105,48,255);
  const ImVec2 boardMin(p.x+8.0f,top-7.0f*scale),boardMax(p.x+z.x-8.0f,p.y+z.y-10.0f);
  if(chibiSkin&&getCardTexture){
   const unsigned int background=getCardTexture(true,-1,0,true);
   if(background)dl->AddImage((ImTextureID)(intptr_t)background,boardMin,boardMax);
   else dl->AddRectFilled(boardMin,boardMax,green);
  }else dl->AddRectFilled(boardMin,boardMax,green);
  auto cardDraw=[&](ImVec2 at,const Card*c,bool back){
   ImVec2 mx(at.x+cw,at.y+ch);
   const unsigned int texture=getCardTexture?getCardTexture(chibiSkin,c?c->suit:0,c?c->rank:1,back):0;
   if(texture) dl->AddImage((ImTextureID)(intptr_t)texture,at,mx);
  };
  auto save=[&](){undo.push_back(game);if(undo.size()>200)undo.erase(undo.begin());if(!timerRunning){started=ImGui::GetTime();timerRunning=true;}};
  int autoMoveSourceType=-1,autoMoveSourceIndex=-1,autoMoveSourceCardIndex=-1;
  auto drop=[&](int type,std::vector<Card>&dest){if(!ImGui::BeginDragDropTarget())return;const ImGuiPayload*pl=ImGui::AcceptDragDropPayload("SOFI_SOLITAIRE_CARD");if(pl&&pl->DataSize==(int)(sizeof(int)*3)){const int*d=(const int*)pl->Data;int st=d[0],si=d[1],ci=d[2];std::vector<Card>*src=NULL;if(st==0&&si==0)src=&game.waste;else if(st==1&&si>=0&&si<7)src=&game.tableau[si];if(src&&ci>=0&&ci<(int)src->size()){Card moving=(*src)[ci];bool valid=type==1?ValidTableau(moving,dest):(ci==(int)src->size()-1&&ValidFoundation(moving,dest));if(valid&&src!=&dest){save();for(int n=ci;n<(int)src->size();++n)dest.push_back((*src)[n]);src->erase(src->begin()+ci,src->end());bool flipped=false;if(st==1&&!src->empty()&&!src->back().faceUp){src->back().faceUp=true;flipped=true;}++game.moves;CheckWin(game);if(playSound)playSound(flipped?"SOLITAIRE_FLIP":"SOLITAIRE_MOVE");}}}ImGui::EndDragDropTarget();};
  ImVec2 stock(X(20),top),waste(X(108),top);ImGui::SetCursorScreenPos(stock);ImGui::InvisibleButton("##SolStock",ImVec2(cw,ch));
  if(ImGui::IsItemClicked()&&(!game.stock.empty()||!game.waste.empty())){save();if(!game.stock.empty()){Card c=game.stock.back();game.stock.pop_back();c.faceUp=true;game.waste.push_back(c);if(playSound)playSound("SOLITAIRE_CARD");}else{while(!game.waste.empty()){Card c=game.waste.back();game.waste.pop_back();c.faceUp=false;game.stock.push_back(c);}if(playSound)playSound("SOLITAIRE_CARD");}++game.moves;}
  if(!game.stock.empty())cardDraw(stock,NULL,true);else dl->AddRect(stock,ImVec2(stock.x+cw,stock.y+ch),IM_COL32(220,235,220,255),4);
  ImGui::SetCursorScreenPos(waste);ImGui::InvisibleButton("##SolWaste",ImVec2(cw,ch));if(!game.waste.empty()&&ImGui::IsItemHovered()&&ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)){autoMoveSourceType=0;autoMoveSourceCardIndex=(int)game.waste.size()-1;}if(!game.waste.empty()){cardDraw(waste,&game.waste.back(),false);if(ImGui::BeginDragDropSource()){int pl[3]={0,0,(int)game.waste.size()-1};ImGui::SetDragDropPayload("SOFI_SOLITAIRE_CARD",pl,sizeof(pl));cardDraw(ImGui::GetCursorScreenPos(),&game.waste.back(),false);ImGui::EndDragDropSource();}}
  for(int f=0;f<4;++f){ImVec2 at(X(330)+f*(cw+10*scale),top);ImGui::SetCursorScreenPos(at);ImGui::InvisibleButton((std::string("##SolFoundation")+std::to_string(f)).c_str(),ImVec2(cw,ch));if(!game.foundation[f].empty())cardDraw(at,&game.foundation[f].back(),false);else dl->AddRect(at,ImVec2(at.x+cw,at.y+ch),IM_COL32(205,225,205,255),4);drop(2,game.foundation[f]);}
  for(int col=0;col<7;++col){
   float x=X(20)+col*(cw+20*scale),y=top+(chibiSkin?190.0f:116.0f)*scale;
   ImVec2 columnTop(x,y);
   if(game.tableau[col].empty()){
    ImGui::SetCursorScreenPos(columnTop);
    ImGui::PushID(col);
    ImGui::InvisibleButton("##SolTableauEmpty",ImVec2(cw,ch));
    drop(1,game.tableau[col]);
    ImGui::PopID();
    dl->AddRect(columnTop,ImVec2(x+cw,y+ch),IM_COL32(205,225,205,255),4);
   }else{
    for(size_t k=0;k<game.tableau[col].size();++k){
     Card&c=game.tableau[col][k];
     ImVec2 pos(x,y);
     const float hitHeight=(k+1<game.tableau[col].size())?(c.faceUp?25.0f:16.0f)*scale:ch;
     cardDraw(pos,&c,!c.faceUp);
     ImGui::SetCursorScreenPos(pos);
     ImGui::PushID(col*100+(int)k);
     ImGui::InvisibleButton("##SolTableauCard",ImVec2(cw,hitHeight));
     if(c.faceUp&&ImGui::IsItemHovered()&&ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { autoMoveSourceType=1; autoMoveSourceIndex=col; autoMoveSourceCardIndex=(int)k; }
     if(c.faceUp&&ImGui::BeginDragDropSource()){
      int pl[3]={1,col,(int)k};
      ImGui::SetDragDropPayload("SOFI_SOLITAIRE_CARD",pl,sizeof(pl));
      cardDraw(ImGui::GetCursorScreenPos(),&c,false);
      ImGui::EndDragDropSource();
     }
     drop(1,game.tableau[col]);
     ImGui::PopID();
     y+=c.faceUp?25*scale:16*scale;
    }
   }
  }
  if(autoMoveSourceType>=0){
   std::vector<Card>*source=autoMoveSourceType==0?&game.waste:&game.tableau[autoMoveSourceIndex];
   const int sourceCardIndex=autoMoveSourceType==0?(int)source->size()-1:autoMoveSourceCardIndex;
   if(sourceCardIndex>=0&&sourceCardIndex<(int)source->size()&&(*source)[sourceCardIndex].faceUp){
    const Card candidate=(*source)[sourceCardIndex];
    bool movedToFoundation=false;
    if(sourceCardIndex==(int)source->size()-1&&candidate.suit>=0&&candidate.suit<4&&ValidFoundation(candidate,game.foundation[candidate.suit])){
     save();
     source->pop_back();
     game.foundation[candidate.suit].push_back(candidate);
     bool flipped=false;
     if(autoMoveSourceType==1&&!source->empty()&&!source->back().faceUp){source->back().faceUp=true;flipped=true;}
     ++game.moves;
     if(playSound)playSound(flipped?"SOLITAIRE_FLIP":"SOLITAIRE_MOVE");
     movedToFoundation=true;
     auto moveTopToFoundation=[&](std::vector<Card>&src){
      if(src.empty()||!src.back().faceUp)return false;
      const Card card=src.back();
      if(card.suit<0||card.suit>=4||!ValidFoundation(card,game.foundation[card.suit]))return false;
      game.foundation[card.suit].push_back(card);
      src.pop_back();
      bool exposed=false;
      if(&src!=&game.waste&&!src.empty()&&!src.back().faceUp){src.back().faceUp=true;exposed=true;}
      ++game.moves;
      if(playSound)playSound(exposed?"SOLITAIRE_FLIP":"SOLITAIRE_MOVE");
      return true;
     };
     bool chained=true;
     while(chained){
      chained=false;
      if(moveTopToFoundation(game.waste))chained=true;
      for(int col=0;col<7;++col)if(moveTopToFoundation(game.tableau[col]))chained=true;
     }
    }
    if(!movedToFoundation){
     for(int destIndex=0;destIndex<7;++destIndex){
      if(autoMoveSourceType==1&&destIndex==autoMoveSourceIndex)continue;
      std::vector<Card>&destination=game.tableau[destIndex];
      if(ValidTableau(candidate,destination)){
       save();
       for(int n=sourceCardIndex;n<(int)source->size();++n)destination.push_back((*source)[n]);
       source->erase(source->begin()+sourceCardIndex,source->end());
       bool flipped=false;
       if(autoMoveSourceType==1&&!source->empty()&&!source->back().faceUp){source->back().faceUp=true;flipped=true;}
       ++game.moves;
       if(playSound)playSound(flipped?"SOLITAIRE_FLIP":"SOLITAIRE_MOVE");
       break;
      }
     }
    }
    CheckWin(game);
   }
  }
  if(game.won&&!victorySoundPlayed){victorySoundPlayed=true;if(playSound)playSound("SOLITAIRE_VICTORY");}
  if(!game.won)victorySoundPlayed=false;
  if(game.won){ImGui::SetCursorScreenPos(ImVec2(p.x+z.x*.5f-95*scale,p.y+z.y-43*scale));ImGui::TextColored(ImVec4(1,1,.7f,1),english?"YOU WIN!":"¡GANASTE!");}
 }
 ImGui::End();
 if(wasOpen&&(!open||!*open)){
  ZL_Application::SettingsSet("solitaire_deck_mode",chibiSkin?"chibi":"classic");
  ZL_Application::SettingsSet("solitaire_window_x",std::to_string(restoredPos.x).c_str());
  ZL_Application::SettingsSet("solitaire_window_y",std::to_string(restoredPos.y).c_str());
  ZL_Application::SettingsSet("solitaire_window_width",std::to_string(restoredSize.x).c_str());
  ZL_Application::SettingsSet("solitaire_window_height",std::to_string(restoredSize.y).c_str());
  ZL_Application::SettingsSynchronize();
  wasOpen=false;
 }
 ImGui::PopStyleColor(6);ImGui::PopStyleVar(5);
}
}
