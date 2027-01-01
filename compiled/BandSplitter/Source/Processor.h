#pragma once
#include "../Core/Bands.h"
#include "../../Shared/Spectrum.h"
#include <juce_audio_processors/juce_audio_processors.h>

// Sends each band to channels of its own: 1 and 2, 3 and 4, 5 and 6, 7 and 8. Channels 9 to 12 tell the Band Joiner
// how loud each band should be. The Chain Editor sets up the channels, and then turns "Connected" on.
class SplitterProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    SplitterProcessor();
    ~SplitterProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Band Splitter"; }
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

    int bandCount() const { return count->getIndex() + 2; }
    bands::Splits splitsNow() const { return bands::tidy({ splits[0]->get(), splits[1]->get(), splits[2]->get() }, bandCount()); }
    std::array<bands::Mix, bands::maxBands> mix() const;
    static juce::String bandName(int band, int of);
    static juce::String hertz(double);
    double rate() const noexcept { return shownRate.load(std::memory_order_relaxed); }
    SoundTap heard;

    juce::AudioParameterChoice* count; std::array<juce::AudioParameterFloat*, bands::maxSplits> splits {}; juce::AudioParameterChoice* phase;
    struct Band { juce::AudioParameterFloat* level; juce::AudioParameterBool *mute, *solo; };
    std::array<Band, bands::maxBands> band {};
    juce::AudioParameterBool* connected;
private:
    static BusesProperties buses();
    void timerCallback() override { updateLatency(); }
    void updateLatency();
    template <class T> T* keep(T* p) { addParameter(p); parameters.push_back(p); return p; }
    std::vector<juce::RangedAudioParameter*> parameters;
    bands::Engine engine;
    std::atomic<int> linearDelay { 0 };
    std::atomic<double> shownRate { 48000 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SplitterProcessor)
};
