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
static void DrawSuit(ImDrawList* dl, ImVec2 c, int suit, ImU32 color, float r)
{
    // Geometric suit marks avoid missing Unicode glyphs in the active font.
    if (suit == 0) {
        dl->AddCircleFilled(ImVec2(c.x,c.y-r*0.20f),r*0.58f,color);
        dl->AddTriangleFilled(ImVec2(c.x-r*0.54f,c.y+r*0.05f),ImVec2(c.x+r*0.54f,c.y+r*0.05f),ImVec2(c.x,c.y-r*1.05f),color);
        dl->AddTriangleFilled(ImVec2(c.x-r*0.25f,c.y+r*0.55f),ImVec2(c.x+r*0.25f,c.y+r*0.55f),ImVec2(c.x,c.y+r*0.05f),color);
        dl->AddRectFilled(ImVec2(c.x-r*0.13f,c.y+r*0.40f),ImVec2(c.x+r*0.13f,c.y+r*0.85f),color);
    } else if (suit == 1) {
        dl->AddCircleFilled(ImVec2(c.x-r*0.30f,c.y-r*0.25f),r*0.48f,color);
        dl->AddCircleFilled(ImVec2(c.x+r*0.30f,c.y-r*0.25f),r*0.48f,color);
        dl->AddTriangleFilled(ImVec2(c.x-r*0.72f,c.y-r*0.10f),ImVec2(c.x+r*0.72f,c.y-r*0.10f),ImVec2(c.x,c.y+r*0.95f),color);
    } else if (suit == 2) {
        dl->AddQuadFilled(ImVec2(c.x,c.y-r),ImVec2(c.x+r*0.65f,c.y),ImVec2(c.x,c.y+r),ImVec2(c.x-r*0.65f,c.y),color);
    } else {
        dl->AddCircleFilled(ImVec2(c.x,c.y-r*0.35f),r*0.43f,color);
        dl->AddCircleFilled(ImVec2(c.x-r*0.40f,c.y+r*0.12f),r*0.43f,color);
        dl->AddCircleFilled(ImVec2(c.x+r*0.40f,c.y+r*0.12f),r*0.43f,color);
        dl->AddTriangleFilled(ImVec2(c.x-r*0.22f,c.y+r*0.10f),ImVec2(c.x+r*0.22f,c.y+r*0.10f),ImVec2(c.x,c.y+r*0.72f),color);
        dl->AddRectFilled(ImVec2(c.x-r*0.12f,c.y+r*0.48f),ImVec2(c.x+r*0.12f,c.y+r*0.90f),color);
    }
}

