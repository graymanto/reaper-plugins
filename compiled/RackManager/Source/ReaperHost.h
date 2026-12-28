#pragma once
#include "../Core/Sequence.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_graphics/juce_graphics.h>
#include <map>

// Everything that talks to REAPER. Use it from the message thread only.
//
// Lanes are driven by REAPER parameter links from this plugin's output parameters, so the
// link itself records which effect belongs to which lane, and it survives reordering.
class ReaperHost final : public juce::VST3ClientExtensions {
public:
    struct Fx {
        int address = -1, index = -1; // address is REAPER's id for API calls; index is the place in this chain
        juce::String guid, name, kind;
        bool self = false, rack = false, instrument = false, enabled = true;
    };
    enum class Link { ok, late, released, missing, conflict, lost };
    struct Transport {
        bool valid = false, playing = false;
        double quarters = 0, bpm = 120;
        int numerator = 4, denominator = 4;
        juce::String position;
    };

    ReaperHost();
    ~ReaperHost() override;
    void setIHostApplication(Steinberg::FUnknown*) override;

    // Finds this instance by the tag shown by its Instance parameter, then lists its chain.
    // False if it isn't in a normal track FX chain or a container within one.
    bool scan(const juce::String& tag, int tagParameter);
    void searchAgain() noexcept { searchWait = searches = 0; }
    bool connected() const noexcept { return selfIndex >= 0; }
    const std::vector<Fx>& chain() const noexcept { return effects; }
    const Fx* find(const std::string& guid) const;
    juce::String trackName() const;
    Transport transport() const;

    // These need a recent scan().
    bool attach(rack::Lane&);              // records the effect's own state in the lane, then links it
    void release(const rack::Lane&);       // unlinks it and puts the effect back as it was
    Link linkOf(const rack::Lane&) const;
    bool adoptLinked(rack::Lane&) const;   // after a duplicated track: follow our link to the effect's new id
    void keepWetRange(rack::Lane&);        // the user moved the effect's wet knob while it was linked
    void setWetLevel(const rack::Lane&, double level); // the effect's own knob does nothing while linked

    // The same for macro targets. Releasing one leaves the parameter at its present value.
    struct Parameter { int index = -1; juce::String name; bool taken = false; }; // taken: already automated or modulated
    std::vector<Parameter> parameters(const Fx&) const;
    juce::String parameterName(const std::string& guid, int parameter) const;
    bool attach(rack::Target&);
    void release(const rack::Target&);
    Link linkOf(const rack::Target&) const;
    bool adoptLinked(rack::Target&) const;
    double value(const std::string& guid, int parameter) const; // normalized, -1 if the effect is missing
    juce::String describe(const rack::Target&, double value) const; // such as "440 Hz"
    // The parameter the user last moved, if it belongs to an effect in this chain.
    struct Touched { std::string guid; int parameter = -1; bool operator==(const Touched&) const = default; };
    Touched lastTouched() const;

    bool isOn(const rack::Lane&) const;
    void open(const std::string& guid) const;

    // Moves this plugin and the given effects into a new container, as one undo step. REAPER keeps
    // the links, ids and values. Never call this from the editor: REAPER may close its window.
    bool nested() const noexcept { return selfIndex >= 0 && effects[size_t(selfIndex)].address >= insideContainer; }
    bool buildRack(const std::vector<std::string>& guids);

    // A saved rack is an ordinary REAPER FX chain file, so REAPER can load it anywhere, links included.
    juce::File racksFolder() const;
    juce::String rackName() const; // empty until the container has a name of its own
    juce::String saveRack(const juce::String& name); // returns what went wrong, if anything
    bool addRack(const juce::File&); // after this one, on the track. Not from the editor either

    // Parallel chains. Releasing one leaves it at its present level.
    bool attach(rack::Chain&);
    void release(const rack::Chain&);
    Link linkOf(const rack::Chain&) const;
    bool adoptLinked(rack::Chain&) const;
    void keepLink(const rack::Chain&); // moving a container can change the link's own values
    void rename(const std::string& guid, const juce::String& name) const;
    // These change the FX chain, so scan again afterwards, and never call them from the editor.
    // A new container beside the other chains, holding these effects. Empty if it failed.
    std::string makeChain(const std::vector<std::string>& effects, const std::vector<rack::Chain>& others, const juce::String& name);
    // Chains only mix properly side by side, all but the first set to run in parallel.
    bool chainsTidy(const std::vector<rack::Chain>&) const;
    void tidyChains(const std::vector<rack::Chain>&);
    void retireChain(const std::string& guid, const std::vector<rack::Chain>& others); // bypasses it, after the others

    // REAPER can drive our Pattern parameter from MIDI program changes: program 1 picks pattern 1.
    enum class Midi { off, on, taken }; // taken: the parameter already has automation or modulation
    Midi midiPatterns() const;
    void setMidiPatterns(bool on);

    // The project's bars and regions, for the song timeline. Positions are in ticks from its start.
    struct Song {
        struct Bar { rack::Tick start; int beats; rack::Tick beat; };
        struct Region { rack::Tick start, end; juce::String name; juce::Colour colour; };
        std::vector<Bar> bars; // one more than the timeline shows, to mark its end
        std::vector<Region> regions;
    };
    Song song(rack::Tick atLeast) const;

    void beginUndo() const;
    void endUndo(const juce::String& name) const;

private:
    struct Api;
    std::unique_ptr<Api> api;
    std::vector<Fx> effects;
    int selfIndex = -1;
    static constexpr int insideContainer = 0x2000000; // where REAPER's ids for effects in containers begin
    bool listChain(const std::vector<int>& addresses, const juce::String& tag, int tagParameter);
    bool listTrack(const juce::String& tag, int tagParameter);
    int searchWait = 0, searches = 0;
    std::map<std::string, std::pair<int, int>> places; // by effect: our address and its own when last checked
    // source is the number of the plugin parameter that drives the link.
    bool ownsLink(int address, int parameter, int source) const;
    bool writeLink(int address, int parameter, int source, double baseline, double scale);
    // Places anywhere on the track, however deeply nested: an index at each level.
    using Path = std::vector<int>;
    std::string guidAt(int address) const;
    int childCount(const Path& container) const; // an empty path is the track itself
    int addressOf(const Path&) const;
    bool locate(const std::string& guid, Path&) const;
    bool move(const std::string& guid, const std::string& container, int index); // an empty container is the track
    juce::File chainsFolder() const;
    std::string parent() const; // the container this plugin is in, if any
    std::vector<std::string> order(const std::vector<rack::Chain>&) const; // as they stand in the FX chain
    int linkedParameter(const Fx&, rack::Switching) const;
};
