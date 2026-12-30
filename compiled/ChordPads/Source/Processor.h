#pragma once
#include "Host.h"

class PadProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    PadProcessor();
    ~PadProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Chord Pads"; }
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
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &host; }

    // Message thread
    int set() const { return setNumber->get() - 1; }
    const chords::Set& pads() const { return sets[size_t(set())]; }
    const chords::Set& pads(int n) const { return sets[size_t(n)]; }
    const chords::Pad& pad(int key) const { return pads()[size_t(key)]; }
    void change(int key, const chords::Pad&, const char* what = "Chord Pads: Change chord");
    void change(const chords::Set&, const char* what);
    juce::String setName(int n) const { return names[size_t(n)]; }
    void rename(int n, const juce::String&);
    void chooseSet(int);
    int changes() const { return changed; }     // goes up whenever a chord or a name does

    bool usesProjectKey() const { return source->getIndex() == 0; }
    std::optional<notes::Scale> projectKey() const { return unpack(sharedKey.load()); }
    std::optional<notes::Scale> key() const;    // the one that was chosen, if any
    notes::Scale workingKey() const;            // or else the one the chords seem to be in
    void setKey(const notes::Scale&);

    void hear(const chords::Pad&, int key = -1); // until hush()
    void hush() { wanted.fetch_add(1); hearing = false; }
    void learn(int key);                        // -1 to stop
    int learning() const { return learningKey.load(); }
    void update();                              // takes in the project's key, and a chord that was learned

    chords::Settings settings() const;
    std::pair<bool, juce::String> write();
    static juce::String toText(const chords::Set&);
    static chords::Set fromText(const juce::String&);

    int playing() const { return shownKey.load(std::memory_order_relaxed); } // the key whose chord sounds, or -1
    bool sounding(int pitch) const { return (lit[size_t(pitch / 64)].load(std::memory_order_relaxed) >> (pitch % 64) & 1) != 0; }

    // REAPER saves automation by parameter order, so only ever add at the end.
    juce::AudioParameterBool* on; juce::AudioParameterInt* setNumber; juce::AudioParameterInt* transpose; juce::AudioParameterBool* still; juce::AudioParameterInt* centre;
    juce::AudioParameterChoice* lasts; juce::AudioParameterChoice* others; juce::AudioParameterChoice* source; juce::AudioParameterChoice* root; juce::AudioParameterChoice* scale;
    int first = 36, selected = 36;              // what the window shows: a C, and the chosen key
    Host host;

private:
    void timerCallback() override { update(); }
    void useProjectKey();
    void publish();
    void finishEdit(const char* what) { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); host.key.undoPoint(what); }
    static unsigned pack(const std::optional<notes::Scale>& s) { return s ? unsigned(s->root) << 12 | s->mask : 0; }
    static std::optional<notes::Scale> unpack(unsigned v) { return v ? std::optional(notes::Scale { int(v >> 12), v & 0xfff }) : std::nullopt; }
    template <class T> T* add(T* p) { addParameter(p); parameters.push_back(p); return p; }
    std::vector<juce::RangedAudioParameter*> parameters;

    using Sets = std::array<chords::Set, chords::setCount>;
    Sets sets {};                       // message thread
    std::array<juce::String, chords::setCount> names;
    int changed = 0;
    bool untouched = true;              // still the chords a new one starts with
    juce::SpinLock lock;                // guards shared, audition and learned, each held only for a copy
    Sets shared {};
    chords::Notes audition, learned;
    int auditionKey = -1;
    std::atomic<int> version { 0 }, wanted { 0 }, learningKey { -1 };
    std::atomic<bool> hearing { false }, heardChord { false };

    Sets live {};                       // audio thread, as are the rest
    int liveVersion = -1, doneWanted = 0;
    bool wasLearning = false;
    chords::Notes gathering;
    int fingers = 0;
    chords::Engine engine;
    std::vector<chords::Event> incoming;
    juce::MidiBuffer outgoing;

    std::atomic<unsigned> sharedKey { 0 };
    std::atomic<int> shownKey { -1 };
    std::array<std::atomic<std::uint64_t>, 2> lit {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PadProcessor)
};
