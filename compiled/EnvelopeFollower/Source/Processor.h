#pragma once
#include "../Core/Follower.h"
#include "../../Shared/ReaperLink.h"

class EnvelopeProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    EnvelopeProcessor();
    ~EnvelopeProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Envelope Follower"; }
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

    // Message thread. Read the targets, copy them, change the copy, then hand it back.
    const env::Targets& targets() const noexcept { return model; }
    unsigned revision() const noexcept { return changes; }
    void preview(const env::Targets&);                                  // while the mouse is still down
    void apply(const env::Targets& next, const juce::String& name);     // links and releases, as one step in REAPER's undo
    bool map(env::Targets&, const std::string& guid, int parameter);    // adds one to the copy
    void reconnect(int output);
    ReaperLink::State stateOf(int output) const { return states[size_t(output)]; }
    void refreshHost();
    juce::String listenTo(const juce::String& trackGuid); // empty for this track. Returns what went wrong
    juce::String sourceName() const { return source; }
    void fitRange();                                      // floor and ceiling from what was just heard

    float now() const noexcept { return shown.load(std::memory_order_relaxed); } // 0 to 1
    // The last few seconds, for the picture: the loudest sample and the envelope, in dB, for each column.
    static constexpr int columns = 1024, columnsPerSecond = 150;
    struct Column { float peak, level; };
    int written() const noexcept { return head.load(std::memory_order_acquire); }
    Column column(int n) const noexcept { const auto& c = history[size_t(n % columns)]; return { c[0].load(std::memory_order_relaxed), c[1].load(std::memory_order_relaxed) }; }

    ReaperLink link;
    juce::AudioParameterBool* on; juce::AudioParameterChoice* input; juce::AudioParameterChoice* mode;
    juce::AudioParameterFloat *lowCut, *highCut, *attack, *hold, *release, *floor, *ceiling;

private:
    void timerCallback() override;
    void adopt(const env::Targets&);
    void tellHost();
    void letGo();
    env::Targets leaving; // links to release after an undo, once their parameters are back at rest
    int leavingTicks = 0;
    void moveLinks(const env::Targets& from, const env::Targets& to);
    void setOutputs(double value);
    template <class T> T* add(T* p) { addParameter(p); parameters.push_back(p); return p; }
    static constexpr int tagParameter = env::maxTargets;
    // Parameter order is saved in projects as link sources: outputs first, and only ever add at the end.
    std::array<juce::AudioParameterFloat*, env::maxTargets> outputs {};
    std::vector<juce::RangedAudioParameter*> parameters; // those to save

    juce::CriticalSection modelLock; // the host may ask for the state from another thread
    env::Targets model;
    unsigned changes = 0;
    std::array<ReaperLink::State, env::maxTargets> states {};
    std::optional<env::Targets> replaced; // what a loaded state took the place of, until its links are checked
    juce::String source { "This track" }, ownSend; // the track whose send we made
    int ticksUntilScan = 0;

    struct Move { std::atomic<bool> used { false }; std::atomic<float> from { 0 }, to { 0 }, curve { 0 }; };
    std::array<Move, env::maxTargets> moves;
    env::Follower follower;
    std::array<std::array<std::atomic<float>, 2>, columns> history {};
    std::atomic<int> head { 0 };
    double columnPeak = 0;
    int inColumn = 0, columnSize = 320;
    std::atomic<float> shown { 0 };
    std::atomic<juce::uint32> lastProcessed { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EnvelopeProcessor)
};
