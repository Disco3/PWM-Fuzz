
/*
* PWM Fuzz V0.9.1-dev4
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
 * - Configurable mono/stereo audio processing
 * - Adjustable PWM output level using VR2
 * - Smoothed PWM level control
 * - Virtual TL072 wet/dry mixer
 * - Adjustable wet/dry blend using VR3
 * - Smoothed blend control
 * - Adjustable CD40106 hysteresis using VR5
 * - Optional USB serial diagnostics
 * - Audio peak and RMS measurements
 * - PWM pulse width and duty cycle measurements
 * - Audio processing load measurements
 * - Configurable oversampling, FIR decimation and dry delay
 * - Hold both footswitches for two seconds to enter STM32 DFU mode
 */

#include "pedal_devkit.h"
#include "lm386.h"
#include "cd40106.h"
#include "rc_network.h"
#include <cmath>
#include <atomic>
#include <cstdint>
#include "diagnostics.h"
#include "oversampling.h"
#include "util/CpuLoadMeter.h"

using namespace daisy;
using namespace daisy::pedal_devkit;

Hardware hw;

// Enable or disable diagnostic mode
constexpr bool ENABLE_DIAGNOSTICS = true;
// false: input 1 to both outputs; true: independent stereo channels.
constexpr bool ENABLE_STEREO = false;
constexpr unsigned OVERSAMPLE_FACTOR = 8;
Oversampler<OVERSAMPLE_FACTOR> oversampleLeft;
Oversampler<OVERSAMPLE_FACTOR> oversampleRight;

// Diagnostic components
Diagnostics diagnostics;
CpuLoadMeter cpuMeter;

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

// Footswitch DFU gesture: detect in the audio callback, act in main().
constexpr uint32_t DFU_HOLD_MS = 2000;
constexpr uint32_t DFU_ARM_MS = 50;
constexpr uint32_t DFU_FLASH_MS = 150;
std::atomic<bool> dfu_requested{false};

void CheckDfuGesture(bool first, bool second, uint32_t now)
{
    static bool armed = false;
    static bool releasing = false;
    static uint32_t released_since = 0;
    static bool holding = false;
    static uint32_t held_since = 0;

    // Require both switches released after startup before arming.
    if(!armed)
    {
        if(first || second)
            releasing = false;
        else if(!releasing)
        {
            releasing = true;
            released_since = now;
        }
        else if(now - released_since >= DFU_ARM_MS)
            armed = true;
        return;
    }

    if(!(first && second))
    {
        holding = false;
        return;
    }
    if(!holding)
    {
        holding = true;
        held_since = now;
    }
    else if(now - held_since >= DFU_HOLD_MS)
        dfu_requested.store(true, std::memory_order_release);
}

// Main-loop only: stop audio before taking over the pedal LEDs.
void EnterDfuMode()
{
    hw.seed.StopAudio();
    hw.seed.SetLed(false);

    // Alternate LED1 and blue LED2, three flashes each.
    for(unsigned i = 0; i < 6; ++i)
    {
        const bool first = (i % 2 == 0);
        hw.led1.Set(first ? 1.0f : 0.0f);
        hw.led2.Set(0.0f, 0.0f, first ? 0.0f : 1.0f);
        const uint32_t start = System::GetNow();
        do
        {
            hw.led1.Update();
            hw.led2.Update();
            System::Delay(1);
        } while(System::GetNow() - start < DFU_FLASH_MS);
    }
    hw.led1.Set(0.0f);
    hw.led2.Set(0.0f, 0.0f, 0.0f);
    hw.led1.Update();
    hw.led2.Update();
    System::ResetToBootloader(System::BootloaderMode::STM);

    // Should never return; avoid resuming with stopped audio if it does.
    while(true)
        System::Delay(10);
}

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
constexpr float OUTPUT_SCALE = 0.035f / 4.5f;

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

