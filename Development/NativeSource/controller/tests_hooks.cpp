#define JPOG_CONTROLLER_TEST
#include "controller.cpp"
#include <cstdlib>
bool testForeground = true;
static int focusCallbacks=0,lastFocus=-1;
static void __stdcall FocusCallback(BOOL active){++focusCallbacks;lastFocus=active?1:0;}
static bool hudDown=false;
static BOOL __stdcall HUDClick(BOOL down){hudDown=down!=FALSE;return down;}
static int pointerDX=0;
static BOOL __stdcall MovePointer(int dx,int){pointerDX+=dx;return TRUE;}
MappedInput testInput;
struct FakeDevice {
    void** table;
    BYTE state[256]{};
    DIDEVICEOBJECTDATA event{};
    bool hasEvent = false;
    ULONG refs = 1;
    int unacquires = 0;
    int acquires = 0;
    DWORD cooperativeFlags=0;
};
static HRESULT STDMETHODCALLTYPE FakeCooperative(void* p,HWND,DWORD flags){static_cast<FakeDevice*>(p)->cooperativeFlags=flags;return DI_OK;}
static HRESULT STDMETHODCALLTYPE FakeAcquire(void* p) { ++static_cast<FakeDevice*>(p)->acquires;return DI_OK; }
static HRESULT STDMETHODCALLTYPE FakeUnacquire(void* p) { ++static_cast<FakeDevice*>(p)->unacquires;return DI_OK; }
static HRESULT STDMETHODCALLTYPE FakeFormat(void*, LPCDIDATAFORMAT) { return DI_OK; }
static HRESULT STDMETHODCALLTYPE FakeState(void* p, DWORD size, LPVOID out) { memcpy(out, static_cast<FakeDevice*>(p)->state, size); return DI_OK; }
static HRESULT STDMETHODCALLTYPE FakeData(void* p, DWORD size, LPDIDEVICEOBJECTDATA out, LPDWORD count, DWORD flags) {
    auto device = static_cast<FakeDevice*>(p);
    if (out && *count && device->hasEvent) { memcpy(out, &device->event, size); *count = 1; if (!(flags & DIGDD_PEEK)) device->hasEvent = false; }
    else *count = 0;
    return DI_OK;
}
static ULONG STDMETHODCALLTYPE FakeRelease(void* p) { return --static_cast<FakeDevice*>(p)->refs; }
static ULONG STDMETHODCALLTYPE FakeAdd(void* p) { return ++static_cast<FakeDevice*>(p)->refs; }
static void Check(bool value, const char* name) { if (!value) { printf("FAIL: %s\n", name); exit(1); } printf("PASS: %s\n", name); }
int main() {
    void* table[32]{}; table[1] = reinterpret_cast<void*>(&FakeAdd); table[2] = reinterpret_cast<void*>(&FakeRelease);
    table[9] = reinterpret_cast<void*>(&FakeState); table[10] = reinterpret_cast<void*>(&FakeData); table[11] = reinterpret_cast<void*>(&FakeFormat);
    table[7] = reinterpret_cast<void*>(&FakeAcquire);table[8] = reinterpret_cast<void*>(&FakeUnacquire);
    table[13]=reinterpret_cast<void*>(&FakeCooperative);
    FakeDevice real{}; real.table = table; void* object = &real; InstallDevice(&object, GUID_SysKeyboard);
    auto device = static_cast<IDirectInputDevice8A*>(object);
    Check(device->AddRef() == 2 && device->Release() == 1, "Forwarding thunk preserves COM this and arguments");
    Check(SUCCEEDED(device->SetDataFormat(&c_dfDIKeyboard)) && Find(object)->standardFormat, "Keyboard layout recognized");
    testInput.keys[0x11] = 0x80; BYTE state[256]{};
    device->GetDeviceState(256, state); Check(state[0x11] == 0x80, "Virtual key merged into state");
    DIDEVICEOBJECTDATA data[8]{}; DWORD count = 8;
    device->GetDeviceData(sizeof(data[0]), data, &count, DIGDD_PEEK);
    Check(count == 1 && data[0].dwOfs == 0x11 && data[0].dwData == 0x80, "State read preserves buffered press and peek");
    count = 8; device->GetDeviceData(sizeof(data[0]), data, &count, 0); Check(count == 1, "Buffered press consumed once");
    count = 8; device->GetDeviceData(sizeof(data[0]), data, &count, 0); Check(count == 0, "Held key produces no repeated transition");
    testInput = {}; count = 8; device->GetDeviceData(sizeof(data[0]), data, &count, 0);
    Check(count == 1 && data[0].dwData == 0, "Disconnect or neutral releases held button");
    real.state[0x11] = 0x80; testInput.keys[0x11] = 0x80; device->GetDeviceState(256, state);
    count = 8; device->GetDeviceData(sizeof(data[0]), data, &count, 0);
    testInput = {}; count = 8; device->GetDeviceData(sizeof(data[0]), data, &count, 0);
    Check(count == 1 && data[0].dwData == 0x80, "Controller release preserves physical held key");
    real.state[0x11] = 0; testForeground = false; testInput.keys[0x20] = 0x80;
    device->GetDeviceState(256, state); Check(!state[0x20], "Foreground guard suppresses virtual state");
    count = 8; device->GetDeviceData(sizeof(data[0]), data, &count, 0); Check(count == 0, "Focus loss discards pending synthetic input");
    testForeground = true; testInput = {}; real.hasEvent = true; real.event.dwOfs = 0x30; real.event.dwData = 0x80;
    testInput.keys[0x20] = 0x80; count = 1; device->GetDeviceData(sizeof(data[0]), data, &count, 0);
    Check(count == 1 && data[0].dwOfs == 0x30, "Physical buffered event has priority at capacity");
    count = 8; device->GetDeviceData(sizeof(data[0]), data, &count, 0); Check(count == 1 && data[0].dwOfs == 0x20, "Synthetic event retained for next read");
    DIDATAFORMAT custom = c_dfDIKeyboard; custom.dwDataSize = 128; device->SetDataFormat(&custom);
    Check(!Find(object)->standardFormat, "Custom formats pass through without offset assumptions");
    Check(device->Release() == 0 && !Find(object), "Proxy lifetime cleaned up");
    FakeDevice mouse{}; mouse.table = table; object = &mouse; InstallDevice(&object, GUID_SysMouse);
    auto mouseDevice = static_cast<IDirectInputDevice8A*>(object);
    mouseDevice->SetDataFormat(&c_dfDIMouse2); Check(Find(object)->standardFormat, "Mouse layout recognized");
    mouseDevice->SetCooperativeLevel(nullptr,DISCL_EXCLUSIVE|DISCL_FOREGROUND);
    Check(mouse.cooperativeFlags==(DISCL_EXCLUSIVE|DISCL_FOREGROUND),"Normal gameplay keeps its original mouse capture flags");
    testMouseMode=true;mouseDevice->SetCooperativeLevel(nullptr,DISCL_EXCLUSIVE|DISCL_FOREGROUND);
    Check(mouse.cooperativeFlags==(DISCL_NONEXCLUSIVE|DISCL_FOREGROUND),"Test mode requests a mouse that can leave the game window");testMouseMode=false;
    testInput = {}; testInput.mouse[0] = 0x80;
    DIMOUSESTATE2 ms{}; mouseDevice->GetDeviceState(sizeof(ms), &ms); Check(ms.rgbButtons[0] == 0x80, "Mouse click merged");
    count = 8; mouseDevice->GetDeviceData(sizeof(data[0]), data, &count, 0); Check(count == 1 && data[0].dwOfs == DIMOFS_BUTTON0, "Mouse click buffered");
    testInput = {}; count = 8; mouseDevice->GetDeviceData(sizeof(data[0]), data, &count, 0); Check(count == 1 && data[0].dwData == 0, "Mouse click released");
    optionalModMenuMouse=HUDClick;testInput.mouse[0]=0x80;
    mouseDevice->GetDeviceState(sizeof(ms),&ms);
    Check(hudDown&&!ms.rgbButtons[0],"Controller click reaches HUD handler and is consumed before game state");
    count=8;mouseDevice->GetDeviceData(sizeof(data[0]),data,&count,0);
    Check(count==0,"Consumed controller HUD click does not leak into buffered game input");
    testInput={};mouseDevice->GetDeviceState(sizeof(ms),&ms);
    Check(!hudDown,"Controller HUD button release reaches handler");
    mouse.state[DIMOFS_BUTTON0]=0x80;mouseDevice->GetDeviceState(sizeof(ms),&ms);
    Check(hudDown&&!ms.rgbButtons[0],"Physical mouse still reaches HUD handler and is consumed");
    mouse.state[DIMOFS_BUTTON0]=0;optionalModMenuMouse=nullptr;
    optionalModMenuMovePointer=MovePointer;testInput={};testInput.dx=850;
    Find(object)->lastTime=GetTickCount64()-20;
    mouseDevice->GetDeviceState(sizeof(ms),&ms);
    Check(pointerDX>0&&ms.lX==0,"Pointer motion reaches native GUI without duplicate relative motion");
    pointerDX=0;testInput.camera=true;Find(object)->lastTime=GetTickCount64()-20;
    mouseDevice->GetDeviceState(sizeof(ms),&ms);
    Check(pointerDX==0&&ms.lX>0,"Camera motion remains relative and bypasses native cursor");
    optionalModMenuMovePointer=nullptr;testInput={};
    optionalModMenuInputFocus=FocusCallback;
    ProxySetUIFocus(TRUE);Check(mouse.unacquires==0&&focusCallbacks==0,"Menu thread only queues mouse release and cursor handoff");
    mouseDevice->GetDeviceState(sizeof(ms),&ms);Check(mouse.unacquires==1,"Game input thread releases the captured physical mouse");
    Check(focusCallbacks==1&&lastFocus==1,"Cursor handoff runs once on the game input thread");
    ProxySetUIFocus(TRUE);Check(mouse.unacquires==1,"Repeated menu ticks do not repeatedly unacquire the mouse");
    Check(mouseDevice->Acquire()==DIERR_OTHERAPPHASPRIO,"Game cannot recapture the mouse while configuring mods");
    ProxySetUIFocus(FALSE);Check(focusCallbacks==1,"Menu thread queues cursor restoration without native GUI calls");
    mouseDevice->GetDeviceState(sizeof(ms),&ms);
    Check(mouse.acquires==1,"Closing the Mods overlay re-acquires the mouse automatically");
    Check(mouse.unacquires==1,"Closing the Mods overlay does not release the mouse again");
    Check(mouseDevice->Acquire()==DI_OK,"Game input can resume after closing Mods");
    Check(focusCallbacks==2&&lastFocus==0,"Game input thread restores the cursor when returning from Mods");
    mouseDevice->Release(); puts("All synthetic input integration tests passed.");
}
