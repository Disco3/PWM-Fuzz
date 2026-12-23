/*
 * Shared Daisy Seed pedal component - dual-footswitch DFU bootloader
 * Version 1.0 (extracted from PWM Fuzz V0.9.1-dev4)
 *
 * Update() is called after debouncing switches in the audio callback.
 * Service() is called from the main loop, never from the audio callback.
 * Hardware adapter: seed, led1 (mono), led2 (RGB), as on the Pedal Dev Kit.
 * Normal footswitch actions remain the responsibility of the application.
 */
#pragma once

#include <atomic>
#include <cstdint>
#include "daisy_seed.h"

class DfuBootloader
{
public:
    static constexpr std::uint32_t HOLD_MS = 2000;
    static constexpr std::uint32_t ARM_MS = 50;
    static constexpr std::uint32_t FLASH_MS = 150;

    // Audio callback only. Inputs must already be debounced.
    // The subtraction is unsigned so timing works across timer rollover.
    void Update(bool first, bool second, std::uint32_t now)
    {
        if(!armed_)
        {
            if(first || second)
                releasing_ = false;
            else if(!releasing_)
            {
                releasing_ = true;
                released_since_ = now;
            }
            else if(now - released_since_ >= ARM_MS)
                armed_ = true;
            return;
        }

        if(!(first && second))
        {
            holding_ = false;
            return;
        }
        if(!holding_)
        {
            holding_ = true;
            held_since_ = now;
        }
        else if(now - held_since_ >= HOLD_MS)
            requested_.store(true, std::memory_order_release);
    }

    bool Requested() const
    {
        return requested_.load(std::memory_order_acquire);
    }

    // Main loop only. Once requested, stop audio and take over LEDs.
    // The hardware type is inferred, so no project-specific global is needed.
    template <typename Hardware>
    void Service(Hardware& hw)
    {
        if(!Requested())
            return;

        hw.seed.StopAudio();
        hw.seed.SetLed(false);

        // Alternate LED1 and blue LED2, three flashes each.
        for(unsigned i = 0; i < 6; ++i)
        {
            const bool first = (i % 2 == 0);
            hw.led1.Set(first ? 1.0f : 0.0f);
            hw.led2.Set(0.0f, 0.0f, first ? 0.0f : 1.0f);
            const std::uint32_t start = daisy::System::GetNow();
            do
            {
                hw.led1.Update();
                hw.led2.Update();
                daisy::System::Delay(1);
            } while(daisy::System::GetNow() - start < FLASH_MS);
        }
        hw.led1.Set(0.0f);
        hw.led2.Set(0.0f, 0.0f, 0.0f);
        hw.led1.Update();
        hw.led2.Update();
        daisy::System::ResetToBootloader(daisy::System::BootloaderMode::STM);

        // Do not resume with audio stopped if the reset unexpectedly returns.
        while(true)
            daisy::System::Delay(10);
    }

private:
    bool armed_ = false;
    bool releasing_ = false;
    std::uint32_t released_since_ = 0;
    bool holding_ = false;
    std::uint32_t held_since_ = 0;
    std::atomic<bool> requested_{false};
};
