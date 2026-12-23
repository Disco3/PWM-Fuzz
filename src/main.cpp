
/*
* PWM Fuzz V0.9.1-dev10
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
 * - Independent CPU load monitoring
 * - Split hardware-rate audio and oversampled circuit diagnostics
 * - Configurable oversampling, FIR decimation and dry delay
 * - Hold both footswitches for two seconds to enter STM32 DFU mode
 * - Configurable startup mute and fade-in for both audio outputs
 */

#include "pedal_devkit.h"
#include "lm386.h"
#include "cd40106.h"
#include "rc_network.h"
#include <cmath>
#include "dfu_bootloader.h"
#include "startup_mute.h"
#include "diagnostics.h"
#include "oversampling.h"
#include "util/CpuLoadMeter.h"
#include "usb_logger.h"

using namespace daisy;
using namespace daisy::pedal_devkit;

Hardware hw;

// Enable or disable diagnostic mode
constexpr bool ENABLE_DIAGNOSTICS = false;
constexpr bool ENABLE_CPU_MONITOR = true;
constexpr bool ENABLE_REPORTING = ENABLE_DIAGNOSTICS || ENABLE_CPU_MONITOR;
// false: input 1 to both outputs; true: independent stereo channels.
constexpr bool ENABLE_STEREO = false;
constexpr unsigned OVERSAMPLE_FACTOR = 8;
Oversampler<OVERSAMPLE_FACTOR> oversampleLeft;
Oversampler<OVERSAMPLE_FACTOR> oversampleRight;

// Diagnostic components
Diagnostics diagnostics;
CpuLoadMeter cpuMeter;
UsbLogger usbLogger;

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

// Reusable dual-footswitch DFU controller
DfuBootloader dfuBootloader;

