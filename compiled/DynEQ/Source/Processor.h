#pragma once
#include "../Core/Engine.h"
#include "../../Shared/ReaperLink.h"

// The last moments of a sound, handed from the audio thread to the picture.
class Tap {
public:
    static constexpr int size = 1 << 14;
    void add(float v) noexcept { const int n = head.load(std::memory_order_relaxed); ring[size_t(n & (size - 1))].store(v, std::memory_order_relaxed); head.store((n + 1) & 0x3fffffff, std::memory_order_release); }
    int written() const noexcept { return head.load(std::memory_order_acquire); }
    void latest(float* to, int count) const noexcept { const int end = written(); for (int i = 0; i < count; ++i) to[i] = ring[size_t((end - count + i) & (size - 1))].load(std::memory_order_relaxed); }
private:
    std::array<std::atomic<float>, size> ring {};
    std::atomic<int> head { 0 };
};

struct BandParameters {
    juce::AudioParameterChoice *state, *type; juce::AudioParameterFloat *freq, *gain, *q; juce::AudioParameterChoice* slope;
    juce::AudioParameterFloat *range, *threshold, *ratio, *attack, *release;
    juce::AudioParameterChoice *when, *hears, *ears; juce::AudioParameterInt* group;
    bool used() const { return state->getIndex() > 0; }
    bool isOn() const { return state->getIndex() == 2; }
};

class DynEqProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    DynEqProcessor();
    ~DynEqProcessor() override;
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DynEQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &link; }

    // Message thread
    eq::Band band(int) const;
    void write(int, const eq::Band&);                        // every setting of a band, as one gesture each
    static void put(juce::RangedAudioParameter*, float);     // a value in the parameter's own units
    void edit(const juce::String& name, const std::function<void()>&); // one step in REAPER's undo
    int freeBand() const;
    int add(const eq::Band&);                                // which it became, or -1 if there's no room
    void remove(int);
    int selected = -1, spread = 12;                          // for the editor: a band, and dB from the middle to the top
    juce::String hear(int band, const juce::String& track);  // empty for this track. Returns what went wrong
    juce::String connect(const juce::String& track, int& input); // finds or makes a way to hear it, and keeps it until releaseUnused()
    void keep(int input) { kept = input; }                   // an input to hold on to with no band on it, or -1
    void releaseUnused();
    void refreshHost();
    void follow();                                           // keeps latency and linked bands up to date
    juce::String sourceName(int source) const { return source <= 0 ? juce::String("This track") : names[size_t(source - 1)]; }
    void listen(int band) { listening.store(band, std::memory_order_relaxed); }
    int listeningTo() const { return listening.load(std::memory_order_relaxed); }

    float level(int n) const noexcept { return levels[size_t(n)].load(std::memory_order_relaxed); }
    float moved(int n) const noexcept { return moves[size_t(n)].load(std::memory_order_relaxed); }
    double rate() const noexcept { return shownRate.load(std::memory_order_relaxed); }
    Tap before, after, other;
    std::atomic<int> otherInput { -1 };                      // which sidechain input the picture wants

    ReaperLink link;
    juce::AudioParameterBool* on; juce::AudioParameterFloat* output; juce::AudioParameterChoice* lookAhead;
    std::array<BandParameters, eq::maxBands> bands {};

private:
    void timerCallback() override { follow(); }
    void matchGroups();
    void updateLatency();
    template <class T> T* keepParameter(T* p) { addParameter(p); parameters.push_back(p); return p; }
    std::vector<juce::RangedAudioParameter*> parameters;     // those to save

    eq::Engine engine;
    std::array<std::atomic<float>, eq::maxBands> levels {}, moves {};
    std::atomic<int> listening { -1 };
    std::atomic<double> shownRate { 48000 };
    juce::CriticalSection sendLock;                          // the host may ask for the state from another thread
    std::array<juce::String, eq::maxInputs> ownSends, names; // the tracks whose sends we made
    int kept = -1, ticksUntilScan = 0;
    struct Shared { int group = 0; float freq = 0, q = 0; };
    std::array<Shared, eq::maxBands> shared;                 // as last seen, to notice changes
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DynEqProcessor)
};
