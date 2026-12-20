
/*
 * Virtual CD40106 Schmitt Trigger Inverter
 * PWM Fuzz V0.7
 */

#pragma once

class CD40106
{
public:

    void SetHysteresis(float hysteresis);

    float Process(float inputVolts);

private:

    bool outputHigh_ = true;

    static constexpr float supply_ = 9.0f;
    static constexpr float midpoint_ = 4.5f;

    float upperThreshold_ = 5.5f;
    float lowerThreshold_ = 3.5f;
};
