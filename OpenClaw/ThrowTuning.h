#pragma once

namespace ThrowTuning
{
constexpr unsigned KnockdownMs = 2000;
constexpr unsigned FullChargeMs = 3000;

// Start visible on landing. Hide only the sprite, leaving its hurtbox active.
constexpr bool HiddenDuringKnockdown(unsigned ms)
{
    return ms < KnockdownMs && ms % 200 >= 150;
}

constexpr double LaunchSpeed(bool keg, unsigned ms)
{
    const double charge = double(ms < FullChargeMs ? ms : FullChargeMs) / FullChargeMs;
    return (keg ? 1.4 : 1.1) * (1.0 + 2.0 * charge);
}

// The second enemy recoils away from the contact without starting a chain.
constexpr double RecoilSpeed(double dx, int damage)
{
    return (dx < 0 ? -1 : 1) * (1.2 + 0.18 * damage);
}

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
