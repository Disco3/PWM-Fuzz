#include "cd40106.h"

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