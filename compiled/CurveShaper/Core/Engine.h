#pragma once
#include "Curve.h"
namespace cs {
enum class Trigger { transport, free, midi, audio };
enum class Playback { loop, oneShot, pingPong };
struct Settings {
    Trigger trigger = Trigger::transport;
    Playback playback = Playback::loop;
    double beats = 4, hz = 1, phase = 0, depth = 1, offset = 0, smoothMs = 5, threshold = 0.15, bpm = 120;
    bool inTempo = false; // when something other than the song starts it, whether beats or hz sets the length
};
struct Frame { double phase, value; bool active, first; }; // active: on its way through the curve. first: and not yet repeating
class Engine {
public:
    void prepare(double sampleRate) noexcept { sr = std::max(1.0,sampleRate); release = -std::expm1(-1.0/(sr*0.01)); reset(); }
    void reset() noexcept { position=0; filtered=1; running=false; wasPlaying=false; repeating=false; lastTrigger=Trigger::transport; gate=false; level=0; held=0; }
    void begin(const Settings& s) noexcept {
        settings=s;
        if (s.trigger != lastTrigger) { position=0; running=false; gate=false; lastTrigger=s.trigger; }
        alpha = s.smoothMs <= 0 ? 1 : -std::expm1(-1.0/(sr*s.smoothMs*0.001));
    }
    Frame tick(const Curve& curve, double ppq, bool playing, bool midiTrigger, double sidechain) noexcept {
        const auto& s=settings;
        bool active=true;
        // A note or a sound can start a curve while the song is stopped, but stopping the song ends what it started.
        if (wasPlaying && !playing && (s.trigger==Trigger::midi || s.trigger==Trigger::audio)) { running=false; position=0; }
        wasPlaying=playing;
        if (s.trigger == Trigger::transport) {
            active=playing; position=ppq/std::max(0.0001,s.beats);
        } else if (s.trigger == Trigger::free) {
            if (!running) { running=true; position=0; }
        } else {
            bool fire=midiTrigger && s.trigger==Trigger::midi;
            if (s.trigger==Trigger::audio) {
                // The level, not the wave itself, which passes zero twice a cycle: held for the longest
                // gap between two peaks of a 20 Hz tone, then let go quickly enough for a fast roll.
                if (sidechain>=level) { level=sidechain; held=int(sr*0.026); }
                else if (held>0) --held;
                else level+=(sidechain-level)*release;
                if (!gate && level>=s.threshold) { gate=true; fire=true; }
                if (gate && level<s.threshold*0.5) gate=false;
            }
            if (fire) { running=true; position=0; repeating=false; }
            active=running;
        }
        double p=position+s.phase;
        if (s.playback==Playback::pingPong) {
            p=std::fmod(p,2.0); if(p<0) p+=2; if(p>1) p=2-p;
        } else if (s.playback==Playback::oneShot && s.trigger!=Trigger::transport) {
            p=std::clamp(p,0.0,1.0);
        } else { p-=std::floor(p); }
        // Before first trigger or when stopped, use unity (no gain reduction).
        // Completed one-shots hold their endpoint until retriggered.
        double target=active ? std::clamp((1-s.depth)+s.depth*curve.evaluate(p)+s.offset,0.0,1.0) : 1;
        filtered += alpha*(target-filtered);
        if (s.playback==Playback::oneShot && s.trigger!=Trigger::transport && p>=1) active=false; // there, and staying
        repeating|=position>=1;
        const bool first=active && !repeating;
        if (s.trigger!=Trigger::transport && running) {
            position+=(s.inTempo ? std::max(1.0,s.bpm)/60/std::max(0.0001,s.beats) : std::max(0.0001,s.hz))/sr;
            if (s.playback==Playback::oneShot) position=std::min(1.0,position);
            else if (position>=2) position=std::fmod(position,2.0);
        }
        return {p,filtered,active,first};
    }
private:
    Settings settings;
    double sr=44100, position=0, filtered=1, alpha=1;
    double level=0, release=1;
    int held=0;
    bool running=false, gate=false, wasPlaying=false, repeating=false;
    Trigger lastTrigger=Trigger::transport;
};
}
