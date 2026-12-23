/*
 * Shared Daisy pedal component: startup output mute and fade-in, V1.0.
 * Init before starting audio; NextGain/Finished from the audio callback only.
 * Count hardware-rate samples, not oversampled DSP samples.
 */
#pragma once
#include <cstdint>

class StartupMute
{
public:
    void Init(float sampleRate, float muteSeconds, float fadeSeconds)
    {
        muteRemaining_ = Samples(sampleRate, muteSeconds);
        fadeSamples_ = Samples(sampleRate, fadeSeconds);
        fadeRemaining_ = fadeSamples_;
        fadeStep_ = fadeSamples_ ? 1.0f / static_cast<float>(fadeSamples_) : 0.0f;
    }

    bool Finished() const
    {
        return muteRemaining_ == 0 && fadeRemaining_ == 0;
    }

    float NextGain()
    {
        if(muteRemaining_ > 0)
        {
            --muteRemaining_;
            return 0.0f;
        }
        if(fadeRemaining_ > 0)
        {
            --fadeRemaining_;
            if(fadeRemaining_ == 0)
                return 1.0f;
            return static_cast<float>(fadeSamples_ - fadeRemaining_) * fadeStep_;
        }
        return 1.0f;
    }

private:
    static std::uint32_t Samples(float sampleRate, float seconds)
    {
        return (sampleRate > 0.0f && seconds > 0.0f)
                   ? static_cast<std::uint32_t>(sampleRate * seconds + 0.5f)
                   : 0u;
    }

    std::uint32_t muteRemaining_ = 0;
    std::uint32_t fadeSamples_ = 0;
    std::uint32_t fadeRemaining_ = 0;
    float fadeStep_ = 0.0f;
};
