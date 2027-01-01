#include "Host.h"
using namespace juce;

std::pair<bool, String> Host::write(const chords::Set& set, const chords::Settings& settings, const std::function<void()>& done) {
    int turned = 0;
    const auto result = items.rewrite("Chord Pads: Write chords", [&](const ItemNotes& item) -> std::optional<std::vector<ItemNote>> {
        std::vector<chords::Written> in; int here = 0;
        for (const auto& n : item.notes) { in.push_back({ n.start, n.end, n.channel, n.pitch, n.velocity }); here += set[size_t(n.pitch)].on(); }
        if (!here) return {};
        turned += here;
        std::vector<ItemNote> out;
        for (const auto& n : chords::write(std::move(in), set, settings, item.end)) out.push_back({ n.start, n.end, n.channel, n.pitch, n.velocity });
        return out;
    }, done);
    switch (result) {
        case MidiItems::Result::notReaper: return { false, "This needs REAPER" };
        case MidiItems::Result::noItem: return { false, "Select a MIDI item on this track first" };
        case MidiItems::Result::nothingToDo: return { false, "None of the notes in the selected item is on a key with a chord" };
        case MidiItems::Result::failed: return { false, "REAPER couldn't change this item, so nothing was written" };
        case MidiItems::Result::done: break;
    }
    return { true, String(turned) + (turned == 1 ? " chord" : " chords") + " written. Chords are off now, so they don't play twice." };
}
