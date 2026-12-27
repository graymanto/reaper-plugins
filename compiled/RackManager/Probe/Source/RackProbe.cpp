// RackProbe: a diagnostic VST3 for the Rack Manager timing question.
//
// It emits a tempo-synced on/off gate through the "Gate Out" parameter so a
// REAPER parameter link (plink) can drive another FX's :bypass or :wet. It can
// also replace its input with a quiet 1 kHz test tone so an offline render shows
// exactly when the linked FX switched. See ../README.md for the test procedure.
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cmath>

using namespace juce;

namespace {
enum Mode { audioThread, audioThreadLookahead, messageThread };
constexpr double divisionPpq[] = { 1.0, 0.5, 0.25, 0.125 };
constexpr float toneGain = 0.125f; // about -18 dBFS
constexpr double toneHz = 1000.0;
} // namespace

class RackProbe final : public AudioProcessor, private Timer {
public:
    RackProbe()
        : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo(), true)
                                          .withOutput("Output", AudioChannelSet::stereo(), true)) {
        // Gate Out comes first so it is parameter 0 for REAPER links.
        addParameter(gate = new AudioParameterFloat(ParameterID { "gate", 1 }, "Gate Out", 0.0f, 1.0f, 0.0f));
        addParameter(mode = new AudioParameterChoice(ParameterID { "mode", 1 }, "Emit mode",
            StringArray { "Audio thread", "Audio thread + 1 block lookahead", "Message thread (60 Hz)" }, audioThread));
        addParameter(division = new AudioParameterChoice(ParameterID { "division", 1 }, "Step length",
            StringArray { "1/4", "1/8", "1/16", "1/32" }, 2));
        addParameter(tone = new AudioParameterBool(ParameterID { "tone", 1 }, "Test tone", true));
        // The same gate, exposed in the two ways that ask a host not to automate it.
        // JUCE gives the first no kCanAutomate flag, and marks meter-category parameters kIsReadOnly.
        addParameter(gateHidden = new AudioParameterFloat(ParameterID { "gateNoAuto", 1 }, "Gate Out (not automatable)",
            NormalisableRange<float> { 0.0f, 1.0f }, 0.0f, AudioParameterFloatAttributes().withAutomatable(false)));
        addParameter(gateReadOnly = new AudioParameterFloat(ParameterID { "gateReadOnly", 1 }, "Gate Out (read only)",
            NormalisableRange<float> { 0.0f, 1.0f }, 0.0f,
            AudioParameterFloatAttributes().withCategory(AudioProcessorParameter::outputMeter)));
        // Only the chosen output moves, so each one's automation behaviour is seen on its own.
        addParameter(output = new AudioParameterChoice(ParameterID { "output", 1 }, "Active output",
            StringArray { "Gate Out", "Not automatable", "Read only" }, 0));
        startTimerHz(60);
    }

    ~RackProbe() override { stopTimer(); }

    void prepareToPlay(double sampleRate, int) override {
        rate = sampleRate > 0 ? sampleRate : 44100.0;
        tonePhase = 0;
        lastEmitted = -1;
    }
    void releaseResources() override {}

    bool isBusesLayoutSupported(const BusesLayout& layout) const override {
        const auto main = layout.getMainOutputChannelSet();
        return (main == AudioChannelSet::mono() || main == AudioChannelSet::stereo())
            && main == layout.getMainInputChannelSet();
    }

    void processBlock(AudioBuffer<float>& buffer, MidiBuffer&) override {
        ScopedNoDenormals noDenormals;
        const int samples = buffer.getNumSamples();
        double ppq = 0, bpm = 120;
        bool playing = false;
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition()) {
                if (auto v = pos->getBpm()) bpm = *v;
                if (auto v = pos->getPpqPosition()) { ppq = *v; playing = pos->getIsPlaying(); }
            }

        const auto emitMode = mode->getIndex();
        // With lookahead, publish the state the gate will have at the start of the next block,
        // which covers a host that applies output changes one block late.
        const double at = emitMode == audioThreadLookahead ? ppq + samples * bpm / (60.0 * rate) : ppq;
        const float value = playing ? gateAt(at) : 0.0f;

        if (emitMode == messageThread) {
            pending.store(value, std::memory_order_relaxed);
        } else if (value != lastEmitted) {
            // JUCE's VST3 wrapper turns audio-thread changes into IParameterChanges output
            // points (sample offset 0) at the end of this process() call.
            emit(value);
            lastEmitted = value;
        }

        if (tone->get()) {
            const double step = MathConstants<double>::twoPi * toneHz / rate;
            for (int i = 0; i < samples; ++i) {
                const auto s = toneGain * float(std::sin(tonePhase));
                tonePhase += step;
                if (tonePhase >= MathConstants<double>::twoPi) tonePhase -= MathConstants<double>::twoPi;
                for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.setSample(c, i, s);
            }
        }
    }

    AudioProcessorEditor* createEditor() override { return new GenericAudioProcessorEditor(*this); }
    bool hasEditor() const override { return true; }
    const String getName() const override { return "RackProbe"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}

    void getStateInformation(MemoryBlock& data) override {
        MemoryOutputStream out(data, false);
        out.writeInt(mode->getIndex());
        out.writeInt(division->getIndex());
        out.writeBool(tone->get());
        out.writeInt(output->getIndex());
    }
    void setStateInformation(const void* data, int size) override {
        MemoryInputStream in(data, size_t(size), false);
        if (size < 9) return;
        *mode = in.readInt();
        *division = in.readInt();
        *tone = in.readBool();
        if (size >= 13) *output = in.readInt();
    }

private:
    // On for even steps, off for odd steps, counted from project PPQ zero.
    float gateAt(double ppq) const {
        const auto length = divisionPpq[jlimit(0, 3, division->getIndex())];
        const auto index = (long long) std::floor(ppq / length + 1e-9);
        return (index & 1) == 0 ? 1.0f : 0.0f;
    }

    AudioParameterFloat* activeGate() const {
        const auto index = output->getIndex();
        return index == 1 ? gateHidden : index == 2 ? gateReadOnly : gate;
    }

    void emit(float value) {
        activeGate()->setValueNotifyingHost(value);
    }

    void timerCallback() override {
        if (mode->getIndex() != messageThread) return;
        const auto value = pending.load(std::memory_order_relaxed);
        if (value != activeGate()->get()) emit(value);
    }

    AudioParameterFloat* gate;
    AudioParameterFloat* gateHidden;
    AudioParameterFloat* gateReadOnly;
    AudioParameterChoice* mode;
    AudioParameterChoice* division;
    AudioParameterBool* tone;
    AudioParameterChoice* output;
    std::atomic<float> pending { 0.0f };
    double rate = 44100, tonePhase = 0;
    float lastEmitted = -1;
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RackProbe(); }
