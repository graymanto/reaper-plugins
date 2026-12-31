#pragma once
#include "../Core/Engine.h"
#include "../../Shared/MidiItems.h"
#include "../../Shared/ProjectKey.h"

class RhythmProcessor final : public juce::AudioProcessor, private juce::VST3ClientExtensions {
public:
    RhythmProcessor();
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
    void setIHostApplication(Steinberg::FUnknown* context) override { key.setIHostApplication(context); items.connect(context); }

    // Message thread
    int chosen() const { return number->get() - 1; }
    const rhythm::Pattern& pattern() const { return patterns[size_t(chosen())]; }
    const rhythm::Pattern& pattern(int n) const { return patterns[size_t(n)]; }
    juce::String nameOf(int n) const { return names[size_t(n)]; }
    void show(const rhythm::Pattern&);                                      // while drawing. Follow with change()
    void change(const rhythm::Pattern&, const char* what, const std::optional<juce::String>& name = {});
    void rename(int n, const juce::String&);
    void choose(int);
    int changes() const { return changed; }                                 // goes up whenever a pattern or a name does
    void hear(bool now) { hearing = now; }                                    // holds a chord, to try patterns with
    bool isHearing() const { return hearing; }

    rhythm::Settings settings() const;
    std::pair<bool, juce::String> write();
    juce::File patternsFolder() const { return items.dataFolder("Grayman_RhythmPatterns"); } // empty outside REAPER
    std::optional<notes::Scale> projectKey() const { return key.read(); }

    int playingPattern() const { return shownPattern.load(std::memory_order_relaxed); }
    int playingStep() const { return shownStep.load(std::memory_order_relaxed); }   // or -1
    chords::Notes heldChord() const;                                                // the last one, if none is held now
    bool holding() const { return held.load(std::memory_order_relaxed); }

    // REAPER saves automation by parameter order, so only ever add at the end.
    juce::AudioParameterBool* on; juce::AudioParameterInt* number; juce::AudioParameterChoice* sound; juce::AudioParameterInt* strum; juce::AudioParameterInt* swing; juce::AudioParameterInt* human;
    juce::AudioParameterInt* bassOctave; juce::AudioParameterChoice* lasts; juce::AudioParameterChoice* start; juce::AudioParameterChoice* fillEvery; juce::AudioParameterChoice* fill;
    juce::AudioParameterChoice* keys; juce::AudioParameterChoice* channel;

private:
    void publish();
    void finishEdit(const char* what) { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); key.undoPoint(what); }
    template <class T> T* add(T* p) { addParameter(p); parameters.push_back(p); return p; }
    std::vector<juce::RangedAudioParameter*> parameters;
    ProjectKey key;
    MidiItems items { "Rhythm Patterns" };

    rhythm::Patterns patterns {};               // message thread
    std::array<juce::String, rhythm::patternCount> names;
    int changed = 0;
    juce::SpinLock lock;                        // guards shared, held only for a copy
    rhythm::Patterns shared {};
    std::atomic<int> version { 0 };
    std::atomic<bool> hearing { false }, stopAll { false }, held { false };
    std::atomic<std::uint64_t> chordLow { 0 }, chordHigh { 0 };

    rhythm::Patterns live {};                   // audio thread, as are the rest
    int liveVersion = -1;
    chords::Notes trying, last;
    int tryingChannel = 0;
    rhythm::Engine engine;
    std::vector<rhythm::Event> incoming;
    juce::MidiBuffer outgoing;
    std::atomic<int> shownPattern { 0 }, shownStep { -1 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RhythmProcessor)
};
