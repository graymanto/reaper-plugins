#pragma once
#include "WriterLink.h"

class WriterProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    WriterProcessor();
    ~WriterProcessor() override { stopTimer(); }
    void prepareToPlay(double rate, int) override { perSecond = std::max(1.0, rate); }
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout& l) const override { return l.getMainInputChannelSet() == l.getMainOutputChannelSet(); }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MIDI Writer"; }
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

    // Message thread
    enum class Shows { nothing, original, played, preview, old, written }; // old: a preview from before something changed
    struct View {
        bool inReaper = false;
        WriterLink::Target target;
        std::vector<WriterLink::Effect> effects;
        Shows shows = Shows::nothing;
        writer::Part original, notes;                       // what goes in, and what comes out
        std::vector<writer::Span> missing;                  // never played
        std::vector<double> bars; int firstBar = 1;
        bool operator==(const View&) const = delete;
    };
    const View& view() const { return now; }
    int viewNumber() const { return views; }                // another one whenever the view is different
    void look();                                            // brings the view up to date. A few times a second is enough
    WriterLink::Outcome preview();
    WriterLink::Outcome write();
    WriterLink::Outcome clear();
    bool asPlayed() const { return source->getIndex() == 1; }
    WriterLink::Place where() const { return WriterLink::Place(place->getIndex()); }
    double beat() const { return shownBeat.load(std::memory_order_relaxed); } // where the song is, or less than 0 while it's stopped

    std::optional<WriterLink::Outcome> askedFor;            // what came of the last request from the action Write_MIDI.lua, for the window to show

    WriterLink link;
    juce::AudioParameterChoice* source; juce::AudioParameterChoice* place; juce::AudioParameterBool* ring;
    void showForTest(View v) { now = std::move(v); ++views; testing = true; }
    std::vector<writer::Pass> listen(const std::function<void()>& task); // what reaches us while the task has REAPER run the effects

private:
    void timerCallback() override;
    void send(const writer::Message&);
    void gatherHeard();
    void answer();                                          // does what the action asks for
    int untilAsked = 0;
    template <class T> T* add(T* p) { addParameter(p); parameters.push_back(p); return p; }
    std::vector<juce::RangedAudioParameter*> parameters;    // those to save
    std::optional<writer::Span> lastPlayed() const;

    View now; int views = 0; juce::uint64 seen = 0; bool testing = false;
    writer::Heard heard; int heardNumber = 0, seenHeard = -1;
    struct Preview { WriterLink::Target target; std::vector<writer::Part> parts; int changes = -1; WriterLink::Place place {}; bool ring = false; };
    std::optional<Preview> last;
    bool isFresh() const { return last && last->changes == link.changes() && last->ring == ring->get(); }

    // From the audio thread. While REAPER runs the effects offline, messages go to a list, because nothing empties the queue then.
    static constexpr int room = 1 << 15;
    juce::AbstractFifo queue { room };
    std::vector<writer::Message> messages { size_t(room) };
    bool lost = false;                                      // the queue was full, so a stretch is missing
    bool wasPlaying = false;
    std::atomic<bool> listening { false };
    juce::SpinLock offlineLock;
    std::vector<writer::Message> offline;
    double perSecond = 48000;
    std::atomic<double> shownBeat { -1 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WriterProcessor)
};
