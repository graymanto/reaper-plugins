#pragma once
#include "../Core/Engine.h"
#include "ReaperHost.h"

// A macro knob. REAPER lists it as "Macro 1 - Brightness" once it has a name.
class MacroParameter final : public juce::AudioParameterFloat {
public:
    explicit MacroParameter(int index);
    juce::String getName(int maximumLength) const override;
    bool setTitle(const juce::String&); // true if it changed
private:
    const juce::String plain;
    juce::String title;
    juce::CriticalSection lock; // the host may ask from any thread
};

class RackProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    RackProcessor();
    ~RackProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Rack Manager"; }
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
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &host; }

    // Message thread. Read the sequence, copy it, change the copy, then hand it back.
    const rack::Sequence& sequence() const noexcept { return model; }
    unsigned revision() const noexcept { return changes; }
    // Shows an edit while the mouse is still down. Never touches links or undo.
    void preview(const rack::Sequence&);
    // Finishes an edit. Lanes that appeared, vanished or changed effect are linked or released.
    void apply(rack::Sequence next, const juce::String& name);
    void applyFrom(const rack::Sequence& before, rack::Sequence next, const juce::String& name);
    // Lanes and macro targets by output number; none for neither, all for every one.
    static constexpr int none = -2, all = -1;
    void reconnect(int lane, int target);
    // Moves this plugin and these effects into a new container, once the editor is out of the way.
    void buildRack(std::vector<std::string> guids) { rackToBuild = std::move(guids); }
    void undo();
    void redo();
    bool canUndo() const noexcept { return history.canUndo(); }
    bool canRedo() const noexcept { return history.canRedo(); }

    void refreshHost();
    ReaperHost::Link linkOf(int lane) const { return juce::isPositiveAndBelow(lane, int(links.size())) ? links[size_t(lane)] : ReaperHost::Link::released; }
    ReaperHost::Link targetLink(int output) const { return targetLinks[size_t(output)]; }
    ReaperHost host;
    juce::AudioParameterBool* enabled = nullptr;
    std::array<MacroParameter*, rack::maxMacros> macros {};
    bool showMacros = true; // saved with the project, but not an edit to undo

private:
    void timerCallback() override;
    void publish();
    void moveLinks(const rack::Sequence& from, rack::Sequence& to);
    void changeLinks(const rack::Sequence& from, rack::Sequence& to, const juce::String& name);
    void restOutputs();
    void restTargets();
    void adopt(const rack::Sequence&);
    std::array<float, rack::maxMacros> knobs() const;

    // Parameter order is saved in projects as link sources: outputs first, and only ever add at the end.
    std::array<juce::AudioParameterFloat*, rack::maxLanes> outputs {};
    std::array<juce::AudioParameterFloat*, rack::maxTargets> targetOutputs {};
    static constexpr int tagParameter = rack::maxLanes + 1;
    const juce::String tag = juce::Uuid().toString();

    juce::CriticalSection modelLock; // the host may ask for the state from another thread
    rack::Sequence model;
    unsigned changes = 0;
    rack::History<rack::Sequence> history;
    std::vector<ReaperHost::Link> links;
    std::array<ReaperHost::Link, rack::maxTargets> targetLinks {};
    int ticksUntilScan = 0;
    std::vector<std::string> rackToBuild;
    std::optional<rack::Sequence> replaced; // what a loaded state took the place of, until its links are checked

    std::unique_ptr<rack::Snapshot> scratch = std::make_unique<rack::Snapshot>(), playing = std::make_unique<rack::Snapshot>();
    std::unique_ptr<rack::SnapshotExchange> exchange = std::make_unique<rack::SnapshotExchange>();
    unsigned playingRevision = 0;
    rack::Engine engine;
    std::atomic<juce::uint32> lastProcessed { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RackProcessor)
};