float dc_previous_input_left  = PWM_BIAS * OUTPUT_SCALE;
float dc_previous_input_right = PWM_BIAS * OUTPUT_SCALE;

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
    if(ENABLE_DIAGNOSTICS)
    {
    cpuMeter.OnBlockStart();
    }
    hw.UpdateAllControls();

    // Controls are already debounced by UpdateAllControls().
    const bool fsw1 = hw.fsw_1.Pressed();
    const bool fsw2 = hw.fsw_2.Pressed();
    CheckDfuGesture(fsw1, fsw2, System::GetNow());

    // Preserve press-to-toggle bypass; suppress it if FSW2 is already held.
    if(hw.fsw_1.RisingEdge() && !fsw2)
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
    if(ENABLE_STEREO)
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
        if(ENABLE_STEREO)
            lm386Right.SetGain(lm386_gain);

        // Original clean signal
        float dryLeft  = in[0][i];
        float dryRight = ENABLE_STEREO ? in[1][i] : 0.0f;

        // Controls are smoothed at the hardware rate, held for each substep.
        inverterLeft.SetHysteresis(hysteresis);
        if(ENABLE_STEREO)
            inverterRight.SetHysteresis(hysteresis);

        // Raw test points at the INTERNAL sample rate.
        float lmL[OVERSAMPLE_FACTOR], lmR[OVERSAMPLE_FACTOR];
        float pwmL[OVERSAMPLE_FACTOR], pwmR[OVERSAMPLE_FACTOR];
        bool clipL[OVERSAMPLE_FACTOR], clipR[OVERSAMPLE_FACTOR];

        for(unsigned k = 0; k < OVERSAMPLE_FACTOR; ++k)
        {
            const float xL = oversampleLeft.Interpolate(dryLeft, k);

            // LM386, first inverter, RC network, second inverter.
            lmL[k] = lm386Left.Process(xL * INPUT_SCALE);
            clipL[k] = lmL[k] <= LM386_CLIP_LOW || lmL[k] >= LM386_CLIP_HIGH;
            if(clipL[k]) clipped = true;
            pwmL[k] = inverter2Left.Process(rcLeft.Process(inverterLeft.Process(lmL[k])));
            oversampleLeft.Push((pwmL[k] - PWM_BIAS) * OUTPUT_SCALE);

            if(ENABLE_STEREO)
            {
                const float xR = oversampleRight.Interpolate(dryRight, k);
                lmR[k] = lm386Right.Process(xR * INPUT_SCALE);
                clipR[k] = lmR[k] <= LM386_CLIP_LOW || lmR[k] >= LM386_CLIP_HIGH;
                if(clipR[k]) clipped = true;
                pwmR[k] = inverter2Right.Process(rcRight.Process(inverterRight.Process(lmR[k])));
                oversampleRight.Push((pwmR[k] - PWM_BIAS) * OUTPUT_SCALE);
            }
        }
        oversampleLeft.EndInput(dryLeft);

        // Anti-aliasing filter before returning to the hardware rate.
        float wetLeft = oversampleLeft.Downsample();

        // Align dry and bypass with the FIR's group delay.
        const float alignedDryLeft = oversampleLeft.DelayDry(dryLeft);

        // Remove residual DC
        wetLeft = DCBlock(
            wetLeft,
            dc_previous_input_left,
            dc_previous_output_left
        );

        // Diagnostic test point: PWM before VR2
        const float fullWetLeft = wetLeft;

        // Apply PWM output level (VR2)
        wetLeft *= pwm_level;

        // Virtual TL072 wet/dry mixer (VR3)
        float mixedLeft =
            alignedDryLeft * (1.0f - wet_dry_blend)
            + wetLeft * wet_dry_blend;
        mixedLeft *= current_gain;

        // Crossfade between bypass and effect
        out[0][i] = alignedDryLeft * (1.0f - effect_mix)
                    + mixedLeft * effect_mix;

        float fullWetRight = 0.0f;
        float wetRight = 0.0f;
        if(ENABLE_STEREO)
        {
            oversampleRight.EndInput(dryRight);
            wetRight = oversampleRight.Downsample();
            const float alignedDryRight = oversampleRight.DelayDry(dryRight);
            wetRight = DCBlock(wetRight,
                               dc_previous_input_right,
                               dc_previous_output_right);
            fullWetRight = wetRight;
            wetRight *= pwm_level;
            float mixedRight = alignedDryRight * (1.0f - wet_dry_blend)
                               + wetRight * wet_dry_blend;
            mixedRight *= current_gain;
            out[1][i] = alignedDryRight * (1.0f - effect_mix)
                        + mixedRight * effect_mix;
        }
        else
        {
            // Dual mono: one DSP path, identical signal on both outputs.
            out[1][i] = out[0][i];
        }

        // Observe every internal PWM sample. Repeating base-rate audio
        // meter values Factor times preserves their RMS and peak statistics.
        if(ENABLE_DIAGNOSTICS)
        {
            for(unsigned k = 0; k < OVERSAMPLE_FACTOR; ++k)
            {
                if(ENABLE_STEREO)
                {
                    diagnostics.AddFrame(
                        dryLeft, dryRight,
                        lmL[k], lmR[k], clipL[k], clipR[k],
                        pwmL[k], pwmR[k], fullWetLeft, fullWetRight,
                        wetLeft, wetRight, out[0][i], out[1][i]);
                }
                else
                {
                    diagnostics.AddMonoFrame(
                        dryLeft, lmL[k], clipL[k], pwmL[k],
                        fullWetLeft, wetLeft, out[0][i]);
                }
            }
        }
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
    // Complete diagnostic measurements
    if(ENABLE_DIAGNOSTICS)
    {
    cpuMeter.OnBlockEnd();

    if(diagnostics.WindowComplete())
    {
        float pots[6];

        for(unsigned p = 0; p < 6; p++)
        {
            pots[p] = hw.pot[p].Value();
        }

        diagnostics.Publish(
            pots,
            cpuMeter.GetAvgCpuLoad(),
            cpuMeter.GetMaxCpuLoad(),
            bypass
        );
    }
}
}


