#pragma once
#include "../Core/Chain.h"
#include "../../Shared/ProjectKey.h"

class NoteProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    NoteProcessor();
    ~NoteProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override { chain.reset(); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Note FX"; }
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
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &project; }

    // Message thread
    notes::Pattern pattern() const;
    void setPattern(const notes::Pattern&);     // while the mouse is down
    void finishEdit() {
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); // or REAPER sees nothing to undo
        project.undoPoint("Note FX: Edit steps"); // without this, REAPER merges more of the edits made close together
    }
    bool usesProjectKey() const { return source->getIndex() == 0; }
    std::optional<notes::Scale> projectKey() const { return unpack(sharedKey.load()); }
    std::optional<notes::Scale> key() const;    // the one in use, if there is one
    void setKey(const notes::Scale&);           // for the project, or just here
    int step() const { return shownStep.load(std::memory_order_relaxed); }
    bool sounding(int pitch) const { return (lit[size_t(pitch / 64)].load(std::memory_order_relaxed) >> (pitch % 64) & 1) != 0; }

    // REAPER saves automation by parameter order, so only ever add at the end.
    juce::AudioParameterBool* arp; juce::AudioParameterChoice* order; juce::AudioParameterChoice* rate; juce::AudioParameterInt* steps;
    juce::AudioParameterInt* octaves; juce::AudioParameterInt* swing; juce::AudioParameterInt* gate;
    juce::AudioParameterChoice* start; juce::AudioParameterBool* latch;
    juce::AudioParameterBool* snap; juce::AudioParameterChoice* source; juce::AudioParameterChoice* root; juce::AudioParameterChoice* scale; juce::AudioParameterChoice* how;
    juce::AudioParameterBool* chance; juce::AudioParameterInt* odds; juce::AudioParameterChoice* who; juce::AudioParameterInt* bars; juce::AudioParameterInt* vary;
    juce::AudioParameterBool* chord; juce::AudioParameterChoice* chordSteps; std::array<juce::AudioParameterInt*, notes::maxVoices> voices; juce::AudioParameterInt* invert; juce::AudioParameterInt* added;
    juce::AudioParameterBool* strum; juce::AudioParameterChoice* way; juce::AudioParameterInt* gap; juce::AudioParameterInt* fade;
    juce::AudioParameterBool* echo; juce::AudioParameterChoice* echoTime; juce::AudioParameterInt* echoes; juce::AudioParameterInt* keep; juce::AudioParameterInt* echoShift;
    const std::vector<juce::RangedAudioParameter*>& all() const { return parameters; }
    unsigned barsOn() const { return playedBars.load(std::memory_order_relaxed); } // bit n: notes play in bar n
    void setBarsOn(unsigned b) { playedBars.store(b & 0xff, std::memory_order_relaxed); }
    int bar() const { return shownBar.load(std::memory_order_relaxed); }           // of the chance pattern, -1 when stopped
    std::atomic<int> page { 2 };        // the module the window shows
    ProjectKey project;

private:
    void timerCallback() override;
    static unsigned pack(const std::optional<notes::Scale>& s) { return s ? unsigned(s->root) << 12 | s->mask : 0; }
    static std::optional<notes::Scale> unpack(unsigned v) { return v ? std::optional(notes::Scale { int(v >> 12), v & 0xfff }) : std::nullopt; }
    template <class T> T* add(T* p) { addParameter(p); parameters.push_back(p); return p; }
    std::vector<juce::RangedAudioParameter*> parameters;

    mutable juce::SpinLock patternLock; // held only for a small copy
    notes::Pattern model;
    notes::ChainSettings settings;      // audio thread
    notes::Chain chain;
    std::atomic<unsigned> playedBars { 0xff };
    std::atomic<int> shownBar { -1 };
    std::atomic<unsigned> sharedKey { 0 };
    std::atomic<int> shownStep { -1 };
    std::array<std::atomic<std::uint64_t>, 2> lit {};
    std::vector<notes::Event> incoming;
    juce::MidiBuffer outgoing;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NoteProcessor)
};
