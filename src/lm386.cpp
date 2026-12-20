
#include "lm386.h"

void LM386::SetGain(float gain)
{
    // Limit gain to the LM386 operating range
    if(gain < 20.0f)
        gain = 20.0f;

    if(gain > 200.0f)
        gain = 200.0f;

    gain_ = gain;
}

float LM386::Process(float inputVolts) const
{
    // Amplification and DC bias
    float output = inputVolts * gain_ + bias_;

    // Upper voltage clipping
    if(output > maxOutput_)
        output = maxOutput_;

    // Lower voltage clipping
    if(output < minOutput_)
        output = minOutput_;

    // Return the virtual output voltage
    return output;
}