// Print peak and RMS in millionths of full scale
void PrintMeter(const char* name,
                const SignalMeter& meter,
                unsigned samples)
{
    hw.seed.PrintLine(
        "%s: Peak=%ld RMS=%ld",
        name,
        static_cast<long>(meter.peak * 1000000.0f),
        static_cast<long>(meter.RMS(samples) * 1000000.0f)
    );
}


// Print measurements for one channel
void PrintChannel(const ChannelStats& c,
                  unsigned samples,
                  float sampleRate)
{
    PrintMeter("DRY", c.dry, samples);
    PrintMeter("WET FULL", c.wetFull, samples);
    PrintMeter("WET VR2", c.wet, samples);
    PrintMeter("OUTPUT", c.output, samples);

    hw.seed.PrintLine(
        "Input DC offset: %ld ppm",
        static_cast<long>(
            c.dry.Mean(samples) * 1000000.0f
        )
    );

    hw.seed.PrintLine(
        "LM386: Min=%ld mV Max=%ld mV",
        static_cast<long>(c.lmMin * 1000.0f),
        static_cast<long>(c.lmMax * 1000.0f)
    );

    float clipPercent =
        100.0f * c.clipCount / samples;

    hw.seed.PrintLine(
        "LM386 clipping: " FLT_FMT3 "%%",
        FLT_VAR3(clipPercent)
    );

    float dutyCycle =
        100.0f * c.pwmLowSamples / samples;

    float pulseWidth = 0.0f;

    if(c.pulseCount > 0)
    {
        pulseWidth =
            1000000.0f * c.pulseSamples
            / (sampleRate * c.pulseCount);
    }

    hw.seed.PrintLine(
        "PWM low duty: " FLT_FMT3 "%%",
        FLT_VAR3(dutyCycle)
    );

    hw.seed.PrintLine(
        "PWM pulse: %ld us, Count: %lu",
        static_cast<long>(pulseWidth),
        static_cast<unsigned long>(c.pulseCount)
    );
}


