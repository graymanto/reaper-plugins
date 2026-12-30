#pragma once
#include "Scale.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>

// The key every plugin in a REAPER project shares, kept in the project file. Message thread only.
class ProjectKey final : public juce::VST3ClientExtensions {
public:
    ProjectKey();
    ~ProjectKey() override;
    void setIHostApplication(Steinberg::FUnknown*) override;
    bool connected() const;
    std::optional<notes::Scale> read() const; // empty if the project has no key
    void write(const notes::Scale&);
    void undoPoint(const char* what) const;
private:
    struct Api;
    std::unique_ptr<Api> api;
};
