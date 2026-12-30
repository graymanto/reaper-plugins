#pragma once
#include "../Core/Engine.h"
#include "../../Shared/LinkSet.h"
#include <optional>

class HubProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    HubProcessor();
    ~HubProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "ModHub"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &link; }

    // Message thread. Read the model, copy it, change the copy, then hand it back.
    const hub::Hub& model() const noexcept { return kept; }
    unsigned revision() const noexcept { return changes; }
    void preview(const hub::Hub&);                              // while the mouse is still down
    void apply(const hub::Hub& next, const juce::String& name); // links and releases, as one step in REAPER's undo
    bool map(hub::Hub&, int scene, int slot, bool second, const std::string& guid, int parameter); // adds a route to the copy
    std::pair<double, double> firstRange(const hub::Target&) const; // a safe one to start with
    void reconnect(int output);
    ReaperLink::State stateOf(int output) const { return links.stateOf(output); }
    void refreshHost();
    juce::String listenTo(int scene, int slot, const juce::String& trackGuid); // empty for this track. Returns what went wrong
    juce::String heardFrom() const { return source; }           // the tracks sent to the sidechain

    int openScene() const noexcept { return kept.nearest(double(scene->get()) - 1); } // the one to edit
    void playScene(double position);                            // 1 to 16

    // What is playing, for the pictures. Any thread.
    struct Moment { float value = 0, second = 0, weight = 0, phase = 0, level = -100; };
    static constexpr int columns = 512, columnsPerSecond = 60;
    Moment now(int slot) const noexcept { return column(slot, written() - 1); }
    int firstColumn(int slot) const noexcept { return began[size_t(slot)]; } // since this slot has had its present type
    bool isLive(int slot) const noexcept { return written() > firstColumn(slot); } // false until it has run, as when REAPER is idle
    int written() const noexcept { return head.load(std::memory_order_acquire); }
    Moment column(int slot, int n) const noexcept;
    float mixOf(int number) const noexcept { return shares[size_t(number)].load(std::memory_order_relaxed); }
    float outputValue(int output) const { return outputs[size_t(output)]->get(); }
    double beats() const noexcept { return songBeats.load(std::memory_order_relaxed); }
    bool playing() const noexcept { return songPlaying.load(std::memory_order_relaxed); }
    int lastController() const noexcept { return heardController.load(std::memory_order_relaxed); }
    std::pair<int, int> meter() const noexcept { return { numerator.load(), denominator.load() }; }

    int selected = 0; // the slot shown in the editor, kept while the window is closed
    ReaperLink link;
    juce::AudioParameterBool* on;
    juce::AudioParameterFloat* scene;
    std::array<juce::AudioParameterFloat*, hub::maxModulators> knobs {}, seconds {};

private:
    void timerCallback() override;
    void adopt(const hub::Hub&);
    void tellHost() { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); } // REAPER only asks for our state after this
    void rest();
    static LinkSet::List linked(const hub::Hub&);
    template <class T> T* add(T* p) { addParameter(p); parameters.push_back(p); return p; }

    std::array<juce::AudioParameterFloat*, hub::maxTargets> outputs {};
    std::vector<juce::RangedAudioParameter*> parameters; // those to save
    juce::CriticalSection modelLock; // the host may ask for the state from another thread
    hub::Hub kept;
    unsigned changes = 0;
    LinkSet links;
    std::optional<hub::Hub> replaced; // what a loaded state took the place of, until its links are checked
    juce::String source, ownSend;     // the track whose send we made
    int ticksUntilScan = 0;

    hub::Engine engine;
    std::array<hub::Event, 1024> events;
    std::array<std::atomic<bool>, hub::maxTargets> used {};
    void noteTypes();
    std::atomic<int> blocksToNudge { 0 };
    std::array<int, hub::maxModulators> began {}, types {};
    std::array<std::array<std::array<std::atomic<float>, 5>, columns>, hub::maxModulators> history {};
    std::array<std::atomic<float>, hub::maxScenes> shares {};
    std::atomic<int> head { 0 }, heardController { -1 }, shownScene { 0 }, numerator { 4 }, denominator { 4 };
    std::atomic<bool> songPlaying { false }, scenesFromMidi { true };
    std::atomic<double> songBeats { 0 };
    std::atomic<juce::uint32> lastProcessed { 0 };
    double sinceColumn = 0, rate = 44100;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HubProcessor)
};
