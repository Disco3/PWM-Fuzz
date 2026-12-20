
/*
 * PWM Fuzz V0.2
 * Daisy Seed3 Pedal Dev Kit
 *
 * Features:
 * - Virtual LM386 amplifier
 * - Adjustable gain using VR4
 * - Master volume using VR6
 * - Digital bypass using FSW1
 * - Smoothed controls and bypass
 * - Stereo audio processing
 */

#include "pedal_devkit.h"
#include "lm386.h"

using namespace daisy;
using namespace daisy::pedal_devkit;

Hardware hw;

// Virtual LM386 amplifiers
LM386 lm386Left;
LM386 lm386Right;

// Pedal state
bool bypass = true;

// Smoothed control values
float current_gain = 1.0f;
float effect_mix = 0.0f;
float lm386_gain = 20.0f;
float smoothing = 0.002f;

// Virtual voltage calibration
constexpr float INPUT_SCALE = 5.0f;
constexpr float LM386_BIAS = 4.5f;
constexpr float OUTPUT_SCALE = 0.35f / 3.7f;

// LM386 clipping indicator
constexpr float LM386_CLIP_LOW  = 0.8f;
constexpr float LM386_CLIP_HIGH = 8.2f;
constexpr float CLIP_HOLD_TIME  = 0.15f;

size_t clip_hold_samples = 0;
size_t clip_hold_duration = 0;

// Potentiometer assignments
constexpr size_t POT_WIDTH     = 0;
constexpr size_t POT_PWM_LEVEL = 1;
constexpr size_t POT_BLEND     = 2;
constexpr size_t POT_LM386     = 3;
constexpr size_t POT_THRESHOLD = 4;
constexpr size_t POT_MASTER    = 5;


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

    // Read controls
    float master = hw.pot[POT_MASTER].Value();

    float target_lm386_gain =
        20.0f + hw.pot[POT_LM386].Value() * 180.0f;

    float target_mix = bypass ? 0.0f : 1.0f;
    
    // Track clipping within this audio block
bool clipped = false;

    for(size_t i = 0; i < size; i++)
    {
        // Smooth master volume
        current_gain += smoothing *
                        (master - current_gain);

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

        // Remove DC bias and normalize
        wetLeft =
            (wetLeft - LM386_BIAS) * OUTPUT_SCALE;

        wetRight =
            (wetRight - LM386_BIAS) * OUTPUT_SCALE;

        // Apply master volume to effect only
        wetLeft  *= current_gain;
        wetRight *= current_gain;

        // Crossfade between bypass and effect
        out[0][i] = dryLeft * (1.0f - effect_mix)
                    + wetLeft * effect_mix;

        out[1][i] = dryRight * (1.0f - effect_mix)
                    + wetRight * effect_mix;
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

// RGB LED: red when clipping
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

    // Approximately 10ms smoothing
    smoothing = 1.0f /
                (hw.seed.AudioSampleRate() * 0.01f);

                // Calculate clipping indicator hold duration
clip_hold_duration = static_cast<size_t>(
    hw.seed.AudioSampleRate() * CLIP_HOLD_TIME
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
