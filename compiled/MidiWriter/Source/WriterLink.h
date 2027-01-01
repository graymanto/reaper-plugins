#pragma once
#include "../Core/Heard.h"
#include "../../Shared/ReaperChain.h"

// Runs the effects before this plugin over items, and writes what they make into REAPER. Message thread only.
// The original notes stay in the item, as a take of their own. So writing again starts from them, and Clear goes back to them.
class WriterLink final : public ReaperChain {
public:
    using ReaperChain::ReaperChain;

    struct Effect { int address = -1; juce::String guid, name; bool on = true, instrument = false, switchedOff = false; }; // switchedOff: by us
    std::vector<Effect> before() const;                     // the effects that the MIDI passes on its way here, in order

    void show(const Effect&) const;                         // its window

    enum class Place { item, track };
    struct Item {
        void* item = nullptr;                               // null for one that isn't made yet
        writer::Span span;
        double end = 0;                                     // later than the span if what was written rings out after it
        bool repeats = false, written = false;              // written: the notes we wrote are what plays
    };
    struct Target {
        std::vector<Item> items;
        writer::Span span;
        juce::String what, where;                           // such as "Bass" and "Bars 5 to 8"
        int others = 0;                                     // more MIDI items on this track, that weren't written
        bool anyWritten = false, allWritten = false;
        explicit operator bool() const { return !items.empty(); }
        bool same(const Target& t) const { return span == t.span && items.size() == t.items.size() && std::equal(items.begin(), items.end(), t.items.begin(), [](const Item& a, const Item& b) { return a.item == b.item && a.span == b.span; }); }
    };
    // The selected MIDI items on this track. Without any, the ones in the time selection, or a new item there. Without that, all of them.
    // heard: what was played last, for when there are no items at all.
    Target target(Place, std::optional<writer::Span> heard) const;
    writer::Part original(const Target&) const;             // the notes the effects are given
    writer::Part written(const Target&, Place) const;       // what we wrote
    juce::uint64 glance() const;                            // another number when something on the track may be different. Quick
    int changes() const;                                    // another number after any change to the project
    std::vector<double> bars(writer::Span, int& first) const;   // where they start

    struct Outcome { bool good = false; juce::String words; };
    // Plays the given task's MIDI to us, and returns what we heard.
    using Listen = std::function<std::vector<writer::Pass>(const std::function<void()>& task)>;
    Outcome work(const Target&, bool ring, const Listen&, std::vector<writer::Part>& out); // without writing anything. ring: also what sounds after the end
    // parts: what to write into each item, or null to work it out first.
    Outcome write(const Target&, Place, bool ring, const Listen&, const std::vector<writer::Part>* parts);
    Outcome clear(const Target&, Place);
    // Scripts/Grayman/Write_MIDI.lua asks through REAPER's ext state, by track.
    juce::String asked();                                   // what, if it's for this track. Nothing the next time
    void answer(const Outcome&) const;

private:
    struct Api; struct Visit; struct Mark;
    Api* api = nullptr;                                     // ReaperChain owns it
    std::unique_ptr<ReaperChain::Api> makeApi(Steinberg::FUnknown*) override;
    bool follow(const std::vector<int>& addresses, size_t depth, std::vector<Effect>&) const;
    bool holdsInstrument(int address) const;
    juce::StringArray switchedOff() const;
    void rememberOff(const juce::StringArray&) const;
    juce::String cannot() const;                            // why nothing can be done now, or nothing
    bool apply(const Target&, bool ring, const Listen*, std::vector<writer::Part>& out, juce::StringArray& sources) const;
    bool listenOnly(const Target&, bool ring, const Listen&, std::vector<writer::Part>& out) const;
    void* destination(bool make) const;                     // the track for Place::track
    std::vector<void*> onDestination(writer::Span) const;
};
