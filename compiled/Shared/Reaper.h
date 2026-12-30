#pragma once
#include <juce_core/juce_core.h>
#include <pluginterfaces/base/funknown.h>

// REAPER's functions, as a plugin inside it finds them. Only for the .cpp files that talk to REAPER.
namespace reaper {
using namespace Steinberg;
#include "reaper_vst3_interfaces.h"
struct MediaTrack;
struct ReaProject;

// Derive from this, list the functions needed as members, and add a ready() that says whether all were found.
struct Connection {
    explicit Connection(IReaperHostApplication* h) : host(h) {}
    ~Connection() { host->release(); }
    IReaperHostApplication* const host;
    template <class T> T load(const char* name) { return reinterpret_cast<T>(host->getReaperApi(name)); }
    ReaProject* ownProject() const { return static_cast<ReaProject*>(host->getReaperParent(3)); } // null in a container
    JUCE_DECLARE_NON_COPYABLE(Connection)
};
#define REAPER_API(result, member, name, ...) result (*member) (__VA_ARGS__) = load<decltype(member)>(name)

// Empty if this isn't REAPER, or is one too old.
template <class Api> std::unique_ptr<Api> connect(FUnknown* context) {
    void* found = nullptr;
    if (!context || context->queryInterface(IReaperHostApplication_iid, &found) != kResultOk) return {};
    auto api = std::make_unique<Api>(static_cast<IReaperHostApplication*>(found));
    if (!api->ready()) api.reset();
    return api;
}

// Text that a plugin keeps in the project file, for all of them to share.
struct ProjectText : Connection {
    using Connection::Connection;
    REAPER_API(int, get, "GetProjExtState", ReaProject*, const char*, const char*, char*, int);
    REAPER_API(int, set, "SetProjExtState", ReaProject*, const char*, const char*, const char*);
    REAPER_API(void, dirty, "MarkProjectDirty", ReaProject*);
    REAPER_API(ReaProject*, projectAt, "EnumProjects", int, char*, int);
    REAPER_API(void, undo, "Undo_OnStateChangeEx2", ReaProject*, const char*, int, int);
    bool ready() const { return get && set && dirty && projectAt && undo; }
    ReaProject* project() const {
        if (auto* own = ownProject()) return own;
        return projectAt(-1, nullptr, 0); // REAPER doesn't say which project a plugin in a container belongs to
    }
};

// Tracks, their effects, and those effects' parameters.
struct Effects : Connection {
    using Connection::Connection;
    REAPER_API(int, count, "TrackFX_GetCount", MediaTrack*);
    REAPER_API(bool, fxName, "TrackFX_GetFXName", MediaTrack*, int, char*, int);
    REAPER_API(const void*, fxGuid, "TrackFX_GetFXGUID", MediaTrack*, int);
    REAPER_API(void, guidToString, "guidToString", const void*, char*);
    REAPER_API(bool, getConfig, "TrackFX_GetNamedConfigParm", MediaTrack*, int, const char*, char*, int);
    REAPER_API(int, findParam, "TrackFX_GetParamFromIdent", MediaTrack*, int, const char*);
    REAPER_API(double, getValue, "TrackFX_GetParamNormalized", MediaTrack*, int, int);
    REAPER_API(bool, setValue, "TrackFX_SetParamNormalized", MediaTrack*, int, int, double);
    REAPER_API(void, show, "TrackFX_Show", MediaTrack*, int, int);
    REAPER_API(void*, envelope, "GetFXEnvelope", MediaTrack*, int, int, bool);
    REAPER_API(int, paramCount, "TrackFX_GetNumParams", MediaTrack*, int);
    REAPER_API(bool, paramName, "TrackFX_GetParamName", MediaTrack*, int, int, char*, int);
    REAPER_API(bool, format, "TrackFX_FormatParamValueNormalized", MediaTrack*, int, int, double, char*, int);
    REAPER_API(bool, touched, "GetTouchedOrFocusedFX", int, int*, int*, int*, int*, int*);
    REAPER_API(ReaProject*, projectAt, "EnumProjects", int, char*, int);
    REAPER_API(int, trackCount, "CountTracks", ReaProject*);
    REAPER_API(MediaTrack*, trackAt, "GetTrack", ReaProject*, int);
    REAPER_API(MediaTrack*, master, "GetMasterTrack", ReaProject*);
    REAPER_API(bool, trackName, "GetTrackName", MediaTrack*, char*, int);
    REAPER_API(bool, valid, "ValidatePtr2", ReaProject*, void*, const char*);
    bool ready() const {
        return count && fxName && fxGuid && guidToString && getConfig && findParam && getValue && setValue && show && envelope && paramCount && paramName
            && format && projectAt && trackCount && trackAt && master && trackName && valid; // learning is all that needs touched
    }
    juce::String text(const void* guid) const { char s[64] {}; if (guid) guidToString(guid, s); return juce::String::fromUTF8(s); }
    juce::String nameOf(MediaTrack* t) const { char s[512] {}; return trackName(t, s, int(sizeof s)) ? juce::String::fromUTF8(s) : juce::String(); }
    juce::String configOf(MediaTrack* t, int fx, const juce::String& key) const {
        char s[1024] {};
        return t && getConfig(t, fx, key.toRawUTF8(), s, int(sizeof s)) ? juce::String::fromUTF8(s) : juce::String();
    }
    static juce::String key(int parameter, const char* field) { return "param." + juce::String(parameter) + "." + field; }
    bool isTaken(MediaTrack* t, int fx, int parameter) const { return configOf(t, fx, key(parameter, "mod.active")).getIntValue() != 0 || envelope(t, fx, parameter, false) != nullptr; }
    // What the effect calls a value, such as "440 Hz".
    juce::String describe(MediaTrack* t, int fx, int parameter, double value) const {
        char s[256] {};
        if (!format(t, fx, parameter, value, s, int(sizeof s)) || s[0] == 0) return percent(value);
        const auto words = juce::String::fromUTF8(s).trim();
        // Some JSFX show every decimal of a bare number.
        const bool bare = words.containsOnly("+-.0123456789") && words.fromFirstOccurrenceOf(".", false, false).length() > 2;
        return bare ? juce::String(words.getDoubleValue(), 2) : words;
    }
    static juce::String percent(double value) { return juce::String(juce::roundToInt(value * 100)) + "%"; }
};
}
