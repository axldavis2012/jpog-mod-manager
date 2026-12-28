#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include <cstdio>
#include <cstdlib>
#include "controller_core.h"
#include "vehicle_context.h"
static void Check(bool condition, const char* name) { if (!condition) { printf("FAIL: %s\n", name); exit(1); } printf("PASS: %s\n", name); }
int main() {
    ControllerSettings s; XINPUT_GAMEPAD p{};
    s.jweLayout = false;
    auto m = MapController(p, s);
    Check(m.dx == 0 && m.dy == 0 && !m.keys[0x11] && !m.mouse[0], "Neutral controller releases controls");
    p.sThumbLX = 5000; p.sThumbRY = -5000; m = MapController(p, s);
    Check(!m.keys[0x20] && m.dy == 0, "Stick deadzone prevents drift");
    p = {}; p.sThumbLX = -32768; p.sThumbLY = 32767; p.sThumbRX = 32767; p.sThumbRY = -32768;
    m = MapController(p, s);
    Check(m.keys[0x1e] && m.keys[0x11] && !m.keys[0x20] && !m.keys[0x1f], "Movement directions");
    Check(m.dx == s.cursorSpeed && m.dy == s.cursorSpeed, "Analog endpoints and Y direction");
    p.wButtons = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER;
    m = MapController(p, s);
    Check(m.camera && m.keys[0x1d] && std::fabs(m.dx - s.cursorSpeed * s.precision) < .1f, "Camera modifier and precision");
    p = {}; p.wButtons = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y;
    p.bLeftTrigger = 255; p.bRightTrigger = 255; m = MapController(p, s);
    Check(m.mouse[0] && m.mouse[1] && m.keys[0x01] && m.keys[0x30], "Face buttons map to game actions");
    Check(m.keys[0x13] && m.keys[0x21], "Independent trigger zoom");
    s.keyY = 0x3c; m = MapController(p, s); Check(m.keys[0x3c] && !m.keys[0x30], "Custom binding");
    s = {}; s.jweLayout = true; p = {}; p.sThumbRX = 32767;
    m=MapController(p,s,false);Check(m.camera&&m.mouse[1]&&!m.keys[0x1d]&&m.dx==s.cameraSpeed,"JWE right stick always orbits using native mouse modifier");
    auto toggled=MapController(p,s,true);Check(toggled.dx==s.cursorSpeed&&!toggled.mouse[1]&&!toggled.camera,"Pointer mode moves the native cursor without rotating the camera");
    p.wButtons=XINPUT_GAMEPAD_A;toggled=MapController(p,s,true);Check(toggled.mouse[0]&&!toggled.mouse[1],"Pointer mode A clicks without holding camera rotation");
    p.wButtons=0;p.bRightTrigger=255;toggled=MapController(p,s,false,VehicleContext::Menu);Check(toggled.dx>0&&toggled.mouse[0]&&!toggled.mouse[1],"Menu right stick moves pointer and RT clicks");p.bRightTrigger=0;
    p.wButtons=XINPUT_GAMEPAD_X;m=MapController(p,s);Check(m.camera&&m.keys[0x30]&&m.mouse[1],"X opens JPOG control/build menu without switching camera mode");
    p={};m=MapController(p,s);Check(!m.mouse[1]&&!m.keys[0x1d]&&m.dx==0,"Neutral right stick releases orbit modifier");
    p.wButtons=XINPUT_GAMEPAD_Y;m=MapController(p,s);Check(m.keys[0x32],"Y opens tactical map via M binding");
    p={};p.wButtons=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B;p.sThumbLX=32767;p.sThumbRX=32767;p.bRightTrigger=255;
    m=MapController(p,s,false,VehicleContext::Popup);Check(m.keys[0x1c]&&m.keys[0x01]&&!m.mouse[0]&&!m.mouse[1]&&!m.keys[0x13]&&m.keys[0xcd],"Popup A/B confirm/cancel without click or camera zoom");
    p={};p.wButtons=XINPUT_GAMEPAD_DPAD_DOWN;m=MapController(p,s,false,VehicleContext::Menu);Check(m.keys[0xd0]&&!m.keys[0x1f],"Menu D-pad navigates instead of moving the park camera");
    p={};p.wButtons=XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER;
    m=MapController(p,s);Check(m.keys[0x1a]&&m.keys[0x1b],"Bumpers rotate placement selection");
    p={};p.sThumbRX=32767;p.sThumbRY=32767;m=MapController(p,s);
    Check(std::fabs(std::sqrt(m.dx*m.dx+m.dy*m.dy)-s.cameraSpeed)<.1f,"Radial stick limits orbit diagonal speed");
    p = {}; p.sThumbLX = -32768; p.sThumbLY = 32767; p.sThumbRX = 32767; p.bRightTrigger = 255;
    m = MapController(p, s, false, VehicleContext::Car);
    Check(m.keys[0x1e] && m.keys[0x11] && !m.keys[0x13] && !m.mouse[0], "Car steering/throttle excludes park zoom and fire");
    p.bRightTrigger = 0; p.bLeftTrigger = 255; m = MapController(p, s, false, VehicleContext::Car);
    Check(m.keys[0x1f] && !m.keys[0x21], "Car brake excludes park zoom-out");
    p = {}; p.bRightTrigger = 255; p.sThumbRX = 32767; p.wButtons = XINPUT_GAMEPAD_Y;
    m = MapController(p, s, true, VehicleContext::HelicopterAim);
    Check(m.mouse[0] && m.keys[0x26] && !m.keys[0x13] && !m.keys[0x1d] && !m.keys[0x30], "Helicopter trigger fires, Y lands, right stick aims without park controls");
    p.bLeftTrigger = 255; auto precise = MapController(p, s, false, VehicleContext::HelicopterAim);
    Check(std::fabs(precise.dx - m.dx*s.precision) < .1f, "Helicopter LT precision aiming");
    p = {}; p.wButtons = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_DPAD_UP;
    m = MapController(p, s, false, VehicleContext::HelicopterFlight);
    Check(m.keys[0x1a] && m.keys[0x06] && !m.keys[0x30], "Helicopter tools replace building shortcuts");
    p = {}; m = MapController(p, s, false, VehicleContext::Car);
    Check(!m.keys[0x11] && !m.keys[0x1f] && !m.mouse[0], "Vehicle neutral releases throttle, brakes and fire");
    // State-reader tests use real memory reads over a small simulated game tree.
    uintptr_t rootNode[40]{}, vehicleNode[40]{}, overlayNode[40]{}, fakeController[16]{};
    uintptr_t controllerPointer = reinterpret_cast<uintptr_t>(fakeController);
    GameContextReader reader; reader.supported = true; reader.singleton = reinterpret_cast<uintptr_t>(&controllerPointer);
    reader.baseOffset = 0x24; reader.childOffset = 8; reader.modeOffset = 0x74;
    reader.carTable = 11; reader.rangerTable = 22; reader.safariTable = 33;
    fakeController[0x24/4] = reinterpret_cast<uintptr_t>(rootNode); rootNode[0] = 99; rootNode[2] = reinterpret_cast<uintptr_t>(vehicleNode);
    vehicleNode[0] = reader.carTable;
    Check(reader.Detect() == VehicleContext::Car, "Automatic car detection from deepest active state");
    vehicleNode[0] = reader.rangerTable; vehicleNode[0x74/4] = 3;
    Check(reader.Detect() == VehicleContext::HelicopterFlight, "Automatic helicopter flight detection");
    vehicleNode[0x74/4] = 1;
    Check(reader.Detect() == VehicleContext::HelicopterAim, "Automatic helicopter aiming detection");
    vehicleNode[2] = reinterpret_cast<uintptr_t>(overlayNode); overlayNode[0] = 99;
    Check(reader.Detect() == VehicleContext::Park, "Pause/dialog overlay suppresses vehicle layout");
    vehicleNode[2] = reinterpret_cast<uintptr_t>(vehicleNode);
    Check(reader.Detect() == VehicleContext::Park, "Cyclic state tree fails safely");
    controllerPointer = 1;
    Check(reader.Detect() == VehicleContext::Park, "Unreadable game state fails safely");
    controllerPointer=reinterpret_cast<uintptr_t>(fakeController);vehicleNode[2]=0;reader.popupTable=55;reader.menuTables={66};
    vehicleNode[0]=55;Check(reader.DetectUI()==VehicleContext::Popup,"Message popup detected independently of vehicle context");
    vehicleNode[0]=66;Check(reader.DetectUI()==VehicleContext::Menu,"Menu state detected for focus navigation");
    vehicleNode[0]=reader.carTable;Check(reader.DetectUI()==VehicleContext::Park,"Driving state does not acquire menu controls");
    ContextInputGate gate; p = {}; p.bRightTrigger = 255;
    gate.Apply(p, VehicleContext::Car, 40);
    auto held = gate.Apply(p, VehicleContext::HelicopterAim, 40);
    Check(!held.bRightTrigger, "Held car accelerator cannot fire after context change");
    p.bRightTrigger = 0; gate.Apply(p, VehicleContext::HelicopterAim, 40);
    p.bRightTrigger = 255; held = gate.Apply(p, VehicleContext::HelicopterAim, 40);
    Check(held.bRightTrigger == 255, "Vehicle action enabled after trigger release and repress");
    GameplayActions actions;p={};p.wButtons=XINPUT_GAMEPAD_BACK;
    auto action=actions.Apply(p,VehicleContext::Park);Check(action.pause&&!(action.pad.wButtons&XINPUT_GAMEPAD_BACK),"Select requests pause without opening a map");
    Check(!actions.Apply(p,VehicleContext::Park).pause,"Holding Select cannot toggle pause repeatedly");
    p={};actions.Apply(p,VehicleContext::Park);p.wButtons=XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER;
    action=actions.Apply(p,VehicleContext::Park);Check(action.undo&&!(action.pad.wButtons&(XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER)),"Both bumpers request Undo without rotating placement");
    Check(!actions.Apply(p,VehicleContext::Park).undo,"Holding Undo chord cannot repeat deletion");
    p={};actions.Apply(p,VehicleContext::Popup);p.wButtons=XINPUT_GAMEPAD_BACK;Check(!actions.Apply(p,VehicleContext::Popup).pause,"Select does not alter popup-owned pause");
    p={};actions.Apply(p,VehicleContext::Menu);p.wButtons=XINPUT_GAMEPAD_BACK;
    Check(actions.Apply(p,VehicleContext::Menu).pause,"Select can release tools pause when the game reports menu context");
    p={};actions.Apply(p,VehicleContext::Menu);p.wButtons=XINPUT_GAMEPAD_Y;
    Check(actions.Apply(p,VehicleContext::Menu).mods,"Y requests Mods in game menus");
    Check(!actions.Apply(p,VehicleContext::Menu).mods,"Holding Y cannot repeatedly toggle Mods");
    p={};actions.Apply(p,VehicleContext::Park);p.wButtons=XINPUT_GAMEPAD_Y;
    Check(!actions.Apply(p,VehicleContext::Park).mods,"Y retains its park-map role outside game menus");
    p={};actions.Apply(p,VehicleContext::Park);p.wButtons=XINPUT_GAMEPAD_LEFT_THUMB|XINPUT_GAMEPAD_Y;
    action=actions.Apply(p,VehicleContext::Park);Check(action.mods&&!(action.pad.wButtons&XINPUT_GAMEPAD_Y),"Stick click plus Y opens Mods from park without opening map");
    Check(!actions.Apply(p,VehicleContext::Park).mods,"Held gameplay Mods chord cannot repeat");
    p={};actions.Apply(p,VehicleContext::Menu,false);p.wButtons=XINPUT_GAMEPAD_Y;
    action=actions.Apply(p,VehicleContext::Menu,false);Check(!action.mods&&(action.pad.wButtons&XINPUT_GAMEPAD_Y),"Hammond features-only mode preserves Y and cannot request Mods");
    HMODULE dll = LoadLibraryW(L"build\\dinput8.dll"); Check(dll != nullptr, "32-bit DLL loads");
    for (auto name : {"DirectInput8Create", "DllCanUnloadNow", "DllGetClassObject", "DllRegisterServer", "DllUnregisterServer", "GetdfDIJoystick"})
        Check(GetProcAddress(dll, name) != nullptr, name);
    using Create = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, void**, LPUNKNOWN);
    auto create = reinterpret_cast<Create>(GetProcAddress(dll, "DirectInput8Create"));
    wchar_t systemPath[MAX_PATH]; GetSystemDirectoryW(systemPath, MAX_PATH); wcscat_s(systemPath, L"\\dinput8.dll");
    HMODULE realDll = LoadLibraryW(systemPath);
    auto realCreate = reinterpret_cast<Create>(GetProcAddress(realDll, "DirectInput8Create"));
    IDirectInput8A* realInput = nullptr; IDirectInputDevice8A* realKeyboard = nullptr;
    HRESULT realHr = realCreate(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, reinterpret_cast<void**>(&realInput), nullptr);
    if (SUCCEEDED(realHr)) { realHr = realInput->CreateDevice(GUID_SysKeyboard, &realKeyboard, nullptr); if (realKeyboard) realKeyboard->Release(); realInput->Release(); }
    printf("System keyboard baseline HRESULT: 0x%08lx\n", realHr);
    IDirectInput8A* input = nullptr;
    Check(SUCCEEDED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, reinterpret_cast<void**>(&input), nullptr)), "Forwarded ANSI DirectInput creation");
    IDirectInputDevice8A* keyboard = nullptr; IDirectInputDevice8A* mouse = nullptr;
    HRESULT deviceHr = input->CreateDevice(GUID_SysKeyboard, &keyboard, nullptr);
    printf("Keyboard HRESULT: 0x%08lx\n", deviceHr);
    Check(SUCCEEDED(deviceHr), "Keyboard wrapper");
    Check(SUCCEEDED(keyboard->SetDataFormat(&c_dfDIKeyboard)), "Keyboard standard format");
    Check(SUCCEEDED(input->CreateDevice(GUID_SysMouse, &mouse, nullptr)), "Mouse wrapper");
    Check(SUCCEEDED(mouse->SetDataFormat(&c_dfDIMouse2)), "Mouse standard format");
    BYTE keys[256]{}; HRESULT hr = keyboard->GetDeviceState(sizeof(keys), keys);
    Check(hr == DIERR_NOTACQUIRED, "Unacquired keyboard error preserved");
    DIMOUSESTATE2 mouseState{}; hr = mouse->GetDeviceState(sizeof(mouseState), &mouseState);
    Check(hr == DIERR_NOTACQUIRED, "Unacquired mouse error preserved");
    Check(keyboard->Release() == 0 && mouse->Release() == 0 && input->Release() == 0, "COM device lifetimes");
    IDirectInput8W* wide = nullptr;
    Check(SUCCEEDED(create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void**>(&wide), nullptr)), "Forwarded Unicode DirectInput creation");
    IDirectInputDevice8W* wideMouse = nullptr;
    Check(SUCCEEDED(wide->CreateDevice(GUID_SysMouse, &wideMouse, nullptr)), "Unicode device wrapper");
    Check(SUCCEEDED(wideMouse->SetDataFormat(&c_dfDIMouse)), "Legacy mouse format");
    wideMouse->Release(); wide->Release();
    puts("All controller mapping and DirectInput smoke tests passed.");
    // Keep proxy module loaded until process exit, as in the game.
    return 0;
}

