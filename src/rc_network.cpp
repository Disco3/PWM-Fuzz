#include "rc_network.h"
#include <cmath>

void RCNetwork::Init(float sampleRate)
{
    sampleRate_ = sampleRate;

    previousInput_ = 9.0f;
    voltage_ = 0.0f;

    SetResistance(500000.0f);
}


void RCNetwork::SetResistance(float resistance)
{
    // Limit virtual resistance
    if(resistance < 1000.0f)
        resistance = 1000.0f;

    if(resistance > 500000.0f)
        resistance = 500000.0f;

    // Calculate RC time constant
    float tau = resistance * capacitance_;

    // Calculate capacitor decay per sample
    decay_ = std::exp(
        -1.0f / (sampleRate_ * tau)
    );
}


float RCNetwork::Process(float inputVolts)
{
    // Calculate input voltage change
    float inputChange =
        inputVolts - previousInput_;

    // Discharge capacitor and apply input change
    voltage_ = voltage_ * decay_ + inputChange;

    // Remember input for next sample
    previousInput_ = inputVolts;

    // Simplified input protection clamping
    if(voltage_ < 0.0f)
        voltage_ = 0.0f;

    if(voltage_ > supply_)
        voltage_ = supply_;

    return voltage_;
}