static void DrawClassicBack(ImDrawList* dl, ImVec2 a, ImVec2 b, float s)
{
    const ImU32 blue=IM_COL32(0,0,128,255), light=IM_COL32(235,240,255,255), mid=IM_COL32(95,145,220,255);
    dl->AddRectFilled(a,b,blue,3.0f*s);
    dl->AddRect(ImVec2(a.x+3*s,a.y+3*s),ImVec2(b.x-3*s,b.y-3*s),light,2*s,0,1.2f*s);
    dl->AddRect(ImVec2(a.x+6*s,a.y+6*s),ImVec2(b.x-6*s,b.y-6*s),mid,1*s,0,1*s);
    dl->AddRect(ImVec2(a.x+9*s,a.y+9*s),ImVec2(b.x-9*s,b.y-9*s),light,0,0,.8f*s);
    const float cx=(a.x+b.x)*.5f, cy=(a.y+b.y)*.5f;
    for(int y=-3;y<=3;++y) for(int x=-2;x<=2;++x) {
        ImVec2 c(cx+x*8*s,cy+y*8*s);
        if(c.x>a.x+12*s&&c.x<b.x-12*s&&c.y>a.y+12*s&&c.y<b.y-12*s) {
            dl->AddQuadFilled(ImVec2(c.x,c.y-2.2f*s),ImVec2(c.x+2.2f*s,c.y),ImVec2(c.x,c.y+2.2f*s),ImVec2(c.x-2.2f*s),mid);
        }
    }
    dl->AddQuadFilled(ImVec2(cx,cy-8*s),ImVec2(cx+8*s,cy),ImVec2(cx,cy+8*s),ImVec2(cx-8*s),light);
    dl->AddQuadFilled(ImVec2(cx,cy-5*s),ImVec2(cx+5*s,cy),ImVec2(cx,cy+5*s),ImVec2(cx-5*s),blue);
}
static void DrawClassicPips(ImDrawList* dl, ImVec2 a, ImVec2 b, int rank, int suit, ImU32 color, float s)
{
    if(rank<2||rank>10) return;
    const float x1=a.x+ b.x*0.0f + 18*s, x2=(a.x+b.x)*.5f, x3=b.x-18*s;
    const float y1=a.y+25*s, y2=a.y+43*s, y3=a.y+61*s, y4=a.y+78*s;
    const float top=a.y+22*s, bottom=b.y-22*s;
    struct P { float x,y; bool flip; };
    P p[10]; int n=0;
    auto add=[&](float x,float y,bool flip=false){p[n++]={x,y,flip};};
    if(rank==2){add(x2,top);add(x2,bottom,true);}
    if(rank==3){add(x2,top);add(x2,(top+bottom)*.5f);add(x2,bottom,true);}
    if(rank==4||rank==5){add(x1,top);add(x3,top);add(x1,bottom,true);add(x3,bottom,true);if(rank==5)add(x2,(top+bottom)*.5f);}
    if(rank==6||rank==7||rank==8){add(x1,top);add(x3,top);add(x1,(top+bottom)*.5f);add(x3,(top+bottom)*.5f,true);add(x1,bottom,true);add(x3,bottom,true);if(rank>=7)add(x2,top+10*s);if(rank==8)add(x2,bottom-10*s,true);}
    if(rank==9||rank==10){add(x1,top);add(x3,top);add(x1,top+15*s);add(x3,top+15*s);add(x1,bottom-15*s,true);add(x3,bottom-15*s,true);add(x1,bottom,true);add(x3,bottom,true);add(x2,(top+bottom)*.5f);if(rank==10){add(x2,top+9*s);add(x2,bottom-9*s,true);}}
    for(int i=0;i<n;++i){ImVec2 c(p[i].x,p[i].y);if(p[i].flip) c.y=top+bottom-c.y;DrawSuit(dl,c,suit,color,5.2f*s);}
}
static void DrawClassicCourt(ImDrawList* dl, ImVec2 a, ImVec2 b, int rank, int suit, ImU32 color, float s)
{
    const float cx=(a.x+b.x)*.5f, cy=(a.y+b.y)*.5f;
    const ImU32 gold=IM_COL32(205,160,45,255), dark=IM_COL32(35,35,55,255), skin=IM_COL32(245,205,160,255);
    dl->AddRectFilled(ImVec2(a.x+10*s,a.y+23*s),ImVec2(b.x-10*s,b.y-10*s),IM_COL32(250,247,225,255));
    dl->AddLine(ImVec2(a.x+11*s,a.y+25*s),ImVec2(b.x-11*s,b.y+25*s),color,2*s);
    dl->AddLine(ImVec2(a.x+11*s,b.y-12*s),ImVec2(b.x-11*s,b.y-12*s),color,2*s);
    for(int half=0;half<2;++half){
        const float cyh=half?cy+17*s:cy-17*s;
        const float dir=half?1.0f:-1.0f;
        dl->AddCircleFilled(ImVec2(cx,cyh),8*s,skin,12);
        dl->AddCircle(ImVec2(cx,cyh),8*s,dark,12,1*s);
        dl->AddTriangleFilled(ImVec2(cx-12*s,cyh-7*s),ImVec2(cx+12*s,cyh-7*s),ImVec2(cx,cyh-19*s*dir),gold);
        dl->AddRectFilled(ImVec2(cx-11*s,cyh+8*s*dir),ImVec2(cx+11*s,cyh+19*s*dir),color);
        dl->AddLine(ImVec2(cx-10*s,cyh+10*s*dir),ImVec2(cx+10*s,cyh+10*s*dir),gold,1.2f*s);
    }
    DrawSuit(dl,ImVec2(cx,cy),suit,color,6*s);
    dl->AddRect(ImVec2(a.x+13*s,a.y+27*s),ImVec2(b.x-13*s,b.y-14*s),gold,0,0,.8f*s);
}

