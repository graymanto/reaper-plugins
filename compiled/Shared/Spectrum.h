#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

// The last moments of a sound, handed from the audio thread to the picture.
class SoundTap {
public:
    static constexpr int size = 1 << 14;
    void add(float v) noexcept { const int n = head.load(std::memory_order_relaxed); ring[size_t(n & (size - 1))].store(v, std::memory_order_relaxed); head.store((n + 1) & 0x3fffffff, std::memory_order_release); }
    int written() const noexcept { return head.load(std::memory_order_acquire); }
    void latest(float* to, int count) const noexcept { const int end = written(); for (int i = 0; i < count; ++i) to[i] = ring[size_t((end - count + i) & (size - 1))].load(std::memory_order_relaxed); }
private:
    std::array<std::atomic<float>, size> ring {};
    std::atomic<int> head { 0 };
};

// How loud each frequency of it is, from 20 Hz to 20 kHz.
class SoundSpectrum {
public:
    static constexpr int points = 360;
    static double freqOf(double point) { return 20 * std::pow(1000.0, point / (points - 1)); }
    const std::array<float, points>& levels() const { return shown; } // dB, where a full sine is 0
    void read(const SoundTap& tap, double rate) {
        const int now = tap.written();
        still = now == last ? still + 1 : 0; last = now;
        if (still >= 5) { for (auto& v : shown) v = juce::jmax(-120.f, v - 3.f); return; }
        if (still > 0) return;
        tap.latest(work.data(), window);
        for (int i = 0; i < window; ++i) { work[size_t(i)] *= .5f - .5f * std::cos(juce::MathConstants<float>::twoPi * float(i) / float(window)); work[size_t(i + window)] = 0; }
        fft.performFrequencyOnlyForwardTransform(work.data(), true);
        const auto power = [this](int b) { const float v = work[size_t(b)] * 4.f / float(window); return v * v; }; // a full sine reads 1
        const double perBin = rate / window;
        for (int n = 0; n < points; ++n) {
            const double from = freqOf(n - .5) / perBin, to = freqOf(n + .5) / perBin;
            float p = 0;
            if (to - from < 1) { const double at = freqOf(n) / perBin; const int b = int(at); if (b + 1 < window / 2) p = power(b) + (power(b + 1) - power(b)) * float(at - b); } // between two bins
            else for (int b = int(std::ceil(from)); b <= int(to) && b < window / 2; ++b) p = juce::jmax(p, power(b));
            rough[size_t(n)] = p;
        }
        for (int n = 0; n < points; ++n) { // about a sixth of an octave wide
            float sum = 0, share = 0;
            for (int i = juce::jmax(0, n - 3); i <= juce::jmin(points - 1, n + 3); ++i) { const float w = float(4 - std::abs(i - n)); sum += rough[size_t(i)] * w; share += w; }
            const float db = 10 * std::log10(sum / share + 1e-12f);
            auto& s = shown[size_t(n)]; s = db > s ? s + (db - s) * .5f : juce::jmax(db, s - .9f);
        }
    }
private:
    static constexpr int order = 13, window = 1 << order;
    juce::dsp::FFT fft { order };
    std::vector<float> work = std::vector<float>(size_t(window) * 2);
    std::array<float, points> shown = [] { std::array<float, points> a; a.fill(-120); return a; }(), rough {};
    int last = -1, still = 100;
};
