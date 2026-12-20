/*
 * Virtual CD40106 Schmitt Trigger Inverter
 * PWM Fuzz V0.3
 */

#pragma once

class CD40106
{
public:

    float Process(float inputVolts);

private:

    bool outputHigh_ = true;

    static constexpr float supply_ = 9.0f;

    static constexpr float upperThreshold_ = 5.5f;
    static constexpr float lowerThreshold_ = 3.5f;
};