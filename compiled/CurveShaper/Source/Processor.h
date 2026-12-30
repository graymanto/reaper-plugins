#pragma once
#include "../Core/Engine.h"
#include "../../Shared/LinkSet.h"
#include "Distant.h"

class CurveProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    CurveProcessor();
    ~CurveProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "CurveShaper"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &host; }

    // One curve: its shape, and the parameters that say how it plays.
    struct Lane {
        juce::AudioParameterChoice *trigger, *playback, *beats, *mode, *timing, *feel;
        juce::AudioParameterFloat *rate, *depth, *offset, *phase, *smooth, *threshold;
        juce::AudioParameterInt *cc, *note;
        cs::CurveExchange shape;
        std::atomic<float> atPhase { 0 }, value { 1 };
        std::atomic<bool> active { false };
        bool volume() const { return mode->getIndex() == 1; }
        double length() const { return cs::lengthOf(beats->getIndex(), cs::Feel(feel->getIndex())); } // in beats
        bool inTempo() const { return trigger->getIndex() == 0 || timing->getIndex() == 1; }
        std::vector<juce::RangedAudioParameter*> all() const { return { trigger, playback, beats, rate, depth, offset, phase, smooth, threshold, cc, mode, timing, feel, note }; }
    private:
        friend class CurveProcessor;
        cs::Curve playing;
        cs::Engine engine;
        unsigned seen = 0;
        int lastTrigger = -1;
    };
    std::array<Lane, cs::curveCount> lanes;
    enum Triggers { song, free, midiNote, midiCC, sidechain };

    // Message thread. Change a curve while the mouse is down with preview, then keep it as one step in REAPER's undo.
    void preview(int lane, const cs::Curve& c) { lanes[size_t(lane)].shape.publish(c); }
    void keep(const juce::String& name);
    void edit(const juce::String& name, const std::function<void()>&); // several changes as one step

    const cs::Targets& targets() const noexcept { return model; }
    unsigned revision() const noexcept { return changes; }
    void preview(const cs::Targets& next) { adopt(next); }
    void apply(const cs::Targets& next, const juce::String& name);  // links and releases
    bool map(cs::Targets&, int lane, const std::string& guid, int parameter); // adds one to the copy
    bool mapDistant(cs::Targets&, int lane);                         // the last one moved, on another track
    void reconnect(int output);
    ReaperLink::State stateOf(const cs::Target& t) const { return t.distant() ? distant.stateOf(t) : links.stateOf(t.output); }
    void refreshHost();
    juce::String listenTo(const juce::String& trackGuid); // for the sidechain; empty for none. Returns what went wrong
    juce::String heard() const { return source; }          // the tracks sent to the sidechain

    // For the picture: the loudest sample at each part of the shown curve's cycle.
    static constexpr int waveformBins = 512;
    float waveformPeak(int bin) const noexcept { return waveform[size_t(bin)].load(std::memory_order_relaxed); }
    float sidePeak(int bin) const noexcept { return sideWave[size_t(bin)].load(std::memory_order_relaxed); } // and of what starts it
    std::atomic<int> shown { 0 }, lastNote { -1 };
    std::atomic<float> sideLevel { 0 }, tempo { 120 };
    static constexpr double outlineSeconds = .012;
    struct View { int grid = 16; bool snap = true, waveform = false; } view; // kept with the project

    ReaperLink link;
    Distant distant;

private:
    struct Host final : juce::VST3ClientExtensions {
        explicit Host(CurveProcessor& p) : owner(p) {}
        void setIHostApplication(Steinberg::FUnknown* h) override { owner.link.setIHostApplication(h); owner.distant.connect(h); }
        CurveProcessor& owner;
    } host { *this };
    void timerCallback() override;
    void adopt(const cs::Targets&);
    void setOutputs();
    void tellHost() { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); }
    static LinkSet::List linked(const cs::Targets&);

    std::array<juce::AudioParameterFloat*, cs::maxTargets> outputs {};
    juce::AudioParameterFloat* modulationOutput = nullptr; // the first curve, for links made by hand
    juce::CriticalSection modelLock; // the host may ask for the state from another thread
    cs::Targets model;
    unsigned changes = 0;
    LinkSet links;
    std::optional<cs::Targets> replaced; // what a loaded state took the place of, until its links are checked
    juce::String source, ownSend;        // the track whose send we made
    int ticksUntilScan = 0;

    struct Move { std::atomic<bool> used { false }; std::atomic<int> lane { 0 }; std::atomic<float> from { 0 }, to { 0 }, bend { 0 }; };
    std::array<Move, cs::maxTargets> moves;
    std::array<std::atomic<bool>, cs::curveCount> needed {}; // whether anything follows the curve
    std::atomic<juce::uint32> lastProcessed { 0 };
    std::atomic<bool> rested { false }; // we weren't run for a while, so nothing is under way any more
    std::array<std::atomic<float>, waveformBins> waveform {}, sideWave {};
    int captureBin = -1, sideBin = -1, captured = 0;
    float capturePeak = 0, captureSide = 0;
    // The outline of a sound: up at once, and over the gaps between the peaks of a low note, so a kick is one shape.
    struct Outline {
        float level = 0; int held = 0;
        float next(float peak, int hold, float fall) noexcept { if (peak >= level) { level = peak; held = hold; } else if (held > 0) --held; else level = juce::jmax(peak, level * fall); return level; }
    } mainOutline, sideOutline;
    void forgetWaves();
    double rate = 44100;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CurveProcessor)
};
