#pragma once
#include "../Core/Engine.h"
#include "ReaperHost.h"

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
    void reconnect(int output); // every lane if output is -1
    void undo();
    void redo();
    bool canUndo() const noexcept { return history.canUndo(); }
    bool canRedo() const noexcept { return history.canRedo(); }

    void refreshHost();
    ReaperHost::Link linkOf(int lane) const { return juce::isPositiveAndBelow(lane, int(links.size())) ? links[size_t(lane)] : ReaperHost::Link::released; }
    ReaperHost host;
    juce::AudioParameterBool* enabled = nullptr;

private:
    void timerCallback() override;
    void publish();
    void changeLinks(const rack::Sequence& from, rack::Sequence& to, const juce::String& name);
    void restOutputs();

    // Parameter order is saved in projects as link sources: outputs first, and only ever add at the end.
    std::array<juce::AudioParameterFloat*, rack::maxLanes> outputs {};
    static constexpr int tagParameter = rack::maxLanes + 1;
    const juce::String tag = juce::Uuid().toString();

    juce::CriticalSection modelLock; // the host may ask for the state from another thread
    rack::Sequence model;
    unsigned changes = 0;
    rack::History<rack::Sequence> history;
    std::vector<ReaperHost::Link> links;
    int ticksUntilScan = 0;

    std::unique_ptr<rack::Snapshot> scratch = std::make_unique<rack::Snapshot>(), playing = std::make_unique<rack::Snapshot>();
    std::unique_ptr<rack::SnapshotExchange> exchange = std::make_unique<rack::SnapshotExchange>();
    unsigned playingRevision = 0;
    rack::Engine engine;
    std::atomic<juce::uint32> lastProcessed { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RackProcessor)
};
