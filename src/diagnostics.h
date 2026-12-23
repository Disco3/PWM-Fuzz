
/*
 * PWM Fuzz V0.9.1-dev7
 * Audio Signal Diagnostics
 */

#pragma once

#include <cmath>
#include <atomic>

// Peak and RMS signal measurement
struct SignalMeter
{
    float peak = 0.0f;
    float sum = 0.0f;
    float sumSquares = 0.0f;

    void Add(float value)
    {
        float magnitude = std::fabs(value);

        if(magnitude > peak)
            peak = magnitude;

        sum += value;
        sumSquares += value * value;
    }

    float RMS(unsigned count) const
    {
        return count > 0
            ? std::sqrt(sumSquares / count)
            : 0.0f;
    }

    float Mean(unsigned count) const
    {
        return count > 0 ? sum / count : 0.0f;
    }
};


// Measurements for one audio channel
struct ChannelStats
{
    SignalMeter dry;
    SignalMeter wetFull;
    SignalMeter wet;
    SignalMeter output;

    float lmMin = 9.0f;
    float lmMax = 0.0f;

    unsigned clipCount = 0;

    unsigned pwmLowSamples = 0;
    unsigned pulseCount = 0;
    unsigned pulseSamples = 0;

    // Audio test points are sampled once per hardware audio frame.
    void AddAudio(float drySignal, float fullWetSignal,
                  float wetSignal, float outputSignal)
    {
        dry.Add(drySignal);
        wetFull.Add(fullWetSignal);
        wet.Add(wetSignal);
        output.Add(outputSignal);
    }

    // Circuit test points are sampled at the full oversampled rate.
    void AddInternal(float lmVoltage, bool lmClipped, float pwmVoltage,
                     unsigned& lowRun)
    {
        // LM386 voltage range
        if(lmVoltage < lmMin)
            lmMin = lmVoltage;

        if(lmVoltage > lmMax)
            lmMax = lmVoltage;

        if(lmClipped)
            clipCount++;

        // Measure active-low PWM pulses
        if(pwmVoltage < 4.5f)
        {
            pwmLowSamples++;
            lowRun++;
        }
        else if(lowRun > 0)
        {
            pulseSamples += lowRun;
            pulseCount++;
            lowRun = 0;
        }
    }
};


// One measurement window
struct DiagnosticFrame
{
    ChannelStats channel[2];

    unsigned audioSamples = 0;
    unsigned internalSamples = 0;

    float pots[6] = {};

    float cpuAverage = 0.0f;
    float cpuMaximum = 0.0f;

    bool bypassed = true;
};


// Diagnostic collection and transfer
class Diagnostics
{
public:

    void Init(float sampleRate)
    {
        windowSamples_ =
            static_cast<unsigned>(sampleRate * 0.5f);

        working_ = DiagnosticFrame{};
        published_ = DiagnosticFrame{};

        lowRun_[0] = 0;
        lowRun_[1] = 0;

        ready_.store(false);
    }

    void AddAudioFrame(float dryL, float dryR,
                       float fullWetL, float fullWetR,
                       float wetL, float wetR, float outL, float outR)
    {
        working_.channel[0].AddAudio(dryL, fullWetL, wetL, outL);
        working_.channel[1].AddAudio(dryR, fullWetR, wetR, outR);
    }

    void AddMonoAudioFrame(float dry, float fullWet, float wet, float output)
    {
        working_.channel[0].AddAudio(dry, fullWet, wet, output);
    }

    void AddInternalFrame(float lmL, float lmR, bool clipL, bool clipR,
                          float pwmL, float pwmR)
    {
        working_.channel[0].AddInternal(lmL, clipL, pwmL, lowRun_[0]);
        working_.channel[1].AddInternal(lmR, clipR, pwmR, lowRun_[1]);
        ++working_.internalSamples;
    }

    void AddMonoInternalFrame(float lm, bool clip, float pwm)
    {
        working_.channel[0].AddInternal(lm, clip, pwm, lowRun_[0]);
        ++working_.internalSamples;
    }

    // Advance once per completed audio block, also in CPU-only mode.
    void AdvanceAudioFrames(unsigned count)
    {
        working_.audioSamples += count;
    }

    bool WindowComplete() const
    {
        return working_.audioSamples >= windowSamples_;
    }

    void Publish(const float* pots,
                 float cpuAverage,
                 float cpuMaximum,
                 bool bypassed)
    {
        for(unsigned i = 0; i < 6; i++)
            working_.pots[i] = pots[i];

        working_.cpuAverage = cpuAverage;
        working_.cpuMaximum = cpuMaximum;
        working_.bypassed = bypassed;

        // Never overwrite an unread report
        if(!ready_.load(std::memory_order_acquire))
        {
            published_ = working_;

            ready_.store(
                true, std::memory_order_release
            );
        }

        working_ = DiagnosticFrame{};
    }

    bool Read(DiagnosticFrame& destination)
    {
        if(!ready_.load(std::memory_order_acquire))
            return false;

        destination = published_;

        ready_.store(
            false, std::memory_order_release
        );

        return true;
    }

private:

    unsigned windowSamples_ = 24000;

    unsigned lowRun_[2] = {};

    DiagnosticFrame working_;
    DiagnosticFrame published_;

    std::atomic<bool> ready_{false};
};
