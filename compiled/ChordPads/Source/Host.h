#pragma once
#include "../Core/Engine.h"
#include "../../Shared/MidiItems.h"
#include "../../Shared/ProjectKey.h"

// What Chord Pads asks of REAPER. Message thread only.
class Host final : public juce::VST3ClientExtensions {
public:
    void setIHostApplication(Steinberg::FUnknown* context) override { key.setIHostApplication(context); items.connect(context); }
    // Puts the chords themselves into the selected MIDI items of this track. Switches the plugin off through done, inside the same undo step.
    // Returns what to tell the user, and whether it worked.
    std::pair<bool, juce::String> write(const chords::Set&, const chords::Settings&, const std::function<void()>& done);
    juce::File setsFolder() const { return items.dataFolder("Grayman_ChordSets"); } // empty outside REAPER
    ProjectKey key;
private:
    MidiItems items { "Chord Pads" };
};
