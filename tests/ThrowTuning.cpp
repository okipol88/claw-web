// Run with g++ -std=c++17 tests/ThrowTuning.cpp -o /tmp/throw-test && /tmp/throw-test
#include "../OpenClaw/ThrowTuning.h"
#include <cassert>

int main()
{
    using namespace ThrowTuning;
    static_assert(ExtraLean(0) == 0 && ExtraLean(1500) == 8);
    static_assert(ExtraLean(3000) == 18 && ExtraLean(6000) == 18);
    static_assert(ImpactDamage(0) == 2 && ImpactDamage(50) == 2);
    static_assert(ImpactDamage(134) == 6 && ImpactDamage(218) == 10);
    static_assert(ChargeTime(180, 60) == 3000 && ChargeTime(90, 30) == 3000);
    static_assert(ChargeTime(180, 0) == 3000 && ChargeTime(30, -1) == 500);
    static_assert(ChargeTime(179, 60) < 3000);
    static_assert(ImpactDamage(217) == 9);
    const unsigned times[] = {0, 500, 1000, 2000, 3000};
    const double multipliers[] = {1, 1.35, 1.8, 3.2, 4.5};
    for (int j = 0; j < 5; ++j)
    {
        for (int keg = 0; keg <= 1; ++keg)
        {
            double diff = LaunchSpeed(keg, times[j]) / LaunchSpeed(keg, 0) - multipliers[j];
            assert(diff > -1e-8 && diff < 1e-8);
        }
    }
    for (unsigned i = 1; i <= 3500; ++i)
    {
        assert(LaunchSpeed(false, i) >= LaunchSpeed(false, i - 1));
        assert(ExtraLean(i) >= ExtraLean(i - 1));
        assert(ImpactDamage(i) >= ImpactDamage(i - 1));
        assert(ImpactDamage(i) <= 10);
    }
}

static_assert(ThrowTuning::KnockdownMs == 2000);
static_assert(!ThrowTuning::HiddenDuringKnockdown(0));
static_assert(ThrowTuning::HiddenDuringKnockdown(175));
static_assert(!ThrowTuning::HiddenDuringKnockdown(200));
static_assert(!ThrowTuning::HiddenDuringKnockdown(2000));
static_assert(ThrowTuning::LaunchSpeed(true, 0) > ThrowTuning::LaunchSpeed(false, 0));
static_assert(ThrowTuning::LaunchSpeed(false, 3000) == 4.5 * ThrowTuning::LaunchSpeed(false, 0));
static_assert(ThrowTuning::LaunchSpeed(true, 5000) == ThrowTuning::LaunchSpeed(true, 3000));
static_assert(ThrowTuning::RecoilSpeed(-10, 4) == -ThrowTuning::RecoilSpeed(10, 4));
static_assert(ThrowTuning::RecoilSpeed(1, 10) > ThrowTuning::RecoilSpeed(1, 2));
