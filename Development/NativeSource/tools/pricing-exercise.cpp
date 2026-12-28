#include "ticket_pricing_core.h"
#include <cstdio>
#include <cmath>

// Closed-loop exercise against a *simulated* demand curve, to show the
// controller converges and does not oscillate. This is a model, not gameplay
// evidence: the real park's demand curve is the game's own.
static int failures = 0;
static void Check(bool ok, const char* label) { printf("%s: %s\n", ok ? "PASS" : "FAIL", label); if (!ok) ++failures; }

int main() {
    TicketPricingSettings options;
    TicketPricingController control;
    TicketPricingSample sample{};
    sample.park = 1; sample.capacity = 100; sample.priceLimit = 5000;
    sample.rating = 9; sample.open = true;

    const double ceiling = 300.0;   // fee at which the model park starts refusing guests
    double guests = 100.0;
    FILE* csv = nullptr;
    fopen_s(&csv, "pricing-demand-exercise.csv", "w");
    if (csv) fprintf(csv, "simulation_seconds,fee,guests,capacity,model_full_fee_ceiling\n");

    double finalFee = 0, finalGuests = 0;
    int finalSamples = 0;
    int fee = 200;

    for (int second = 0; second <= 86400; ++second) {
        // Guests react slowly to the fee and drift away above the ceiling.
        double target = std::clamp(100.0 + (ceiling - fee) * 0.2, 0.0, 100.0);
        guests += (target - guests) / 120.0;
        sample.seconds = second;
        sample.guests = int(std::lround(guests));
        sample.averagePop = float(guests);
        sample.price = fee;
        fee = control.Recommend(sample, options);
        if (csv && second % 60 == 0) fprintf(csv, "%d,%d,%d,100,300\n", second, fee, sample.guests);
        if (second >= 79200) { finalFee += fee; finalGuests += guests; ++finalSamples; }
    }
    if (csv) fclose(csv);

    finalFee /= finalSamples; finalGuests /= finalSamples;
    Check(finalFee >= 280 && finalFee <= 340, "Model park settles near the highest fee it still fills");
    Check(finalGuests >= 93, "Model park stays full once the fee settles");
    printf("Model result, final two simulated hours: mean fee %.1f, mean guests %.1f/100, model ceiling 300.\n", finalFee, finalGuests);
    printf("Exercise failures: %d\n", failures);
    return failures ? 1 : 0;
}
