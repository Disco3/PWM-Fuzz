
/*
* PWM Fuzz V0.7
 * Daisy Seed3 Pedal Dev Kit
 *
 * Features:
 * - Virtual LM386 amplifier
 * - Two CD40106 Schmitt trigger inverters
 * - Virtual 4.7nF / 500k RC network
 * - Adjustable pulse width using VR1
 * - Adjustable LM386 gain using VR4
 * - LM386 clipping indicator
 * - Master volume using VR6
 * - DC blocking filter
 * - Digital bypass using FSW1
 * - Smoothed gain and bypass
 * - Stereo audio processing
 * - Adjustable PWM output level using VR2
 * - Smoothed PWM level control
 * - Virtual TL072 wet/dry mixer
 * - Adjustable wet/dry blend using VR3
 * - Smoothed blend control
 * - Adjustable CD40106 hysteresis using VR5
 */

#include "pedal_devkit.h"
#include "lm386.h"
#include "cd40106.h"
#include "rc_network.h"
#include <cmath>

using namespace daisy;
using namespace daisy::pedal_devkit;

Hardware hw;

// Virtual LM386 amplifiers
LM386 lm386Left;
LM386 lm386Right;

// First CD40106 inverter stage
CD40106 inverterLeft;
CD40106 inverterRight;

// Virtual RC pulse-width networks
RCNetwork rcLeft;
RCNetwork rcRight;

// Second CD40106 inverter stage
CD40106 inverter2Left;
CD40106 inverter2Right;

// Pedal state
bool bypass = true;

// Smoothed control values
float current_gain = 1.0f;
float effect_mix = 0.0f;
float lm386_gain = 20.0f;
float pwm_level = 1.0f;
float wet_dry_blend = 1.0f;
float hysteresis = 2.0f;
float smoothing = 0.002f;

// Virtual voltage calibration
constexpr float INPUT_SCALE = 5.0f;
constexpr float PWM_BIAS = 4.5f;
constexpr float OUTPUT_SCALE = 0.02f / 4.5f;

// RC network resistance range
constexpr float RC_MIN = 1000.0f;
constexpr float RC_MAX = 500000.0f;

// CD40106 hysteresis range
constexpr float HYSTERESIS_MIN = 0.5f;
constexpr float HYSTERESIS_MAX = 3.5f;

// LM386 clipping indicator
constexpr float LM386_CLIP_LOW  = 0.8f;
constexpr float LM386_CLIP_HIGH = 8.2f;
constexpr float CLIP_HOLD_TIME  = 0.15f;

size_t clip_hold_samples = 0;
size_t clip_hold_duration = 0;

// DC blocking filter
constexpr float DC_CUTOFF = 10.0f;

float dc_coefficient = 0.0f;

float dc_previous_input_left  = 0.35f;
float dc_previous_input_right = 0.35f;

float dc_previous_output_left  = 0.0f;
float dc_previous_output_right = 0.0f;

// Potentiometer assignments
constexpr size_t POT_WIDTH     = 0;
constexpr size_t POT_PWM_LEVEL = 1;
constexpr size_t POT_BLEND     = 2;
constexpr size_t POT_LM386     = 3;
constexpr size_t POT_THRESHOLD = 4;
constexpr size_t POT_MASTER    = 5;


// DC blocking filter
float DCBlock(float input,
              float& previousInput,
              float& previousOutput)
{
    float output = input - previousInput
                   + dc_coefficient * previousOutput;

    previousInput = input;
    previousOutput = output;

    return output;
}


