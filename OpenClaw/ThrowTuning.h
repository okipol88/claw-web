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

constexpr double MaxMultiplier = 4.5;
constexpr unsigned ChargeTime(unsigned ticks, int configuredFps)
{
    const unsigned fps = configuredFps > 0 ? configuredFps : 60;
    return ticks >= 3 * fps ? FullChargeMs : (ticks * 1000u) / fps;
}

// Fraction of the additional speed at 0, 0.5, 1, 2 and 3 seconds.
constexpr double Power(unsigned ms)
{
    return ms < 500 ? ms / 500.0 * 0.10 :
           ms < 1000 ? (0.35 + (ms - 500) * 0.0009) / 3.5 :
           ms < 2000 ? (0.80 + (ms - 1000) * 0.0014) / 3.5 :
           ms < 3000 ? (2.20 + (ms - 2000) * 0.0013) / 3.5 : 1.0;
}

constexpr double LaunchSpeed(bool keg, unsigned ms, double maximum = MaxMultiplier)
{
    return (keg ? 1.4 : 1.1) * (1.0 + (maximum - 1.0) * Power(ms));
}

constexpr double Lift(bool keg) { return keg ? 8.2 : 6.6; }
constexpr double GravityScale(bool keg) { return keg ? 3.0 : 2.7; }

// The second enemy recoils away from the contact without starting a chain.
constexpr double RecoilSpeed(double dx, int damage)
{
    return (dx < 0 ? -1 : 1) * (1.2 + 0.18 * damage);
}

// Frame 44 already leans five pixels farther back than the upright grip.
// Add one pixel at a time, keeping the boots and collision body planted.
constexpr int ExtraLean(unsigned ms)
{
    return int(Power(ms) * 18 + 0.5);
}

// Level 1 flat-ground throws travel roughly 50 to 225 world pixels.
// Use measured travel so a wall or an early collision limits damage.
constexpr int ImpactDamage(double distance)
{
    return distance >= 218 ? 10 : distance <= 50 ? 2 : 2 + int((distance - 50) / 21);
}
}
