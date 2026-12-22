 /* PWM Fuzz V0.9 - oversampling and decimation helpers */
#pragma once
#include <cmath>
#include <cstddef>

template<unsigned Factor>
class Oversampler
{
    static_assert(Factor == 1 || Factor == 2 || Factor == 4 || Factor == 8,
                  "Supported factors: 1, 2, 4, 8");
public:
    static constexpr unsigned DelaySamples = Factor == 1 ? 0 : 12;
    static constexpr unsigned Taps = Factor == 1 ? 1 : 24 * Factor + 1;

    void Init(float sampleRate, float initialWet)
    {
        previous_ = 0.0f;
        write_ = dryWrite_ = 0;
        for(unsigned i = 0; i < 2 * Taps; ++i)
            history_[i] = initialWet;
        for(unsigned i = 0; i < DelaySamples + 1; ++i)
            dryHistory_[i] = 0.0f;
        if(Factor == 1)
        {
            coefficients_[0] = 1.0f;
            return;
        }
        constexpr float pi = 3.14159265358979323846f;
        // 18 kHz at 48 kHz base rate; normalized cutoff at other rates.
        const float cutoff = (0.375f * sampleRate) / (sampleRate * Factor);
        float sum = 0.0f;
        for(unsigned i = 0; i < Taps; ++i)
        {
            const int m = static_cast<int>(i) - static_cast<int>(Taps / 2);
            const float sinc = m == 0 ? 2.0f * cutoff
                : std::sin(2.0f * pi * cutoff * m) / (pi * m);
            const float phase = 2.0f * pi * i / (Taps - 1);
            const float window = 0.42f - 0.5f * std::cos(phase)
                                + 0.08f * std::cos(2.0f * phase);
            coefficients_[i] = sinc * window;
            sum += coefficients_[i];
        }
        for(unsigned i = 0; i < Taps; ++i)
            coefficients_[i] /= sum;
    }

    // Causal linear interpolation from previous to current input sample.
    float Interpolate(float current, unsigned substep) const
    {
        if(Factor == 1) return current;
        return previous_ + (current - previous_) *
               (static_cast<float>(substep + 1) / Factor);
    }
    void EndInput(float current) { previous_ = current; }

    // Store all high-rate samples; evaluate FIR only at the output rate.
    void Push(float wet)
    {
        history_[write_] = history_[write_ + Taps] = wet;
        if(++write_ == Taps) write_ = 0;
    }
    float Downsample() const
    {
        const float* x = history_ + write_;
        if(Factor == 1) return x[0];
        // Symmetric FIR: half the multiplications of a direct convolution.
        float output = coefficients_[Taps / 2] * x[Taps / 2];
        for(unsigned i = 0; i < Taps / 2; ++i)
            output += coefficients_[i] * (x[i] + x[Taps - 1 - i]);
        return output;
    }

    // Match the FIR group delay in both the dry and digital bypass paths.
    float DelayDry(float dry)
    {
        if(Factor == 1) return dry;
        dryHistory_[dryWrite_] = dry;
        if(++dryWrite_ == DelaySamples + 1) dryWrite_ = 0;
        return dryHistory_[dryWrite_];
    }
private:
    float previous_ = 0.0f;
    unsigned write_ = 0;
    unsigned dryWrite_ = 0;
    float coefficients_[Taps] = {};
    float history_[2 * Taps] = {};
    float dryHistory_[DelaySamples + 1] = {};
};