// Print a complete diagnostic report
void PrintDiagnostics(const DiagnosticFrame& d)
{
    float sampleRate = hw.seed.AudioSampleRate();

    hw.seed.PrintLine("-------------------------");
    hw.seed.PrintLine("PWM FUZZ V0.9.1-dev4 DIAGNOSTICS");
    hw.seed.PrintLine("Channels: %s", ENABLE_STEREO ? "STEREO" : "MONO (input 1 to both outputs)");

    hw.seed.PrintLine(
        "Mode: %s",
        d.bypassed ? "BYPASS" : "EFFECT"
    );

    hw.seed.PrintLine(
        "Sample rate: %ld Hz",
        static_cast<long>(sampleRate)
    );

    hw.seed.PrintLine("Oversampling: %dx, internal rate: %ld Hz",
        static_cast<int>(OVERSAMPLE_FACTOR),
        static_cast<long>(sampleRate * OVERSAMPLE_FACTOR));

    // Potentiometer positions: 0 to 1000
    hw.seed.PrintLine(
        "VR1=%d VR2=%d VR3=%d",
        static_cast<int>(d.pots[0] * 1000),
        static_cast<int>(d.pots[1] * 1000),
        static_cast<int>(d.pots[2] * 1000)
    );

    hw.seed.PrintLine(
        "VR4=%d VR5=%d VR6=%d",
        static_cast<int>(d.pots[3] * 1000),
        static_cast<int>(d.pots[4] * 1000),
        static_cast<int>(d.pots[5] * 1000)
    );

    hw.seed.PrintLine("LEFT CHANNEL");

    PrintChannel(
        d.channel[0], d.samples, sampleRate * OVERSAMPLE_FACTOR
    );

    if(ENABLE_STEREO)
    {
        hw.seed.PrintLine("RIGHT CHANNEL");
        PrintChannel(
            d.channel[1], d.samples, sampleRate * OVERSAMPLE_FACTOR
        );
    }

    hw.seed.PrintLine(
        "CPU average: " FLT_FMT3 "%%",
        FLT_VAR3(d.cpuAverage * 100.0f)
    );

    hw.seed.PrintLine(
        "CPU maximum: " FLT_FMT3 "%%",
        FLT_VAR3(d.cpuMaximum * 100.0f)
    );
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
    const float internalSampleRate = sampleRate * OVERSAMPLE_FACTOR;
    rcLeft.Init(internalSampleRate);
    oversampleLeft.Init(sampleRate, PWM_BIAS * OUTPUT_SCALE);
    if(ENABLE_STEREO)
    {
        rcRight.Init(internalSampleRate);
        oversampleRight.Init(sampleRate, PWM_BIAS * OUTPUT_SCALE);
    }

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

    // Initialize diagnostic mode
    if(ENABLE_DIAGNOSTICS)
    {
    diagnostics.Init(internalSampleRate);

    cpuMeter.Init(
        sampleRate,
        hw.seed.AudioBlockSize()
    );

    // Initialize USB logging without waiting for a connection
        hw.seed.StartLog(false);
    }
    // Start audio processing
    hw.seed.StartAudio(AudioCallback);

    while(true)
{
    if(dfu_requested.load(std::memory_order_acquire))
        EnterDfuMode();

    auto now = System::GetNow();

    // Heartbeat LED
    hw.seed.SetLed((now & 1023) < 511);

    // USB serial reporting
    if(ENABLE_DIAGNOSTICS)
    {
        DiagnosticFrame report;

        if(diagnostics.Read(report))
        {
            PrintDiagnostics(report);
        }
    }

    System::Delay(1);
}

    return 0;
}
