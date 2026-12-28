#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <commctrl.h>
#pragma comment(lib,"comctl32.lib")
#include <dinput.h>
#include <xinput.h>
#include <unordered_map>
#include <memory>
#include <mutex>
#include <deque>
#include <cstdio>
#include <atomic>
#include "controller_core.h"
#include "vehicle_context.h"

// Per-object COM proxies intercept the existing DirectInput stream. No game
// executable edits, global hooks, synthetic OS keystrokes or graphics wrappers.
static HMODULE selfModule, systemInput, xinputModule;
static std::once_flag initialized;
static ControllerSettings settings;
static GameContextReader gameContext;
static bool autoVehicles = true;
static bool enabled = true, syncCursor = false;
static bool testMouseMode=false;
static int preferredController = -1;
static wchar_t basePath[MAX_PATH], logPath[MAX_PATH];
static void (__stdcall* optionalToolsTick)() = nullptr;
static void (__stdcall* optionalToolsRequest)(int) = nullptr;
static void (__stdcall* optionalModMenuTick)() = nullptr;
static void (__stdcall* optionalNativeHUDTick)() = nullptr;
static void (__stdcall* optionalModMenuKey)(BOOL) = nullptr;
static BOOL (__stdcall* optionalModMenuMouse)(BOOL) = nullptr;
static void (__stdcall* optionalModMenuInputFocus)(BOOL) = nullptr;
static BOOL (__stdcall* optionalModMenuMovePointer)(int,int) = nullptr;
static std::atomic<bool> modUiFocus{false};
static std::atomic<bool> modUiReleasePending{false};
static void ReleaseForModUI();
static std::mutex logMutex;
static void Log(const char* message) {
    std::lock_guard<std::mutex> guard(logMutex);
    FILE* f = nullptr;
    if (_wfopen_s(&f, logPath, L"a") == 0 && f) { fprintf(f, "%s\n", message); fclose(f); }
}
static void Init() {
    GetModuleFileNameW(selfModule, basePath, MAX_PATH);
    wchar_t* slash = wcsrchr(basePath, L'\\'); if (slash) slash[1] = 0;
    swprintf_s(logPath, L"%sJPOGController.log", basePath);
    wchar_t path[MAX_PATH]; GetSystemDirectoryW(path, MAX_PATH);
    wcscat_s(path, L"\\dinput8.dll"); systemInput = LoadLibraryW(path);
    GetSystemDirectoryW(path, MAX_PATH); wcscat_s(path, L"\\xinput1_4.dll");
    xinputModule = LoadLibraryW(path);
    if (!xinputModule) { GetSystemDirectoryW(path, MAX_PATH); wcscat_s(path, L"\\xinput9_1_0.dll"); xinputModule = LoadLibraryW(path); }
    swprintf_s(path, L"%sJPOGController.ini", basePath);
    enabled = GetPrivateProfileIntW(L"Controller", L"Enabled", 1, path) != 0;
    testMouseMode=GetPrivateProfileIntW(L"Controller",L"TestMouseMode",0,path)!=0;
    syncCursor = GetPrivateProfileIntW(L"Controller", L"SyncCursor", 0, path) != 0;
    preferredController = int(GetPrivateProfileIntW(L"Controller", L"ControllerIndex", -1, path));
    auto number = [&](const wchar_t* key, float fallback) {
        wchar_t buf[64], def[64]; swprintf_s(def, L"%.4f", fallback);
        GetPrivateProfileStringW(L"Controller", key, def, buf, 64, path); return float(_wtof(buf));
    };
    settings.deadzone = std::clamp(number(L"Deadzone", .22f), .05f, .90f);
    settings.cursorSpeed = std::clamp(number(L"CursorSpeed", 850.f), 50.f, 3000.f);
    settings.precision = std::clamp(number(L"PrecisionMultiplier", .30f), .05f, 1.f);
    settings.cameraSpeed = std::clamp(number(L"CameraSpeed", 300.f), 30.f, 2000.f);
    settings.aimSpeed = std::clamp(number(L"AimSpeed", 420.f), 30.f, 2000.f);
    autoVehicles = GetPrivateProfileIntW(L"Controller", L"AutoVehicles", 1, path) != 0;
    settings.jweLayout = GetPrivateProfileIntW(L"Controller", L"JWELayout", 1, path) != 0;
    if (GetPrivateProfileIntW(L"Controller", L"ToolsEnabled", 0, path)) {
        wchar_t toolsPath[MAX_PATH]; swprintf_s(toolsPath,L"%sJPOGTools.dll",basePath);
        HMODULE toolsModule = LoadLibraryW(toolsPath);
        if (toolsModule) {optionalToolsTick=reinterpret_cast<void(__stdcall*)()>(GetProcAddress(toolsModule,"JPOGToolsTick"));optionalToolsRequest=reinterpret_cast<void(__stdcall*)(int)>(GetProcAddress(toolsModule,"JPOGToolsRequest"));}
    }
    if (GetPrivateProfileIntW(L"Controller", L"ModMenuEnabled", 1, path)) {
        wchar_t menuPath[MAX_PATH]; swprintf_s(menuPath,L"%sJPOGModMenu.dll",basePath);
        HMODULE menuModule=LoadLibraryW(menuPath);
        if(menuModule) {
            optionalModMenuTick=reinterpret_cast<void(__stdcall*)()>(GetProcAddress(menuModule,"JPOGModMenuTick"));
            optionalModMenuKey=reinterpret_cast<void(__stdcall*)(BOOL)>(GetProcAddress(menuModule,"JPOGModMenuKey"));
            if(!GetPrivateProfileIntW(L"Controller",L"ModBrowserEnabled",1,path))optionalModMenuKey=nullptr;
            optionalModMenuMouse=reinterpret_cast<BOOL(__stdcall*)(BOOL)>(GetProcAddress(menuModule,"JPOGModMenuMouse"));
            optionalModMenuInputFocus=reinterpret_cast<void(__stdcall*)(BOOL)>(GetProcAddress(menuModule,"JPOGModMenuInputFocus"));
            optionalModMenuMovePointer=reinterpret_cast<BOOL(__stdcall*)(int,int)>(GetProcAddress(menuModule,"JPOGModMenuMovePointer"));
        }
    }
    if (GetPrivateProfileIntW(L"Controller", L"NativeHUDEnabled", 0, path)) {
        wchar_t nativePath[MAX_PATH]; swprintf_s(nativePath,L"%sJPOGNativeHUD.dll",basePath);
        HMODULE native=LoadLibraryW(nativePath);
        if(native)optionalNativeHUDTick=reinterpret_cast<void(__stdcall*)()>(GetProcAddress(native,"JPOGNativeHUDTick"));
    }
    settings.triggerThreshold = std::clamp(int(GetPrivateProfileIntW(L"Controller", L"TriggerThreshold", 40, path)), 1, 254);
    auto binding = [&](const wchar_t* name, int& value) { value = std::clamp(int(GetPrivateProfileIntW(L"Bindings", name, value, path)), 0, 255); };
    binding(L"X", settings.keyX); binding(L"Y", settings.keyY); binding(L"Start", settings.keyStart);
    binding(L"Back", settings.keyBack); binding(L"DpadUp", settings.keyUp); binding(L"DpadDown", settings.keyDown);
    binding(L"DpadLeft", settings.keyLeft); binding(L"DpadRight", settings.keyRight);
    Log("JPOG Controller 1.3 x86 initialized. Context menus and fixed JWE camera layout.");
    Log(gameContext.Initialize(GetModuleHandleW(nullptr)) ? "Game state exports verified: automatic vehicle detection available." : "WARNING: Unknown game state layout; automatic vehicle detection disabled.");
    Log(systemInput ? "System DirectInput loaded." : "ERROR: System DirectInput unavailable.");
    Log(xinputModule ? "XInput loaded." : "WARNING: XInput unavailable; normal input passes through.");
}
static bool Foreground() {
#ifdef JPOG_CONTROLLER_TEST
    extern bool testForeground;
    return testForeground;
#else
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
#endif
}
static MappedInput Poll() {
#ifndef JPOG_CONTROLLER_TEST
    if(!modUiFocus&&Foreground())SetCursor(nullptr);
#endif
#ifndef JPOG_CONTROLLER_TEST
    if(optionalToolsTick) optionalToolsTick();
    if(optionalModMenuTick) optionalModMenuTick();
    if(optionalNativeHUDTick) optionalNativeHUDTick();
#endif
#ifdef JPOG_CONTROLLER_TEST
    extern MappedInput testInput;
    return Foreground() ? testInput : MappedInput{};
#else
    static std::mutex pollMutex;
    std::lock_guard<std::mutex> guard(pollMutex);
    using GetState = DWORD (WINAPI*)(DWORD, XINPUT_STATE*);
    static GetState getState = xinputModule ? reinterpret_cast<GetState>(GetProcAddress(xinputModule, "XInputGetState")) : nullptr;
    static int active = -1;
    static bool cameraMode = false;
    static WORD previousButtons = 0;
    static VehicleContext previousContext = VehicleContext::Park;
    static ContextInputGate contextGate;
    static GameplayActions gameplayActions;
    auto mapState = [&](const XINPUT_GAMEPAD& pad) {


        VehicleContext context = autoVehicles ? gameContext.Detect() : VehicleContext::Park;
        VehicleContext ui=gameContext.DetectUI();if(ui!=VehicleContext::Park)context=ui;
        if(context==VehicleContext::Park&&(pad.wButtons&XINPUT_GAMEPAD_RIGHT_THUMB)&&!(previousButtons&XINPUT_GAMEPAD_RIGHT_THUMB)){
            cameraMode=!cameraMode;
            Log(cameraMode?"Pointer mode: right stick moves the game cursor; A clicks.":"Camera mode: right stick orbits; click right stick for pointer.");
        }
        previousButtons = pad.wButtons;
        if (context != previousContext) {
            const char* names[] = {"Park controls active: left stick pans, right stick orbits.", "Car controls active: RT throttle, LT brake, left stick steering.", "Helicopter flight controls active.", "Helicopter aiming/tool controls active.", "Safari aiming/photo controls active.","Menu controls: left stick/D-pad navigation, A confirm, B back.","Popup controls: A confirms without pointer, B cancels."};
            Log(names[static_cast<int>(context)]);
            previousContext = context;
        }
        auto actions=gameplayActions.Apply(contextGate.Apply(pad,context,settings.triggerThreshold),context,optionalModMenuKey!=nullptr);
        if(optionalToolsRequest){if(actions.pause)optionalToolsRequest(1);if(actions.undo)optionalToolsRequest(2);}
        if(actions.mods&&optionalModMenuKey){optionalModMenuKey(FALSE);optionalModMenuKey(TRUE);optionalModMenuKey(FALSE);}
        return MapController(actions.pad, settings, cameraMode, context);
    };
    static ULONGLONG nextSearch = 0;
    MappedInput empty;
    if (!enabled || !getState || !Foreground()) return empty;
    XINPUT_STATE state{};
    if (active >= 0 && getState(active, &state) == ERROR_SUCCESS) return mapState(state.Gamepad);
    if (active >= 0) { Log("Controller disconnected; releasing virtual controls."); active = -1; previousButtons = 0; cameraMode = false; }
    ULONGLONG now = GetTickCount64();
    if (now < nextSearch) return empty;
    nextSearch = now + 1500;
    for (int i = 0; i < 4; ++i) {
        if (preferredController >= 0 && i != preferredController) continue;
        if (getState(i, &state) == ERROR_SUCCESS) { active = i; Log("XInput controller connected. Context-aware JWE controls active."); return mapState(state.Gamepad); }
    }
    return empty;
#endif
}
struct Hook {
    void* object;
    void** original;
    void* table[32]{};
    int kind = 0; // 0 root, 1 keyboard, 2 mouse, 3 untouched device
    DWORD dataSize = 0;
    bool standardFormat = false;
    bool consumeClick = false;
    BYTE previous[256]{};
    BYTE physical[256]{};
    std::deque<DIDEVICEOBJECTDATA> pending;
    DWORD sequence = 0;
    // Set after the overlay releases and re-acquires the device. DirectInput can
    // report one large absolute jump on the first read; feeding that to the
    // camera snaps the field of view, so the first frame is discarded.
    bool resetNextState = false;
    ULONGLONG lastTime = 0;
    float fractionX = 0, fractionY = 0;
    std::mutex mutex;
};
struct ProxyObject { void** table; void* real; };
// x86 stdcall COM forwarding: preserve every argument and replace only 'this'.
#define THUNK(N) static __declspec(naked) void Forward##N() { __asm { mov eax, [esp+4] } __asm { mov eax, [eax+4] } __asm { mov [esp+4], eax } __asm { mov eax, [eax] } __asm { jmp dword ptr [eax+N*4] } }
THUNK(0) THUNK(1) THUNK(2) THUNK(3) THUNK(4) THUNK(5) THUNK(6) THUNK(7)
THUNK(8) THUNK(9) THUNK(10) THUNK(11) THUNK(12) THUNK(13) THUNK(14) THUNK(15)
THUNK(16) THUNK(17) THUNK(18) THUNK(19) THUNK(20) THUNK(21) THUNK(22) THUNK(23)
THUNK(24) THUNK(25) THUNK(26) THUNK(27) THUNK(28) THUNK(29) THUNK(30) THUNK(31)
#define F(N) reinterpret_cast<void*>(&Forward##N)
static void* forwarders[32] = {F(0),F(1),F(2),F(3),F(4),F(5),F(6),F(7),F(8),F(9),F(10),F(11),F(12),F(13),F(14),F(15),F(16),F(17),F(18),F(19),F(20),F(21),F(22),F(23),F(24),F(25),F(26),F(27),F(28),F(29),F(30),F(31)};
static std::mutex hooksMutex;
static std::unordered_map<void*, std::shared_ptr<Hook>> hooks;
static std::shared_ptr<Hook> Find(void* p) { std::lock_guard<std::mutex> g(hooksMutex); auto it = hooks.find(p); return it == hooks.end() ? nullptr : it->second; }
template<class F> static F Original(const std::shared_ptr<Hook>& h, int slot) { return reinterpret_cast<F>(h->original[slot]); }
static HRESULT STDMETHODCALLTYPE Query(void* p, REFIID iid, void** out) {
    auto h = Find(p); if (!h) return E_NOINTERFACE;
    HRESULT hr = Original<HRESULT(STDMETHODCALLTYPE*)(void*, REFIID, void**)>(h, 0)(h->object, iid, out);
    if (SUCCEEDED(hr) && out && *out == h->object) *out = p;
    return hr;
}
static ULONG STDMETHODCALLTYPE Release(void* p) {
    auto h = Find(p); if (!h) return 0;
    auto count = Original<ULONG(STDMETHODCALLTYPE*)(void*)>(h, 2)(h->object);
    if (!count) { std::lock_guard<std::mutex> g(hooksMutex); hooks.erase(p); delete static_cast<ProxyObject*>(p); }
    return count;
}
static void Queue(Hook& h, DWORD offset, DWORD value) {
    DIDEVICEOBJECTDATA e{}; e.dwOfs = offset; e.dwData = value;
    e.dwTimeStamp = GetTickCount(); e.dwSequence = ++h.sequence;
    if (h.pending.size() >= 256) h.pending.pop_front();
    h.pending.push_back(e);
}
static void Sample(Hook& h, MappedInput& mapped, LONG& dx, LONG& dy) {
    mapped = Poll(); dx = dy = 0;
    if (!Foreground()) {
        ZeroMemory(h.previous, sizeof(h.previous)); h.pending.clear(); h.lastTime = 0;
        h.fractionX = h.fractionY = 0; return;
    }
    if (h.kind == 1) {
        for (int i = 0; i < 256; ++i) if (mapped.keys[i] != h.previous[i]) {
            Queue(h, i, mapped.keys[i] | h.physical[i]); h.previous[i] = mapped.keys[i];
        }
    } else if (h.kind == 2) {
        h.consumeClick=optionalModMenuMouse&&optionalModMenuMouse(((mapped.mouse[0]|h.physical[0])&0x80)!=0);
        if(h.consumeClick)mapped.mouse[0]=0;
        ULONGLONG now = GetTickCount64();
        float dt = h.lastTime ? std::min(float(now - h.lastTime) / 1000.f, .05f) : 0;
        h.lastTime = now;
        h.fractionX += mapped.dx * dt; h.fractionY += mapped.dy * dt;
        dx = LONG(h.fractionX); dy = LONG(h.fractionY);
        h.fractionX -= dx; h.fractionY -= dy;
        if(!mapped.camera&&(dx||dy)&&optionalModMenuMovePointer&&optionalModMenuMovePointer(dx,dy))dx=dy=0;
        for (int i = 0; i < (h.dataSize == sizeof(DIMOUSESTATE2) ? 8 : 4); ++i) if (mapped.mouse[i] != h.previous[i]) {
            Queue(h, DIMOFS_BUTTON0 + i, mapped.mouse[i] | h.physical[i]); h.previous[i] = mapped.mouse[i];
        }
        // Deliver the camera modifier before its motion in buffered input.
        if (dx) Queue(h, DIMOFS_X, DWORD(dx));
        if (dy) Queue(h, DIMOFS_Y, DWORD(dy));
        if (syncCursor && !mapped.camera && (dx || dy)) {
            POINT point{}; if (GetCursorPos(&point)) {
                HWND window = GetForegroundWindow(); RECT client{};
                if (GetClientRect(window, &client)) {
                    POINT origin{client.left, client.top}, end{client.right, client.bottom};
                    ClientToScreen(window, &origin); ClientToScreen(window, &end);
                    if (end.x > origin.x && end.y > origin.y)
                        SetCursorPos(std::clamp(point.x + dx, origin.x, end.x - 1), std::clamp(point.y + dy, origin.y, end.y - 1));
                }
            }
        }
    }
}
static HRESULT STDMETHODCALLTYPE SetFormat(void* p, LPCDIDATAFORMAT format) {
    auto h = Find(p); if (!h) return DIERR_GENERIC;
    HRESULT hr = Original<HRESULT(STDMETHODCALLTYPE*)(void*, LPCDIDATAFORMAT)>(h, 11)(h->object, format);
    if (SUCCEEDED(hr) && format) {
        std::lock_guard<std::mutex> guard(h->mutex);
        h->dataSize = format->dwDataSize; h->standardFormat = false;
        if (h->kind == 1 && format->dwDataSize == 256 && format->dwNumObjs == 256) {
            h->standardFormat = true;
            for (DWORD i = 0; i < format->dwNumObjs; ++i) {
                auto object = reinterpret_cast<const DIOBJECTDATAFORMAT*>(reinterpret_cast<const BYTE*>(format->rgodf) + i * format->dwObjSize);
                if (object->dwOfs != DIDFT_GETINSTANCE(object->dwType)) h->standardFormat = false;
            }
        }
        if (h->kind == 2 && (format->dwDataSize == sizeof(DIMOUSESTATE) || format->dwDataSize == sizeof(DIMOUSESTATE2))) {
            bool axes[3]{}; bool buttons[8]{}; bool valid = (format->dwFlags & DIDF_RELAXIS) != 0;
            for (DWORD i = 0; i < format->dwNumObjs; ++i) {
                auto o = reinterpret_cast<const DIOBJECTDATAFORMAT*>(reinterpret_cast<const BYTE*>(format->rgodf) + i * format->dwObjSize);
                if ((o->dwType & DIDFT_AXIS) && o->pguid) {
                    if (*o->pguid == GUID_XAxis && o->dwOfs == DIMOFS_X) axes[0] = true;
                    else if (*o->pguid == GUID_YAxis && o->dwOfs == DIMOFS_Y) axes[1] = true;
                    else if (*o->pguid == GUID_ZAxis && o->dwOfs == DIMOFS_Z) axes[2] = true;
                    else valid = false;
                } else if (o->dwType & DIDFT_BUTTON) {
                    // Standard mouse formats use DIDFT_ANYINSTANCE for buttons.
                    if (o->dwOfs >= DIMOFS_BUTTON0 && o->dwOfs < DIMOFS_BUTTON0 + 8)
                        buttons[o->dwOfs - DIMOFS_BUTTON0] = true;
                    else valid = false;
                }
            }
            h->standardFormat = valid && axes[0] && axes[1] && axes[2] && buttons[0] && buttons[1];
        }
        ZeroMemory(h->previous, sizeof(h->previous)); h->pending.clear();
        Log(h->standardFormat ? "Standard keyboard/mouse format hooked." : "Custom input format: passthrough only.");
    }
    return hr;
}
static HRESULT STDMETHODCALLTYPE GetState(void* p, DWORD size, LPVOID data) {
    ReleaseForModUI();
    auto h = Find(p); if (!h) return DIERR_GENERIC;
    HRESULT hr = Original<HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPVOID)>(h, 9)(h->object, size, data);
    if (FAILED(hr) || !data) return hr;
    std::lock_guard<std::mutex> guard(h->mutex);
    if (!h->standardFormat || size != h->dataSize) return hr;
    if (h->resetNextState) {
        h->resetNextState = false;
        if (h->kind == 2 && size >= sizeof(DIMOUSESTATE)) {
            auto fresh = static_cast<DIMOUSESTATE*>(data);
            fresh->lX = 0; fresh->lY = 0; fresh->lZ = 0;
        } else if (h->kind == 1) {
            ZeroMemory(data, size);
        }
    }
    if (h->kind == 1) {memcpy(h->physical, data, 256);if(optionalModMenuKey)optionalModMenuKey(Foreground()&&(h->physical[DIK_F8]&0x80));}
    if (h->kind == 2) {auto buttons=reinterpret_cast<BYTE*>(data)+DIMOFS_BUTTON0;memcpy(h->physical,buttons,size-DIMOFS_BUTTON0);}
    MappedInput input; LONG dx, dy; Sample(*h, input, dx, dy);
    if (h->kind == 1) { auto keys = static_cast<BYTE*>(data); for (int i = 0; i < 256; ++i) keys[i] |= input.keys[i]; }
    else if (h->kind == 2) {
        auto mouse = static_cast<DIMOUSESTATE*>(data); mouse->lX += dx; mouse->lY += dy;
        auto buttons = reinterpret_cast<BYTE*>(data) + DIMOFS_BUTTON0;
        for (DWORD i = 0; i < size - DIMOFS_BUTTON0; ++i) buttons[i] |= input.mouse[i];
        if(h->consumeClick)buttons[0]=0;
    }
    // Preserve transitions if the game also reads buffered events this frame.
    return hr;
}
static HRESULT STDMETHODCALLTYPE GetData(void* p, DWORD objectSize, LPDIDEVICEOBJECTDATA data, LPDWORD count, DWORD flags) {
    ReleaseForModUI();
    auto h = Find(p); if (!h) return DIERR_GENERIC;
    if (!count) return E_POINTER;
    DWORD capacity = *count;
    HRESULT hr = Original<HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD)>(h, 10)(h->object, objectSize, data, count, flags);
    if (FAILED(hr) || (objectSize != sizeof(DIDEVICEOBJECTDATA) && objectSize != FIELD_OFFSET(DIDEVICEOBJECTDATA, uAppData))) return hr;
    std::lock_guard<std::mutex> guard(h->mutex);
    if (!h->standardFormat) return hr;
    // Record physical transitions before merging. A virtual button release must
    // not cancel the same button still held on the real keyboard or mouse.
    if (data) for (DWORD i = 0; i < *count; ++i) {
        auto e = reinterpret_cast<DIDEVICEOBJECTDATA*>(reinterpret_cast<BYTE*>(data) + i * objectSize);
        if (h->kind == 1 && e->dwOfs < 256) {h->physical[e->dwOfs] = BYTE(e->dwData);if(e->dwOfs==DIK_F8&&optionalModMenuKey)optionalModMenuKey(Foreground()&&(e->dwData&0x80));}
        if (h->kind == 2 && e->dwOfs >= DIMOFS_BUTTON0 && e->dwOfs < DIMOFS_BUTTON0 + 8) h->physical[e->dwOfs - DIMOFS_BUTTON0] = BYTE(e->dwData);
    }
    MappedInput input; LONG dx, dy; Sample(*h, input, dx, dy);
    if (data && Foreground()) for (DWORD i = 0; i < *count; ++i) {
        auto e = reinterpret_cast<DIDEVICEOBJECTDATA*>(reinterpret_cast<BYTE*>(data) + i * objectSize);
        if (h->kind == 1 && e->dwOfs < 256) e->dwData |= input.keys[e->dwOfs];
        if (h->kind == 2 && e->dwOfs >= DIMOFS_BUTTON0 && e->dwOfs < DIMOFS_BUTTON0 + 8) e->dwData |= input.mouse[e->dwOfs - DIMOFS_BUTTON0];
        if(h->kind==2&&e->dwOfs==DIMOFS_BUTTON0&&h->consumeClick)e->dwData=0;
    }
    if (!data) {
        if (capacity == INFINITE && !(flags & DIGDD_PEEK)) h->pending.clear();
        else *count += DWORD(h->pending.size());
        return hr;
    }
    DWORD copied = std::min(capacity - std::min(capacity, *count), DWORD(h->pending.size()));
    for (DWORD i = 0; i < copied; ++i) memcpy(reinterpret_cast<BYTE*>(data) + (*count + i) * objectSize, &h->pending[i], objectSize);
    *count += copied;
    if (!(flags & DIGDD_PEEK)) for (DWORD i = 0; i < copied; ++i) h->pending.pop_front();
    return hr;
}
static HRESULT STDMETHODCALLTYPE Acquire(void* p){ReleaseForModUI();auto h=Find(p);if(!h)return DIERR_GENERIC;if(modUiFocus)return DIERR_OTHERAPPHASPRIO;return Original<HRESULT(STDMETHODCALLTYPE*)(void*)>(h,7)(h->object);}
static LRESULT CALLBACK GameCursorProcedure(HWND window,UINT message,WPARAM wParam,LPARAM lParam,UINT_PTR id,DWORD_PTR){
    if(message==WM_KEYDOWN&&wParam==VK_F8&&!(lParam&(1L<<30))&&optionalModMenuKey){optionalModMenuKey(FALSE);optionalModMenuKey(TRUE);optionalModMenuKey(FALSE);return 0;}
    if(message==WM_SETCURSOR&&!modUiFocus&&LOWORD(lParam)==HTCLIENT){SetCursor(nullptr);return TRUE;}
    if(message==WM_NCDESTROY)RemoveWindowSubclass(window,GameCursorProcedure,id);
    return DefSubclassProc(window,message,wParam,lParam);
}
static HRESULT STDMETHODCALLTYPE Cooperative(void* p,HWND window,DWORD flags){
    auto h=Find(p);if(!h)return DIERR_GENERIC;
    if(h->kind==2&&window)SetWindowSubclass(window,GameCursorProcedure,0x4a504f47,0);
    if(testMouseMode&&h->kind==2)flags=(flags&~DISCL_EXCLUSIVE)|DISCL_NONEXCLUSIVE;
    return Original<HRESULT(STDMETHODCALLTYPE*)(void*,HWND,DWORD)>(h,13)(h->object,window,flags);
}
extern "C" void WINAPI ProxySetUIFocus(BOOL on){
    bool requested=on!=FALSE;if(modUiFocus.exchange(requested)==requested)return;
    modUiReleasePending=true;
}
static std::vector<std::shared_ptr<Hook>> releasedDevices;
// Release every synthetic button/key the game is still holding before another
// window takes input. Without this the game keeps a latched click or zoom key
// and the camera stops responding normally after the menu closes.
static void FlushSynthetic(Hook& h){
    if(h.kind==1){
        for(int i=0;i<256;++i)if(h.previous[i]){Queue(h,DWORD(i),h.physical[i]);h.previous[i]=0;}
    }else if(h.kind==2){
        for(int i=0;i<8;++i)if(h.previous[i]){Queue(h,DIMOFS_BUTTON0+i,h.physical[i]);h.previous[i]=0;}
        h.fractionX=h.fractionY=0;h.lastTime=0;
    }
    ZeroMemory(h.physical,sizeof(h.physical));
}
static void ReleaseForModUI(){
    if(!modUiReleasePending.exchange(false))return;
    if(modUiFocus){
        std::vector<std::shared_ptr<Hook>> devices;{std::lock_guard<std::mutex> guard(hooksMutex);for(const auto& pair:hooks)if(pair.second->kind==1||pair.second->kind==2)devices.push_back(pair.second);}
        for(auto& device:devices){
            { std::lock_guard<std::mutex> guard(device->mutex); FlushSynthetic(*device); }
            Original<HRESULT(STDMETHODCALLTYPE*)(void*)>(device,8)(device->object);
        }
        releasedDevices=devices;
        if(optionalModMenuInputFocus)optionalModMenuInputFocus(TRUE);
    }else{
        if(optionalModMenuInputFocus)optionalModMenuInputFocus(FALSE);
        // The game only acquires input at startup or on a focus change, so the
        // devices we released must be acquired again here or the mouse never
        // works in the park after closing the Mods overlay.
        int recovered=0;
        for(auto& device:releasedDevices){
            { std::lock_guard<std::mutex> guard(device->mutex); ZeroMemory(device->physical,sizeof(device->physical)); ZeroMemory(device->previous,sizeof(device->previous)); device->pending.clear(); device->lastTime=0; device->fractionX=device->fractionY=0; }
            if(SUCCEEDED(Original<HRESULT(STDMETHODCALLTYPE*)(void*)>(device,7)(device->object)))++recovered;
            device->resetNextState=true;
        }
        if(!releasedDevices.empty())Log(recovered==int(releasedDevices.size())?"Mods overlay closed: mouse and keyboard re-acquired.":"Mods overlay closed: input re-acquire was refused; click the game window once.");
        releasedDevices.clear();
    }
}
static void InstallDevice(void** output, REFGUID guid) {
    void* p = *output;
    std::lock_guard<std::mutex> guard(hooksMutex);
    if (hooks.count(p)) return;
    auto h = std::make_shared<Hook>(); h->object = p; h->original = *reinterpret_cast<void***>(p);
    memcpy(h->table, forwarders, sizeof(h->table));
    h->kind = guid == GUID_SysKeyboard ? 1 : guid == GUID_SysMouse ? 2 : 3;
    h->table[0] = reinterpret_cast<void*>(&Query); h->table[2] = reinterpret_cast<void*>(&Release);
    if (h->kind == 1 || h->kind == 2) {
        h->table[7]=reinterpret_cast<void*>(&Acquire);
        h->table[9] = reinterpret_cast<void*>(&GetState); h->table[10] = reinterpret_cast<void*>(&GetData);
        h->table[11] = reinterpret_cast<void*>(&SetFormat);
        h->table[13] = reinterpret_cast<void*>(&Cooperative);
    }
    auto proxy = new ProxyObject{h->table, p}; hooks[proxy] = h; *output = proxy;
    Log(h->kind == 1 ? "Keyboard device attached." : h->kind == 2 ? "Mouse device attached." : "Other input device passed through.");
}
static HRESULT STDMETHODCALLTYPE CreateDevice(void* p, REFGUID guid, void** device, LPUNKNOWN outer) {
    auto h = Find(p); if (!h) return DIERR_GENERIC;
    HRESULT hr = Original<HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, void**, LPUNKNOWN)>(h, 3)(h->object, guid, device, outer);
    if (SUCCEEDED(hr) && device && *device) InstallDevice(device, guid);
    return hr;
}
extern "C" HRESULT WINAPI ProxyDirectInput8Create(HINSTANCE instance, DWORD version, REFIID iid, void** output, LPUNKNOWN outer) {
    std::call_once(initialized, Init);
    using Fn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, void**, LPUNKNOWN);
    auto fn = systemInput ? reinterpret_cast<Fn>(GetProcAddress(systemInput, "DirectInput8Create")) : nullptr;
    if (!fn) return DIERR_GENERIC;
    HRESULT hr = fn(instance, version, iid, output, outer);
    if (SUCCEEDED(hr) && output && *output && (iid == IID_IDirectInput8A || iid == IID_IDirectInput8W)) {
        std::lock_guard<std::mutex> guard(hooksMutex);
        if (!hooks.count(*output)) {
            auto h = std::make_shared<Hook>(); h->object = *output; h->original = *reinterpret_cast<void***>(*output);
            memcpy(h->table, forwarders, 11 * sizeof(void*));
            h->table[0] = reinterpret_cast<void*>(&Query); h->table[2] = reinterpret_cast<void*>(&Release); h->table[3] = reinterpret_cast<void*>(&CreateDevice);
            auto proxy = new ProxyObject{h->table, *output}; hooks[proxy] = h; *output = proxy;
            Log("DirectInput8 interface attached.");
        }
    }
    return hr;
}
extern "C" HRESULT WINAPI ProxyDllCanUnloadNow() { return S_FALSE; }
extern "C" HRESULT WINAPI ProxyDllGetClassObject(REFCLSID cls, REFIID iid, LPVOID* out) {
    std::call_once(initialized, Init);
    using Fn = HRESULT(WINAPI*)(REFCLSID, REFIID, LPVOID*);
    auto fn = systemInput ? reinterpret_cast<Fn>(GetProcAddress(systemInput, "DllGetClassObject")) : nullptr;
    return fn ? fn(cls, iid, out) : CLASS_E_CLASSNOTAVAILABLE;
}
extern "C" HRESULT WINAPI ProxyDllRegisterServer() { return E_NOTIMPL; }
extern "C" HRESULT WINAPI ProxyDllUnregisterServer() { return E_NOTIMPL; }
extern "C" LPCDIDATAFORMAT WINAPI ProxyGetdfDIJoystick() {
    std::call_once(initialized, Init);
    using Fn = LPCDIDATAFORMAT(WINAPI*)();
    auto fn = systemInput ? reinterpret_cast<Fn>(GetProcAddress(systemInput, "GetdfDIJoystick")) : nullptr;
    return fn ? fn() : nullptr;
}
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { selfModule = instance; DisableThreadLibraryCalls(instance); }
    return TRUE;
}


