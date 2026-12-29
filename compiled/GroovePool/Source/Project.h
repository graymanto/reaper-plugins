#pragma once
#include "../Core/Groove.h"
#include <juce_audio_processors/juce_audio_processors.h>

// What the plugin asks of REAPER: the project's shared grooves, and something to take one from. Message thread only.
class Project final : public juce::VST3ClientExtensions {
public:
    struct Shared { juce::String id; groove::Groove groove; };
    struct Source { juce::String name; std::vector<groove::Hit> hits; double bar = 4, length = 4; juce::String problem; };
    Project();
    ~Project() override;
    void setIHostApplication(Steinberg::FUnknown*) override;
    bool connected() const { return api != nullptr; }
    std::vector<Shared> all() const;
    bool read(const juce::String& id, groove::Groove&) const;
    void write(const juce::String& id, const groove::Groove&);
    void remove(const juce::String& id);
    void undoPoint(const juce::String& what) const;
    double slowest(double otherwise) const; // tempo anywhere in the project
    Source selected(const groove::Filter&) const; // the first selected item, as notes or as drum hits
private:
    struct Api;
    std::unique_ptr<Api> api;
};
