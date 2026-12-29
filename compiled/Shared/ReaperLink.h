#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Lets a plugin move parameters of the effects beside it, through REAPER's own parameter links from this
// plugin's output parameters. REAPER saves the links, follows effects that move, and renders them offline.
// Use it from the message thread only.
class ReaperLink final : public juce::VST3ClientExtensions {
public:
    struct Fx {
        int address = -1, index = -1; // address is REAPER's id for API calls; index is the place in this chain
        juce::String guid, name, kind;
        bool self = false, enabled = true;
    };
    enum class State { ok, missing, conflict, lost };

    // product is this plugin's name, and tag the text its parameter tagParameter shows, which tells instances apart.
    ReaperLink(juce::String product, juce::String tag, int tagParameter);
    ~ReaperLink() override;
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

    // Listening to other tracks, through the plugin's second input (pins 3 and 4).
    struct Track { juce::String guid, name; juce::Colour colour; bool feedsBack = false; };
    std::vector<Track> tracks() const;                 // all but this one
    std::vector<Track> listening() const;              // those whose sends reach the second input
    juce::String listenTo(const juce::String& guid, const juce::String& instead = {});   // makes the send. Returns what went wrong, if anything
    void stopListening(const juce::String& guid);      // removes the send, unless another effect uses it too

    enum { fxChange = 2, anyChange = -1 };
    void beginUndo() const;
    void endUndo(const juce::String& name, int what = fxChange) const;

private:
    struct Api;
    std::unique_ptr<Api> api;
    const juce::String product, tag;
    const int tagParameter;
    std::vector<Fx> effects;
    std::vector<int> around; // the containers this plugin is in, outermost first
    int selfIndex = -1, searchWait = 0, searches = 0;
    static constexpr int secondInput = 2; // the first of its pins
    bool listTrack();
    bool listChain(const std::vector<int>& addresses, std::vector<int>& containers);
    bool ownsLink(int address, int parameter, int source) const;
    juce::uint64 heardChannels() const; // the track channels that reach the second input
};
