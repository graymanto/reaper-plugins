#pragma once
#include <algorithm>
#include <cmath>

// Places in the song, in quarter notes, and how to go from one to the next without getting stuck.
namespace song {
// Just past a beat, to look for what comes after it. Not std::nextafter: after beat 0 that gives a number so small that
// audio threads round it back to 0, and a loop that steps with it never ends. This step is far shorter than a sample.
inline double justAfter(double beat) { return beat + std::max(1e-9, std::abs(beat) * 1e-15); }
// A number from the host, or another one where it makes no sense.
inline double sane(double value, double low, double high, double instead) { return value >= low && value <= high ? value : instead; }
inline constexpr double farthest = 1e7; // about two months at 120 bpm
inline double saneTempo(double tempo) { return std::isfinite(tempo) ? std::clamp(tempo, 1.0, 10000.0) : 120; }
}
