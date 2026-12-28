// C++17, with Source/PromptsNight on the include path. No engine runtime needed.
#include "NightWheelHistory.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>
#include <vector>

namespace
{
using History = FNightWheelHistory;
using Steps = std::vector<std::pair<std::uint8_t, float>>;
constexpr std::uint8_t Gas = 1, Left = 4, Brake = 16, Boost = 32;

// A failed replay must leave the motor untouched so the caller can fall back.
void Expect(const History& history, std::uint16_t seat, int ageMs, double now,
            bool expected, const Steps& steps = {})
{
    Steps actual;
    const bool used = history.Replay(seat, ageMs, now, [&](std::uint8_t keys, float span) {
        actual.emplace_back(keys, span);
    });
    if (used != expected || actual != steps)
    {
        std::fprintf(stderr, "Replay failed at seat %u age %d ms time %.12f, got %d/%zu expected %d/%zu\n",
                     unsigned(seat), ageMs, now, int(used), actual.size(), int(expected), steps.size());
        std::exit(EXIT_FAILURE);
    }
}

void Boundaries()
{
    History h;
    Expect(h, 7, 0, 1., false);
    h.Record(7, Gas, 65.375);
    h.Record(7, Gas | Boost, 65.5);
    h.Record(7, Gas | Boost | Left, 65.5625);
    h.Record(7, Brake, 65.625);
    h.Record(7, Brake, 65.65);
    // Through wrapped at 65.536 s. The caller already decoded its signed age.
    constexpr double now = 65.6875;
    Expect(h, 0, 250, now, false);
    Expect(h, 8, 250, now, false);
    Expect(h, 7, -1, now, false);
    Expect(h, 7, 301, now, false);
    Expect(h, 7, 10, std::numeric_limits<double>::infinity(), false);
    Expect(h, 7, 10, std::numeric_limits<double>::quiet_NaN(), false);
    Expect(h, 7, 0, now, true);
    Expect(h, 7, 250, now, true, {{Gas, .0625f}, {Gas | Boost, .0625f},
                                {Gas | Boost | Left, .0625f}, {Brake, .0625f}});
    Expect(h, 7, 125, now, true, {{Gas | Boost | Left, .0625f}, {Brake, .0625f}});
    h.Record(8, Left, 70.);
    Expect(h, 7, 10, 70.125, false);
    Expect(h, 8, 126, 70.125, false);
    Expect(h, 8, 125, 70.125, true, {{Left, .125f}});
    h.Record(8, Boost, 4.); // Local clock regressed.
    Expect(h, 8, 125, 4.125, true, {{Boost, .125f}});
    Expect(h, 8, 126, 4.125, false);
    h.Reset();
    Expect(h, 8, 0, 4.125, false);
    h.Record(9, Gas, 5.);
    h.Record(9, Boost, 5.0000005);
    Expect(h, 9, 125, 5.125, true, {{Boost, float(5.125 - 5.0000005)}});
    h.Reset();
    h.Record(9, Gas, 1.);
    Expect(h, 9, 300, 1.5, true, {{Gas, .3f}});
}

void CompareSpans()
{
    // FNightSteeringHistory::Replay in NightMotorPrediction.h clips each
    // interval to the cursor and skips spans of one microsecond or less.
    // Keep all transitions in the reference so only coverage depends on 32.
    struct Change { double start; std::uint8_t keys; };
    std::vector<Change> changes;
    History h;
    for (int i = 0; i < 320; ++i)
    {
        const double now = 131. + i / 256.;
        const auto keys = std::uint8_t((i / 2) & 63);
        h.Record(65535, keys, now);
        if (changes.empty() || changes.back().keys != keys) changes.push_back({now, keys});
        for (const int age : {0, 1, 9, 60, 125, 240, 250, 300})
        {
            const double cursor = now - .001 * age;
            const auto oldest = changes.size() > 32 ? changes.size() - 32 : 0;
            const bool covered = cursor >= changes[oldest].start;
            Steps expected;
            if (covered)
            {
                for (std::size_t j = 0; j < changes.size(); ++j)
                {
                    const double begin = std::max(cursor, changes[j].start);
                    const double end = j + 1 < changes.size() ? changes[j + 1].start : now;
                    if (end > begin + 1.e-6) expected.emplace_back(changes[j].keys, float(end - begin));
                }
            }
            Expect(h, 65535, age, now, covered, expected);
        }
    }
}
}

int main()
{
    Boundaries();
    CompareSpans();
    // Brake refresh works independently of prediction and packet flushing.
    for (bool wasDown : {false, true})
    for (bool down : {false, true})
    for (bool guest : {false, true})
    for (bool enabled : {false, true})
        if (NightWheelPolicy::Repeat(wasDown, down, guest, enabled) != (!wasDown && down && guest && enabled))
        {
            std::fputs("Brake refresh policy failed\n", stderr);
            return EXIT_FAILURE;
        }
    std::puts("Wheel replay boundaries, 2560 span comparisons and 16 brake refresh cases passed.");
}
