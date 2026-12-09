#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Core/Engine.h"
#include "ReaperMapping.h"

class CurveProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    CurveProcessor();
    ~CurveProcessor() override { stopTimer(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override { lastProcessTime.store(0,std::memory_order_relaxed); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "CurveShaper"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &mapping; }
    ReaperMapping mapping;
    juce::AudioProcessorValueTreeState state;
    cs::CurveExchange curves;
    std::atomic<float> displayPhase{0}, displayValue{1};
    std::atomic<bool> displayActive{false};
    static constexpr int waveformBins=512;
    float waveformPeak(int bin) const noexcept {
        return waveform[size_t(bin)].load(std::memory_order_relaxed);
    }
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    enum P { triggerP, playbackP, beatsP, rateP, depthP, offsetP, phaseP, smoothP, thresholdP, ccP, modeP, countP };
    std::array<std::atomic<float>*,countP> parameters{};
    float param(P id) const noexcept { return parameters[id]->load(std::memory_order_relaxed); }
    void timerCallback() override;
    cs::Curve audioCurve;
    unsigned curveRevision=0;
    cs::Engine engine;
    double rate=44100;
    int lastTriggerSelection=-1;
    juce::AudioParameterFloat* output=nullptr;
    std::atomic<juce::uint32> lastProcessTime{0};
    std::array<std::atomic<float>,waveformBins> waveform{};
    int captureBin=-1;
    float capturePeak=0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CurveProcessor)
};
