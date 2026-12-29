#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <thread>

namespace cs {
enum class Shape : int { linear, power, smooth, step, bezier, sine };
struct Point {
    double x = 0, y = 1, tension = 0;
    Shape shape = Shape::power; // shape of outgoing segment
    double handle1X = 1.0/3, handle2X = 2.0/3;
    double handle1Y = 1, handle2Y = 1;
    bool operator==(const Point&) const = default;
};
// The curve from a to b, at an x between them. Also used by ModHub.
inline double between(const Point& a, const Point& b, double x) noexcept {
    double t = (x - a.x) / (b.x - a.x);
    switch (a.shape) {
        case Shape::step: t = 0; break;
        case Shape::power: if (a.tension != 0) t = std::pow(t, std::exp2(3 * a.tension)); break;
        case Shape::smooth: {
            double e = std::exp2(2 * a.tension + 1);
            double u = std::pow(t,e), v = std::pow(1-t,e);
            t = u / (u+v); break;
        }
        case Shape::bezier: {
            if(t<=0) return a.y;
            const auto cubic=[](double t,double a,double b,double c,double d) {
                const auto u=1-t;
                return u*u*u*a+3*u*u*t*b+3*u*t*t*c+t*t*t*d;
            };
            double lo=0, hi=1;
            for(int iteration=0;iteration<18;++iteration) {
                const auto mid=(lo+hi)*.5;
                if(cubic(mid,0,a.handle1X,a.handle2X,1)<t) lo=mid;
                else hi=mid;
            }
            return cubic((lo+hi)*.5,a.y,a.handle1Y,a.handle2Y,b.y);
        }
        case Shape::sine: t = .5 * (1 - std::cos(std::numbers::pi * t)); break;
        case Shape::linear: break;
    }
    return a.y + (b.y - a.y) * t;
}
struct Curve {
    static constexpr int capacity = 256;
    static constexpr double separation = 0.00001;
    std::array<Point, capacity> points{};
    int count = 2;
    Curve() { points[0] = {0, 1}; points[1] = {1, 1}; }
    bool valid() const noexcept {
        if (count < 2 || count > capacity || points[0].x != 0 || points[count-1].x != 1) return false;
        for (int i = 0; i < count; ++i) {
            const auto& p = points[i];
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.tension)
                || p.y < 0 || p.y > 1 || std::abs(p.tension) > 1
                || int(p.shape) < 0 || int(p.shape) > int(Shape::sine)
                || !(p.handle1X >= 0 && p.handle1X <= p.handle2X && p.handle2X <= 1
                     && p.handle1Y >= 0 && p.handle1Y <= 1 && p.handle2Y >= 0 && p.handle2Y <= 1)
                || (i && p.x - points[i-1].x < separation * 0.999)) return false;
        }
        return true;
    }
    int segment(double x) const noexcept {
        int a = 0, b = count - 1;
        while (b - a > 1) {
            int m = (a + b) / 2;
            if (x < points[m].x) b = m; else a = m;
        }
        return a;
    }
    double evaluate(double x) const noexcept {
        if (!std::isfinite(x) || x <= 0) return points[0].y;
        if (x >= 1) return points[count-1].y;
        const int i = segment(x);
        return between(points[i], points[i+1], x);
    }
    int insert(double x, double y) noexcept {
        if (count == capacity || !std::isfinite(x) || !std::isfinite(y) || x <= 0 || x >= 1) return -1;
        int i = segment(x)+1;
        if (x-points[i-1].x < separation || points[i].x-x < separation) return -1;
        auto incoming = points[i-1];
        for (int j=count; j>i; --j) points[j] = points[j-1];
        points[i] = incoming;
        points[i].x=x;
        points[i].y=std::clamp(y,0.0,1.0);
        ++count;
        return i;
    }
    void move(int i, double x, double y) noexcept {
        if (i < 0 || i >= count || !std::isfinite(x) || !std::isfinite(y)) return;
        points[i].y = std::clamp(y,0.0,1.0);
        if (i > 0 && i < count-1) {
            const auto lo=points[i-1].x+separation, hi=points[i+1].x-separation;
            if (lo<=hi) points[i].x = std::clamp(x,lo,hi);
        }
    }
    void erase(int i) noexcept {
        if (i <= 0 || i >= count-1) return;
        for (int j=i; j<count-1; ++j) points[j] = points[j+1];
        --count;
    }
    bool operator==(const Curve& other) const noexcept {
        return count == other.count && std::equal(points.begin(),points.begin()+count,other.points.begin());
    }
};
// Non-real-time writers/readers may wait. Audio thread tries once per block,
// using its last valid snapshot if an edit is in progress. No heap objects or
// destruction, locks that can block, or host calls on this exchange's audio path.
class CurveExchange {
public:
    void publish(const Curve& curve) noexcept {
        if (!curve.valid()) return;
        acquire(); current = curve; ++revision; release();
    }
    Curve read(unsigned* version = nullptr) const noexcept {
        acquire(); auto copy = current; if (version) *version = revision; release(); return copy;
    }
    bool tryRead(Curve& target, unsigned& lastRevision) const noexcept {
        if (guard.test_and_set(std::memory_order_acquire)) return false;
        bool changed = lastRevision != revision;
        if (changed) {target = current; lastRevision = revision;}
        release(); return changed;
    }
private:
    void acquire() const noexcept { while (guard.test_and_set(std::memory_order_acquire)) std::this_thread::yield(); }
    void release() const noexcept { guard.clear(std::memory_order_release); }
    mutable std::atomic_flag guard = ATOMIC_FLAG_INIT;
    Curve current;
    unsigned revision = 1;
};
}
