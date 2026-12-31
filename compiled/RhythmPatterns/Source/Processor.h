#pragma once
#include "../Core/Engine.h"
#include "../../Shared/MidiItems.h"
#include "../../Shared/ProjectSong.h"

class RhythmProcessor final : public juce::AudioProcessor, private juce::VST3ClientExtensions, private juce::Timer {
public:
    RhythmProcessor();
    ~RhythmProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void reset() override { stopAll = true; }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Rhythm Patterns"; }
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
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }
    void setIHostApplication(Steinberg::FUnknown* context) override { song.connect(context); items.connect(context); }

    // Message thread
    int chosen() const { return number->get() - 1; }
    bool isLine() const { return mode->getIndex() == 0; }                     // one note, or else chords. Each has its own eight patterns
    const rhythm::Pattern& pattern() const { return pattern(chosen()); }
    const rhythm::Pattern& pattern(int n) const { return banks[size_t(isLine())].patterns[size_t(n)]; }
    juce::String nameOf(int n) const { return banks[size_t(isLine())].names[size_t(n)]; }
    void show(const rhythm::Pattern&);                                      // while drawing. Follow with change()
    void change(const rhythm::Pattern&, const char* what, const std::optional<juce::String>& name = {});
    void rename(int n, const juce::String&);
    void choose(int);
    int changes() const { return changed * 2 + isLine(); }                  // another number whenever the patterns or their names are different
    void hear(bool now) { hearing = now; }                                    // holds a chord, to try patterns with
    bool isHearing() const { return hearing; }

    rhythm::Settings settings() const;
    std::pair<bool, juce::String> write();
    juce::File patternsFolder() const { const auto f = items.dataFolder("Grayman_RhythmPatterns"); return f == juce::File() || !isLine() ? f : f.getChildFile("One note"); } // empty outside REAPER
    std::optional<notes::Scale> projectKey() const { return song.key(); }             // here in the song
    bool followsTrack() const { return from->getIndex() == 1; }                        // the Chords track, and not what is played
    bool hasChords() const { return !song.song().chords.empty(); }

    int playingPattern() const { return shownPattern.load(std::memory_order_relaxed); }
    int playingStep() const { return shownStep.load(std::memory_order_relaxed); }   // or -1
    chords::Notes heldChord() const;                                                // the last one, if none is held now
    rhythm::Lead lead() const { if (const auto n = waiting(true); n.count) return { *n.begin(), 0 }; const int v = shownLead.load(std::memory_order_relaxed); return v < 0 ? rhythm::Lead {} : rhythm::Lead { v & 127, unsigned(v) >> 8 }; } // the note a line follows, or followed last
    bool holding() const { return held.load(std::memory_order_relaxed); }

    // REAPER saves automation by parameter order, so only ever add at the end.
    juce::AudioParameterBool* on; juce::AudioParameterInt* number; juce::AudioParameterChoice* sound; juce::AudioParameterInt* strum; juce::AudioParameterInt* swing; juce::AudioParameterInt* human;
    juce::AudioParameterInt* bassOctave; juce::AudioParameterChoice* lasts; juce::AudioParameterChoice* start; juce::AudioParameterChoice* fillEvery; juce::AudioParameterChoice* fill;
    juce::AudioParameterChoice* keys; juce::AudioParameterChoice* channel;
    juce::AudioParameterChoice* mode; juce::AudioParameterInt* noteLength; juce::AudioParameterChoice* steps;
    juce::AudioParameterChoice* from;

private:
    struct Bank { rhythm::Patterns patterns {}; std::array<juce::String, rhythm::patternCount> names; };
    // Stopped, and following the Chords track: the chord at the edit cursor, which is the next to play.
    chords::Notes waiting(bool line) const { return followsTrack() && !holding() && !moving.load(std::memory_order_relaxed) ? notesOf(song.chord(), line) : chords::Notes {}; }
    std::atomic<bool> moving { false };
    static chords::Notes notesOf(const std::optional<song::Chord>& c, bool line) { return !c ? chords::Notes {} : line ? song::lineOf(*c) : song::handsOf(*c); }
    void timerCallback() override { song.poll(); }
    void publish();
    void finishEdit(const char* what) { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); song.project.undoPoint(what); }
    template <class T> T* add(T* p) { addParameter(p); parameters.push_back(p); return p; }
    std::vector<juce::RangedAudioParameter*> parameters;
    ProjectSong song;
    MidiItems items { "Rhythm Patterns" };

    std::array<Bank, 2> banks;                  // message thread. Chords, then one note
    int changed = 0;
    juce::SpinLock lock;                        // guards shared, held only for a copy
    std::array<rhythm::Patterns, 2> shared {};
    std::atomic<int> version { 0 };
    std::atomic<bool> hearing { false }, stopAll { false }, held { false };
    std::atomic<std::uint64_t> chordLow { 0 }, chordHigh { 0 };
    std::atomic<int> shownLead { -1 };

    std::array<rhythm::Patterns, 2> live {};                   // audio thread, as are the rest
    int liveVersion = -1;
    chords::Notes trying;
    std::array<chords::Notes, 2> last;          // played in each mode
    int tryingChannel = 0;
    bool tryingLine = false;
    std::optional<song::Chord> given;           // by the Chords track
    chords::Notes givenNotes;
    double givenFrom = -1, perSecond = 48000;
    bool givenLine = false, wasGiving = false;
    rhythm::Engine engine;
    std::vector<rhythm::Event> incoming, part;
    juce::MidiBuffer outgoing;
    std::atomic<int> shownPattern { 0 }, shownStep { -1 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RhythmProcessor)
};
