#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "MidiEvents.h"

// Lets a MIDI plugin put what it plays into the selected items of its own track. Message thread only.
struct ItemNotes {
    std::vector<ItemNote> notes;                                // muted notes are left out, and stay as they are
    double start = 0, end = 0;                                  // of the item, or of one loop
    bool loops = false;                                         // the item is longer than one loop
    std::function<double(double)> toQuarters, toTicks;          // the take's ticks, and quarter notes in the project
    struct Place { double tempo = 120, barStart = 0, barLength = 4; };
    std::function<Place(double quarters)> placeAt;
};
class MidiItems final {
public:
    explicit MidiItems(juce::String pluginName);
    ~MidiItems();
    void connect(Steinberg::FUnknown*);
    // change returns the new notes, or nothing to leave an item alone. They take the place of all its notes at once.
    // done runs inside the same undo step. failed: REAPER took none of them, and nothing was changed.
    enum class Result { done, notReaper, noItem, nothingToDo, failed };
    Result rewrite(const juce::String& undoName, const std::function<std::optional<std::vector<ItemNote>>(const ItemNotes&)>& change, const std::function<void()>& done);
    juce::File dataFolder(const juce::String& name) const;      // in REAPER's own Data folder. Empty outside REAPER
private:
    struct Api;
    std::unique_ptr<Api> api;
    const juce::String plugin;
};
