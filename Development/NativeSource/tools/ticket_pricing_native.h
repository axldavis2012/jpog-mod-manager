#pragma once
#include "ticket_pricing_core.h"
#include <cstring>
namespace TicketPricingNative {
using Getter = void*(__stdcall*)();
using Number = int(__thiscall*)(void*);
using Float = float(__thiscall*)(void*);
using Clock = float(__thiscall*)(void*);
using Change = void(__thiscall*)(void*, int);

static TicketPricingController controller;
static TicketPricingSettings settings;
static Getter getPark, getInfo, getPlayer, getClock;
static Number population, capacity, price, limit, toggleState, rating;
static Float averagePop;
static Clock seconds;
static Change change;
static bool initialized = false, supported = false, active = false;
static DWORD nextPoll = 0;
static wchar_t ini[MAX_PATH]{};

inline void SetPath(HMODULE module) {
    if (ini[0]) return;
    GetModuleFileNameW(module, ini, MAX_PATH);
    auto slash = wcsrchr(ini, L'\\');
    if (slash) wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - ini), L"JPOGTools.ini");
}

inline bool Initialize() {
    HMODULE game = GetModuleHandleW(nullptr);
    auto resolve = [&](const char* name) { return GetProcAddress(game, name); };
    getPark = reinterpret_cast<Getter>(resolve("?GetParkManager@AParkManager@@SGPAV1@XZ"));
    getInfo = reinterpret_cast<Getter>(resolve("?GetParkInfo@AParkManager@@SGPAVAParkInfo@@XZ"));
    getPlayer = reinterpret_cast<Getter>(resolve("?GetPlayerInfo@AParkManager@@SGPAVAPlayerInfo@@XZ"));
    getClock = reinterpret_cast<Getter>(resolve("?GetParkTime@AParkManager@@SGPAVAParkTime@@XZ"));
    seconds = reinterpret_cast<Clock>(resolve("?GetTotalParkTime@AParkTime@@QBEMXZ"));
    population = reinterpret_cast<Number>(resolve("?GetVisitorPopulation@AParkInfo@@QAEHXZ"));
    capacity = reinterpret_cast<Number>(resolve("?GetCurrentMaxPopulation@AParkInfo@@QAEHXZ"));
    // The park's own long-run population figure, used as the fill measurement.
    averagePop = reinterpret_cast<Float>(resolve("?GetAveragePop@AParkInfo@@QBEMXZ"));
    rating = reinterpret_cast<Number>(resolve("?GetCurrent10Rating@AParkInfo@@QBEHXZ"));
    price = reinterpret_cast<Number>(resolve("?GetEntryFee@APlayerInfo@@QBEIXZ"));
    limit = reinterpret_cast<Number>(resolve("?GetMaxEntryFee@APlayerInfo@@QBEIXZ"));
    toggleState = reinterpret_cast<Number>(resolve("?GetToggleParkOpenClosedState@AParkManager@@QAE?AW4ParkState@1@XZ"));
    // The game's own fee-adjustment method, identified by ordinal and verified
    // by its instruction signature before ever being called.
    change = reinterpret_cast<Change>(GetProcAddress(game, MAKEINTRESOURCEA(10253)));
    const unsigned char setter[] = {0x56,0x8b,0x44,0x24,0x08,0x03,0x41,0x04,0x85,0xc0,0x7d,0x04,0x33,0xc0,0xeb,0x0c};
    const unsigned char reader[] = {0x8b,0x41,0x04,0xc3};
    return getPark && getInfo && getPlayer && getClock && seconds && population && capacity && price && limit && toggleState && change &&
        !memcmp(reinterpret_cast<void*>(change), setter, sizeof(setter)) &&
        !memcmp(reinterpret_cast<void*>(price), reader, sizeof(reader));
}

