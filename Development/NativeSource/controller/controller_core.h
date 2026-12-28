#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <xinput.h>
#include <cmath>
#include <algorithm>

struct ControllerSettings {
    bool jweLayout = true;
    float deadzone = 0.22f, cursorSpeed = 850.f, precision = 0.30f;
    float cameraSpeed = 300.f;
    float aimSpeed = 420.f;
    int triggerThreshold = 40;
    // DirectInput scan codes, not Windows virtual-key codes.
    int keyX = 0, keyY = 0x30, keyStart = 0x01, keyBack = 0x3b;
    int keyUp = 0x0f, keyDown = 0x32, keyLeft = 0x1a, keyRight = 0x1b;
};
enum class VehicleContext { Park, Car, HelicopterFlight, HelicopterAim, SafariAim, Menu, Popup };
struct GameplayActions {
    bool previousPause=false,previousUndo=false,previousMods=false;
    struct Result {bool pause=false,undo=false;XINPUT_GAMEPAD pad{};bool mods=false;};
    Result Apply(XINPUT_GAMEPAD pad,VehicleContext context,bool allowMods=true){
        bool active=context!=VehicleContext::Menu&&context!=VehicleContext::Popup;
        bool pause=(pad.wButtons&XINPUT_GAMEPAD_BACK)!=0;
        bool undo=(pad.wButtons&(XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER))==(XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER);
        Result result{context!=VehicleContext::Popup&&pause&&!previousPause,active&&undo&&!previousUndo,pad};
        bool mods=allowMods&&(context==VehicleContext::Menu||(pad.wButtons&XINPUT_GAMEPAD_LEFT_THUMB))&&(pad.wButtons&XINPUT_GAMEPAD_Y)!=0;
        result.mods=mods&&!previousMods;
        if(mods)result.pad.wButtons&=~(XINPUT_GAMEPAD_Y|XINPUT_GAMEPAD_LEFT_THUMB);
        if(pause)result.pad.wButtons&=~XINPUT_GAMEPAD_BACK;
        if(undo)result.pad.wButtons&=~(XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER);
        previousPause=pause;previousUndo=undo;previousMods=mods;return result;
    }
};
struct ContextInputGate {
    VehicleContext previous = VehicleContext::Park;
    WORD blockedButtons = 0;
    bool blockLeftTrigger = false, blockRightTrigger = false;
    XINPUT_GAMEPAD Apply(XINPUT_GAMEPAD pad, VehicleContext context, int threshold) {
        if (context != previous) {
            blockedButtons |= pad.wButtons;
            blockLeftTrigger = blockLeftTrigger || pad.bLeftTrigger > threshold;
            blockRightTrigger = blockRightTrigger || pad.bRightTrigger > threshold;
            previous = context;
        }
        blockedButtons &= pad.wButtons;
        pad.wButtons &= ~blockedButtons;
        if (pad.bLeftTrigger <= threshold) blockLeftTrigger = false;
        if (pad.bRightTrigger <= threshold) blockRightTrigger = false;
        if (blockLeftTrigger) pad.bLeftTrigger = 0;
        if (blockRightTrigger) pad.bRightTrigger = 0;
        return pad;
    }
};
inline void Stick(SHORT x, SHORT y, float deadzone, float& ox, float& oy) {
    float fx = x < 0 ? float(x) / 32768.f : float(x) / 32767.f;
    float fy = y < 0 ? float(y) / 32768.f : float(y) / 32767.f;
    float magnitude = std::sqrt(fx * fx + fy * fy);
    ox = oy = 0;
    if (magnitude <= deadzone) return;
    float scaled = (std::min(magnitude, 1.f) - deadzone) / (1.f - deadzone);
    ox = fx / magnitude * scaled * scaled; oy = fy / magnitude * scaled * scaled;
}
struct MappedInput {
    BYTE keys[256]{};
    BYTE mouse[8]{};
    float dx = 0, dy = 0;
    bool camera = false;
};
inline float Axis(SHORT value, float deadzone) {
    float x = value < 0 ? float(value) / 32768.f : float(value) / 32767.f;
    float magnitude = std::fabs(x);
    if (magnitude <= deadzone) return 0;
    float normalized = (magnitude - deadzone) / (1.f - deadzone);
    return std::copysign(normalized * normalized, x);
}
inline MappedInput MapController(const XINPUT_GAMEPAD& pad, const ControllerSettings& s, bool cameraMode = false, VehicleContext context = VehicleContext::Park) {
    MappedInput out;
    auto key = [&](int scan, bool down) { if (scan > 0 && scan < 256 && down) out.keys[scan] = 0x80; };
    auto button = [&](WORD mask) { return (pad.wButtons & mask) != 0; };
    if(context==VehicleContext::Menu||context==VehicleContext::Popup){
        float lx,ly,rx,ry;Stick(pad.sThumbLX,pad.sThumbLY,s.deadzone,lx,ly);Stick(pad.sThumbRX,pad.sThumbRY,s.deadzone,rx,ry);
        key(0xc8,ly>.35f||button(XINPUT_GAMEPAD_DPAD_UP));key(0xd0,ly<-.35f||button(XINPUT_GAMEPAD_DPAD_DOWN));
        key(0xcb,lx<-.35f||button(XINPUT_GAMEPAD_DPAD_LEFT));key(0xcd,lx>.35f||button(XINPUT_GAMEPAD_DPAD_RIGHT));
        key(0x1c,button(XINPUT_GAMEPAD_A));key(0x01,button(XINPUT_GAMEPAD_B)||button(XINPUT_GAMEPAD_START));
        // Pointer fallback stays available without requiring it for an OK/Cancel popup.
        out.dx=rx*s.cursorSpeed;out.dy=-ry*s.cursorSpeed;
        out.mouse[0]=context==VehicleContext::Menu&&pad.bRightTrigger>s.triggerThreshold?0x80:0;
        return out;
    }
    if (context != VehicleContext::Park) {
        float lx, ly, rx, ry;
        Stick(pad.sThumbLX, pad.sThumbLY, s.deadzone, lx, ly);
        Stick(pad.sThumbRX, pad.sThumbRY, s.deadzone, rx, ry);
        key(0x1e, lx < -.04f); key(0x20, lx > .04f);
        bool car = context == VehicleContext::Car;
        bool aiming = context == VehicleContext::HelicopterAim || context == VehicleContext::SafariAim;
        key(0x11, car ? pad.bRightTrigger > s.triggerThreshold : ly > .04f);
        key(0x1f, car ? pad.bLeftTrigger > s.triggerThreshold : ly < -.04f);
        float speed = s.aimSpeed * (pad.bLeftTrigger > s.triggerThreshold && !car ? s.precision : 1.f);
        out.dx = rx * speed; out.dy = -ry * speed;
        // Relative mouse aims directly in first person. Do not engage park Ctrl.
        out.camera = true;
        out.mouse[0] = (button(XINPUT_GAMEPAD_A) || (!car && pad.bRightTrigger > s.triggerThreshold)) ? 0x80 : 0;
        out.mouse[1] = button(XINPUT_GAMEPAD_RIGHT_THUMB) ? 0x80 : 0;
        key(0x01, button(XINPUT_GAMEPAD_B) || button(XINPUT_GAMEPAD_START));
        key(0x1a, button(XINPUT_GAMEPAD_LEFT_SHOULDER)); key(0x1b, button(XINPUT_GAMEPAD_RIGHT_SHOULDER));
        // Y lands at the ranger depot; X selects/activates the current tool.
        key(0x26, !car && context != VehicleContext::SafariAim && button(XINPUT_GAMEPAD_Y));
        key(0x1c, button(XINPUT_GAMEPAD_X));
        key(0x10, !car && button(XINPUT_GAMEPAD_DPAD_LEFT));
        key(0x12, !car && button(XINPUT_GAMEPAD_DPAD_RIGHT));
        // D-pad selects safe rescue / tranquilize tools. Hold X for lure / heal.
        if (!car && context != VehicleContext::SafariAim) {
            key(button(XINPUT_GAMEPAD_X) ? 0x09 : 0x06, button(XINPUT_GAMEPAD_DPAD_UP));
            key(button(XINPUT_GAMEPAD_X) ? 0x04 : 0x02, button(XINPUT_GAMEPAD_DPAD_DOWN));
        }
        key(0x0f, button(XINPUT_GAMEPAD_BACK));
        (void)aiming;
        return out;
    }
    if (s.jweLayout) {
        float lx, ly, rx, ry;
        Stick(pad.sThumbLX, pad.sThumbLY, s.deadzone, lx, ly);
        Stick(pad.sThumbRX, pad.sThumbRY, s.deadzone, rx, ry);
        key(0x1e, lx < -.04f); key(0x20, lx > .04f); key(0x11, ly > .04f); key(0x1f, ly < -.04f);
        // Clicking the right stick switches between pointer selection and orbit.
        // JPOG's Ctrl modifier uses a Windows virtual key, which a DirectInput-only
        // keyboard proxy cannot set. Its native right-mouse modifier works here.
        out.camera = !cameraMode;
        bool rotating=rx!=0||ry!=0;
        out.mouse[1]=rotating&&!cameraMode?0x80:0;
        float speed = cameraMode?s.cursorSpeed:s.cameraSpeed;
        if (button(XINPUT_GAMEPAD_LEFT_THUMB)) speed *= s.precision;
        out.dx = rx * speed; out.dy = -ry * speed;
        key(0x13, pad.bRightTrigger > s.triggerThreshold);
        key(0x21, pad.bLeftTrigger > s.triggerThreshold);
        out.mouse[0] = button(XINPUT_GAMEPAD_A) ? 0x80 : 0;
        key(0x01, button(XINPUT_GAMEPAD_B));
        key(0x30, button(XINPUT_GAMEPAD_X)); // closest JPOG equivalent: build/control menu
        key(0x32, button(XINPUT_GAMEPAD_Y)); // map; options.ini maps M to tactical map
        key(s.keyStart, button(XINPUT_GAMEPAD_START));
        key(s.keyUp, button(XINPUT_GAMEPAD_DPAD_UP)); key(s.keyDown, button(XINPUT_GAMEPAD_DPAD_DOWN));
        key(s.keyLeft, button(XINPUT_GAMEPAD_DPAD_LEFT)); key(s.keyRight, button(XINPUT_GAMEPAD_DPAD_RIGHT));
        key(0x1a, button(XINPUT_GAMEPAD_LEFT_SHOULDER)); key(0x1b, button(XINPUT_GAMEPAD_RIGHT_SHOULDER));
        (void)cameraMode;
        return out;
    }
    float lx = Axis(pad.sThumbLX, s.deadzone), ly = Axis(pad.sThumbLY, s.deadzone);
    key(0x1e, lx < 0); key(0x20, lx > 0); key(0x11, ly > 0); key(0x1f, ly < 0);
    out.camera = button(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    key(0x1d, out.camera);
    float speed = s.cursorSpeed * (button(XINPUT_GAMEPAD_LEFT_SHOULDER) ? s.precision : 1.f);
    out.dx = Axis(pad.sThumbRX, s.deadzone) * speed;
    out.dy = -Axis(pad.sThumbRY, s.deadzone) * speed;
    key(0x13, pad.bRightTrigger > s.triggerThreshold);
    key(0x21, pad.bLeftTrigger > s.triggerThreshold);
    out.mouse[0] = button(XINPUT_GAMEPAD_A) ? 0x80 : 0;
    out.mouse[1] = button(XINPUT_GAMEPAD_X) && !s.keyX ? 0x80 : 0;
    key(0x01, button(XINPUT_GAMEPAD_B));
    key(s.keyX, button(XINPUT_GAMEPAD_X)); key(s.keyY, button(XINPUT_GAMEPAD_Y));
    key(s.keyStart, button(XINPUT_GAMEPAD_START)); key(s.keyBack, button(XINPUT_GAMEPAD_BACK));
    key(s.keyUp, button(XINPUT_GAMEPAD_DPAD_UP)); key(s.keyDown, button(XINPUT_GAMEPAD_DPAD_DOWN));
    key(s.keyLeft, button(XINPUT_GAMEPAD_DPAD_LEFT)); key(s.keyRight, button(XINPUT_GAMEPAD_DPAD_RIGHT));
    key(0x39, button(XINPUT_GAMEPAD_LEFT_THUMB));
    key(0x1c, button(XINPUT_GAMEPAD_RIGHT_THUMB));
    return out;
}
