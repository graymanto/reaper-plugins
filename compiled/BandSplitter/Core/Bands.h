#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

// Splits stereo sound into two to four bands that add up to the original again.
// "Live" uses Linkwitz-Riley filters, 24 dB for each octave: no delay, and together the bands only turn the phase.
// "Linear" has the same slopes without touching the phase: together the bands are exactly the original, a little later.
namespace bands {
constexpr int maxBands = 4, maxSplits = maxBands - 1;
constexpr double lowest = 20, highest = 20000, closest = 1.12; // splits keep at least this ratio between them
constexpr double pi = 3.14159265358979323846;
using Splits = std::array<double, maxSplits>;

// Splits in order, with room between them. An automated one pushes the ones above it.
inline Splits tidy(Splits s, int count) {
    for (int i = 0; i < maxSplits; ++i) {
        auto& v = s[size_t(i)];
        if (!std::isfinite(v)) v = 1000;
        const double above = std::pow(closest, std::max(0, count - 2 - i)), least = i ? s[size_t(i - 1)] * closest : lowest;
        v = std::max(least, std::min(v, highest / above));
    }
    return s;
}
// How much of a frequency goes to a band. All of them together are always 1.
inline double share(const Splits& s, int count, int band, double hz) {
    double left = 1;
    for (int i = 0; i < count - 1; ++i) {
        const double r = hz / s[size_t(i)], low = 1 / (1 + r * r * r * r);
        if (i == band) return left * low;
        left *= 1 - low;
    }
    return left;
}
// What each band is turned to. A band that isn't used is off.
struct Mix { float level = 0; bool mute = false, solo = false; };
inline std::array<float, maxBands> gains(const std::array<Mix, maxBands>& m, int count) {
    bool any = false;
    for (int b = 0; b < count; ++b) any = any || m[size_t(b)].solo;
    std::array<float, maxBands> g {};
    for (int b = 0; b < count; ++b) { const auto& x = m[size_t(b)]; g[size_t(b)] = x.mute || (any && !x.solo) ? 0.f : std::pow(10.f, x.level / 20.f); }
    return g;
}
// Gains travel to the joiner as sound, beside the bands, so they stay with the bands whatever the effects do.
// Nothing at all means there is no splitter, and the joiner then adds the bands as they are.
inline float encode(float gain) { return (gain + 1) / 16; }

struct Frame { std::array<float, maxBands> left {}, right {}; };

class Crossover { // two Butterworth filters in a row, and what they leave
public:
    void set(double hz, double rate) { g = std::tan(pi * std::min(hz, rate * .49) / rate); h = 1 / (1 + root * g + g * g); }
    void clear() { s = {}; }
    void split(double x, double& low, double& high) {
        const double all = turn(x); // also leaves the first filter's low in l
        const double yh = (l - (root + g) * s[2] - s[3]) * h, yb = g * yh + s[2]; s[2] = g * yh + yb;
        low = g * yb + s[3]; s[3] = g * yb + low; high = all - low;
    }
    double turn(double x) { // the same turn of the phase as low and high together
        const double yh = (x - (root + g) * s[0] - s[1]) * h, yb = g * yh + s[0]; s[0] = g * yh + yb;
        l = g * yb + s[1]; s[1] = g * yb + l;
        return l - root * yb + yh;
    }
private:
    static constexpr double root = 1.41421356237309505;
    double g = .1, h = 1, l = 0;
    std::array<double, 4> s {};
};

class Live {
public:
    void prepare(double r) { rate = r; clear(); }
    void clear() { for (auto& c : cross) for (auto& x : c) x.clear(); for (auto& c : turns) for (auto& x : c) for (auto& y : x) y.clear(); }
    void set(const Splits& s, int n) {
        count = n;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n - 1; ++i) { cross[c][i].set(s[size_t(i)], rate); for (int b = 0; b < i; ++b) turns[c][b][i].set(s[size_t(i)], rate); }
    }
    Frame tick(float left, float right) {
        Frame f;
        for (int c = 0; c < 2; ++c) {
            double rest = c ? right : left;
            auto& to = c ? f.right : f.left;
            for (int i = 0; i < count - 1; ++i) {
                double low, high; cross[c][i].split(rest, low, high);
                for (int k = i + 1; k < count - 1; ++k) low = turns[c][i][k].turn(low);
                to[size_t(i)] = float(low); rest = high;
            }
            to[size_t(count - 1)] = float(rest);
        }
        return f;
    }
private:
    double rate = 48000;
    int count = 3;
    Crossover cross[2][maxSplits], turns[2][maxSplits][maxSplits];
};

