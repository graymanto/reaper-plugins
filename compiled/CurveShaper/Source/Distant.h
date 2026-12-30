#pragma once
#include "../Core/Edit.h"
#include "../../Shared/ReaperLink.h"
#include <map>

// Parameters on other tracks, which REAPER's links can't reach. They are set from the message thread while the
// song plays, so unlike links they aren't rendered offline.
class Distant {
public:
    Distant();
    ~Distant();
    void connect(Steinberg::FUnknown*);
    bool connected() const { return api != nullptr; }
    const void* chainProject = nullptr; // the project, for when this plugin is in a container and can't ask
    bool lastTouched(cs::Target&, double& value) const; // fills in where it is and what it's called
    void set(const cs::Target&, double value);
    double value(const cs::Target&) const; // -1 if it's missing
    juce::String describe(const cs::Target&, double value) const;
    int parameter(const cs::Target&) const; // its number, -1 if it's missing
    juce::String effectName(const cs::Target&) const;
    juce::String trackName(const cs::Target&) const;
    ReaperLink::State stateOf(const cs::Target&) const;
    void open(const cs::Target&) const;
private:
    struct Api;
    std::unique_ptr<Api> api;
    mutable std::map<std::string, std::pair<void*, int>> places; // where each effect was last found
    struct Spot { void* track = nullptr; int fx = -1, param = -1; };
    Spot find(const cs::Target&) const;
};
