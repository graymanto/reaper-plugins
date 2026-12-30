#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>

// Finds this plugin in REAPER, and reads and moves the parameters of the effects beside it, through REAPER's own
// parameter links from this plugin's output parameters. REAPER saves the links, follows effects that move, and
// renders them offline. Use it from the message thread only.
class ReaperChain : public juce::VST3ClientExtensions {
public:
    struct Fx {
        int address = -1, index = -1; // address is REAPER's id for API calls; index is the place in this chain
        juce::String guid, name, kind;
        bool self = false, enabled = true;
        bool sameKind = false;        // this plugin, or another copy of it
        bool instrument = false;
    };
    enum class State { ok, missing, conflict, lost };

    // product is this plugin's name, and tag the text its parameter tagParameter shows, which tells instances apart.
    ReaperChain(juce::String product, juce::String tag, int tagParameter);
    ~ReaperChain() override;
    void setIHostApplication(Steinberg::FUnknown*) override;

    const juce::String& ownTag() const noexcept { return tag; }
    bool scan(); // finds this instance, then lists its chain: a track's, or a container's
    void searchAgain() noexcept { searchWait = searches = 0; }
    bool connected() const noexcept { return selfIndex >= 0; }
    const std::vector<Fx>& chain() const noexcept { return effects; }
    const Fx* find(const std::string& guid) const;
    void open(const std::string& guid) const;

    // The rest needs a recent scan(). source is the number of the plugin parameter that drives the link.
    struct Parameter { int index = -1; juce::String name; bool taken = false; }; // taken: already automated or modulated
    std::vector<Parameter> parameters(const Fx&) const;
    juce::String parameterName(const std::string& guid, int parameter) const;
    double value(const std::string& guid, int parameter) const; // normalized, -1 if it's missing
    juce::String describe(const std::string& guid, int parameter, double value) const; // such as "440 Hz"
    bool attach(const std::string& guid, int parameter, int source);
    void release(const std::string& guid, int parameter, int source, double rest); // rest: the value to leave it at
    State stateOf(const std::string& guid, int parameter, int source) const;
    std::string linkedTo(int parameter, int source) const; // the effect our link is on, after a copied track gave it a new id

    struct Touched {
        std::string guid; int parameter = -1; double value = -1;
        bool elsewhere = false; // it belongs to another chain
        bool operator==(const Touched&) const = default;
    };
    Touched lastTouched() const; // the parameter the user moved last

    const void* project() const; // tells open projects apart

    enum { fxChange = 2, anyChange = -1 };
    void beginUndo() const;
    void endUndo(const juce::String& name, int what = fxChange) const;

protected:
    // Derive from Api, in ReaperChainApi.h, for more of REAPER's functions, and keep a pointer to what makeApi() makes.
    struct Api;
    virtual std::unique_ptr<Api> makeApi(Steinberg::FUnknown*) = 0;
    const Fx& self() const { return effects[size_t(selfIndex)]; } // only while connected()
    const std::vector<int>& containers() const noexcept { return around; } // the ones this plugin is in, outermost first
    bool ownsLink(int address, int parameter, int source) const;
    // The parameter becomes baseline, in its own units, plus scale times our output.
    bool writeLink(int address, int parameter, int source, double baseline, double scale);
    bool unlink(const Fx*, int parameter, int source); // false if it wasn't ours. REAPER leaves the last linked value behind

private:
    std::unique_ptr<Api> common;
    const juce::String product, tag;
    const int tagParameter;
    std::vector<Fx> effects;
    std::vector<int> around;
    int selfIndex = -1, searchWait = 0, searches = 0;
    bool listTrack();
    bool listChain(const std::vector<int>& addresses, std::vector<int>& containers);
};