class Linear {
public:
    using C = std::complex<float>;
    void prepare(double r) {
        rate = r; size = 8192; while (size < rate / 48000 * 8192 * .9) size *= 2;
        hop = size / 8;
        twiddle.resize(size_t(size / 2)); for (int i = 0; i < size / 2; ++i) twiddle[size_t(i)] = C(float(std::cos(2 * pi * i / size)), float(-std::sin(2 * pi * i / size)));
        swap.resize(size_t(size)); for (int i = 1, j = 0; i < size; ++i) { int bit = size >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; swap[size_t(i)] = j; }
        window.resize(size_t(size / 4 + 1)); for (int i = 0; i <= size / 4; ++i) window[size_t(i)] = float(.5 + .5 * std::cos(pi * i / (size / 4.)));
        ring.assign(size_t(size), {}); heard.resize(size_t(size)); work.resize(size_t(size)); kernel.resize(size_t(size));
        for (auto* set : { &filters, &older }) for (auto& f : *set) f.assign(size_t(size), 0);
        for (auto& o : out) o.assign(size_t(hop), {});
        made = {}; madeCount = 0; clear();
    }
    void clear() { std::fill(ring.begin(), ring.end(), C()); for (auto& o : out) std::fill(o.begin(), o.end(), C()); at = head = 0; fresh = true; }
    int delay() const { return size / 4 + hop; }
    void set(const Splits& s, int n) { wanted = s; count = n; }
    Frame tick(float left, float right) {
        Frame f;
        for (int b = 0; b < count; ++b) { const C v = out[size_t(b)][size_t(at)]; f.left[size_t(b)] = v.real(); f.right[size_t(b)] = v.imag(); }
        ring[size_t(head)] = C(left, right); head = (head + 1) & (size - 1);
        if (++at == hop) { at = 0; block(); }
        return f;
    }
private:
    void transform(std::vector<C>& x) const {
        for (int i = 1; i < size; ++i) if (i < swap[size_t(i)]) std::swap(x[size_t(i)], x[size_t(swap[size_t(i)])]);
        C* const d = x.data();
        for (int i = 0; i < size; i += 2) { const C a = d[i], b = d[i + 1]; d[i] = a + b; d[i + 1] = a - b; }
        for (int half = 2; half < size; half *= 2) {
            const int step = size / (2 * half);
            for (int i = 0; i < size; i += 2 * half) for (int k = 0; k < half; ++k) {
                const C w = twiddle[size_t(k * step)], v = d[i + k + half], u = d[i + k];
                const C t(v.real() * w.real() - v.imag() * w.imag(), v.real() * w.imag() + v.imag() * w.real());
                d[i + k] = u + t; d[i + k + half] = u - t;
            }
        }
    }
    // The shares, smoothed until they fit in the time there is. Two at once, because each is real and the same both ways.
    void design() {
        for (int b = 0; b < count - 1; b += 2) {
            const bool two = b + 1 < count - 1;
            for (int i = 0; i <= size / 2; ++i) {
                const double hz = i * rate / size;
                const C v(float(share(wanted, count, b, hz)), two ? float(share(wanted, count, b + 1, hz)) : 0.f);
                kernel[size_t(i)] = v; if (i && i < size / 2) kernel[size_t(size - i)] = v;
            }
            transform(kernel);
            for (int i = 0; i <= size / 2; ++i) { const float w = i <= size / 4 ? window[size_t(i)] / float(size) : 0; kernel[size_t(i)] *= w; if (i && i < size / 2) kernel[size_t(size - i)] *= w; }
            transform(kernel);
            for (int i = 0; i < size; ++i) { filters[size_t(b)][size_t(i)] = kernel[size_t(i)].real(); if (two) filters[size_t(b + 1)][size_t(i)] = kernel[size_t(i)].imag(); }
        }
        made = wanted; madeCount = count;
    }
    void run(const std::vector<float>& filter) { // leaves the result backwards, which is how the second transform gives it
        const float scale = 1.f / float(size);
        for (int i = 0; i < size; ++i) work[size_t(i)] = heard[size_t(i)] * (filter[size_t(i)] * scale);
        transform(work);
    }
    void block() {
        const bool change = made != wanted || madeCount != count, blend = change && !fresh && madeCount == count;
        if (blend) std::swap(filters, older);
        if (change) design();
        fresh = false;
        for (int i = 0; i < size; ++i) heard[size_t(i)] = ring[size_t((head + i) & (size - 1))];
        const int from = size * 3 / 4 - hop;
        auto& last = out[size_t(count - 1)];
        for (int i = 0; i < hop; ++i) last[size_t(i)] = heard[size_t(from + i)]; // the sound itself, less the other bands
        transform(heard);
        for (int b = 0; b < count - 1; ++b) {
            auto& to = out[size_t(b)];
            if (blend) { run(older[size_t(b)]); for (int i = 0; i < hop; ++i) to[size_t(i)] = work[size_t(size - from - i)]; }
            run(filters[size_t(b)]);
            for (int i = 0; i < hop; ++i) {
                const C v = work[size_t(size - from - i)];
                if (blend) { const float mix = (float(i) + 1) / float(hop); to[size_t(i)] += (v - to[size_t(i)]) * mix; } else to[size_t(i)] = v;
                last[size_t(i)] -= to[size_t(i)];
            }
        }
    }
    double rate = 48000;
    int size = 8192, hop = 1024, at = 0, head = 0, count = 3, madeCount = 0;
    bool fresh = true;
    Splits wanted { 150, 1500, 6000 }, made {};
    std::vector<C> twiddle, ring, heard, work, kernel;
    std::vector<int> swap;
    std::vector<float> window;
    std::array<std::vector<float>, maxSplits> filters, older;
    std::array<std::vector<C>, maxBands> out;
};

