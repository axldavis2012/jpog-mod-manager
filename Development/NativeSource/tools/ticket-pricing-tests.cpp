#include "ticket_pricing_core.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;
static void Check(bool result, const char* text) {
    printf("%s: %s\n", result ? "PASS" : "FAIL", text);
    if (!result) ++failures;
}

// A sample helper so the tests read like park states, not field order.
static TicketPricingSample Make(double seconds, int guests, int capacity, int price, int limit,
                                bool open = true, bool paused = false, int rating = 8,
                                float averagePop = -1.f) {
    TicketPricingSample sample{};
    sample.park = 1;
    sample.seconds = seconds;
    sample.guests = guests;
    sample.capacity = capacity;
    sample.price = price;
    sample.priceLimit = limit;
    sample.averagePop = averagePop;
    sample.rating = rating;
    sample.open = open;
    sample.paused = paused;
    return sample;
}

// Runs the controller for a span of park seconds at the game's 1 Hz poll rate,
// with a fixed park state, returning the fee it settled on.
static int Run(TicketPricingController& control, const TicketPricingSettings& options,
               int& price, double from, double to, int guests, int capacity,
               float averagePop, int rating, int limit, int* raised = nullptr) {
    for (double t = from; t <= to; t += 1.0) {
        TicketPricingSample sample = Make(t, guests, capacity, price, limit, true, false, rating, averagePop);
        int next = control.Recommend(sample, options);
        if (raised && next != price) *raised = next;
        price = next;
    }
    return price;
}

int main() {
    TicketPricingSettings options;

    {
        TicketPricingController control;
        int price = 200;
        Run(control, options, price, 0, 500, 500, 500, 500.f, 8, 5000);
        Check(price == 200, "Warm-up period changes nothing");
        Run(control, options, price, 501, 1200, 500, 500, 500.f, 8, 5000);
        Check(price > 200, "A full, healthy park gets an upward probe after warm-up");
    }

    {
        TicketPricingController control;
        int price = 200;
        Run(control, options, price, 0, 3000, 500, 500, 500.f, 9, 5000);
        Check(price > 200, "Repeated full windows keep raising the fee");
        Run(control, options, price, 3001, 40000, 500, 500, 500.f, 9, 5000);
        Check(price <= 5000, "The fee never exceeds the game's own maximum");
    }

    {
        // A raise that empties the park must be reverted, not repeated.
        TicketPricingController control;
        int price = 200;
        Run(control, options, price, 0, 1200, 500, 500, 500.f, 9, 5000);
        int raised = price;
        Check(raised > 200, "Fee went up while the park was full");
        Run(control, options, price, 1201, 2000, 300, 500, 300.f, 9, 5000);
        Check(price <= 200, "Attendance loss reverts the increase");
        int previous = price;
        Run(control, options, price, 2001, 2999, 500, 500, 500.f, 9, 5000);
        Check(price == previous, "The rejected fee is not retried immediately");
    }

    {
        // A park that is simply empty must not be pushed into a loss spiral.
        TicketPricingController control;
        int price = 200;
        Run(control, options, price, 0, 86400, 30, 500, 30.f, 5, 5000);
        Check(price >= 100, "An empty park only lowers the fee a few steps, never to zero");
    }

    {
        TicketPricingController control;
        int price = 200;
        for (double t = 0; t <= 2000; t += 1.0) {
            TicketPricingSample sample = Make(t, 500, 500, price, 5000, true, true, 8, 500.f);
            price = control.Recommend(sample, options);
        }
        Check(price == 200, "Paused parks are never repriced");
        for (double t = 2001; t <= 4000; t += 1.0) {
            TicketPricingSample sample = Make(t, 500, 500, price, 5000, false, false, 8, 500.f);
            price = control.Recommend(sample, options);
        }
        Check(price == 200, "Closed parks are never repriced");
        TicketPricingSample manual = Make(5000, 500, 500, 777, 5000, true, false, 8, 500.f);
        Check(control.Recommend(manual, options) == 777, "A manual fee change restarts the observation");
    }

    {
        TicketPricingController control;
        int price = 4500;
        Run(control, options, price, 0, 20000, 500, 500, 500.f, 8, 5000);
        Check(price == 5000, "The game's maximum entry fee is respected");
    }

    {
        // Low park rating blocks price rises: guests will not pay more for a
        // badly rated park, so the controller holds still.
        TicketPricingController control;
        int price = 200;
        Run(control, options, price, 0, 20000, 500, 500, 500.f, 2, 5000);
        Check(price == 200, "A poor park rating blocks price increases");
    }

    {
        TicketPricingController control;
        int price = 200;
        Run(control, options, price, 0, 2000, 500, 500, 500.f, 8, 5000);
        TicketPricingSample other = Make(3000, 500, 500, price, 5000, true, false, 8, 500.f);
        other.park = 2;
        Check(control.Recommend(other, options) == price, "A different park resets the controller");
    }

    {
        TicketPricingController control;
        int price = 200;
        Run(control, options, price, 0, 2000, 0, 500, 0.f, 8, 5000);
        Check(price == 200, "An empty new park does not drop the fee");
    }

    {
        // Instantaneous guest dips must not be mistaken for a demand collapse
        // when the park's own long-run average says the park is full.
        TicketPricingController control;
        int price = 200;
        for (double t = 0; t <= 3000; t += 1.0) {
            int guests = int(t) % 30 < 20 ? 500 : 480;
            TicketPricingSample sample = Make(t, guests, 500, price, 5000, true, false, 8, 500.f);
            price = control.Recommend(sample, options);
        }
        Check(price > 200, "Brief guest turnover does not stall price discovery");
    }

    printf("Ticket pricing test failures: %d\n", failures);
    return failures ? 1 : 0;
}
