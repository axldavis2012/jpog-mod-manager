#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Admission pricing driven by the park's own reported numbers: capacity,
// long-run visitor population, park rating and the entry-fee limits.
//
// It is a closed loop, not a price oracle:
//   * raise the fee only while the park has been genuinely full for a while,
//   * undo a raise that cost attendance and wait before trying again,
//   * lower the fee only when a well-behaved park stays empty for a long time,
//     and never chase it far below where the player set it.
// All timing is park time, so pausing cannot speed it up.
struct TicketPricingSettings {
    int minimum = 0, maximum = 5000, step = 25;
    double observeSeconds = 240;   // settle time after any change
    double fullSeconds = 300;      // sustained-full time before raising
    double retrySeconds = 1800;    // cooldown after a raise that lost guests
    double warmupSeconds = 600;    // hands off while the park is new
};

struct TicketPricingSample {
    uintptr_t park = 0;
    double seconds = 0;            // total park time in seconds
    int guests = 0, capacity = 0, price = 0, priceLimit = 0;
    float averagePop = -1.f;       // AParkInfo::GetAveragePop; < 0 means unavailable
    int rating = 0;                // 0-10 park rating
    bool open = false, paused = false;
};

class TicketPricingController {
    uintptr_t park = 0;
    double previousTime = 0, firstSeen = 0, sinceChange = 0;
    double fullRun = 0, fillIntegral = 0, fillTime = 0;
    int startPrice = -1, expected = -1, raiseFrom = -1;
    double raiseBlockedUntil = -1;

    void BeginWindow() { sinceChange = 0; fullRun = 0; fillIntegral = 0; fillTime = 0; }

    int FloorPrice(int minimum, int scaled) const {
        if (startPrice < 0) return minimum;
        // An empty park is rarely an admission-price problem, so only a few
        // steps below the player's own price are ever explored.
        return std::max(minimum, startPrice - scaled * 4);
    }

public:
    void Reset() { *this = TicketPricingController{}; }

    int Recommend(const TicketPricingSample& s, const TicketPricingSettings& cfg) {
        if (!s.park || !std::isfinite(s.seconds) || s.seconds < 0) { Reset(); return s.price; }

        const int limit = s.priceLimit > 0 ? s.priceLimit : 0;
        const int minimum = std::clamp(cfg.minimum, 0, std::max(0, limit));
        const int maximum = std::clamp(cfg.maximum, minimum, std::max(minimum, limit));
        const int step = std::clamp(cfg.step, 1, 500);
        const double observe = std::clamp(cfg.observeSeconds, 30.0, 3600.0);
        const double full = std::clamp(cfg.fullSeconds, observe, 7200.0);
        const double retry = std::clamp(cfg.retrySeconds, 0.0, 14400.0);
        const double warmup = std::clamp(cfg.warmupSeconds, 0.0, 7200.0);

        // A different park, a rewound clock, or a fee we did not set (the player
        // edited it by hand) restarts the whole calculation.
        if (park != s.park || s.seconds < previousTime || (expected >= 0 && s.price != expected)) {
            const int keepPrice = s.price;
            Reset();
            park = s.park;
            startPrice = keepPrice;
            firstSeen = s.seconds;
            previousTime = s.seconds;
            expected = keepPrice;
            return keepPrice;
        }
        if (startPrice < 0) startPrice = s.price;

        double dt = s.seconds - previousTime;
        previousTime = s.seconds;
        if (!(dt > 0) || dt > 60) dt = 0;   // ignore the first sample and long stalls

        if (!s.open || s.paused || s.capacity <= 0 || s.price < 0 || s.price > s.priceLimit || s.guests < 0) {
            BeginWindow();
            expected = s.price;
            return s.price;
        }

        double fill = s.averagePop >= 0.f ? double(s.averagePop) / s.capacity
                                          : double(s.guests) / s.capacity;
        fill = std::clamp(fill, 0.0, 1.0);
        fillIntegral += fill * dt;
        fillTime += dt;
        sinceChange += dt;
        if (fill >= 0.97) fullRun += dt; else fullRun = 0;

        const double avg = fillTime > 0 ? fillIntegral / fillTime : fill;
        const int scaled = std::max(step, s.price / 20);
        const bool quality = s.rating <= 0 || s.rating >= 4;

        if (s.seconds - firstSeen < warmup || sinceChange < observe) {
            expected = s.price;
            return s.price;
        }

        // A raise we already made is costing attendance: put the old fee back and
        // stay away from raising again for a while.
        if (raiseFrom >= 0 && avg < 0.90) {
            const int proposal = std::clamp(raiseFrom, minimum, maximum);
            raiseFrom = -1;
            raiseBlockedUntil = s.seconds + retry;
            BeginWindow();
            expected = proposal;
            return proposal;
        }

        // Sustained full park at a healthy rating: probe one step upward.
        if (avg >= 0.97 && fullRun >= full && quality && s.seconds >= raiseBlockedUntil) {
            const int proposal = std::clamp(s.price + scaled, minimum, maximum);
            if (proposal != s.price) {
                if (raiseFrom < 0) raiseFrom = s.price;
                BeginWindow();
                expected = proposal;
                return proposal;
            }
        }

        // A calm park that stays mostly empty for a long time: test one step
        // down. A park with no guests at all is not a pricing problem.
        if (raiseFrom < 0 && s.guests > 0 && avg < 0.70 && sinceChange >= observe * 2) {
            const int floor = FloorPrice(minimum, scaled);
            const int proposal = std::clamp(s.price - scaled, floor, maximum);
            if (proposal < s.price) {
                BeginWindow();
                expected = proposal;
                return proposal;
            }
        }

        expected = s.price;
        return s.price;
    }
};
