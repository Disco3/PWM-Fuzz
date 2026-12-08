
/*
 * PWM Fuzz V0.1
 * Daisy Seed3 Pedal Dev Kit
 *
 * Features:
 * - Stereo clean audio passthrough
 * - Digital bypass using FSW1
 * - Master volume using VR6
 * - Red LED effect status
 * - Smoothed volume and bypass transitions
 */

#include "pedal_devkit.h"

using namespace daisy;
using namespace daisy::pedal_devkit;

Hardware hw;

// Pedal state
bool bypass = true;

// Smoothed output gain
float current_gain = 1.0f;
float smoothing = 0.002f;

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
    // Read knobs and switches
    hw.UpdateAllControls();

    // Toggle bypass when FSW1 is pressed
    if(hw.fsw_1.RisingEdge())
    {
        bypass = !bypass;
    }

    // Read master volume (0.0 to 1.0)
    float master = hw.pot[POT_MASTER].Value();

    // Unity gain when bypassed
    float target_gain = bypass ? 1.0f : master;

    // Process each audio sample
    for(size_t i = 0; i < size; i++)
    {
        // Smooth gain changes to reduce clicks
        current_gain += smoothing
                        * (target_gain - current_gain);

        // Left audio channel
        out[0][i] = in[0][i] * current_gain;

        // Right audio channel
        out[1][i] = in[1][i] * current_gain;
    }

    // Red LED indicates effect enabled
    hw.led1.Set(bypass ? 0.0f : 1.0f);
    hw.led1.Update();
}


int main(void)
{
    // Initialize Pedal Dev Kit hardware
    hw.Init();

    System::Delay(50);

    // Initialize LED states
    hw.led1.Set(0.0f);
    hw.led1.Update();

    hw.led2.Set(0.0f, 0.0f, 0.0f);
    hw.led2.Update();

    // Set smoothing time to approximately 10 ms
    smoothing = 1.0f /
                (hw.seed.AudioSampleRate() * 0.01f);

    // Start audio processing
    hw.seed.StartAudio(AudioCallback);

    // Main loop
    while(true)
    {
        // Blink onboard Seed LED as heartbeat
        auto now = System::GetNow();

        hw.seed.SetLed((now & 1023) < 511);

        System::Delay(1);
    }

    return 0;
}
