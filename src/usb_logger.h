/* Reusable USB CDC report logger, V1.0 (experimental).
 * Main-loop only; do not call from an audio callback or USB ISR.
 * Do not initialize another logger on the same USB peripheral.
 * Targets libDaisy's legacy STM32 CDC layout (pClassData / TxState).
 */
#pragma once
#include <cstdarg>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include "hid/usb.h"
#include "usbd_core.h"
#include "usbd_cdc.h"
#include "stm32h7xx.h"

extern "C" {
extern USBD_HandleTypeDef hUsbDeviceFS;
}

class UsbLogger
{
public:
    void Init()
    {
        usb_.Init(daisy::UsbHandle::FS_INTERNAL);
        initialized_ = true;
    }

    void BeginReport()
    {
        length_ = 0;
        overflow_ = false;
    }

    void PrintLine(const char* format, ...)
    {
        if(overflow_)
            return;
        const std::size_t remaining = CAPACITY - length_;
        if(remaining < 3)
        {
            overflow_ = true;
            return;
        }
        char* dest = reinterpret_cast<char*>(buffers_[staging_] + length_);
        va_list args;
        va_start(args, format);
        const int n = std::vsnprintf(dest, remaining - 2, format, args);
        va_end(args);
        if(n < 0 || static_cast<std::size_t>(n) >= remaining - 2)
        {
            overflow_ = true;
            return;
        }
        length_ += static_cast<std::size_t>(n);
        buffers_[staging_][length_++] = '\r';
        buffers_[staging_][length_++] = '\n';
    }

    // Exactly one submission attempt. Formatting occurs outside the guard.
    // A short interrupt guard prevents a USB reset/deinit between the
    // readiness check and CDC_Transmit_FS's unguarded pClassData access.
    bool SendReport()
    {
        if(!initialized_ || overflow_ || length_ == 0)
            return false;

        bool attempted = false;
        bool accepted = false;
        {
            InterruptGuard guard;
            if(hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED
               && hUsbDeviceFS.pClassData != nullptr)
            {
                auto* cdc = static_cast<USBD_CDC_HandleTypeDef*>(
                    hUsbDeviceFS.pClassData);
                if(cdc->TxState == 0)
                {
                    attempted = true;
                    accepted = usb_.TransmitInternal(buffers_[staging_], length_)
                               == daisy::UsbHandle::Result::OK;
                }
            }
        }
        // Keep the submitted buffer intact until the stack is idle again.
        // Also rotate after an error, in case the driver retained the pointer.
        if(attempted)
            staging_ ^= 1u;
        BeginReport();
        return accepted;
    }

private:
    class InterruptGuard
    {
    public:
        InterruptGuard() : saved_(__get_PRIMASK()) { __disable_irq(); }
        ~InterruptGuard() { __set_PRIMASK(saved_); }
        InterruptGuard(const InterruptGuard&) = delete;
        InterruptGuard& operator=(const InterruptGuard&) = delete;
    private:
        std::uint32_t saved_;
    };

    static constexpr std::size_t CAPACITY = 2048;
    daisy::UsbHandle usb_;
    alignas(32) std::uint8_t buffers_[2][CAPACITY] = {};
    std::size_t length_ = 0;
    unsigned staging_ = 0;
    bool overflow_ = false;
    bool initialized_ = false;
};
