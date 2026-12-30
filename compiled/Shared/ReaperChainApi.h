#pragma once
#include "Reaper.h"
#include "ReaperChain.h"

// Only for the .cpp files of ReaperChain and what derives from it.
struct ReaperChain::Api : reaper::Effects {
    using MediaTrack = reaper::MediaTrack;
    using ReaProject = reaper::ReaProject;
    using Effects::Effects;
    virtual ~Api() = default;
    REAPER_API(bool, setConfig, "TrackFX_SetNamedConfigParm", MediaTrack*, int, const char*, const char*);
    REAPER_API(bool, valueText, "TrackFX_GetFormattedParamValue", MediaTrack*, int, int, char*, int);
    REAPER_API(bool, getEnabled, "TrackFX_GetEnabled", MediaTrack*, int);
    REAPER_API(double, paramRange, "TrackFX_GetParam", MediaTrack*, int, int, double*, double*);
    REAPER_API(double, trackInfo, "GetMediaTrackInfo_Value", MediaTrack*, const char*);
    REAPER_API(void, colour, "ColorFromNative", int, int*, int*, int*);
    REAPER_API(void, holdRefresh, "PreventUIRefresh", int);
    REAPER_API(void, undoBegin, "Undo_BeginBlock2", ReaProject*);
    REAPER_API(void, undoEnd, "Undo_EndBlock2", ReaProject*, const char*, int);
    bool ready() const { return Effects::ready() && setConfig && valueText && getEnabled && paramRange && trackInfo && colour && holdRefresh && undoBegin && undoEnd; }

    // Asked for each time, because REAPER can move or delete either.
    MediaTrack* track() const {
        if (auto* direct = given()) return direct;
        return foundTrack && isOpen(foundProject) && valid(foundProject, foundTrack, "MediaTrack*") ? foundTrack : nullptr;
    }
    ReaProject* project() const {
        if (auto* direct = ownProject()) return direct;
        return isOpen(foundProject) ? foundProject : nullptr;
    }
    // Null inside a container, where scan() has to find the track, and for effects on items.
    MediaTrack* given() const { return host->getReaperParent(2) ? nullptr : static_cast<MediaTrack*>(host->getReaperParent(1)); }
    bool isOpen(ReaProject* wanted) const {
        for (int i = 0; auto* open = projectAt(i, nullptr, 0); ++i) if (open == wanted) return true;
        return false;
    }
    MediaTrack* foundTrack = nullptr;
    ReaProject* foundProject = nullptr;

    juce::String config(int fx, const juce::String& key) const { return configOf(track(), fx, key); }
    bool set(int fx, const juce::String& key, const juce::String& value) const { auto* t = track(); return t && setConfig(t, fx, key.toRawUTF8(), value.toRawUTF8()); }
    bool taken(int fx, int parameter) const { return isTaken(track(), fx, parameter); }
    std::vector<int> inside(int fx) const { // the addresses in a container
        std::vector<int> result;
        const int children = config(fx, "container_count").getIntValue();
        for (int i = 0; i < children; ++i) result.push_back(config(fx, "container_item." + juce::String(i)).getIntValue());
        return result;
    }
    juce::Colour colourOf(int native, juce::Colour none) const { // none is for something without a colour of its own
        int r = 0, g = 0, b = 0;
        if (native == 0) return none;
        colour(native & 0xffffff, &r, &g, &b);
        return juce::Colour(juce::uint8(r), juce::uint8(g), juce::uint8(b));
    }
};
