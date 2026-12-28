#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <windows.h>
#include <mmsystem.h>

#pragma comment(lib, "winmm.lib")

namespace blasting {

class SirenTone {
public:
    static constexpr unsigned sampleRate = 48000;

    void Fill(int16_t* samples, size_t count, bool held) {
        constexpr double turn = 6.283185307179586;
        const double rate = held ? 1.0 / (1.55 * sampleRate) : -1.0 / (2.3 * sampleRate);
        for (size_t i = 0; i < count; ++i) {
            speed_ = std::clamp(speed_ + rate, 0.0, 1.0);
            const double step = turn * speed_ / sampleRate;
            lowPhase_ += 372 * step;
            highPhase_ += 496 * step;
            rotorPhase_ += 31 * step;
            if (lowPhase_ >= turn) lowPhase_ -= turn;
            if (highPhase_ >= turn) highPhase_ -= turn;
            if (rotorPhase_ >= turn) rotorPhase_ -= turn;
            const double low = std::sin(lowPhase_) + 0.18 * std::sin(2 * lowPhase_);
            const double high = std::sin(highPhase_) + 0.12 * std::sin(2 * highPhase_);
            const double rotor = 0.93 + 0.07 * std::sin(rotorPhase_);
            samples[i] = static_cast<int16_t>(4400 * speed_ * speed_ * rotor * (0.68 * low + 0.43 * high));
        }
    }

    bool Silent() const { return speed_ == 0; }

private:
    double speed_ = 0;
    double lowPhase_ = 0;
    double highPhase_ = 0;
    double rotorPhase_ = 0;
};

class WarningSiren {
public:
    void SetHeld(bool held) {
        if (!held) {
            heldUntil_ = 0;
            failed_ = false;
            return;
        }
        // Let the motor coast down if the game stops delivering input frames.
        heldUntil_ = GetTickCount64() + 250;
        if (failed_ || running_.exchange(true)) return;
        const auto entry = reinterpret_cast<LPCWSTR>(reinterpret_cast<uintptr_t>(&RunThread));
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, entry, &module_)) {
            failed_ = true;
            running_ = false;
            return;
        }
        if (const HANDLE thread = CreateThread(nullptr, 0, &RunThread, this, 0, nullptr)) {
            CloseHandle(thread);
        } else {
            FreeLibrary(module_);
            failed_ = true;
            running_ = false;
        }
    }

    bool Failed() const { return failed_; }

private:
    static DWORD WINAPI RunThread(void* owner) {
        auto& siren = *static_cast<WarningSiren*>(owner);
        const HMODULE module = siren.module_;
        siren.Play();
        siren.running_ = false;
        FreeLibraryAndExitThread(module, 0);
    }

    bool Held() const {
        DWORD foreground = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
        return foreground == GetCurrentProcessId() && GetTickCount64() < heldUntil_.load();
    }

    void Play() {
        const HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!ready) {
            failed_ = true;
            return;
        }
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = SirenTone::sampleRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = sizeof(int16_t);
        format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
        HWAVEOUT output = nullptr;
        if (waveOutOpen(&output, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(ready), 0, CALLBACK_EVENT)
            != MMSYSERR_NOERROR) {
            CloseHandle(ready);
            failed_ = true;
            return;
        }

        std::array<std::array<int16_t, 480>, 3> audio{};
        std::array<WAVEHDR, audio.size()> buffers{};
        size_t prepared = 0;
        for (; prepared < buffers.size(); ++prepared) {
            auto& header = buffers[prepared];
            header.lpData = reinterpret_cast<LPSTR>(audio[prepared].data());
            header.dwBufferLength = static_cast<DWORD>(sizeof audio[prepared]);
            if (waveOutPrepareHeader(output, &header, sizeof header) != MMSYSERR_NOERROR) break;
        }

        SirenTone tone;
        bool healthy = prepared == buffers.size();
        while (healthy) {
            const bool held = Held();
            bool pending = false;
            for (size_t i = 0; i < prepared; ++i) {
                auto& header = buffers[i];
                if (header.dwFlags & WHDR_INQUEUE) {
                    pending = true;
                    continue;
                }
                if (!held && tone.Silent()) continue;
                tone.Fill(audio[i].data(), audio[i].size(), held);
                if (waveOutWrite(output, &header, sizeof header) != MMSYSERR_NOERROR) {
                    healthy = false;
                    break;
                }
                pending = true;
            }
            if (!pending || !healthy) break;
            healthy = WaitForSingleObject(ready, 30) != WAIT_FAILED;
        }

        waveOutReset(output);
        for (size_t i = 0; i < prepared; ++i) waveOutUnprepareHeader(output, &buffers[i], sizeof buffers[i]);
        waveOutClose(output);
        CloseHandle(ready);
        if (!healthy) failed_ = true;
    }

    std::atomic<ULONGLONG> heldUntil_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> failed_{false};
    HMODULE module_ = nullptr;
};

} // namespace blasting
