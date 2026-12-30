#pragma once
#include "../Core/Engine.h"
#include "../../Shared/ProjectKey.h"

// What Chord Pads asks of REAPER, besides the project's key. Message thread only.
class Host final : public juce::VST3ClientExtensions {
public:
    Host();
    ~Host() override;
    void setIHostApplication(Steinberg::FUnknown*) override;
    // Puts the chords themselves into the selected MIDI items of this track. Switches the plugin off through done, inside the same undo step.
    // Returns what to tell the user, and whether it worked.
    std::pair<bool, juce::String> write(const chords::Set&, const chords::Settings&, const std::function<void()>& done);
    juce::File setsFolder() const; // empty outside REAPER
    ProjectKey key;
private:
    struct Api;
    std::unique_ptr<Api> api;
};
