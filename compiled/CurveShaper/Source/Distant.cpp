#include "Distant.h"
#include <pluginterfaces/base/funknown.h>

namespace reaper {
using namespace Steinberg;
#include "reaper_vst3_interfaces.h"
}
using namespace juce;
namespace { struct MediaTrack; struct ReaProject; }

struct Distant::Api {
    explicit Api(reaper::IReaperHostApplication* h) : host(h) {}
    ~Api() { host->release(); }
    reaper::IReaperHostApplication* const host;
    template <class T> T load(const char* name) { return reinterpret_cast<T>(host->getReaperApi(name)); }
#define DISTANT_API(result, member, name, ...) result (*member) (__VA_ARGS__) = load<decltype(member)>(name)
    DISTANT_API(bool, touched, "GetTouchedOrFocusedFX", int, int*, int*, int*, int*, int*);
    DISTANT_API(ReaProject*, projectAt, "EnumProjects", int, char*, int);
    DISTANT_API(MediaTrack*, master, "GetMasterTrack", ReaProject*);
    DISTANT_API(MediaTrack*, trackAt, "GetTrack", ReaProject*, int);
    DISTANT_API(int, trackCount, "CountTracks", ReaProject*);
    DISTANT_API(const void*, trackGuid, "GetTrackGUID", MediaTrack*);
    DISTANT_API(bool, trackName, "GetTrackName", MediaTrack*, char*, int);
    DISTANT_API(int, count, "TrackFX_GetCount", MediaTrack*);
    DISTANT_API(const void*, fxGuid, "TrackFX_GetFXGUID", MediaTrack*, int);
    DISTANT_API(bool, fxName, "TrackFX_GetFXName", MediaTrack*, int, char*, int);
    DISTANT_API(void, guidToString, "guidToString", const void*, char*);
    DISTANT_API(int, paramCount, "TrackFX_GetNumParams", MediaTrack*, int);
    DISTANT_API(bool, paramIdent, "TrackFX_GetParamIdent", MediaTrack*, int, int, char*, int);
    DISTANT_API(int, findParam, "TrackFX_GetParamFromIdent", MediaTrack*, int, const char*);
    DISTANT_API(bool, paramName, "TrackFX_GetParamName", MediaTrack*, int, int, char*, int);
    DISTANT_API(bool, getConfig, "TrackFX_GetNamedConfigParm", MediaTrack*, int, const char*, char*, int);
    DISTANT_API(double, getValue, "TrackFX_GetParamNormalized", MediaTrack*, int, int);
    DISTANT_API(bool, setValue, "TrackFX_SetParamNormalized", MediaTrack*, int, int, double);
    DISTANT_API(bool, format, "TrackFX_FormatParamValueNormalized", MediaTrack*, int, int, double, char*, int);
    DISTANT_API(void, show, "TrackFX_Show", MediaTrack*, int, int);
    DISTANT_API(void*, envelope, "GetFXEnvelope", MediaTrack*, int, int, bool);
    DISTANT_API(bool, valid, "ValidatePtr2", ReaProject*, void*, const char*);
#undef DISTANT_API
    bool ready() const {
        return touched && projectAt && master && trackAt && trackCount && trackGuid && trackName && count && fxGuid && fxName && guidToString && paramCount && paramIdent
            && findParam && paramName && getConfig && getValue && setValue && format && show && envelope && valid;
    }
    ReaProject* project(const void* otherwise) const { // only while it's the one in front, because that is the one REAPER's last-touched control belongs to
        auto* own = static_cast<ReaProject*>(host->getReaperParent(3));
        if (!own) own = static_cast<ReaProject*>(const_cast<void*>(otherwise));
        return own && own == projectAt(-1, nullptr, 0) ? own : nullptr;
    }
    std::string guid(const void* id) const { char text[64] {}; if (id) guidToString(id, text); return text; }
    bool taken(MediaTrack* track, int fx, int param) const {
        if (envelope(track, fx, param, false)) return true;
        char now[32] {};
        return getConfig(track, fx, ("param." + String(param) + ".mod.active").toRawUTF8(), now, int(sizeof now)) && String(now).getIntValue() != 0;
    }
};
namespace { String shortName(const String& name) { return name.fromFirstOccurrenceOf(": ", false, false).isEmpty() ? name : name.fromFirstOccurrenceOf(": ", false, false).upToLastOccurrenceOf(" (", false, false); } }