static bool Red(const Card& c){return c.suit==1||c.suit==2;}
static std::string RankText(int r){if(r==1)return "A";if(r==11)return "J";if(r==12)return "Q";if(r==13)return "K";return std::to_string(r);}
static void NewGame(State& s){s=State();std::vector<Card>d;for(int u=0;u<4;++u)for(int r=1;r<=13;++r){Card c={u,r,false};d.push_back(c);}for(int i=51;i>0;--i){int j=std::rand()%(i+1);std::swap(d[i],d[j]);}int n=0;for(int col=0;col<7;++col)for(int row=0;row<=col;++row){Card c=d[n++];c.faceUp=row==col;s.tableau[col].push_back(c);}while(n<52)s.stock.push_back(d[n++]);s.moves=0;s.won=false;}
static bool ValidTableau(const Card& c,const std::vector<Card>& p){if(p.empty())return c.rank==13;const Card&t=p.back();return t.faceUp&&Red(t)!=Red(c)&&t.rank==c.rank+1;}
static bool ValidFoundation(const Card& c,const std::vector<Card>& p){return p.empty()?c.rank==1:(p.back().suit==c.suit&&p.back().rank+1==c.rank);}
static void CheckWin(State&s){int n=0;for(int i=0;i<4;++i)n+=(int)s.foundation[i].size();s.won=n==52;}
using WindowChromeFn = void(*)(const char*,const char*,bool,bool&,bool&,bool&,bool,bool);
inline void Render(bool* open,bool english,WindowChromeFn drawChrome,const unsigned int* chibiTextures,unsigned int chibiBackgroundTexture){
 static State game;static bool initialized=false;static std::vector<State>undo;static double started=0;static bool timerRunning=false;static bool maximized=false;static bool chibiSkin=false;
 if(!initialized){std::srand((unsigned int)std::time(NULL));NewGame(game);initialized=true;}
 const char*title=english?"SOFI SOLITAIRE":"SOFI SOLITARIO";
 static ImVec2 restoredPos(0,0),restoredSize(760,560);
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
  const ImU32 winGray=IM_COL32(192,192,192,255),winDark=IM_COL32(0,0,0,255),winWhite=IM_COL32(255,255,255,255),winBlue=IM_COL32(0,0,128,255),winMid=IM_COL32(128,128,128,255);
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
   undo.clear();NewGame(game);started=ImGui::GetTime();timerRunning=true;
  }
  if(drawClassicButton("##SolUndo",english?"Undo":"Deshacer",ImVec2(X(132),Y(44)),ImVec2(112*scale,34*scale),!undo.empty())&&!undo.empty()){game=undo.back();undo.pop_back();}
  if(drawClassicButton("##SolClassic","Classic",ImVec2(X(520),Y(44)),ImVec2(80*scale,34*scale),true,!chibiSkin))chibiSkin=false;
  if(drawClassicButton("##SolChibi","Chibi",ImVec2(X(608),Y(44)),ImVec2(80*scale,34*scale),true,chibiSkin))chibiSkin=true;
  int secs=timerRunning?(int)(ImGui::GetTime()-started):0;char status[96];sprintf_s(status,sizeof(status),english?"Moves: %d    Time: %02d:%02d":"Movimientos: %d    Tiempo: %02d:%02d",game.moves,secs/60,secs%60);dl->AddText(ImGui::GetFont(),ImGui::GetFontSize()*scale,ImVec2(X(296),Y(51)),IM_COL32(0,0,0,255),status);
  const float top=Y(82), cw=72*scale,ch=94*scale;const ImU32 green=IM_COL32(0,105,48,255),white=IM_COL32(255,255,255,255),black=IM_COL32(20,20,20,255),red=IM_COL32(190,0,0,255),edge=IM_COL32(20,55,30,255);
  const ImVec2 boardMin(p.x+8.0f,top-7.0f*scale),boardMax(p.x+z.x-8.0f,p.y+z.y-10.0f);
  if(chibiSkin&&chibiBackgroundTexture)dl->AddImage((ImTextureID)(intptr_t)chibiBackgroundTexture,boardMin,boardMax);
  else dl->AddRectFilled(boardMin,boardMax,green);
  auto cardDraw=[&](ImVec2 at,const Card*c,bool back){
   ImVec2 mx(at.x+cw,at.y+ch);
   if(back){DrawClassicBack(dl,at,mx,scale);return;}
   dl->AddRectFilled(at,mx,white,3.0f*scale);
   dl->AddRect(at,mx,edge,3.0f*scale,0,1.0f*scale);
   if(!c)return;
   ImU32 col=Red(*c)?red:black;
   const int portrait=(c->rank==11)?0:((c->rank==12)?1:((c->rank==13)?2:-1));
   if(chibiSkin&&portrait>=0&&chibiTextures&&chibiTextures[portrait]){
      dl->AddImage((ImTextureID)(intptr_t)chibiTextures[portrait],ImVec2(at.x+2*scale,at.y+2*scale),ImVec2(mx.x-2*scale,mx.y-2*scale));
   } else if(!chibiSkin&&(c->rank==11||c->rank==12||c->rank==13)){
      DrawClassicCourt(dl,at,mx,c->rank,c->suit,col,scale);
   } else if(!chibiSkin){
      DrawClassicPips(dl,at,mx,c->rank,c->suit,col,scale);
   }
   std::string t=RankText(c->rank);
   dl->AddText(ImGui::GetFont(),ImGui::GetFontSize()*scale,ImVec2(at.x+5*scale,at.y+4*scale),col,t.c_str());
   DrawSuit(dl,ImVec2(at.x+20*scale,at.y+10*scale),c->suit,col,3.2f*scale);
   dl->AddText(ImGui::GetFont(),ImGui::GetFontSize()*scale,ImVec2(mx.x-13*scale,mx.y-17*scale),col,t.c_str());
   DrawSuit(dl,ImVec2(mx.x-9*scale,mx.y-7*scale),c->suit,col,3.2f*scale);
  }
  auto save=[&](){undo.push_back(game);if(undo.size()>200)undo.erase(undo.begin());if(!timerRunning){started=ImGui::GetTime();timerRunning=true;}};
  auto drop=[&](int type,std::vector<Card>&dest){if(!ImGui::BeginDragDropTarget())return;const ImGuiPayload*pl=ImGui::AcceptDragDropPayload("SOFI_SOLITAIRE_CARD");if(pl&&pl->DataSize==(int)(sizeof(int)*3)){const int*d=(const int*)pl->Data;int st=d[0],si=d[1],ci=d[2];std::vector<Card>*src=NULL;if(st==0&&si==0)src=&game.waste;else if(st==1&&si>=0&&si<7)src=&game.tableau[si];if(src&&ci>=0&&ci<(int)src->size()){Card moving=(*src)[ci];bool valid=type==1?ValidTableau(moving,dest):(ci==(int)src->size()-1&&ValidFoundation(moving,dest));if(valid&&src!=&dest){save();for(int n=ci;n<(int)src->size();++n)dest.push_back((*src)[n]);src->erase(src->begin()+ci,src->end());if(st==1&&!src->empty()&&!src->back().faceUp)src->back().faceUp=true;++game.moves;CheckWin(game);}}}ImGui::EndDragDropTarget();};
  ImVec2 stock(X(20),top),waste(X(108),top);ImGui::SetCursorScreenPos(stock);ImGui::InvisibleButton("##SolStock",ImVec2(cw,ch));
  if(ImGui::IsItemClicked()&&(!game.stock.empty()||!game.waste.empty())){save();if(!game.stock.empty()){Card c=game.stock.back();game.stock.pop_back();c.faceUp=true;game.waste.push_back(c);}else{while(!game.waste.empty()){Card c=game.waste.back();game.waste.pop_back();c.faceUp=false;game.stock.push_back(c);}}++game.moves;}
  if(!game.stock.empty())cardDraw(stock,NULL,true);else dl->AddRect(stock,ImVec2(stock.x+cw,stock.y+ch),IM_COL32(220,235,220,255),4);
  ImGui::SetCursorScreenPos(waste);ImGui::InvisibleButton("##SolWaste",ImVec2(cw,ch));if(!game.waste.empty()){cardDraw(waste,&game.waste.back(),false);if(ImGui::BeginDragDropSource()){int pl[3]={0,0,(int)game.waste.size()-1};ImGui::SetDragDropPayload("SOFI_SOLITAIRE_CARD",pl,sizeof(pl));cardDraw(ImGui::GetCursorScreenPos(),&game.waste.back(),false);ImGui::EndDragDropSource();}}
  for(int f=0;f<4;++f){ImVec2 at(X(330)+f*(cw+10*scale),top);ImGui::SetCursorScreenPos(at);ImGui::InvisibleButton((std::string("##SolFoundation")+std::to_string(f)).c_str(),ImVec2(cw,ch));if(!game.foundation[f].empty())cardDraw(at,&game.foundation[f].back(),false);else dl->AddRect(at,ImVec2(at.x+cw,at.y+ch),IM_COL32(205,225,205,255),4);drop(2,game.foundation[f]);}
  for(int col=0;col<7;++col){float x=X(20)+col*(cw+20*scale),y=top+116*scale;ImVec2 at(x,y);ImGui::SetCursorScreenPos(at);ImGui::InvisibleButton((std::string("##SolTableauTarget")+std::to_string(col)).c_str(),ImVec2(cw,ch));drop(1,game.tableau[col]);if(game.tableau[col].empty())dl->AddRect(at,ImVec2(x+cw,y+ch),IM_COL32(205,225,205,255),4);
   for(size_t k=0;k<game.tableau[col].size();++k){Card&c=game.tableau[col][k];ImVec2 pos(x,y);cardDraw(pos,&c,!c.faceUp);ImGui::SetCursorScreenPos(pos);ImGui::PushID(col*100+(int)k);ImGui::InvisibleButton("##SolTableauCard",ImVec2(cw,c.faceUp&&k+1<game.tableau[col].size()?25*scale:ch));drop(1,game.tableau[col]);if(c.faceUp&&ImGui::BeginDragDropSource()){int pl[3]={1,col,(int)k};ImGui::SetDragDropPayload("SOFI_SOLITAIRE_CARD",pl,sizeof(pl));cardDraw(ImGui::GetCursorScreenPos(),&c,false);ImGui::EndDragDropSource();}ImGui::PopID();y+=c.faceUp?25*scale:16*scale;}
  }
  if(game.won){ImGui::SetCursorScreenPos(ImVec2(p.x+z.x*.5f-95*scale,p.y+z.y-43*scale));ImGui::TextColored(ImVec4(1,1,.7f,1),english?"YOU WIN!":"¡GANASTE!");}
 }
 ImGui::End();ImGui::PopStyleColor(6);ImGui::PopStyleVar(5);
}
}
