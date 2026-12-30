#pragma once
#include "Eq.h"

// Makes room for another track: finds where both are loud at the same time, and suggests bands that dip there
// only while the other one sounds.
namespace eq {
class Room {
public:
    static constexpr int points = 61, framesNeeded = 210, mostBands = 3; // frames in which both could be heard
    static double freqOf(int point) { return 70 * std::pow(2, point / 8.0); } // up to about 12.7 kHz, in eighths of an octave

    // The level around each point, in dB, as a band-pass hears a peak: sharp to tell where each track is, and bandQ for
    // the level the new band will hear of the other one. Gives false if either is silent.
    static constexpr double bandQ = 1.4, sharpQ = 4;
    using Frame = std::array<double, points>;
    bool add(const Frame& own, const Frame& other, const Frame& heard) {
        if (*std::max_element(own.begin(), own.end()) < -66 || *std::max_element(other.begin(), other.end()) < -66) return false;
        for (size_t n = 0; n < size_t(points); ++n) { ownPower[n] += std::pow(10, own[n] / 10); otherPower[n] += std::pow(10, other[n] / 10); heardLevels[n].push_back(heard[n]); }
        ++frames;
        return true;
    }
    double progress() const { return std::min(1.0, double(frames) / framesNeeded); }
    void clear() { *this = {}; }

    std::vector<Band> suggest(int source, int room = mostBands) const {
        std::vector<Band> result;
        if (frames == 0) return result;
        // Music gets quieter towards the top at about this rate, so lean against it to compare lows with highs.
        Frame own {}, other {}, score {};
        const auto level = [&](const Frame& power, size_t n) { return 10 * std::log10(power[n] / frames + 1e-12) + 3.0 * double(n) / 8; };
        for (size_t n = 0; n < size_t(points); ++n) { own[n] = level(ownPower, n); other[n] = level(otherPower, n); }
        const double ownTop = *std::max_element(own.begin(), own.end()), otherTop = *std::max_element(other.begin(), other.end());
        for (size_t n = 0; n < size_t(points); ++n) score[n] = std::min(own[n] - ownTop, other[n] - otherTop) + .35 * std::max(own[n] - ownTop, other[n] - otherTop);
        const double best = *std::max_element(score.begin(), score.end());
        std::array<bool, points> taken {};
        while (int(result.size()) < std::min(room, mostBands)) {
            int pick = -1;
            for (int n = 0; n < points; ++n) if (!taken[size_t(n)] && (pick < 0 || score[size_t(n)] > score[size_t(pick)])) pick = n;
            // Only where both really are strong
            if (pick < 0 || score[size_t(pick)] < best - 9 || own[size_t(pick)] < ownTop - 16 || other[size_t(pick)] < otherTop - 16) break;
            // The foot of a hill already taken is not a hill
            const auto beside = [&](int n) { return n < 0 || n >= points ? -1e9 : score[size_t(n)]; };
            if (beside(pick - 1) > score[size_t(pick)] || beside(pick + 1) > score[size_t(pick)]) { taken[size_t(pick)] = true; continue; }
            for (int n = std::max(0, pick - 9); n <= std::min(points - 1, pick + 9); ++n) taken[size_t(n)] = true;
            auto levels = heardLevels[size_t(pick)];
            std::sort(levels.begin(), levels.end());
            Band b;
            b.on = true; b.freq = std::round(freqOf(pick)); b.q = bandQ; b.source = source; b.ratio = 3; b.attack = 8; b.release = 160;
            b.range = result.empty() ? -5 : -4;
            b.threshold = std::clamp(std::round(levels[size_t(double(levels.size() - 1) * .8)] - 9), -72.0, 0.0);
            result.push_back(b);
        }
        std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.freq < b.freq; });
        return result;
    }
private:
    Frame ownPower {}, otherPower {};
    std::array<std::vector<double>, points> heardLevels;
    int frames = 0;
};
}