Distant::Distant() = default;
Distant::~Distant() = default;
void Distant::connect(Steinberg::FUnknown* context) {
    void* found = nullptr;
    api.reset(); places.clear();
    if (!context || context->queryInterface(reaper::IReaperHostApplication_iid, &found) != Steinberg::kResultOk) return;
    api = std::make_unique<Api>(static_cast<reaper::IReaperHostApplication*>(found));
    if (!api->ready()) api.reset();
}
Distant::Spot Distant::find(const cs::Target& t) const {
    auto* project = api ? api->project(chainProject) : nullptr;
    if (!project || !t.distant()) return {};
    auto& [kept, fx] = places.try_emplace(t.track + t.guid, nullptr, -1).first->second;
    auto* track = static_cast<MediaTrack*>(kept);
    if (!track || !api->valid(project, track, "MediaTrack*") || api->guid(api->trackGuid(track)) != t.track) {
        track = nullptr;
        for (int i = -1; i < api->trackCount(project) && !track; ++i) if (auto* c = i < 0 ? api->master(project) : api->trackAt(project, i); c && api->guid(api->trackGuid(c)) == t.track) track = c;
        kept = track;
        if (!track) return {};
    }
    const int count = api->count(track);
    if (!isPositiveAndBelow(fx, count) || api->guid(api->fxGuid(track, fx)) != t.guid) {
        fx = -1;
        for (int i = 0; i < count && fx < 0; ++i) if (api->guid(api->fxGuid(track, i)) == t.guid) fx = i;
        if (fx < 0) return {};
    }
    int param = -1;
    if (const String ident(CharPointer_UTF8(t.ident.c_str())); ident.startsWith("index:")) { // it has no name of its own, so its title has to match too
        char name[512] {};
        param = ident.substring(6).getIntValue();
        if (!isPositiveAndBelow(param, api->paramCount(track, fx)) || !api->paramName(track, fx, param, name, int(sizeof name)) || t.name != name) param = -1;
    } else param = api->findParam(track, fx, t.ident.c_str());
    return { track, fx, param };
}
#define SPOT(otherwise) const auto s = find(t); if (s.param < 0) return otherwise; auto* track = static_cast<MediaTrack*>(s.track)
bool Distant::lastTouched(cs::Target& t, double& value) const {
    auto* project = api ? api->project(chainProject) : nullptr;
    int at = -1, item = -1, take = -1, fx = -1, param = -1;
    if (!project || !api->touched(0, &at, &item, &take, &fx, &param) || item != -1 || fx < 0 || param < 0) return false;
    auto* track = at < 0 ? api->master(project) : api->trackAt(project, at);
    if (!track || fx >= api->count(track) || param >= api->paramCount(track, fx) || api->taken(track, fx, param)) return false; // containers aren't reached
    char name[512] {}, effect[512] {}, ident[512] {};
    if (!api->paramName(track, fx, param, name, int(sizeof name)) || !api->fxName(track, fx, effect, int(sizeof effect))) return false;
    t.track = api->guid(api->trackGuid(track)); t.guid = api->guid(api->fxGuid(track, fx)); t.param = param; t.name = name;
    t.fx = shortName(String::fromUTF8(effect)).toStdString();
    t.ident = api->paramIdent(track, fx, param, ident, int(sizeof ident)) && ident[0] ? std::string(ident) : "index:" + std::to_string(param);
    value = api->getValue(track, fx, param);
    return true;
}
void Distant::set(const cs::Target& t, double value) { SPOT(); if (!api->taken(track, s.fx, s.param) && std::abs(api->getValue(track, s.fx, s.param) - value) > 1e-4) api->setValue(track, s.fx, s.param, value); }
double Distant::value(const cs::Target& t) const { SPOT(-1); return api->getValue(track, s.fx, s.param); }
String Distant::describe(const cs::Target& t, double value) const {
    const auto plain = String(roundToInt(value * 100)) + "%";
    SPOT(plain);
    char text[256] {};
    return api->format(track, s.fx, s.param, value, text, int(sizeof text)) && text[0] ? String::fromUTF8(text) : plain;
}
int Distant::parameter(const cs::Target& t) const { return find(t).param; }
String Distant::effectName(const cs::Target& t) const { SPOT({}); char name[512] {}; return api->fxName(track, s.fx, name, int(sizeof name)) ? shortName(String::fromUTF8(name)) : String(); }
String Distant::trackName(const cs::Target& t) const { SPOT("another track"); char name[512] {}; return api->trackName(track, name, int(sizeof name)) ? String::fromUTF8(name) : String("another track"); }
ReaperLink::State Distant::stateOf(const cs::Target& t) const { SPOT(ReaperLink::State::missing); return api->taken(track, s.fx, s.param) ? ReaperLink::State::conflict : ReaperLink::State::ok; }
void Distant::open(const cs::Target& t) const { SPOT(); api->show(track, s.fx, 3); }
#undef SPOT
