#pragma once
#include "controller_core.h"
#include <cstdint>
#include <vector>

// Read-only context detection. Resolve exported symbols at runtime, and verify
// instruction layouts before following the state tree. No hardcoded game RVAs.
struct GameContextReader {
    uintptr_t singleton = 0, carTable = 0, rangerTable = 0, safariTable = 0;
    unsigned baseOffset = 0, childOffset = 0, modeOffset = 0;
    bool supported = false;
    uintptr_t popupTable=0;
    uintptr_t gameMenuTable=0,startMenuTable=0;
    std::vector<uintptr_t> menuTables;
    static bool Read(uintptr_t address, void* result, size_t size) {
        SIZE_T copied = 0;
        return address && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), result, size, &copied) && copied == size;
    }
    template<class T> static bool ReadValue(uintptr_t address, T& result) { return Read(address, &result, sizeof(T)); }
    bool Initialize(HMODULE game) {
        auto symbol = [&](const char* name) { return reinterpret_cast<uintptr_t>(GetProcAddress(game, name)); };
        BYTE getter[6]{}, base[4]{}, current[16]{}, leaf[16]{}, setDrive[64]{};
        uintptr_t get = symbol("?GetRootStateController@ARootStateController@@SGPAV1@XZ");
        uintptr_t baseGetter = symbol("?GetBaseAppState@ARootStateController@@QAEPAVARootState@@XZ");
        uintptr_t currentGetter = symbol("?GetCurrentGameState@ARootStateController@@QAEAAVARootState@@XZ");
        uintptr_t setMode = symbol("?SetState_UserDriveVehicle@AMiniGameState@@MAEXXZ");
        carTable = symbol("??_7ADriveVehicleState@@6B@");
        rangerTable = symbol("??_7AMiniRgrAttackState@@6B@");
        safariTable = symbol("??_7AMiniSafariState@@6B@");
        popupTable=symbol("??_7AMessagePopupState@@6B@");
        gameMenuTable=symbol("??_7AGameMenuState@@6B@");startMenuTable=symbol("??_7AStartMenuState@@6B@");
        menuTables.clear();
        for(const char* name:{"??_7AModalDialogState@@6B@","??_7AGameMenuState@@6B@","??_7AMenuState@@6B@","??_7AStartMenuState@@6B@","??_7AFrontEndDialogState@@6B@","??_7AFrontEndMainMenuState@@6B@","??_7AFrontEndNewGameState@@6B@","??_7AFrontEndOptionsState@@6B@","??_7AFrontEndScenarioState@@6B@"}){auto table=symbol(name);if(table)menuTables.push_back(table);}
        if (!Read(get, getter, 6) || getter[0] != 0xa1 || getter[5] != 0xc3 ||
            !Read(baseGetter, base, 4) || base[0] != 0x8b || base[1] != 0x41 || base[3] != 0xc3 ||
            !Read(currentGetter, current, 16) || current[0] != 0x56 || current[1] != 0x8b || current[2] != 0x49 || current[4] != 0xe8 ||
            !carTable || !rangerTable || !safariTable) return false;
        uint32_t pointer = 0; memcpy(&pointer, getter + 1, 4); singleton = pointer;
        baseOffset = base[2];
        if (current[3] != baseOffset) return false;
        int32_t displacement = 0; memcpy(&displacement, current + 5, 4);
        uintptr_t leafFunction = currentGetter + 9 + displacement;
        if (!Read(leafFunction, leaf, 16) || leaf[0] != 0x8b || leaf[1] != 0xd1 || leaf[2] != 0x8b || leaf[3] != 0x42 ||
            leaf[5] != 0x85 || leaf[6] != 0xc0 || leaf[9] != 0x8b || leaf[10] != 0x50 || leaf[11] != leaf[4]) return false;
        childOffset = leaf[4];
        if (!Read(setMode, setDrive, sizeof(setDrive))) return false;
        // The driving-state setter writes enum 3 to this object's mode field.
        for (size_t i = 0; i + 7 <= sizeof(setDrive); ++i) {
            if (setDrive[i] == 0xc7 && setDrive[i+1] == 0x47 && setDrive[i+3] == 3 &&
                !setDrive[i+4] && !setDrive[i+5] && !setDrive[i+6]) modeOffset = setDrive[i+2];
        }
        supported = modeOffset != 0;
        return supported;
    }
    VehicleContext Detect() const {
        if (!supported) return VehicleContext::Park;
        uintptr_t controller = 0, node = 0, table = 0, next = 0;
        if (!ReadValue(singleton, controller) || !controller || !ReadValue(controller + baseOffset, node)) return VehicleContext::Park;
        bool rangerAncestor = false;
        for (int depth = 0; node && depth < 32; ++depth) {
            if (!ReadValue(node, table) || !ReadValue(node + childOffset, next)) return VehicleContext::Park;
            if (table == rangerTable) rangerAncestor = true;
            if (!next) {
                if (table == carTable) return rangerAncestor ? VehicleContext::HelicopterFlight : VehicleContext::Car;
                if (table == rangerTable || table == safariTable) {
                    uint32_t mode = 0;
                    if (!ReadValue(node + modeOffset, mode) || mode > 32) return VehicleContext::Park;
                    if (table == rangerTable) return mode == 3 ? VehicleContext::HelicopterFlight : VehicleContext::HelicopterAim;
                    return mode == 3 ? VehicleContext::Car : VehicleContext::SafariAim;
                }
                // A pause/menu/dialog leaf overrides a vehicle ancestor.
                return VehicleContext::Park;
            }
            if (next == node) return VehicleContext::Park;
            node = next;
        }
        return VehicleContext::Park;
    }
    VehicleContext DetectUI() const {
        if(!supported)return VehicleContext::Park;
        uintptr_t controller=0,node=0,table=0,next=0;
        if(!ReadValue(singleton,controller)||!controller||!ReadValue(controller+baseOffset,node))return VehicleContext::Park;
        VehicleContext result=VehicleContext::Park;
        for(int depth=0;node&&depth<32;++depth){
            if(!ReadValue(node,table)||!ReadValue(node+childOffset,next))return VehicleContext::Park;
            if(table==popupTable&&popupTable)result=VehicleContext::Popup;
            else if(result!=VehicleContext::Popup&&std::find(menuTables.begin(),menuTables.end(),table)!=menuTables.end())result=VehicleContext::Menu;
            if(!next)return result;if(next==node)return VehicleContext::Park;node=next;
        }
        return VehicleContext::Park;
    }
    bool IsPauseMenu() const {
        if(!supported)return false;uintptr_t controller=0,node=0,table=0,next=0;
        if(!ReadValue(singleton,controller)||!controller||!ReadValue(controller+baseOffset,node))return false;
        for(int depth=0;node&&depth<32;++depth){if(!ReadValue(node,table)||!ReadValue(node+childOffset,next))return false;
            if((gameMenuTable&&table==gameMenuTable)||(startMenuTable&&table==startMenuTable))return true;
            if(!next||next==node)return false;node=next;}
        return false;
    }
};
