/*
 * Virtual RC Pulse Width Network
 * PWM Fuzz V0.4
 */

#pragma once

class RCNetwork
{
public:

    void Init(float sampleRate);

    void SetResistance(float resistance);

    float Process(float inputVolts);

private:

    static constexpr float capacitance_ = 4.7e-9f;
    static constexpr float supply_ = 9.0f;

    float sampleRate_ = 48000.0f;

    float decay_ = 0.0f;

    float previousInput_ = 9.0f;
    float voltage_ = 0.0f;
};