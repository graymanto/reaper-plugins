#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>

class ReaperMapping final : public juce::VST3ClientExtensions {
public:
    ~ReaperMapping() override;
    void setIHostApplication(Steinberg::FUnknown*) override;
    bool available() const;
    bool hasTarget() const;
    juce::String targetName() const;
    void beginLearn();
    bool pollLearn();
    bool mapLastTouched();
    void clear();
    bool beginRangeCapture();
    bool captureRangeEndpoint(bool atMaximum);
    bool endRangeCapture(bool apply);
    std::optional<std::array<double,2>> pendingRange() const;
    void update(float);
    void save(juce::ValueTree&) const;
    void restore(const juce::ValueTree&);

private:
    struct Api;
    struct Target {
        juce::String track, fx, parameter, name;
        std::array<double,2> range{0,1};
        bool operator==(const Target&) const = default;
        bool sameParameter(const Target& other) const {
            return track==other.track && fx==other.fx && parameter==other.parameter;
        }
        bool valid() const { return track.isNotEmpty() && fx.isNotEmpty() && parameter.isNotEmpty(); }
    };
    struct Touch {
        Target target;
        double value=0;
    };
    Touch lastTouched() const;
    void setTarget(Target);
    std::shared_ptr<Api> host() const;
    mutable juce::CriticalSection lock;
    std::shared_ptr<Api> api;
    Target target;
    Touch initialTouch;
    std::optional<std::array<double,2>> capturedRange;
    double lastOutput=-1;
};