// Audio processing
void AudioCallback(AudioHandle::InputBuffer in,
                   AudioHandle::OutputBuffer out,
                   size_t size)
{
    hw.UpdateAllControls();

    // Toggle bypass
    if(hw.fsw_1.RisingEdge())
    {
        bypass = !bypass;
    }

    // Read master volume
    float master = hw.pot[POT_MASTER].Value();
    // Read PWM output level
    float target_pwm_level =
    hw.pot[POT_PWM_LEVEL].Value();
    // Read wet/dry blend
    float target_blend =
    hw.pot[POT_BLEND].Value();
    // Read CD40106 hysteresis control (VR5)
    float target_hysteresis =
    HYSTERESIS_MIN
    + hw.pot[POT_THRESHOLD].Value()
    * (HYSTERESIS_MAX - HYSTERESIS_MIN);

    // Read LM386 gain
    float target_lm386_gain =
        20.0f + hw.pot[POT_LM386].Value() * 180.0f;

    // Read PWM width control
    float width = hw.pot[POT_WIDTH].Value();

    // Convert VR1 position to virtual resistance
    float resistance =
        RC_MIN + width * (RC_MAX - RC_MIN);

    // Update virtual RC networks
    rcLeft.SetResistance(resistance);
    rcRight.SetResistance(resistance);

    // Bypass crossfade target
    float target_mix = bypass ? 0.0f : 1.0f;

    // Track clipping within this audio block
    bool clipped = false;

    for(size_t i = 0; i < size; i++)
    {
        // Smooth master volume
        current_gain += smoothing *
                        (master - current_gain);
        // Smooth PWM output level
        pwm_level += smoothing *
             (target_pwm_level - pwm_level);
         // Smooth wet/dry blend
        wet_dry_blend += smoothing *
                 (target_blend - wet_dry_blend);
        // Smooth CD40106 hysteresis
        hysteresis += smoothing *
              (target_hysteresis - hysteresis);

        // Smooth amplifier gain
        lm386_gain += smoothing *
                      (target_lm386_gain - lm386_gain);

        // Smooth bypass transition
        effect_mix += smoothing *
                      (target_mix - effect_mix);

        // Set virtual amplifier gain
        lm386Left.SetGain(lm386_gain);
        lm386Right.SetGain(lm386_gain);

        // Original clean signal
        float dryLeft  = in[0][i];
        float dryRight = in[1][i];

        // Process the virtual LM386
        float wetLeft =
            lm386Left.Process(dryLeft * INPUT_SCALE);

        float wetRight =
            lm386Right.Process(dryRight * INPUT_SCALE);

        // Detect virtual LM386 clipping
        if(wetLeft  <= LM386_CLIP_LOW  ||
           wetLeft  >= LM386_CLIP_HIGH ||
           wetRight <= LM386_CLIP_LOW  ||
           wetRight >= LM386_CLIP_HIGH)
        {
            clipped = true;
        }

        // Set first inverter hysteresis (VR5)
        inverterLeft.SetHysteresis(hysteresis);
        inverterRight.SetHysteresis(hysteresis);

        // First CD40106 inverter stage
        wetLeft = inverterLeft.Process(wetLeft);
        wetRight = inverterRight.Process(wetRight);

        // RC pulse-width network
        wetLeft = rcLeft.Process(wetLeft);
        wetRight = rcRight.Process(wetRight);

        // Second CD40106 inverter stage
        wetLeft = inverter2Left.Process(wetLeft);
        wetRight = inverter2Right.Process(wetRight);

        // Center and normalize inverter output
        wetLeft =
            (wetLeft - PWM_BIAS) * OUTPUT_SCALE;

        wetRight =
            (wetRight - PWM_BIAS) * OUTPUT_SCALE;

        // Remove residual DC
        wetLeft = DCBlock(
            wetLeft,
            dc_previous_input_left,
            dc_previous_output_left
        );

        wetRight = DCBlock(
            wetRight,
            dc_previous_input_right,
            dc_previous_output_right
        );

       
        // Apply PWM output level (VR2)
        wetLeft  *= pwm_level;
        wetRight *= pwm_level;

        // Virtual TL072 wet/dry mixer (VR3)
        float mixedLeft =
            dryLeft * (1.0f - wet_dry_blend)
            + wetLeft * wet_dry_blend;

        float mixedRight =
            dryRight * (1.0f - wet_dry_blend)
            + wetRight * wet_dry_blend;

        // Apply master volume (VR6)
        mixedLeft  *= current_gain;
        mixedRight *= current_gain;

        // Crossfade between bypass and effect
        out[0][i] = dryLeft * (1.0f - effect_mix)
                    + mixedLeft * effect_mix;

        out[1][i] = dryRight * (1.0f - effect_mix)
                    + mixedRight * effect_mix;

    }

    // Effect status LED
    hw.led1.Set(bypass ? 0.0f : 1.0f);
    hw.led1.Update();

    // Clipping indicator with peak hold
    if(bypass)
    {
        clip_hold_samples = 0;
    }
    else if(clipped)
    {
        clip_hold_samples = clip_hold_duration;
    }
    else
    {
        clip_hold_samples =
            (clip_hold_samples > size)
            ? clip_hold_samples - size
            : 0;
    }

    // RGB LED: red when LM386 clips
    hw.led2.Set(
        clip_hold_samples > 0 ? 1.0f : 0.0f,
        0.0f,
        0.0f
    );

    hw.led2.Update();
}


int main(void)
{
    hw.Init();

    System::Delay(50);

    // Initialize LEDs
    hw.led1.Set(0.0f);
    hw.led1.Update();

    hw.led2.Set(0.0f, 0.0f, 0.0f);
    hw.led2.Update();

    // Get audio sample rate
    float sampleRate = hw.seed.AudioSampleRate();

    // Initialize virtual RC networks
    rcLeft.Init(sampleRate);
    rcRight.Init(sampleRate);

    // Approximately 10ms smoothing
    smoothing = 1.0f / (sampleRate * 0.01f);

    // Calculate clipping indicator hold duration
    clip_hold_duration = static_cast<size_t>(
        sampleRate * CLIP_HOLD_TIME
    );

    // Calculate DC blocking filter coefficient
    dc_coefficient = std::exp(
        -2.0f * 3.14159265f * DC_CUTOFF
        / sampleRate
    );

    // Start audio processing
    hw.seed.StartAudio(AudioCallback);

    while(true)
    {
        auto now = System::GetNow();

        // Heartbeat LED
        hw.seed.SetLed((now & 1023) < 511);

        System::Delay(1);
    }

    return 0;
}
