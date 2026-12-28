#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <vector>
#include <set>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include "vendor/minhook-1.3.4/include/MinHook.h"
#include "ticket_pricing_native.h"

struct Vec2 { float x,y; };
struct Cost { int amount,type; };
struct Point { Vec2 position; void* pointer; };
struct Record {
    void* park=nullptr; void* player=nullptr; void* manager=nullptr;
    void* building=nullptr; unsigned uid=0;
    void* roads=nullptr; std::vector<Point> points; std::vector<Cost> costs;
    ULONGLONG time=0; bool valid=false;
};
static Record last, working;
static unsigned captureDepth=0;
static unsigned pathCommandDepth=0;
static bool undoing=false, initialized=false, supported=false, ownsPause=false;
static void* pausePark=nullptr;
static HMODULE module;
static HWND statusLabel, gameWindow;
static wchar_t logPath[MAX_PATH];
static DWORD inputThread;
static volatile LONG requestedAction=0, publishedState=0, publishedTime=0;
using TimeValue=float(__thiscall*)(void*);
using Getter=void*(__stdcall*)();
static Getter getParkTime;
static TimeValue getTotalTime;
using Place=void*(__thiscall*)(void*);
using Destroy=void(__thiscall*)(void*,void*);
using Charge=bool(__thiscall*)(void*,int,int);
using RoadCreate=void(__thiscall*)(void*,const Vec2&,const Vec2&);
using PointCreate=void*(__thiscall*)(void*,const Vec2&,bool);
using PathCommand=bool(__thiscall*)(void*,int,void*);
using RoadGet=void*(__thiscall*)(void*,const Vec2&);
using RoadDestroy=void(__thiscall*)(void*,const Vec2&);
using Pause=void(__thiscall*)(void*,bool);
using Money=int(__thiscall*)(void*);
using UID=unsigned(__thiscall*)(void*);
static Getter getPark,getPlayer,getManager,getRoads;
static Place realPlace;
static Destroy realDestroy;
static Charge realCharge;
static RoadCreate realRoadCreate;
static PointCreate realPointCreate;
static PathCommand realPathCommand;
static RoadGet roadGet;
static RoadDestroy roadDestroy;
static Pause pauseGame;
static Money getMoney;
static UID getUID;
static void Log(const char* s) { FILE* f=nullptr; if(_wfopen_s(&f,logPath,L"a")==0 && f) {fprintf(f,"%s\n",s);fclose(f);} }
static bool Read(const void* p,void* out,size_t size) {SIZE_T n=0;return p&&ReadProcessMemory(GetCurrentProcess(),p,out,size,&n)&&n==size;}
static void Status(const wchar_t* text) {if(statusLabel)SetWindowTextW(statusLabel,text);}
static void Clear(const char* reason) { last=Record{};Log(reason); }
static void Begin() { working=Record{};working.park=getPark();working.player=getPlayer();working.manager=getManager();last=Record{}; }
static void Commit() {working.time=GetTickCount64();working.valid=working.park&&working.player&&(working.building||!working.points.empty());last=working;Log(last.valid?"Undo recorded for last placement.":"Placement not reversible; undo history cleared.");}
static void* __fastcall HookPlace(void* self,void*) {
    bool outer=!undoing && captureDepth++==0;
    if(outer)Begin();
    void* building=realPlace(self);
    if(outer&&building) {working.building=building;working.uid=getUID(building);}
    if(!undoing) {--captureDepth;if(outer)Commit();}
    return building;
}
static void __fastcall HookDestroy(void* self,void*,void* unit) {
    if(!undoing&&last.valid&&last.building==unit)Clear("Undo invalidated: building removed by game.");
    realDestroy(self,unit);
}
static bool __fastcall HookCharge(void* self,void*,int amount,int type) {
    int before=(captureDepth&&!undoing)?getMoney(self):0;
    bool okay=realCharge(self,amount,type);
    if(captureDepth&&!undoing&&okay&&amount>0) {
        int delta=before-getMoney(self);
        if(delta>0)working.costs.push_back(Cost{delta,type});
    }
    return okay;
}
static std::vector<Point> Scan(void* roads,const Vec2& a,const Vec2& b) {
    std::vector<Point> result;
    if(!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(b.x)||!std::isfinite(b.y))return result;
    if(std::fabs(a.x)>100000||std::fabs(a.y)>100000||std::fabs(b.x)>100000||std::fabs(b.y)>100000)return result;
    int x0=int(std::floor(std::min(a.x,b.x)))-1,x1=int(std::ceil(std::max(a.x,b.x)))+1;
    int y0=int(std::floor(std::min(a.y,b.y)))-1,y1=int(std::ceil(std::max(a.y,b.y)))+1;
    if(x1-x0>128||y1-y0>128||(x1-x0+1)*(y1-y0+1)>1024)return result;
    std::set<void*> seen;
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x) {Vec2 point{float(x),float(y)};void* p=roadGet(roads,point);if(p&&seen.insert(p).second)result.push_back(Point{point,p});}
    return result;
}
static void RecordPoint(void* roads,const Vec2& position,void* pointer){
    if(!pointer)return;
    working.roads=roads;
    for(const auto& point:working.points)if(point.pointer==pointer)return;
    working.points.push_back(Point{position,pointer});
}
static void* __fastcall HookPointCreate(void* self,void*,const Vec2& point,bool update){
    // Point creation is also used by buildings and scenery; only path commands belong here.
    if(undoing||!pathCommandDepth)return realPointCreate(self,point,update);
    void* before=roadGet(self,point);
    void* result=realPointCreate(self,point,update);
    if(result&&result!=before)RecordPoint(self,point,result);
    return result;
}
static bool __fastcall HookPathCommand(void* self,void*,int command,void* widget){
    if(undoing||command!=0x71)return realPathCommand(self,command,widget);
    bool outer=captureDepth++==0;if(outer)Begin();++pathCommandDepth;
    bool result=realPathCommand(self,command,widget);
    --pathCommandDepth;--captureDepth;if(outer)Commit();return result;
}
static void __fastcall HookRoadCreate(void* self,void*,const Vec2& a,const Vec2& b) {
    bool outer=!undoing&&captureDepth++==0;
    bool capture=outer||(!undoing&&pathCommandDepth);
    std::vector<Point> before;
    if(outer)Begin();if(capture)before=Scan(self,a,b);
    realRoadCreate(self,a,b);
    if(capture){
        auto after=Scan(self,a,b);std::set<void*> existed;for(const auto& p:before)existed.insert(p.pointer);
        for(const auto& p:after)if(!existed.count(p.pointer))RecordPoint(self,p.position,p.pointer);
        working.roads=self;
    }
    if(!undoing){--captureDepth;if(outer)Commit();}
}
static bool Valid() {
    if(!last.valid||GetTickCount64()-last.time>120000)return false;
    if(getPark()!=last.park||getPlayer()!=last.player||getManager()!=last.manager)return false;
    if(last.building){
        // UID accessor is verified to read offset 0x28 before hooks are installed.
        unsigned current=0;if(!Read(static_cast<BYTE*>(last.building)+0x28,&current,4)||current!=last.uid)return false;
    }
    if(last.roads){if(getRoads()!=last.roads)return false;for(const auto& p:last.points)if(roadGet(last.roads,p.position)!=p.pointer)return false;}
    return true;
}
static void TogglePause() {
    void* park=getPark();if(!park)return;
    if(pausePark!=park){ownsPause=false;pausePark=park;}
    pauseGame(park,!ownsPause);ownsPause=!ownsPause;
    Log(ownsPause?"Tools pause acquired.":"Tools pause released.");
}
static void Undo() {
    if(!Valid()){Clear("Undo rejected: placement expired or park/object changed.");Status(L"No reversible last placement");return;}
    // Retain our own pause reference; never release a menu's/game's pause.
    if(!ownsPause)TogglePause();
    Record record=last;last=Record{};undoing=true;
    if(record.building)realDestroy(record.manager,record.building);
    for(auto it=record.points.rbegin();it!=record.points.rend();++it)roadDestroy(record.roads,it->position);
    for(const auto& c:record.costs)realCharge(record.player,-c.amount,c.type);
    undoing=false;Log("Last placement removed and captured costs reversed. Terrain changes are not restored.");Status(L"Undone; paused (Resume to play)");
}
static BOOL CALLBACK FindGame(HWND w,LPARAM) {DWORD pid=0;GetWindowThreadProcessId(w,&pid);RECT r{};GetClientRect(w,&r);if(pid==GetCurrentProcessId()&&IsWindowVisible(w)&&r.right>600&&r.bottom>400){gameWindow=w;return FALSE;}return TRUE;}
static bool Initialize() {
    GetModuleFileNameW(module,logPath,MAX_PATH);wchar_t* slash=wcsrchr(logPath,L'\\');if(slash)wcscpy_s(slash+1,MAX_PATH-(slash+1-logPath),L"JPOGTools.log");
    HMODULE game=GetModuleHandleW(nullptr);
    auto symbol=[&](const char* name){return GetProcAddress(game,name);};
    getPark=reinterpret_cast<Getter>(symbol("?GetParkManager@AParkManager@@SGPAV1@XZ"));
    getParkTime=reinterpret_cast<Getter>(symbol("?GetParkTime@AParkManager@@SGPAVAParkTime@@XZ"));
    getTotalTime=reinterpret_cast<TimeValue>(symbol("?GetTotalParkTime@AParkTime@@QBEMXZ"));
    getPlayer=reinterpret_cast<Getter>(symbol("?GetPlayerInfo@AParkManager@@SGPAVAPlayerInfo@@XZ"));
    getManager=reinterpret_cast<Getter>(symbol("?GetUnitManager@AUnitManager@@SGPAV1@XZ"));
    getRoads=reinterpret_cast<Getter>(symbol("?GetRoadNetwork@ARoadNetwork@@SGPAV1@XZ"));
    pauseGame=reinterpret_cast<Pause>(symbol("?Pause@AParkManager@@QAEX_N@Z"));
    getMoney=reinterpret_cast<Money>(symbol("?GetPlayerMoney@APlayerInfo@@QBEHXZ"));
    getUID=reinterpret_cast<UID>(symbol("?GetUID@AUnit@@QBEIXZ"));
    roadGet=reinterpret_cast<RoadGet>(symbol("?GetRoadPoint@ARoadNetwork@@QBEPAVARoadPoint@@ABVTVector2@Toshi@@@Z"));
    roadDestroy=reinterpret_cast<RoadDestroy>(symbol("?DestroyRoadPoint@ARoadNetwork@@QAEXABVTVector2@Toshi@@@Z"));
    void* place=reinterpret_cast<void*>(symbol("?PlaceBuilding@ABuildPlacementState@@IAEPAVAUnitBuilding@@XZ"));
    void* destroy=reinterpret_cast<void*>(symbol("?DestroyUnit@AUnitManager@@QAEXPAVAUnit@@@Z"));
    void* charge=reinterpret_cast<void*>(symbol("?HaveCost@APlayerInfo@@QAE_NHW4MoneyType@1@@Z"));
    void* roads=reinterpret_cast<void*>(symbol("?CreateRoad@ARoadNetwork@@QAEXABVTVector2@Toshi@@0@Z"));
    void* point=reinterpret_cast<void*>(symbol("?CreateRoadPoint@ARoadNetwork@@QAEPAVARoadPoint@@ABVTVector2@Toshi@@_N@Z"));
    void* pathCommand=reinterpret_cast<void*>(symbol("?ProcessCommand@APathLayingState@@UAE_NW4eSimJPCommandEnum@AGUICommands@@PAVTGUIWidget@Toshi@@@Z"));
    if(!getPark||!getPlayer||!getManager||!getRoads||!pauseGame||!getMoney||!getUID||!roadGet||!roadDestroy||!place||!destroy||!charge||!roads||!point||!pathCommand){Log("Unsupported executable: required exports missing.");return false;}
    BYTE uidBytes[4]{};Read(reinterpret_cast<void*>(getUID),uidBytes,4);
    if(uidBytes[0]!=0x8b||uidBytes[1]!=0x41||uidBytes[2]!=0x28||uidBytes[3]!=0xc3){Log("Unsupported UID accessor layout.");return false;}
    MH_STATUS result=MH_Initialize();if(result!=MH_OK){Log("MinHook initialization failed.");return false;}
    if(MH_CreateHook(place,reinterpret_cast<void*>(&HookPlace),reinterpret_cast<void**>(&realPlace))!=MH_OK||
       MH_CreateHook(destroy,reinterpret_cast<void*>(&HookDestroy),reinterpret_cast<void**>(&realDestroy))!=MH_OK||
       MH_CreateHook(charge,reinterpret_cast<void*>(&HookCharge),reinterpret_cast<void**>(&realCharge))!=MH_OK||
       MH_CreateHook(roads,reinterpret_cast<void*>(&HookRoadCreate),reinterpret_cast<void**>(&realRoadCreate))!=MH_OK||
       MH_CreateHook(point,reinterpret_cast<void*>(&HookPointCreate),reinterpret_cast<void**>(&realPointCreate))!=MH_OK||
       MH_CreateHook(pathCommand,reinterpret_cast<void*>(&HookPathCommand),reinterpret_cast<void**>(&realPathCommand))!=MH_OK){Log("Placement hooks unavailable; tools disabled.");MH_Uninitialize();return false;}
    if(MH_EnableHook(MH_ALL_HOOKS)!=MH_OK){MH_Uninitialize();return false;}
    EnumWindows(FindGame,0);if(!gameWindow){Log("Game window not found.");MH_Uninitialize();return false;}
    inputThread=GetCurrentThreadId();Log("Native pause and experimental one-step placement undo hooks enabled.");return true;
}
extern "C" __declspec(dllexport) void __stdcall JPOGToolsTick() {
    if(!initialized){initialized=true;supported=Initialize();}
    if(!supported||GetCurrentThreadId()!=inputThread)return;
    void* park=getPark();if(park!=pausePark){ownsPause=false;pausePark=park;Clear("Park changed; undo/pause ownership reset.");}
    LONG action=InterlockedExchange(&requestedAction,0);
    if(action==1)TogglePause();if(action==2)Undo();
    InterlockedExchange(&publishedState,(park?1:0)|(ownsPause?2:0)|(Valid()?4:0)|8);
    if(park&&getParkTime&&getTotalTime){void* clock=getParkTime();if(clock)InterlockedExchange(&publishedTime,LONG(getTotalTime(clock)*1000.f));}
    TicketPricingNative::Tick(module,ownsPause,Log);
    static bool wasPause=false,wasUndo=false;
    DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    bool pause=pid==GetCurrentProcessId()&&(GetAsyncKeyState(VK_F6)&0x8000);
    bool undo=pid==GetCurrentProcessId()&&(GetAsyncKeyState(VK_F7)&0x8000);
    if(pause&&!wasPause)TogglePause();if(undo&&!wasUndo)Undo();wasPause=pause;wasUndo=undo;
}
extern "C" __declspec(dllexport) void __stdcall JPOGToolsRequest(int action){if(action==1||action==2)InterlockedCompareExchange(&requestedAction,action,0);}
extern "C" __declspec(dllexport) int __stdcall JPOGToolsState(){return InterlockedCompareExchange(&publishedState,0,0);}
extern "C" __declspec(dllexport) int __stdcall JPOGToolsTime(){return InterlockedCompareExchange(&publishedTime,0,0);}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH){module=instance;DisableThreadLibraryCalls(instance);}return TRUE;}



