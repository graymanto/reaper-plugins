#pragma once
#include "ReaperLink.h"

// Keeps REAPER's parameter links in step with a plugin's own list of the parameters it moves, through edits,
// undo and copied tracks. Message thread only.
struct Linked { // one parameter, and which plugin output moves it
    int output = 0;
    std::string guid; // the effect
    int param = -1;
    double rest = 0;  // where the parameter goes when it's let go
};
class LinkSet {
public:
    using List = std::vector<Linked>;
    // first is the number of the plugin parameter that output 0 is.
    LinkSet(ReaperLink& l, int outputs, std::function<void(int output, float value)> set, int firstParameter = 0) : link(l), setOutput(std::move(set)), first(firstParameter), states(size_t(outputs), ReaperLink::State::lost) {}

    // Lets go of what only `from` has and links what only `to` has. adopt() runs in between, and must give the
    // outputs their new values, or the parameters would jump when they're linked. Needs a recent scan.
    template <class Adopt> void move(const List& from, const List& to, Adopt&& adopt) {
        for (const auto& t : from) if (!has(to, t)) link.release(t.guid, t.param, first + t.output, t.rest);
        adopt();
        for (const auto& t : to) if (!has(from, t)) attach(t);
    }

    void attach(const Linked& t) { link.attach(t.guid, t.param, first + t.output); }

    // On a normal chain REAPER's undo restores the links along with the plugin's state. In a container it restores
    // only the state, so this removes the links that no longer belong and adds the missing ones.
    template <class Adopt> void restored(const List& before, const List& now, int ticks, Adopt&& adopt) {
        // Changing a parameter here would add an undo step and lose the redo ones. So a link that has to go first
        // carries its parameter back to rest, and is released by letGo() once it's there.
        leaving.clear(); ticksLeft = ticks;
        List kept;
        for (const auto& t : before) if (uses(now, t.output)) kept.push_back(t); else { leaving.push_back(t); setOutput(t.output, float(t.rest)); }
        move(kept, now, adopt);
    }
    // Call from the plugin's timer.
    void letGo(const List& now) {
        if (leaving.empty()) return;
        const bool late = --ticksLeft <= 0;
        if (!link.scan()) return;
        std::erase_if(leaving, [&](const auto& t) {
            if (uses(now, t.output)) return true; // back in use
            if (!late && std::abs(link.value(t.guid, t.param) - t.rest) > 1e-4) return false;
            link.release(t.guid, t.param, first + t.output, t.rest);
            return true;
        });
    }
    // Reads how each link is. Call after a scan; without one they all count as lost.
    void check(const List& now) {
        std::fill(states.begin(), states.end(), ReaperLink::State::lost);
        for (const auto& t : now) states[size_t(t.output)] = link.stateOf(t.guid, t.param, first + t.output);
    }
    // The effect's id now, which is a new one after its track was copied.
    std::string whereabouts(const Linked& t) const {
        if (link.find(t.guid)) return t.guid;
        const auto id = link.linkedTo(t.param, first + t.output);
        return id.empty() ? t.guid : id;
    }
    ReaperLink::State stateOf(int output) const { return states[size_t(output)]; }

private:
    static bool has(const List& list, const Linked& t) { return std::any_of(list.begin(), list.end(), [&](const auto& o) { return o.output == t.output && o.guid == t.guid && o.param == t.param; }); }
    static bool uses(const List& list, int output) { return std::any_of(list.begin(), list.end(), [&](const auto& o) { return o.output == output; }); }
    ReaperLink& link;
    std::function<void(int, float)> setOutput;
    const int first;
    std::vector<ReaperLink::State> states;
    List leaving;
    int ticksLeft = 0;
};
