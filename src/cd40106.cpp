
#include "cd40106.h"


void CD40106::SetHysteresis(float hysteresis)
{
    // Limit hysteresis to the permitted range
    if(hysteresis < 0.5f)
        hysteresis = 0.5f;

    if(hysteresis > 3.5f)
        hysteresis = 3.5f;

    // Calculate symmetrical switching thresholds
    float halfHysteresis = hysteresis * 0.5f;

    upperThreshold_ = midpoint_ + halfHysteresis;
    lowerThreshold_ = midpoint_ - halfHysteresis;
}


float CD40106::Process(float inputVolts)
{
    // Upper threshold crossed
    if(inputVolts >= upperThreshold_)
    {
        outputHigh_ = false;
    }

    // Lower threshold crossed
    else if(inputVolts <= lowerThreshold_)
    {
        outputHigh_ = true;
    }

    // Between thresholds, retain previous state

    return outputHigh_ ? supply_ : 0.0f;
}
