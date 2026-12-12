#pragma once

namespace ThrowTuning
{
constexpr unsigned KnockdownMs = 2000;
constexpr unsigned FullChargeMs = 3000;

// Frame 44 already leans five pixels farther back than the upright grip.
// Add one pixel at a time, keeping the boots and collision body planted.
constexpr int ExtraLean(unsigned ms)
{
    return (ms < FullChargeMs ? ms : FullChargeMs) * 18 / FullChargeMs;
}

// Level 1 flat-ground throws travel roughly 50 to 150 world pixels.
// Use measured travel so a wall or an early collision limits damage.
constexpr int ImpactDamage(double distance)
{
    return distance >= 146 ? 10 : distance <= 50 ? 2 : 2 + int((distance - 50) / 12);
}
}
