#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../controller/vehicle_context.h"
#include "vendor/minhook-1.3.4/include/MinHook.h"

// Experimental in-engine GUI adapter. No HWNDs, font substitution, or input
// synthesis. All widgets, labels, hit testing and actions belong to Toshi.
namespace {
using Getter = void* (__stdcall*)();
using MemberGet = void* (__thiscall*)(void*);
using StringGet = void* (__thiscall*)(void*, void*, const char*);
using LabelGet = void* (__thiscall*)(void*, void*, const wchar_t*);
using Dtor = void (__thiscall*)(void*);
using FindStyle = void* (__thiscall*)(void*, const void*);
using FindParameter = int (__thiscall*)(void*, const void*);
using GetBox = void (__thiscall*)(void*, int*);
using FindChild = void* (__thiscall*)(void*, const char*);
using SetName = void (__thiscall*)(void*, const void*);
using AddChild = void (__thiscall*)(void*, void*, bool);
using Pair = void (__thiscall*)(void*, int, int);
using Size = void (__thiscall*)(void*, int&, int&);
using Flag = void (__thiscall*)(void*, bool);
using VoidMember = void (__thiscall*)(void*);
using CountMember = int (__thiscall*)(void*);
using Label = void (__thiscall*)(void*, int, const void*);
using AddAction = void* (__stdcall*)(void*, int, int);
using Fire = void (__thiscall*)(void*, void*, void*);
Getter getGui, getPool, getLocale;
MemberGet getScreen, createWidget;
StringGet poolGet;
LabelGet localeGet;
Dtor stringDestroy, labelDestroy;
FindStyle findStyle;
FindParameter findParameter;
GetBox getBox;
FindChild findChild;
SetName setName;
int labelIndex=0,iconIndex=1;
AddChild addChild;
Pair position, size;
Size getSize;
Flag visible, enabled;
VoidMember orderFront;
using WidgetLayout = void (__thiscall*)(void*, short, short);
WidgetLayout layoutButton;
CountMember childCount;
using PaintScreen = void (__thiscall*)(void*, void*);
using BoolMember = bool (__thiscall*)(void*);
PaintScreen originalPaint;
BoolMember isVisible;
void* paintedScreen;
using WidgetPaint = bool (__thiscall*)(void*, void*);
WidgetPaint originalWidgetPaint;
bool paintSeen[3]{};
Label label;
AddAction addAction;
Fire originalFire;
using ReadTexture = void* (__thiscall*)(void*, unsigned char*, int, int&, int&);
using TextureID = short (__thiscall*)(void*, void*);
using SectionSet = void (__thiscall*)(void*, short, const void*, int,int,int,int,int,bool,bool,bool);
using TextureLabel = void (__thiscall*)(void*, int, void*);
MemberGet getFactory;
Getter newSection;
ReadTexture readTexture;
TextureID textureID;
SectionSet sectionSet;
TextureLabel textureLabel;
void* sections[4]{};
GameContextReader contextReader;
void* screen;
void* widgets[3]{};
void* iconWidgets[3]{};
bool attempted, ready, failed;
DWORD owner;
HMODULE self;
void (__stdcall* request)(int);
unsigned (__stdcall* state)();
void (__stdcall* openMods)(BOOL);

void Log(const char* message) {
    wchar_t path[MAX_PATH]; GetModuleFileNameW(self,path,MAX_PATH);
    wchar_t* slash=wcsrchr(path,L'\\'); if(!slash)return;
    wcscpy_s(slash+1,MAX_PATH-(slash+1-path),L"JPOGNativeHUD.log");
    FILE* f=nullptr; if(!_wfopen_s(&f,path,L"a")&&f){fprintf(f,"%s\n",message);fclose(f);}
}
template<class T> bool Resolve(T& target, HMODULE module, const char* name) {
    target=reinterpret_cast<T>(module?GetProcAddress(module,name):nullptr);
    if(!target)Log(name);return target!=nullptr;
}
void __fastcall OnFire(void* context, void*, void* widget, void* action) {
    if(widget&&widget==widgets[0]){if(request)request(1);Log("Native Pause activated");return;}
    if(widget&&widget==widgets[1]){if(request)request(2);Log("Native Undo activated");return;}
    if(widget&&widget==widgets[2]){if(openMods){openMods(FALSE);openMods(TRUE);openMods(FALSE);}Log("Native Mods activated");return;}
    originalFire(context,widget,action);
}
void __fastcall OnPaintScreen(void* target,void*,void* start) {
    if(isVisible(target))paintedScreen=target;
    originalPaint(target,start);
}
bool __fastcall OnWidgetPaint(void* target,void*,void* display) {
    for(int i=0;i<3;++i)if(target==widgets[i]&&!paintSeen[i]){paintSeen[i]=true;int rectangle[4]{};getBox(target,rectangle);char message[160];sprintf_s(message,"Custom widget %d rendered at %d,%d %dx%d; labels %d icons %d",i,rectangle[0],rectangle[1],rectangle[2],rectangle[3],labelIndex,iconIndex);Log(message);}
    return originalWidgetPaint(target,display);
}
bool Init() {
    HMODULE game=GetModuleHandleW(nullptr), gui=GetModuleHandleW(L"TGuiInterface.dll"), kernel=GetModuleHandleW(L"TKernelInterface.dll");
    if(!gui||!kernel)return false;
    bool ok=true;
#define R(v,m,n) ok=Resolve(v,m,n)&&ok
    R(getGui,game,"?GetGUISystem@AGUISystem@@SGPAV1@XZ");
    R(getPool,kernel,"?GetCStringPool@TSystem@Toshi@@SGPAVTCStringPool@2@XZ");
    R(getLocale,kernel,"?GetLocale@TSystem@Toshi@@SGPAVTLocale@2@XZ");
    R(poolGet,kernel,"?Get@TCStringPool@Toshi@@QAE?AVTPCString@2@PBD@Z");
    R(localeGet,kernel,"?GetTemporary@TLocale@Toshi@@QAE?AVTLString@2@PBG@Z");
    R(stringDestroy,kernel,"??1TPCString@Toshi@@QAE@XZ");
    R(labelDestroy,kernel,"??1TLString@Toshi@@QAE@XZ");
    R(getScreen,game,"?GetScreen@AGUISystem@@QBEPAVTGUIScreen@Toshi@@XZ");
    R(findStyle,gui,"?FindStyleInstance@TGUIInterface@Toshi@@QBEPAVTGUIStyle@2@ABVTPCString@2@@Z");
    R(findParameter,gui,"?FindParameter@TGUIStyle@Toshi@@QBEHABVTPCString@2@@Z");
    R(getBox,gui,"?GetBBox@TGUIWidget@Toshi@@QBEXAAVTGUIRectangle@2@@Z");
    R(findChild,gui,"?FindNamedChild@TGUIWidget@Toshi@@QBEPAV12@PBD@Z");
    R(setName,gui,"?SetName@TGUIWidget@Toshi@@QAEXABVTPCString@2@@Z");
    R(createWidget,gui,"?CreateWidget@TGUIStyle@Toshi@@QAEPAVTGUIWidget@2@XZ");
    R(addChild,gui,"?AddWidget@TGUIWidget@Toshi@@QAEXPAV12@_N@Z");
    R(position,gui,"?SetPosition@TGUIWidget@Toshi@@QAEXHH@Z");
    R(size,gui,"?SetFixedSize@TGUIWidget@Toshi@@QAEXHH@Z");
    R(getSize,gui,"?GetSize@TGUIWidget@Toshi@@QBEXAAH0@Z");
    R(visible,gui,"?SetVisible@TGUIWidget@Toshi@@QAEX_N@Z");
    R(enabled,gui,"?SetEnabled@TGUIWidget@Toshi@@QAEX_N@Z");
    R(orderFront,gui,"?OrderToFront@TGUIWidget@Toshi@@QAEXXZ");
    R(layoutButton,GetModuleHandleW(L"PGUICore.dll"),"?Layout@PGUIPushButton@@UAEXFF@Z");
    R(childCount,gui,"?GetChildCount@TGUIWidget@Toshi@@QBEHXZ");
    R(isVisible,gui,"?IsVisible@TGUIWidget@Toshi@@QBE_NXZ");
    R(label,gui,"?SetParameter@TGUIWidget@Toshi@@QAEXHABVTLString@2@@Z");
    R(addAction,game,"?AddWidgetAction@AGUIInputContext@@SGPAVTGUIWidgetAction@Toshi@@PAVTGUIWidget@3@HW4eSimJPCommandEnum@AGUICommands@@@Z");
    HMODULE renderer=GetModuleHandleW(L"PGUIRenderer.dll");
    R(getFactory,gui,"?GetTextureFactory@TGUIInterface@Toshi@@QBEPAVTGUITextureFactory@2@XZ");
    R(readTexture,renderer,"?ReadPPM@PGUITRTextureFactory@@QAEPAVTTextureResource@Toshi@@PAEHAAH1@Z");
    R(textureID,renderer,"?GetTextureID@PGUITRTextureFactory@@QAEFPAVTTextureResource@Toshi@@@Z");
    R(newSection,gui,"?CreateObject@TGUITextureSection@Toshi@@CGPAVTObject@2@XZ");
    R(sectionSet,gui,"?Set@TGUITextureSection@Toshi@@QAEXFABVTPCString@2@HHHHH_N11@Z");
    R(textureLabel,gui,"?SetParameter@TGUIWidget@Toshi@@QAEXHPAVTGUITextureSection@2@@Z");
    void* interfaceGetter=GetProcAddress(game,"?GetGUIInterface@AGUISystem@@QBE?AV?$TManagedPtr@VTGUIInterface@Toshi@@@Toshi@@XZ");
    // Verified accessor reads the managed pointer at +0x24. Do not assume this
    // layout on other game builds or increment a reference without releasing it.
    const unsigned char prefix[]={0x8b,0x54,0x24,0x04,0x8b,0x41,0x24};
    if(!interfaceGetter||memcmp(interfaceGetter,prefix,sizeof(prefix))){Log("Unsupported GUI interface accessor");ok=false;}
    if(!ok)return false;
    void* fire=GetProcAddress(game,"?FireWidgetAction@AGUIInputContext@@UAEXPAVTGUIWidget@Toshi@@PAVTGUIWidgetAction@3@@Z");
    MH_STATUS result=MH_Initialize();
    if(!fire||(result!=MH_OK&&result!=MH_ERROR_ALREADY_INITIALIZED))return false;
    if(MH_CreateHook(fire,OnFire,reinterpret_cast<void**>(&originalFire))!=MH_OK)return false;
    if(MH_EnableHook(fire)!=MH_OK)return false;
    void* paint=GetProcAddress(gui,"?Paint@TGUIScreen@Toshi@@IAEXPAVTGUIWidget@2@@Z");
    if(!paint||MH_CreateHook(paint,OnPaintScreen,reinterpret_cast<void**>(&originalPaint))!=MH_OK||MH_EnableHook(paint)!=MH_OK)return false;
    void* widgetPaint=GetProcAddress(gui,"?OnPaint@TGUIWidget@Toshi@@UAE_NPAVTGUIDisplayContext@2@@Z");
    if(!widgetPaint||MH_CreateHook(widgetPaint,OnWidgetPaint,reinterpret_cast<void**>(&originalWidgetPaint))!=MH_OK||MH_EnableHook(widgetPaint)!=MH_OK)return false;
    auto tools=GetModuleHandleW(L"JPOGTools.dll");
    request=reinterpret_cast<decltype(request)>(GetProcAddress(tools,"JPOGToolsRequest"));
    state=reinterpret_cast<decltype(state)>(GetProcAddress(tools,"JPOGToolsState"));
    auto menu=GetModuleHandleW(L"JPOGModMenu.dll");
    openMods=reinterpret_cast<decltype(openMods)>(GetProcAddress(menu,"JPOGModMenuKey"));
    contextReader.Initialize(game);
    Log("Native exports resolved; waiting for GUI style");return true;
}
bool LoadIcons(void* interface) {
    void* factory=getFactory(interface);if(!factory)return false;
    const wchar_t* names[]={L"pause",L"undo",L"mods",L"resume"};
    for(int i=0;i<4;++i){
        wchar_t path[MAX_PATH];GetModuleFileNameW(self,path,MAX_PATH);
        auto slash=wcsrchr(path,L'\\');if(!slash)return false;
        swprintf_s(slash+1,MAX_PATH-(slash+1-path),L"JPOGHUD\\%s.ppm",names[i]);
        FILE* file=nullptr;if(_wfopen_s(&file,path,L"rb")||!file){Log("Icon file missing");return false;}
        std::vector<unsigned char> data(4132);size_t length=fread(data.data(),1,data.size(),file);fclose(file);
        if(length!=4132){Log("Unexpected icon size");return false;}
        int w=0,h=0;void* resource=readTexture(factory,data.data(),int(length),w,h);
        if(!resource||w!=32||h!=32){Log("Native icon decoding failed");return false;}
        short id=textureID(factory,resource);if(id<0){Log("Native texture registration failed");return false;}
        void* section=newSection();if(!section)return false;
        void* empty=nullptr;sectionSet(section,id,&empty,0,0,w,h,0,false,false,false);sections[i]=section;
    }
    Log("Loaded all four custom icons through native texture factory");return true;
}
void SetLabel(void* widget,const wchar_t* text) {
    void* value=nullptr;localeGet(getLocale(),&value,text);label(widget,labelIndex,&value);labelDestroy(&value);
}
void Tick() {
    if(failed)return;
    if(!attempted){attempted=true;owner=GetCurrentThreadId();ready=Init();if(!ready){failed=true;Log("Native HUD disabled: ABI resolution failed");return;}}
    if(owner!=GetCurrentThreadId())return;
    void* system=getGui(); if(!system)return;
    void* interface=*reinterpret_cast<void**>(static_cast<unsigned char*>(system)+0x24);if(!interface)return;
    void* current=paintedScreen;if(!current)return;
    // The engine clears the same screen between intro movies, front end and
    // parks. Only create HUD widgets after that UI state is ready, and verify
    // ownership by name rather than dereferencing a potentially freed pointer.
    unsigned flags=state?state():0;
    if(!(flags&1)&&contextReader.DetectUI()!=VehicleContext::Menu)return;
    // Widgets are engine owned. Never touch old pointers after screen changes.
    if(current!=screen){screen=current;memset(widgets,0,sizeof(widgets));memset(iconWidgets,0,sizeof(iconWidgets));}
    if(widgets[2]&&findChild(screen,"JPOG.Native.Mods")!=widgets[2]){
        memset(widgets,0,sizeof(widgets));memset(iconWidgets,0,sizeof(iconWidgets));memset(paintSeen,0,sizeof(paintSeen));
        memset(sections,0,sizeof(sections));Log("Engine rebuilt the screen; creating a new HUD generation");
    }
    if(!widgets[0]) {
        void* name=nullptr;poolGet(getPool(),&name,"tFrontendLabelledButton");
        void* style=findStyle(interface,&name);stringDestroy(&name);if(!style)return;
        poolGet(getPool(),&name,"LABEL");labelIndex=findParameter(style,&name);stringDestroy(&name);
        poolGet(getPool(),&name,"tIcon");void* iconStyle=findStyle(interface,&name);stringDestroy(&name);if(!iconStyle)return;
        poolGet(getPool(),&name,"ICON");iconIndex=findParameter(iconStyle,&name);stringDestroy(&name);
        if(labelIndex<0||iconIndex<0){failed=true;Log("Native style is missing required icon/label parameters");return;}
        if(!sections[0]&&!LoadIcons(interface)){failed=true;return;}
        const wchar_t* labels[]={L"Pause [F6]",L"Undo [F7]",L"Mods [F8]"};
        const char* names[]={"JPOG.Native.Pause","JPOG.Native.Undo","JPOG.Native.Mods"};
        for(int i=0;i<3;++i){
            void* widget=createWidget(style);if(!widget){failed=true;Log("Native button creation failed");return;}
            poolGet(getPool(),&name,names[i]);setName(widget,&name);stringDestroy(&name);
            widgets[i]=widget;SetLabel(widget,labels[i]);addChild(screen,widget,false);
            size(widget,160,42);addAction(widget,0x1000b,7);
            void* icon=createWidget(iconStyle);if(!icon){failed=true;return;}iconWidgets[i]=icon;
            textureLabel(icon,iconIndex,sections[i]);addChild(widget,icon,false);size(icon,32,32);position(icon,4,5);visible(icon,true);
        }
        Log("Created three engine-owned PGUIPushButton widgets");
    }
    int w=0,h=0;getSize(screen,w,h);
    for(int i=0;i<3;++i){position(widgets[i],w-170,145+(i==1?46:0));visible(widgets[i],i==2?(!(flags&1)||contextReader.IsPauseMenu()):bool(flags&1));enabled(widgets[i],i==1?bool(flags&4):i==0?request!=nullptr:true);layoutButton(widgets[i],short(w),short(h));}
    static int previousChildren=-1;int children=childCount(screen);if(children!=previousChildren){for(auto widget:widgets)orderFront(widget);previousChildren=children;}
    static bool loggedLayout=false;if(!loggedLayout){int bw=0,bh=0;getSize(widgets[2],bw,bh);char message[160];sprintf_s(message,"Screen %d x %d; button %d x %d; flags %u",w,h,bw,bh,flags);Log(message);loggedLayout=true;}
    static unsigned previous=~0u;if((flags&2)!=(previous&2)){SetLabel(widgets[0],flags&2?L"Resume [F6]":L"Pause [F6]");textureLabel(iconWidgets[0],iconIndex,sections[flags&2?3:0]);previous=flags;}
}
}
extern "C" __declspec(dllexport) void __stdcall JPOGNativeHUDTick(){Tick();}
extern "C" __declspec(dllexport) BOOL __stdcall JPOGNativeHUDReady(){return widgets[0]&&!failed;}
BOOL WINAPI DllMain(HINSTANCE module,DWORD why,LPVOID){if(why==DLL_PROCESS_ATTACH){self=module;DisableThreadLibraryCalls(module);}return TRUE;}