// Startup output envelope (independent of diagnostics and bypass).
constexpr bool ENABLE_STARTUP_MUTE = true;
constexpr float STARTUP_MUTE_SECONDS = 2.0f;
constexpr float STARTUP_FADE_SECONDS = 0.25f;
StartupMute startupMute;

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
    if(ENABLE_CPU_MONITOR)
        cpuMeter.OnBlockStart();
    hw.UpdateAllControls();

    // Controls are already debounced by UpdateAllControls().
    const bool fsw1 = hw.fsw_1.Pressed();
    const bool fsw2 = hw.fsw_2.Pressed();
    dfuBootloader.Update(fsw1, fsw2, System::GetNow());

    // Preserve press-to-toggle bypass; suppress it if FSW2 is already held.
    if(hw.fsw_1.RisingEdge() && !fsw2)
    {
        bypass = !bypass;
    }

    // Read master volume
    float master = hw.pot[POT_MASTER].Value() * 2.0f;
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

        // Mute/fade the final output only. Keep the DSP, controls and DFU active.
        // Apply one shared envelope sample to both output channels.
        if(ENABLE_STARTUP_MUTE && !startupMute.Finished())
        {
            const float startupGain = startupMute.NextGain();
            out[0][i] *= startupGain;
            out[1][i] *= startupGain;
        }

        // Audio meters run at the hardware rate; circuit measurements
        // retain every internal sample for pulse timing and clipping.
        if(ENABLE_DIAGNOSTICS)
        {
            if(ENABLE_STEREO)
                diagnostics.AddAudioFrame(dryLeft, dryRight,
                    fullWetLeft, fullWetRight, wetLeft, wetRight,
                    out[0][i], out[1][i]);
            else
                diagnostics.AddMonoAudioFrame(dryLeft, fullWetLeft,
                    wetLeft, out[0][i]);

            for(unsigned k = 0; k < OVERSAMPLE_FACTOR; ++k)
            {
                if(ENABLE_STEREO)
                    diagnostics.AddInternalFrame(lmL[k], lmR[k],
                        clipL[k], clipR[k], pwmL[k], pwmR[k]);
                else
                    diagnostics.AddMonoInternalFrame(lmL[k], clipL[k], pwmL[k]);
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
    // Keep the callback timing boundary consistent with dev6.
    if(ENABLE_CPU_MONITOR)
        cpuMeter.OnBlockEnd();

    if(ENABLE_REPORTING)
    {
        diagnostics.AdvanceAudioFrames(static_cast<unsigned>(size));
        if(diagnostics.WindowComplete())
        {
            float pots[6] = {};
            if(ENABLE_DIAGNOSTICS)
            {
                for(unsigned p = 0; p < 6; p++)
                    pots[p] = hw.pot[p].Value();
            }
            diagnostics.Publish(pots,
                ENABLE_CPU_MONITOR ? cpuMeter.GetAvgCpuLoad() : 0.0f,
                ENABLE_CPU_MONITOR ? cpuMeter.GetMaxCpuLoad() : 0.0f,
                bypass);
        }
    }
}


// Print peak and RMS in millionths of full scale
void PrintMeter(const char* name,
                const SignalMeter& meter,
                unsigned samples)
{
    usbLogger.PrintLine(
        "%s: Peak=%ld RMS=%ld",
        name,
        static_cast<long>(meter.peak * 1000000.0f),
        static_cast<long>(meter.RMS(samples) * 1000000.0f)
    );
}


// Print measurements for one channel
void PrintChannel(const ChannelStats& c,
                  unsigned audioSamples,
                  unsigned internalSamples,
                  float sampleRate)
{
    PrintMeter("DRY", c.dry, audioSamples);
    PrintMeter("WET FULL", c.wetFull, audioSamples);
    PrintMeter("WET VR2", c.wet, audioSamples);
    PrintMeter("OUTPUT", c.output, audioSamples);

    usbLogger.PrintLine(
        "Input DC offset: %ld ppm",
        static_cast<long>(
            c.dry.Mean(audioSamples) * 1000000.0f
        )
    );

    usbLogger.PrintLine(
        "LM386: Min=%ld mV Max=%ld mV",
        static_cast<long>(c.lmMin * 1000.0f),
        static_cast<long>(c.lmMax * 1000.0f)
    );

    float clipPercent =
        internalSamples ? 100.0f * c.clipCount / internalSamples : 0.0f;

    usbLogger.PrintLine(
        "LM386 clipping: " FLT_FMT3 "%%",
        FLT_VAR3(clipPercent)
    );

    float dutyCycle =
        internalSamples ? 100.0f * c.pwmLowSamples / internalSamples : 0.0f;

    float pulseWidth = 0.0f;

    if(c.pulseCount > 0)
    {
        pulseWidth =
            1000000.0f * c.pulseSamples
            / (sampleRate * c.pulseCount);
    }

    usbLogger.PrintLine(
        "PWM low duty: " FLT_FMT3 "%%",
        FLT_VAR3(dutyCycle)
    );

    usbLogger.PrintLine(
        "PWM pulse: %ld us, Count: %lu",
        static_cast<long>(pulseWidth),
        static_cast<unsigned long>(c.pulseCount)
    );
}


void PrintCpu(const DiagnosticFrame& d)
{
    usbLogger.PrintLine(
        "CPU average: " FLT_FMT3 "%%",
        FLT_VAR3(d.cpuAverage * 100.0f)
    );

    usbLogger.PrintLine(
        "CPU maximum: " FLT_FMT3 "%%",
        FLT_VAR3(d.cpuMaximum * 100.0f)
    );
}

// Print a complete diagnostic report
void PrintDiagnostics(const DiagnosticFrame& d)
{
    float sampleRate = hw.seed.AudioSampleRate();

    usbLogger.PrintLine("-------------------------");
    usbLogger.PrintLine("PWM FUZZ V0.9.1-dev10 DIAGNOSTICS");
    usbLogger.PrintLine("Channels: %s", ENABLE_STEREO ? "STEREO" : "MONO (input 1 to both outputs)");

    usbLogger.PrintLine(
        "Mode: %s",
        d.bypassed ? "BYPASS" : "EFFECT"
    );

    usbLogger.PrintLine(
        "Sample rate: %ld Hz",
        static_cast<long>(sampleRate)
    );

    usbLogger.PrintLine("Oversampling: %dx, internal rate: %ld Hz",
        static_cast<int>(OVERSAMPLE_FACTOR),
        static_cast<long>(sampleRate * OVERSAMPLE_FACTOR));

    // Potentiometer positions: 0 to 1000
    usbLogger.PrintLine(
        "VR1=%d VR2=%d VR3=%d",
        static_cast<int>(d.pots[0] * 1000),
        static_cast<int>(d.pots[1] * 1000),
        static_cast<int>(d.pots[2] * 1000)
    );

    usbLogger.PrintLine(
        "VR4=%d VR5=%d VR6=%d",
        static_cast<int>(d.pots[3] * 1000),
        static_cast<int>(d.pots[4] * 1000),
        static_cast<int>(d.pots[5] * 1000)
    );

    usbLogger.PrintLine("LEFT CHANNEL");

    PrintChannel(
        d.channel[0], d.audioSamples, d.internalSamples, sampleRate * OVERSAMPLE_FACTOR
    );

    if(ENABLE_STEREO)
    {
        usbLogger.PrintLine("RIGHT CHANNEL");
        PrintChannel(
            d.channel[1], d.audioSamples, d.internalSamples, sampleRate * OVERSAMPLE_FACTOR
        );
    }

    if(ENABLE_CPU_MONITOR)
        PrintCpu(d);
}

// Minimal report for benchmarking without signal diagnostics.
void PrintCpuOnly(const DiagnosticFrame& d)
{
    usbLogger.PrintLine("-------------------------");
    usbLogger.PrintLine("PWM FUZZ V0.9.1-dev10 CPU ONLY");
    usbLogger.PrintLine("Channels: %s", ENABLE_STEREO ? "STEREO" : "MONO (input 1 to both outputs)");
    usbLogger.PrintLine("Mode: %s", d.bypassed ? "BYPASS" : "EFFECT");
    usbLogger.PrintLine("Oversampling: %dx, internal rate: %ld Hz",
        static_cast<int>(OVERSAMPLE_FACTOR),
        static_cast<long>(hw.seed.AudioSampleRate() * OVERSAMPLE_FACTOR));
    PrintCpu(d);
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

    // Reporting window is measured at the hardware audio rate.
    if(ENABLE_REPORTING)
        diagnostics.Init(sampleRate);

    if(ENABLE_CPU_MONITOR)
        cpuMeter.Init(sampleRate, hw.seed.AudioBlockSize());

    // Initialize the raw USB CDC interface (no libDaisy synchronous logger).
    if(ENABLE_REPORTING)
        usbLogger.Init();
    // Initialize the envelope before the first audio callback.
    if(ENABLE_STARTUP_MUTE)
        startupMute.Init(sampleRate, STARTUP_MUTE_SECONDS, STARTUP_FADE_SECONDS);

    // Start audio processing
    hw.seed.StartAudio(AudioCallback);

    while(true)
{
    dfuBootloader.Service(hw);

    auto now = System::GetNow();

    // Heartbeat LED
    hw.seed.SetLed((now & 1023) < 511);

    // USB serial reporting
    if(ENABLE_REPORTING)
    {
        DiagnosticFrame report;

        if(diagnostics.Read(report))
        {
            usbLogger.BeginReport();
            if(ENABLE_DIAGNOSTICS)
                PrintDiagnostics(report);
            else
                PrintCpuOnly(report);
            usbLogger.SendReport();
        }
    }

    System::Delay(1);
}

    return 0;
}