// Both, with moves of the splits and levels made smooth.
class Engine {
public:
    void prepare(double r) { rate = r; live.prepare(r); linear.prepare(r); glide = 1 - std::exp(-step / (.015 * r)); levelGlide = float(1 - std::exp(-1 / (.005 * r))); fadeStep = float(1 / (.005 * r)); started = false; }
    int delay() const { return linear.delay(); }
    void set(const Splits& s, int n, bool isLinear, const std::array<float, maxBands>& g) {
        count = std::clamp(n, 2, maxBands); splits = tidy(s, count); wantLinear = isLinear; target = g;
        if (!started) { started = true; switchOver(); gain = g; fade = 1; }
    }
    // Calls put(frame, gains) for each sample.
    template <class Put> void process(const float* left, const float* right, int samples, Put&& put) {
        for (int i = 0; i < samples; ++i) {
            if (count != nowCount || wantLinear != nowLinear) { fade = std::max(0.f, fade - fadeStep); if (fade <= 0) switchOver(); } // a short dip, not a click
            else if (fade < 1) fade = std::min(1.f, fade + fadeStep);
            if (--untilStep <= 0) { untilStep = step; move(); }
            for (int b = 0; b < maxBands; ++b) gain[size_t(b)] += (target[size_t(b)] - gain[size_t(b)]) * levelGlide;
            auto f = nowLinear ? linear.tick(left[i], right[i]) : live.tick(left[i], right[i]);
            if (fade < 1) for (int b = 0; b < maxBands; ++b) { f.left[size_t(b)] *= fade; f.right[size_t(b)] *= fade; }
            put(i, f, gain);
        }
    }
private:
    void switchOver() {
        nowCount = count; nowLinear = wantLinear; now = splits; untilStep = 0;
        if (nowLinear) { linear.clear(); linear.set(now, nowCount); } else { live.clear(); live.set(now, nowCount); }
    }
    void move() {
        bool moved = false;
        for (size_t i = 0; i < now.size(); ++i) {
            const double ratio = splits[i] / now[i];
            if (std::abs(ratio - 1) < 1e-12) continue;
            moved = true; now[i] = std::abs(ratio - 1) < 1e-4 ? splits[i] : now[i] * std::pow(ratio, glide);
        }
        if (moved) { if (nowLinear) linear.set(splits, nowCount); else live.set(now, nowCount); } // linear blends by itself
    }
    static constexpr int step = 16;
    double rate = 48000, glide = .02;
    float levelGlide = .004f, fadeStep = .004f, fade = 1;
    int count = 3, nowCount = 3, untilStep = 0;
    bool wantLinear = false, nowLinear = false, started = false;
    Splits splits { 150, 1500, 6000 }, now = splits;
    std::array<float, maxBands> target {}, gain {};
    Live live; Linear linear;
};
}
