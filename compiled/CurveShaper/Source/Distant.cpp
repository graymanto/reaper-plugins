#include "Distant.h"
#include "../../Shared/Reaper.h"
using namespace juce;
using reaper::MediaTrack;
using reaper::ReaProject;

struct Distant::Api : reaper::Effects {
    using Effects::Effects;
    REAPER_API(const void*, trackGuid, "GetTrackGUID", MediaTrack*);
    REAPER_API(bool, paramIdent, "TrackFX_GetParamIdent", MediaTrack*, int, int, char*, int);
    bool ready() const { return Effects::ready() && touched && trackGuid && paramIdent; }
    ReaProject* project(const void* otherwise) const { // only while it's the one in front, because that is the one REAPER's last-touched control belongs to
        auto* own = ownProject();
        if (!own) own = static_cast<ReaProject*>(const_cast<void*>(otherwise));
        return own && own == projectAt(-1, nullptr, 0) ? own : nullptr;
    }
    std::string guid(const void* id) const { return text(id).toStdString(); }
};
namespace { String shortName(const String& name) { return name.fromFirstOccurrenceOf(": ", false, false).isEmpty() ? name : name.fromFirstOccurrenceOf(": ", false, false).upToLastOccurrenceOf(" (", false, false); } }

Distant::Distant() = default;
Distant::~Distant() = default;
void Distant::connect(Steinberg::FUnknown* context) {
    places.clear();
    api = reaper::connect<Api>(context);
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
    if (!track || fx >= api->count(track) || param >= api->paramCount(track, fx) || api->isTaken(track, fx, param)) return false; // containers aren't reached
    char name[512] {}, effect[512] {}, ident[512] {};
    if (!api->paramName(track, fx, param, name, int(sizeof name)) || !api->fxName(track, fx, effect, int(sizeof effect))) return false;
    t.track = api->guid(api->trackGuid(track)); t.guid = api->guid(api->fxGuid(track, fx)); t.param = param; t.name = name;
    t.fx = shortName(String::fromUTF8(effect)).toStdString();
    t.ident = api->paramIdent(track, fx, param, ident, int(sizeof ident)) && ident[0] ? std::string(ident) : "index:" + std::to_string(param);
    value = api->getValue(track, fx, param);
    return true;
}
void Distant::set(const cs::Target& t, double value) { SPOT(); if (!api->isTaken(track, s.fx, s.param) && std::abs(api->getValue(track, s.fx, s.param) - value) > 1e-4) api->setValue(track, s.fx, s.param, value); }
double Distant::value(const cs::Target& t) const { SPOT(-1); return api->getValue(track, s.fx, s.param); }
String Distant::describe(const cs::Target& t, double value) const {
    SPOT(reaper::Effects::percent(value));
    return api->describe(track, s.fx, s.param, value);
}
int Distant::parameter(const cs::Target& t) const { return find(t).param; }
String Distant::effectName(const cs::Target& t) const { SPOT({}); char name[512] {}; return api->fxName(track, s.fx, name, int(sizeof name)) ? shortName(String::fromUTF8(name)) : String(); }
String Distant::trackName(const cs::Target& t) const { SPOT("another track"); const auto name = api->nameOf(track); return name.isEmpty() ? String("another track") : name; }
ReaperLink::State Distant::stateOf(const cs::Target& t) const { SPOT(ReaperLink::State::missing); return api->isTaken(track, s.fx, s.param) ? ReaperLink::State::conflict : ReaperLink::State::ok; }
void Distant::open(const cs::Target& t) const { SPOT(); api->show(track, s.fx, 3); }
#undef SPOT
