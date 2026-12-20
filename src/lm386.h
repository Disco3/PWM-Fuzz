
/*
 * Virtual LM386 amplifier
 * PWM Fuzz V0.2
 */

#pragma once

class LM386
{
public:
    void SetGain(float gain);
    float Process(float inputVolts) const;

private:
    float gain_ = 200.0f;

    static constexpr float supply_ = 9.0f;
    static constexpr float bias_   = supply_ / 2.0f;

    static constexpr float minOutput_ = 0.8f;
    static constexpr float maxOutput_ = 8.2f;
};