inline void Tick(HMODULE module, bool paused, void(*log)(const char*)) {
    SetPath(module);
    DWORD now = GetTickCount();
    if (nextPoll && LONG(now - nextPoll) < 0) return;
    nextPoll = now + 1000;

    bool wanted = GetPrivateProfileIntW(L"TicketPricing", L"Enabled", 0, ini) != 0;
    bool telemetry = GetPrivateProfileIntW(L"TicketPricing", L"Telemetry", 0, ini) != 0;
    if (!wanted) { if (active) controller.Reset(); active = false; if (!telemetry) return; }
    if (!initialized) {
        initialized = true;
        supported = Initialize();
        log(supported ? "Ticket pricing: park attendance and fee exports verified."
                      : "Ticket pricing disabled: unsupported executable.");
    }
    if (!supported) return;
    if (wanted && !active) { controller.Reset(); active = true; }

    settings.minimum = GetPrivateProfileIntW(L"TicketPricing", L"Minimum", 0, ini);
    settings.maximum = GetPrivateProfileIntW(L"TicketPricing", L"Maximum", 5000, ini);
    settings.step = GetPrivateProfileIntW(L"TicketPricing", L"Step", 25, ini);
    settings.observeSeconds = GetPrivateProfileIntW(L"TicketPricing", L"ObserveSeconds", 240, ini);
    settings.fullSeconds = GetPrivateProfileIntW(L"TicketPricing", L"FullSeconds", 300, ini);
    settings.retrySeconds = GetPrivateProfileIntW(L"TicketPricing", L"RetrySeconds", 1800, ini);
    settings.warmupSeconds = GetPrivateProfileIntW(L"TicketPricing", L"WarmupSeconds", 600, ini);

    void* park = getPark(); if (!park) { controller.Reset(); return; }
    void* info = getInfo(); void* player = getPlayer(); void* clock = getClock();
    if (!info || !player || !clock) { controller.Reset(); return; }

    TicketPricingSample sample{};
    sample.park = reinterpret_cast<uintptr_t>(park);
    sample.seconds = seconds(clock);
    sample.guests = population(info);
    sample.capacity = capacity(info);
    sample.price = int(price(player));
    sample.priceLimit = int(limit(player));
    sample.averagePop = averagePop ? averagePop(info) : -1.f;
    sample.rating = rating ? rating(info) : 0;
    sample.open = toggleState(park) == 3;
    sample.paused = paused;

    if (sample.price < 0 || sample.price > sample.priceLimit || sample.priceLimit > 1000000 ||
        sample.guests < 0 || sample.capacity > 1000000) return;

    int suggested = wanted ? controller.Recommend(sample, settings) : sample.price;
    if (suggested != sample.price) {
        change(player, suggested - sample.price);
        int actual = int(price(player));
        char message[220];
        sprintf_s(message, "Auto ticket fee %d -> %d | guests %d/%d | park rating %d/10. Follows this park's attendance; it cannot guarantee a specific crowd size.",
                  sample.price, actual, sample.guests, sample.capacity, sample.rating);
        log(message);
    }

    if (telemetry) {
        static double lastTime = -10;
        static int lastPrice = -1, lastEnabled = -1, lastPaused = -1;
        int actual = int(price(player));
        if (sample.seconds < lastTime || sample.seconds - lastTime >= 10 || actual != lastPrice ||
            int(wanted) != lastEnabled || int(paused) != lastPaused) {
            wchar_t csvPath[MAX_PATH];
            wcscpy_s(csvPath, ini);
            auto slash = wcsrchr(csvPath, L'\\');
            if (slash) wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - csvPath), L"JPOGPricingTelemetry.csv");
            bool exists = GetFileAttributesW(csvPath) != INVALID_FILE_ATTRIBUTES;
            FILE* file = nullptr;
            if (!_wfopen_s(&file, csvPath, L"a") && file) {
                if (!exists) fprintf(file, "park_seconds,guests,capacity,average_pop,fee,rating,enabled,open,paused\n");
                fprintf(file, "%.2f,%d,%d,%.1f,%d,%d,%d,%d,%d\n", sample.seconds, sample.guests, sample.capacity,
                        sample.averagePop, actual, sample.rating, int(wanted), int(sample.open), int(paused));
                fclose(file);
            }
            lastTime = sample.seconds;
            lastPrice = actual;
            lastEnabled = int(wanted);
            lastPaused = int(paused);
        }
    }
}
}
