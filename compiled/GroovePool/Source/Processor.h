#pragma once
#include "../Core/Engine.h"
#include "Project.h"
#include <map>

class GrooveProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    GrooveProcessor();
    ~GrooveProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); held.clear(); line.clear(); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Groove Pool"; }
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
    const groove::Groove& groove() const { return model; }
    void setGroove(const groove::Groove&);              // changes every track that shares it
    void choose(const groove::Groove&, const juce::String& id = {});
    void finishEdit(const juce::String& what, bool changedShared = true);
    juce::String take(bool onlyChosen = true);          // from the selected item; returns what went wrong
    groove::Filter filter() const;                      // the notes it applies to
    void setFilter(const groove::Filter&);
    std::bitset<128> heard();                           // notes that came in since the last call
    void setGrid(int);
    void setLength(int);
    bool shared() const { return isShared; }
    void share(bool);
    void removeShared();                                // from the project; this track keeps a copy
    juce::String id() const { return sharedId; }
    void follow();                                      // looks for changes made on other tracks
    double place() const { return shownPlace.load(std::memory_order_relaxed); } // in steps of the groove, -1 when stopped
    double tempoNow() const { return juce::jmax(1.0, tempo.load(std::memory_order_relaxed)); }
    double lookAhead() const { return getSampleRate() > 0 ? getLatencySamples() / getSampleRate() : 0; } // seconds

    // REAPER saves automation by parameter order, so only ever add at the end.
    juce::AudioParameterBool* on; juce::AudioParameterInt* timing; juce::AudioParameterInt* velocity; juce::AudioParameterInt* quantize; juce::AudioParameterInt* random;
    const std::vector<juce::RangedAudioParameter*>& all() const { return parameters; }
    Project project;

private:
    void timerCallback() override { follow(); updateLookAhead(playing.load(std::memory_order_relaxed)); }
    void adopt(const groove::Groove&);
    void updateLookAhead(bool onlyLonger);
    groove::Settings amounts() const;
    template <class T> T* add(T* p) { addParameter(p); parameters.push_back(p); return p; }
    std::vector<juce::RangedAudioParameter*> parameters;

    groove::Groove model;               // message thread
    juce::String sharedId;
    bool isShared = false;
    // REAPER's undo leaves the pool alone, so an undo that changes how many shared edits were made here changes it too.
    // REAPER's own copy of this plugin's state may be older than edits made on other tracks, hence the history.
    struct Edit { juce::String id; groove::Groove before, after; };
    std::map<int, Edit> history;
    std::optional<groove::Groove> beforeEdit;
    int sharedEdits = 0;
    void count(const juce::String& id);
    bool hadState = false, restore = false;
    Project::Source taken;              // so another grid can be tried on the same item
    juce::String takenId;

    juce::SpinLock shapeLock;           // held only for a small copy
    groove::Shape nextShape;
    groove::Settings settings;          // audio thread
    groove::Engine engine;
    std::vector<groove::Event> incoming;
    juce::MidiBuffer outgoing, held, later;
    juce::AudioBuffer<float> line;      // audio waits as long as the notes do
    int writeAt = 0;
    std::array<std::atomic<std::uint64_t>, 2> chosen {}, played {};
    std::atomic<int> channel { 0 };
    std::atomic<int> ahead { 0 };
    std::atomic<double> tempo { 120 }, shownPlace { -1 };
    std::atomic<bool> playing { false };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GrooveProcessor)
};
