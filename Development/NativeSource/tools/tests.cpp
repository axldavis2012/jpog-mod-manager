#include "tools.cpp"
#include <map>
#include <cstdlib>
static int parkMarker,playerMarker,managerMarker,roadsMarker,pauses=2,cash=10000;
static BYTE unit[128]{};
static std::map<std::pair<int,int>,uintptr_t> roadPoints;
static uintptr_t roadID=100;
static void* __stdcall Park(){return &parkMarker;}
static void* __stdcall Player(){return &playerMarker;}
static void* __stdcall Manager(){return &managerMarker;}
static void* __stdcall Roads(){return &roadsMarker;}
static int __fastcall Cash(void*,void*){return cash;}
static unsigned __fastcall UnitID(void* u,void*){return *reinterpret_cast<unsigned*>(static_cast<BYTE*>(u)+0x28);}
static bool __fastcall ChargeFake(void*,void*,int value,int){cash-=value;return true;}
static void __fastcall PauseFake(void*,void*,bool on){pauses+=on?1:-1;}
static void __fastcall DestroyFake(void*,void*,void*){}
static void* __fastcall PlaceFake(void*,void*){HookCharge(&playerMarker,nullptr,1250,3);return unit;}
static void* __fastcall RoadGetFake(void*,void*,const Vec2& p){auto it=roadPoints.find({int(p.x),int(p.y)});return it==roadPoints.end()?nullptr:reinterpret_cast<void*>(it->second);}
static void __fastcall RoadDestroyFake(void*,void*,const Vec2& p){roadPoints.erase({int(p.x),int(p.y)});}
static void __fastcall RoadCreateFake(void*,void*,const Vec2&,const Vec2&){roadPoints[{2,2}]=++roadID;roadPoints[{3,2}]=++roadID;HookCharge(&playerMarker,nullptr,40,4);}
static void* __fastcall PointCreateFake(void*,void*,const Vec2& p,bool){auto key=std::make_pair(int(p.x),int(p.y));if(!roadPoints.count(key))roadPoints[key]=++roadID;return reinterpret_cast<void*>(roadPoints[key]);}
static bool __fastcall PathCommandFake(void*,void*,int command,void* widget){
 if(command!=0x71)return false;
 HookCharge(&playerMarker,nullptr,150,8);
 if(!widget){Vec2 point{4,4};HookPointCreate(&roadsMarker,nullptr,point,true);}
 else {Vec2 a{1,2},b{3,2};HookRoadCreate(&roadsMarker,nullptr,a,b);}
 return true;
}
static void Check(bool yes,const char* name){if(!yes){printf("FAIL: %s\n",name);exit(1);}printf("PASS: %s\n",name);}
int main(){
 getPark=Park;getPlayer=Player;getManager=Manager;getRoads=Roads;
 getMoney=reinterpret_cast<Money>(&Cash);getUID=reinterpret_cast<UID>(&UnitID);
 pauseGame=reinterpret_cast<Pause>(&PauseFake);realCharge=reinterpret_cast<Charge>(&ChargeFake);
 realPlace=reinterpret_cast<Place>(&PlaceFake);realDestroy=reinterpret_cast<Destroy>(&DestroyFake);
 roadGet=reinterpret_cast<RoadGet>(&RoadGetFake);roadDestroy=reinterpret_cast<RoadDestroy>(&RoadDestroyFake);realRoadCreate=reinterpret_cast<RoadCreate>(&RoadCreateFake);
 realPointCreate=reinterpret_cast<PointCreate>(&PointCreateFake);realPathCommand=reinterpret_cast<PathCommand>(&PathCommandFake);
 *reinterpret_cast<unsigned*>(unit+0x28)=42;
 TogglePause();Check(ownsPause&&pauses==3,"Pause acquires only its own reference");
 TogglePause();Check(!ownsPause&&pauses==2,"Resume preserves external pause references");
 HookPlace(nullptr,nullptr);Check(Valid()&&last.building==unit&&last.costs.size()==1&&cash==8750,"Completed building and actual expense captured");
 Undo();Check(!last.valid&&cash==10000,"Building undo reverses captured expense once");
 Undo();Check(cash==10000,"Repeated undo cannot refund twice");
 HookPlace(nullptr,nullptr);HookDestroy(&managerMarker,nullptr,unit);Check(!last.valid,"External building removal invalidates undo");
 HookPlace(nullptr,nullptr);last.uid=77;Check(!Valid(),"Changed unit identity blocks undo");
 HookPlace(nullptr,nullptr);last.player=&managerMarker;Check(!Valid(),"Changed park/player identity blocks undo");
 HookPlace(nullptr,nullptr);last.time=GetTickCount64()-120001;Check(!Valid(),"Old undo history expires");
 cash=10000;roadPoints[{1,2}]=50;
 Vec2 a{1,2},b{3,2};HookRoadCreate(&roadsMarker,nullptr,a,b);
 Check(Valid()&&last.points.size()==2&&cash==9960,"Path capture records new points only");
 Undo();Check(roadPoints.size()==1&&roadPoints[{1,2}]==50&&cash==10000,"Path undo preserves pre-existing road point and refunds cost");
 HookRoadCreate(&roadsMarker,nullptr,a,b);roadPoints[{2,2}]=999;Check(!Valid(),"Modified road point blocks undo");
 Vec2 enormous{1000000,1000000};Check(Scan(&roadsMarker,a,enormous).empty(),"Out-of-range path rejected");
 roadPoints.clear();cash=10000;HookPathCommand(nullptr,nullptr,0x71,nullptr);
 Check(Valid()&&last.points.size()==1&&cash==9850,"Single path tile captures charge before point creation");
 Undo();Check(roadPoints.empty()&&cash==10000,"Single path tile removed and upfront cost refunded");
 roadPoints[{1,2}]=50;HookPathCommand(nullptr,nullptr,0x71,&parkMarker);
 Check(Valid()&&last.points.size()==2&&cash==9810,"Path command captures segment points and upfront charge");
 Undo();Check(roadPoints.size()==1&&roadPoints[{1,2}]==50&&cash==10000,"Segment undo preserves old point and reverses full command cost once");
 Vec2 unrelated{9,9};HookPointCreate(&roadsMarker,nullptr,unrelated,true);
 Check(!last.valid,"Non-path point creation is not recorded as user path placement");
 Check(pathCommandDepth==0,"Path command nesting balanced");
 Check(captureDepth==0,"Placement capture nesting balanced");
 puts("All placement-tools logic checks passed. Mocked engine calls do not establish gameplay compatibility.");
}
