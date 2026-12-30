#pragma once
#include "ReaperChain.h"

// What most plugins need of REAPER: the parameters beside them, as in ReaperChain, sidechains, and REAPER's own undo.
class ReaperLink final : public ReaperChain {
public:
    using ReaperChain::ReaperChain;

    // Listening to other tracks, through the plugin's sidechain inputs: 0 is pins 3 and 4, 1 is pins 5 and 6, and so on.
    struct Track { juce::String guid, name; juce::Colour colour; bool feedsBack = false; };
    std::vector<Track> tracks() const;                 // all but this one
    std::vector<Track> listening(int input = 0) const; // those whose sends reach that input
    juce::String listenTo(const juce::String& guid, const juce::String& instead = {}, int input = 0, bool* made = nullptr); // makes the send, unless there is one. Returns what went wrong, if anything
    void stopListening(const juce::String& guid, int input = 0); // removes the send, unless another effect uses it too

    juce::String nextUndo(bool redo) const; // the name of the step REAPER would undo or redo, or nothing
    void undo(bool redo) const;

private:
    struct Api;
    Api* api = nullptr; // ReaperChain owns it
    std::unique_ptr<ReaperChain::Api> makeApi(Steinberg::FUnknown*) override;
    static int firstPin(int input) { return 2 + input * 2; }
    juce::uint64 heardChannels(int input) const; // the track channels that reach a sidechain input
};
