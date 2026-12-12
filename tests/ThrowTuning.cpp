// Run with g++ -std=c++17 tests/ThrowTuning.cpp -o /tmp/throw-test && /tmp/throw-test
#include "../OpenClaw/ThrowTuning.h"
#include <cassert>

int main()
{
    using namespace ThrowTuning;
    static_assert(ExtraLean(0) == 0 && ExtraLean(1500) == 9);
    static_assert(ExtraLean(3000) == 18 && ExtraLean(6000) == 18);
    static_assert(ImpactDamage(0) == 2 && ImpactDamage(50) == 2);
    static_assert(ImpactDamage(98) == 6 && ImpactDamage(146) == 10);
    for (unsigned i = 1; i <= 3500; ++i)
    {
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
static_assert(ThrowTuning::LaunchSpeed(false, 3000) == 3 * ThrowTuning::LaunchSpeed(false, 0));
static_assert(ThrowTuning::LaunchSpeed(true, 5000) == ThrowTuning::LaunchSpeed(true, 3000));
static_assert(ThrowTuning::RecoilSpeed(-10, 4) == -ThrowTuning::RecoilSpeed(10, 4));
static_assert(ThrowTuning::RecoilSpeed(1, 10) > ThrowTuning::RecoilSpeed(1, 2));
