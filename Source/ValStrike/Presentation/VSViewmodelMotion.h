#pragma once

#include <algorithm>
#include <cmath>

namespace VSViewmodel
{
// All velocities are cm/s. Integrate the gait by distance, fading its amplitude
// at starts, stops and takeoff. The player's camera never inherits this motion.
struct Motion
{
    float Phase = 0;
    float Travel = 0;
    float Strafe = 0;
    float Yaw = 0;
    float Pitch = 0;
    float Landing = 0;
    float Stance = 0;
    float FallSpeed = 0;
    float LastYaw = 0;
    float LastPitch = 0;
    bool HasView = false;

    void Advance(float Dt, bool Grounded, float Speed, float Lateral, float Vertical, float ViewYaw, float ViewPitch, bool Low = false)
    {
        if (Dt <= 0) { return; }
        // Once per rendered stance edge. Opposite transitions cancel residual
        // motion instead of stacking a new offset on top of it.
        if (HasView && WasLow != Low && Dt < .1f)
        {
            StanceImpulse = Low ? 40.f : -40.f;
        }
        WasLow = Low;
        const float Settle = std::exp(-24.f * Dt);
        Stance = (Stance + StanceImpulse * Dt) * Settle;
        StanceImpulse *= Settle;
        const float Blend = 1 - std::exp(-15.f * Dt);
        Speed = Grounded ? Speed : 0;
        Travel += (std::clamp(Speed / 420.f, 0.f, 1.f) - Travel) * Blend;
        Strafe += ((Grounded ? std::clamp(Lateral / 420.f, -1.f, 1.f) : 0.f) - Strafe) * Blend;
        const float Stride = 148.f + 46.f * std::clamp((Speed - 160.f) / 160.f, 0.f, 1.f);
        Phase = std::fmod(Phase + Speed * Dt / Stride, 1.f);

        // A short, bounded lag on turns. Ignore jumps in the viewpoint and paused frames.
        const auto Turn = [this, Dt](float Delta)
        {
            Delta = std::remainder(Delta, 360.f);
            if (!HasView || Dt > .1f || std::abs(Delta) > 40.f) { return 0.f; }
            return std::clamp(Delta / Dt / 340.f, -1.f, 1.f);
        };
        const float Follow = 1 - std::exp(-20.f * Dt);
        Yaw += (Turn(ViewYaw - LastYaw) - Yaw) * Follow;
        Pitch += (Turn(ViewPitch - LastPitch) - Pitch) * Follow;
        LastYaw = ViewYaw;
        LastPitch = ViewPitch;
        HasView = true;

        // A critically damped dip with zero displacement on the contact frame.
        const float Decay = std::exp(-22.f * Dt);
        Landing = (Landing + LandingImpulse * Dt) * Decay;
        LandingImpulse *= Decay;
        if (Grounded && FallSpeed > 160.f)
        {
            LandingImpulse = 52.f * std::clamp((FallSpeed - 160.f) / 510.f, 0.f, 1.f);
        }
        FallSpeed = Grounded ? 0.f : -Vertical;
    }

private:
    float LandingImpulse = 0;
    float StanceImpulse = 0;
    bool WasLow = false;
};

// Ease back ahead of an observed reload end. A late attachment has no start
// time. Only replicated state decides readiness and a shot always takes priority.
struct Reload
{
    float Weight = 0;
    float Remaining = -1;

    void Advance(float Dt, bool Reloading, bool Shot)
    {
        constexpr float ReturnTime = .22f;
        if (!Reloading) { Remaining = -1; }
        else if (Remaining > 0) { Remaining = std::max(0.f, Remaining - Dt); }
        const bool Return = !Reloading || (Remaining >= 0 && Remaining <= ReturnTime);
        Weight = std::clamp(Weight + Dt * (Return ? -1.f / ReturnTime : 3.5f), 0.f, 1.f);
        if (Shot) { Weight = 0; }
    }
};

// Accepted-shot pulse. Start visibly on the event frame and ease through the
// peak. The shorter slide cycle finishes while the hands are still settling.
struct Pulse
{
    float Kick = 0;
    float Slide = 0;

    void Trigger()
    {
        Age = 0;
        Start = std::min(.82f, Kick + .38f);
        Kick = Start;
        Slide = .78f;
    }

    void Advance(float Dt, float Recovery)
    {
        if (Age >= 1.f) { return; }
        Age += std::max(0.f, Dt);
        const float Peak = .021f;
        const float Rise = std::min(1.f, Age / Peak);
        const float Tail = std::max(0.f, Age - Peak) * std::max(1.f, Recovery) * 3.6f;
        Kick = Age < Peak ? 1.f - (1.f - Start) * (1.f - Rise) * (1.f - Rise)
            : (1.f + Tail) * std::exp(-Tail);
        if (Kick < .001f) { Kick = 0; }
        const float Cycle = std::clamp((Age - .013f) / .064f, 0.f, 1.f);
        Slide = Age < .013f ? .78f + .22f * Age / .013f : 1.f - Cycle * Cycle * (3.f - 2.f * Cycle);
    }

private:
    float Age = 1;
    float Start = 0;
};
}
