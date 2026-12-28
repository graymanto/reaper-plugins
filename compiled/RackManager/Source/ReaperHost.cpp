#include "ReaperHost.h"
#include "../Core/RackFile.h"
#include <pluginterfaces/base/funknown.h>

namespace reaper {
using namespace Steinberg;
#include "reaper_vst3_interfaces.h"
}
using namespace juce;
namespace {
struct MediaTrack;
struct ReaProject;
constexpr int undoFx = 2; // REAPER's UNDO_STATE_FX
constexpr int midiSource = -100, programChange = 0xC0; // for a parameter link that follows MIDI
}

struct ReaperHost::Api {
    explicit Api(reaper::IReaperHostApplication* h) : host(h) {}
    ~Api() { host->release(); }
    reaper::IReaperHostApplication* const host;
    template <class T> T load(const char* name) { return reinterpret_cast<T>(host->getReaperApi(name)); }

#define RACK_API(result, member, name, ...) result (*member) (__VA_ARGS__) = load<decltype(member)>(name)
    RACK_API(int, count, "TrackFX_GetCount", MediaTrack*);
    RACK_API(bool, fxName, "TrackFX_GetFXName", MediaTrack*, int, char*, int);
    RACK_API(const void*, fxGuid, "TrackFX_GetFXGUID", MediaTrack*, int);
    RACK_API(void, guidToString, "guidToString", const void*, char*);
    RACK_API(bool, getConfig, "TrackFX_GetNamedConfigParm", MediaTrack*, int, const char*, char*, int);
    RACK_API(bool, setConfig, "TrackFX_SetNamedConfigParm", MediaTrack*, int, const char*, const char*);
    RACK_API(bool, valueText, "TrackFX_GetFormattedParamValue", MediaTrack*, int, int, char*, int);
    RACK_API(int, findParam, "TrackFX_GetParamFromIdent", MediaTrack*, int, const char*);
    RACK_API(double, getValue, "TrackFX_GetParamNormalized", MediaTrack*, int, int);
    RACK_API(bool, setValue, "TrackFX_SetParamNormalized", MediaTrack*, int, int, double);
    RACK_API(bool, getEnabled, "TrackFX_GetEnabled", MediaTrack*, int);
    RACK_API(void, setEnabled, "TrackFX_SetEnabled", MediaTrack*, int, bool);
    RACK_API(void, show, "TrackFX_Show", MediaTrack*, int, int);
    RACK_API(void*, envelope, "GetFXEnvelope", MediaTrack*, int, int, bool);
    RACK_API(bool, trackName, "GetTrackName", MediaTrack*, char*, int);
    RACK_API(int, playState, "GetPlayStateEx", ReaProject*);
    RACK_API(double, playPosition, "GetPlayPositionEx", ReaProject*);
    RACK_API(double, cursor, "GetCursorPositionEx", ReaProject*);
    RACK_API(double, toQuarters, "TimeMap2_timeToQN", ReaProject*, double);
    RACK_API(double, toBeats, "TimeMap2_timeToBeats", ReaProject*, double, int*, int*, double*, int*);
    RACK_API(void, meter, "TimeMap_GetTimeSigAtTime", ReaProject*, double, int*, int*, double*);
    RACK_API(void, undoBegin, "Undo_BeginBlock2", ReaProject*);
    RACK_API(void, undoEnd, "Undo_EndBlock2", ReaProject*, const char*, int);
    RACK_API(ReaProject*, projectAt, "EnumProjects", int, char*, int);
    RACK_API(int, trackCount, "CountTracks", ReaProject*);
    RACK_API(MediaTrack*, trackAt, "GetTrack", ReaProject*, int);
    RACK_API(MediaTrack*, master, "GetMasterTrack", ReaProject*);
    RACK_API(bool, valid, "ValidatePtr2", ReaProject*, void*, const char*);
    RACK_API(int, paramCount, "TrackFX_GetNumParams", MediaTrack*, int);
    RACK_API(bool, paramName, "TrackFX_GetParamName", MediaTrack*, int, int, char*, int);
    RACK_API(double, paramRange, "TrackFX_GetParam", MediaTrack*, int, int, double*, double*);
    RACK_API(bool, format, "TrackFX_FormatParamValueNormalized", MediaTrack*, int, int, double, char*, int);
    RACK_API(bool, touched, "GetTouchedOrFocusedFX", int, int*, int*, int*, int*, int*);
    RACK_API(int, addFx, "TrackFX_AddByName", MediaTrack*, const char*, bool, int);
    RACK_API(void, moveFx, "TrackFX_CopyToTrack", MediaTrack*, int, MediaTrack*, int, bool);
    RACK_API(void*, window, "TrackFX_GetFloatingWindow", MediaTrack*, int);
    RACK_API(double, trackInfo, "GetMediaTrackInfo_Value", MediaTrack*, const char*);
    RACK_API(double, measure, "TimeMap_GetMeasureInfo", ReaProject*, int, double*, double*, int*, int*, double*);
    RACK_API(double, projectLength, "GetProjectLength", ReaProject*);
    RACK_API(int, marker, "EnumProjectMarkers3", ReaProject*, int, bool*, double*, double*, const char**, int*, int*);
    RACK_API(void, colour, "ColorFromNative", int, int*, int*, int*);
    RACK_API(void, holdRefresh, "PreventUIRefresh", int);
    RACK_API(char*, stateText, "GetSetObjectState", void*, const char*);
    RACK_API(void, freeText, "FreeHeapPtr", void*);
    RACK_API(const char*, resources, "GetResourcePath");
#undef RACK_API

    bool ready() const {
        return count && fxName && fxGuid && guidToString && getConfig && setConfig && valueText && findParam && getValue
            && setValue && getEnabled && setEnabled && show && envelope && trackName && playState && playPosition
            && cursor && toQuarters && toBeats && meter && undoBegin && undoEnd && projectAt && trackCount && trackAt && master && valid
            && paramCount && paramName && paramRange && format && addFx && moveFx && window && trackInfo && holdRefresh
            && measure && projectLength && marker && colour && stateText && freeText && resources;
    }
    // Asked for each time, because REAPER can move or delete either.
    MediaTrack* track() const {
        if (auto* direct = given()) return direct;
        return foundTrack && isOpen(foundProject) && valid(foundProject, foundTrack, "MediaTrack*") ? foundTrack : nullptr;
    }
    ReaProject* project() const {
        if (auto* direct = static_cast<ReaProject*>(host->getReaperParent(3))) return direct;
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
    String config(int fx, const String& key) const {
        char text[1024] {};
        auto* t = track();
        return t && getConfig(t, fx, key.toRawUTF8(), text, int(sizeof text)) ? String::fromUTF8(text) : String();
    }
    bool set(int fx, const String& key, const String& value) const {
        auto* t = track();
        return t && setConfig(t, fx, key.toRawUTF8(), value.toRawUTF8());
    }
    static String key(int parameter, const char* field) { return "param." + String(parameter) + "." + field; }
    bool modulated(int fx, int parameter) const { return config(fx, key(parameter, "mod.active")).getIntValue() != 0; }
};

ReaperHost::ReaperHost() = default;
ReaperHost::~ReaperHost() = default;

void ReaperHost::setIHostApplication(Steinberg::FUnknown* context) {
    api.reset();
    effects.clear();
    selfIndex = -1;
    void* found = nullptr;
    if (context && context->queryInterface(reaper::IReaperHostApplication_iid, &found) == Steinberg::kResultOk) {
        api = std::make_unique<Api>(static_cast<reaper::IReaperHostApplication*>(found));
        if (!api->ready()) api.reset();
    }
}

bool ReaperHost::scan(const String& tag, int tagParameter) {
    effects.clear();
    selfIndex = -1;
    if (!api) return false;
    if (listTrack(tag, tagParameter)) { searchAgain(); return true; }
    if (api->given()) return false;
    // Looking through every project is slow, so look less often once there is probably nothing to find.
    if (searchWait-- > 0) return false;
    searchWait = ++searches < 20 ? 1 : 40;
    for (int p = 0; auto* project = api->projectAt(p, nullptr, 0); ++p) {
        api->foundProject = project;
        for (int t = -1; t < api->trackCount(project); ++t) {
            api->foundTrack = t < 0 ? api->master(project) : api->trackAt(project, t);
            if (listTrack(tag, tagParameter)) { searchAgain(); return true; }
        }
    }
    api->foundTrack = nullptr;
    api->foundProject = nullptr;
    return false;
}

bool ReaperHost::listTrack(const String& tag, int tagParameter) {
    auto* track = api->track();
    if (!track) return false;
    std::vector<int> top;
    for (int i = 0; i < api->count(track); ++i) top.push_back(i);
    return listChain(top, tag, tagParameter);
}

bool ReaperHost::listChain(const std::vector<int>& addresses, const String& tag, int tagParameter) {
    auto* track = api->track();
    std::vector<Fx> found;
    int self = -1;
    for (int address : addresses) {
        Fx fx;
        fx.address = address;
        fx.index = int(found.size());
        char text[512] {};
        if (const auto* guid = api->fxGuid(track, address)) api->guidToString(guid, text);
        fx.guid = String::fromUTF8(text);
        text[0] = 0;
        api->fxName(track, address, text, int(sizeof text));
        // "VST3i: Name (Maker)" becomes a name and a kind. A renamed effect has no prefix.
        const auto full = String::fromUTF8(text);
        const auto original = api->config(address, "original_name");
        const auto prefix = original.upToFirstOccurrenceOf(": ", false, false);
        const bool hasPrefix = original.contains(": ") && prefix.length() <= 6;
        fx.instrument = hasPrefix && prefix.endsWithChar('i');
        fx.rack = original.contains("Rack Manager");
        fx.name = full.startsWith(prefix + ": ") ? full.fromFirstOccurrenceOf(": ", false, false) : full;
        const auto maker = fx.name.endsWithChar(')') ? fx.name.fromLastOccurrenceOf(" (", false, false).dropLastCharacters(1) : String();
        if (maker.isNotEmpty() && full != fx.name) fx.name = fx.name.upToLastOccurrenceOf(" (", false, false);
        fx.kind = (hasPrefix ? prefix : String("Container")) + (maker.isNotEmpty() ? " - " + maker : String());
        fx.enabled = api->getEnabled(track, address);
        if (fx.rack) {
            char value[256] {};
            if (api->valueText(track, address, tagParameter, value, int(sizeof value)) && String::fromUTF8(value) == tag) {
                fx.self = true;
                self = fx.index;
            }
        }
        found.push_back(std::move(fx));
    }
    if (self >= 0) {
        effects = std::move(found);
        selfIndex = self;
        return true;
    }
    for (int address : addresses) {
        const int children = api->config(address, "container_count").getIntValue();
        std::vector<int> inside;
        for (int i = 0; i < children; ++i) inside.push_back(api->config(address, "container_item." + String(i)).getIntValue());
        if (!inside.empty() && listChain(inside, tag, tagParameter)) return true;
    }
    return false;
}

const ReaperHost::Fx* ReaperHost::find(const std::string& guid) const {
    if (guid.empty()) return nullptr;
    for (const auto& fx : effects) if (fx.guid.toStdString() == guid) return &fx;
    return nullptr;
}

String ReaperHost::trackName() const {
    char text[512] {};
    auto* track = api ? api->track() : nullptr;
    return track && api->trackName(track, text, int(sizeof text)) ? String::fromUTF8(text) : String();
}

ReaperHost::Transport ReaperHost::transport() const {
    Transport t;
    if (!api) return t;
    auto* project = api->project();
    t.valid = true;
    t.playing = (api->playState(project) & 1) != 0;
    const double seconds = t.playing ? api->playPosition(project) : api->cursor(project);
    t.quarters = api->toQuarters(project, seconds);
    api->meter(project, seconds, &t.numerator, &t.denominator, &t.bpm);
    int measure = 0;
    const double beat = api->toBeats(project, seconds, &measure, nullptr, nullptr, nullptr);
    const int hundredths = int(std::floor(beat * 100 + 1e-6));
    t.position = String(measure + 1) + "." + String(hundredths / 100 + 1) + "." + String(hundredths % 100).paddedLeft('0', 2);
    return t;
}

int ReaperHost::linkedParameter(const Fx& fx, rack::Switching switching) const {
    return api->findParam(api->track(), fx.address, switching == rack::Switching::bypass ? ":bypass" : ":wet");
}

bool ReaperHost::ownsLink(int address, int parameter, int source) const {
    return api->modulated(address, parameter)
        && api->config(address, Api::key(parameter, "plink.active")).getIntValue() == 1
        && api->config(address, Api::key(parameter, "plink.effect")) == String(selfIndex)
        && api->config(address, Api::key(parameter, "plink.param")) == String(source);
}

bool ReaperHost::writeLink(int address, int parameter, int source, double baseline, double scale) {
    const std::pair<const char*, String> fields[] {
        { "mod.active", "1" }, { "mod.baseline", String(baseline, 9) },
        { "plink.effect", String(selfIndex) }, { "plink.param", String(source) },
        { "plink.scale", String(scale, 6) }, { "plink.offset", "0" }, { "plink.active", "1" } };
    for (const auto& [field, value] : fields) api->set(address, Api::key(parameter, field), value);
    return ownsLink(address, parameter, source);
}

bool ReaperHost::attach(rack::Lane& lane) {
    const auto* fx = find(lane.fxGuid);
    if (!connected() || !fx || fx->self || fx->rack) return false;
    auto* track = api->track();
    const int parameter = linkedParameter(*fx, lane.switching);
    if (parameter < 0) return false;
    if (ownsLink(fx->address, parameter, lane.output)) return true;
    // Someone else's automation or modulation is never replaced.
    if (api->modulated(fx->address, parameter) || api->envelope(track, fx->address, parameter, false)) return false;

    lane.restingOff = !api->getEnabled(track, fx->address);
    double baseline = 0, scale = 1;
    if (lane.switching == rack::Switching::wetFade) {
        lane.restingWet = api->getValue(track, fx->address, parameter);
        baseline = lane.restingWet;
        scale = -lane.restingWet;
        if (lane.restingOff) api->setEnabled(track, fx->address, true); // the wet level does the switching now
    }
    return writeLink(fx->address, parameter, lane.output, baseline, scale);
}

void ReaperHost::release(const rack::Lane& lane) {
    const auto* fx = find(lane.fxGuid);
    if (!connected() || !fx) return;
    const int parameter = linkedParameter(*fx, lane.switching);
    if (parameter < 0 || !ownsLink(fx->address, parameter, lane.output)) return;
    api->set(fx->address, Api::key(parameter, "plink.active"), "0");
    api->set(fx->address, Api::key(parameter, "mod.active"), "0");
    // REAPER leaves the last linked value behind, so both have to be put back by hand.
    if (lane.switching == rack::Switching::wetFade) api->setValue(api->track(), fx->address, parameter, lane.restingWet);
    api->setEnabled(api->track(), fx->address, !lane.restingOff);
}

ReaperHost::Link ReaperHost::linkOf(const rack::Lane& lane) const {
    const auto* fx = find(lane.fxGuid);
    if (!fx) return Link::missing;
    const int parameter = linkedParameter(*fx, lane.switching);
    if (parameter >= 0 && lane.attached && ownsLink(fx->address, parameter, lane.output))
        return fx->index < selfIndex ? Link::late : Link::ok;
    if (parameter < 0 || api->modulated(fx->address, parameter)
        || api->envelope(api->track(), fx->address, parameter, false)) return Link::conflict;
    return lane.attached ? Link::lost : Link::released;
}

bool ReaperHost::adoptLinked(rack::Lane& lane) const {
    if (!connected() || !lane.attached || find(lane.fxGuid)) return false;
    for (const auto& fx : effects) {
        const int parameter = fx.self ? -1 : linkedParameter(fx, lane.switching);
        if (parameter < 0 || !ownsLink(fx.address, parameter, lane.output)) continue;
        lane.fxGuid = fx.guid.toStdString();
        lane.fxName = fx.name.toStdString();
        return true;
    }
    return false;
}

void ReaperHost::keepWetRange(rack::Lane& lane) {
    const auto* fx = lane.switching == rack::Switching::wetFade ? find(lane.fxGuid) : nullptr;
    if (!connected() || !fx) return;
    const int parameter = linkedParameter(*fx, lane.switching);
    if (parameter < 0 || !ownsLink(fx->address, parameter, lane.output)) return;
    const double baseline = jlimit(0.0, 1.0, api->config(fx->address, Api::key(parameter, "mod.baseline")).getDoubleValue());
    const std::pair place { effects[size_t(selfIndex)].address, fx->address };
    const auto [last, isNew] = places.try_emplace(lane.fxGuid, place);
    const bool moved = !isNew && last->second != place;
    last->second = place;
    if (std::abs(baseline - lane.restingWet) < 1e-4) return;
    // Moving an effect into a container makes REAPER take its present wet value as the baseline,
    // which is 0 if we had it faded out. That isn't the user's doing, so put ours back.
    if (moved) api->set(fx->address, Api::key(parameter, "mod.baseline"), String(lane.restingWet, 9));
    else lane.restingWet = baseline;
    api->set(fx->address, Api::key(parameter, "plink.scale"), String(-lane.restingWet, 6));
}

void ReaperHost::setWetLevel(const rack::Lane& lane, double level) {
    const auto* fx = lane.switching == rack::Switching::wetFade ? find(lane.fxGuid) : nullptr;
    if (!connected() || !fx) return;
    const int parameter = linkedParameter(*fx, lane.switching);
    if (parameter < 0 || !ownsLink(fx->address, parameter, lane.output)) return;
    beginUndo();
    api->set(fx->address, Api::key(parameter, "mod.baseline"), String(level, 6));
    api->set(fx->address, Api::key(parameter, "plink.scale"), String(-level, 6));
    endUndo("Rack Manager: Wet level");
}

std::vector<ReaperHost::Parameter> ReaperHost::parameters(const Fx& fx) const {
    std::vector<Parameter> result;
    auto* track = api ? api->track() : nullptr;
    if (!track) return result;
    // Lanes switch the effect itself, and Delta is for listening, so neither suits a knob.
    const int skipped[] { api->findParam(track, fx.address, ":bypass"), api->findParam(track, fx.address, ":delta") };
    for (int p = 0; p < api->paramCount(track, fx.address); ++p) {
        if (p == skipped[0] || p == skipped[1]) continue;
        const auto name = parameterName(fx.guid.toStdString(), p);
        if (name.isEmpty() || (p < skipped[0] && name == "Bypass")) continue; // some plugins list their own copy
        result.push_back({ p, name, api->modulated(fx.address, p) || api->envelope(track, fx.address, p, false) != nullptr });
    }
    return result;
}
String ReaperHost::parameterName(const std::string& guid, int parameter) const {
    char text[512] {};
    const auto* fx = find(guid);
    return fx && api->paramName(api->track(), fx->address, parameter, text, int(sizeof text)) ? String::fromUTF8(text) : String();
}

bool ReaperHost::attach(rack::Target& target) {
    const auto* fx = find(target.fxGuid);
    auto* track = connected() ? api->track() : nullptr;
    if (!track || !fx || fx->rack || target.param < 0 || target.param >= api->paramCount(track, fx->address)) return false;
    const int source = rack::firstTargetParameter + target.output;
    if (ownsLink(fx->address, target.param, source)) return true;
    if (api->modulated(fx->address, target.param) || api->envelope(track, fx->address, target.param, false)) return false;
    // REAPER takes the baseline in the parameter's own units but adds the source in normalized ones,
    // and the two don't always match up linearly. Starting from the minimum at full scale makes the
    // parameter equal our output exactly, so the range and curve stay on our side.
    double low = 0, high = 1;
    api->paramRange(track, fx->address, target.param, &low, &high);
    return writeLink(fx->address, target.param, source, low, 1);
}
void ReaperHost::release(const rack::Target& target) {
    const auto* fx = find(target.fxGuid);
    if (!connected() || !fx || !ownsLink(fx->address, target.param, rack::firstTargetParameter + target.output)) return;
    api->set(fx->address, Api::key(target.param, "plink.active"), "0");
    api->set(fx->address, Api::key(target.param, "mod.active"), "0");
}
ReaperHost::Link ReaperHost::linkOf(const rack::Target& target) const {
    const auto* fx = find(target.fxGuid);
    if (!fx || target.param < 0 || target.param >= api->paramCount(api->track(), fx->address)) return Link::missing;
    if (target.attached && ownsLink(fx->address, target.param, rack::firstTargetParameter + target.output)) return Link::ok;
    if (api->modulated(fx->address, target.param) || api->envelope(api->track(), fx->address, target.param, false)) return Link::conflict;
    return target.attached ? Link::lost : Link::released;
}
bool ReaperHost::adoptLinked(rack::Target& target) const {
    if (!connected() || !target.attached || find(target.fxGuid)) return false;
    for (const auto& fx : effects) {
        if (fx.self || target.param < 0 || !ownsLink(fx.address, target.param, rack::firstTargetParameter + target.output)) continue;
        target.fxGuid = fx.guid.toStdString();
        target.fxName = fx.name.toStdString();
        return true;
    }
    return false;
}
double ReaperHost::value(const std::string& guid, int parameter) const {
    const auto* fx = find(guid);
    return fx ? api->getValue(api->track(), fx->address, parameter) : -1.0;
}
String ReaperHost::describe(const rack::Target& target, double value) const {
    char text[256] {};
    if (const auto* fx = find(target.fxGuid))
        if (api->format(api->track(), fx->address, target.param, value, text, int(sizeof text)) && text[0] != 0)
        {
            const auto words = String::fromUTF8(text).trim();
            // Some JSFX show every decimal of a bare number.
            const bool bare = words.containsOnly("+-.0123456789") && words.fromFirstOccurrenceOf(".", false, false).length() > 2;
            return bare ? String(words.getDoubleValue(), 2) : words;
        }
    return String(roundToInt(value * 100)) + "%";
}
ReaperHost::Touched ReaperHost::lastTouched() const {
    int track = -1, item = -1, take = -1, address = -1, parameter = -1;
    if (!connected() || !api->touched || !api->touched(0, &track, &item, &take, &address, &parameter) || item >= 0) return {};
    auto* owner = track < 0 ? api->master(api->project()) : api->trackAt(api->project(), track);
    if (owner != api->track()) return {};
    for (const auto& fx : effects)
        if (fx.address == address && !fx.self && !fx.rack) return { fx.guid.toStdString(), parameter };
    return {};
}

bool ReaperHost::isOn(const rack::Lane& lane) const {
    const auto* fx = find(lane.fxGuid);
    if (!connected() || !fx || !api->getEnabled(api->track(), fx->address)) return false;
    return lane.switching == rack::Switching::bypass
        || api->getValue(api->track(), fx->address, linkedParameter(*fx, lane.switching)) > 0.001;
}

void ReaperHost::open(const std::string& guid) const {
    if (const auto* fx = find(guid)) api->show(api->track(), fx->address, 3);
}
bool ReaperHost::buildRack(const std::vector<std::string>& guids) {
    if (!connected() || nested()) return false;
    auto* const track = api->track();
    auto* const project = api->project();
    const auto textOf = [&](int address) {
        char text[64] {};
        if (const auto* guid = api->fxGuid(track, address)) api->guidToString(guid, text);
        return std::string(text);
    };
    struct Moving { std::string guid; bool floating; };
    std::vector<Moving> moving { { effects[size_t(selfIndex)].guid.toStdString(), api->window(track, selfIndex) != nullptr } };
    int first = selfIndex;
    for (const auto& fx : effects) {
        if (fx.self || fx.rack || std::find(guids.begin(), guids.end(), fx.guid.toStdString()) == guids.end()) continue;
        moving.push_back({ fx.guid.toStdString(), api->window(track, fx.address) != nullptr });
        first = jmin(first, fx.index);
    }
    // Every move renumbers the chain, so look each effect up again just before using it.
    const auto place = [&](const std::string& guid) {
        for (int i = 0; i < api->count(track); ++i) if (textOf(i) == guid) return i;
        return -1;
    };

    api->holdRefresh(1);
    api->undoBegin(project);
    // Once inside, REAPER no longer tells us our track, so remember it.
    api->foundTrack = track;
    api->foundProject = project;
    const int made = api->addFx(track, "Container", false, -1000 - first);
    const auto container = made >= 0 ? textOf(made) : std::string();
    int moved = 0;
    if (made >= 0) {
        // A new container takes two channels, which would cut off sidechain inputs on the others.
        const String channels(int(api->trackInfo(track, "I_NCHAN")));
        for (const char* key : { "container_nch", "container_nch_in", "container_nch_out" }) api->set(made, key, channels);
        for (const auto& fx : moving) {
            const int from = place(fx.guid), to = place(container);
            if (from < 0 || to < 0) continue;
            api->moveFx(track, from, track, insideContainer + (to + 1) + (api->count(track) + 1) * (moved + 1), true);
            if (place(fx.guid) < 0) ++moved;
        }
        // REAPER opens windows for what it adds and moves. Keep only those that were open before.
        const int at = place(container);
        if (at >= 0) {
            if (api->window(track, at)) api->show(track, at, 2);
            for (int i = 0; i < moved; ++i) {
                const int address = api->config(at, "container_item." + String(i)).getIntValue();
                const auto guid = textOf(address);
                const auto was = std::find_if(moving.begin(), moving.end(), [&](const auto& fx) { return fx.guid == guid; });
                if (was != moving.end() && (api->window(track, address) != nullptr) != was->floating) api->show(track, address, was->floating ? 3 : 2);
            }
        }
    }
    api->undoEnd(project, "Rack Manager: Build rack", undoFx);
    api->holdRefresh(-1);
    return moved == int(moving.size());
}

// ---- Parallel chains ----

bool ReaperHost::attach(rack::Chain& chain) {
    const auto* fx = find(chain.fxGuid);
    if (!connected() || !fx || fx->self || fx->rack) return false;
    const int parameter = linkedParameter(*fx, rack::Switching::wetFade), source = rack::firstChainParameter + chain.number;
    if (parameter < 0) return false;
    if (ownsLink(fx->address, parameter, source)) return true;
    if (api->modulated(fx->address, parameter) || api->envelope(api->track(), fx->address, parameter, false)) return false;
    const bool flipped = rack::chainFlipped(chain.number);
    return writeLink(fx->address, parameter, source, flipped ? 1 : 0, flipped ? -1 : 1);
}
void ReaperHost::release(const rack::Chain& chain) {
    const auto* fx = find(chain.fxGuid);
    if (!connected() || !fx) return;
    const int parameter = linkedParameter(*fx, rack::Switching::wetFade);
    if (parameter < 0 || !ownsLink(fx->address, parameter, rack::firstChainParameter + chain.number)) return;
    const double level = api->getValue(api->track(), fx->address, parameter);
    api->set(fx->address, Api::key(parameter, "plink.active"), "0");
    api->set(fx->address, Api::key(parameter, "mod.active"), "0");
    api->setValue(api->track(), fx->address, parameter, level);
}
ReaperHost::Link ReaperHost::linkOf(const rack::Chain& chain) const {
    const auto* fx = find(chain.fxGuid);
    if (!fx) return Link::missing;
    const int parameter = linkedParameter(*fx, rack::Switching::wetFade);
    if (parameter >= 0 && chain.attached && ownsLink(fx->address, parameter, rack::firstChainParameter + chain.number)) return Link::ok;
    if (parameter < 0 || api->modulated(fx->address, parameter) || api->envelope(api->track(), fx->address, parameter, false)) return Link::conflict;
    return chain.attached ? Link::lost : Link::released;
}
bool ReaperHost::adoptLinked(rack::Chain& chain) const {
    if (!connected() || !chain.attached || find(chain.fxGuid)) return false;
    for (const auto& fx : effects) {
        const int parameter = fx.self ? -1 : linkedParameter(fx, rack::Switching::wetFade);
        if (parameter < 0 || !ownsLink(fx.address, parameter, rack::firstChainParameter + chain.number)) continue;
        chain.fxGuid = fx.guid.toStdString();
        return true;
    }
    return false;
}
void ReaperHost::keepLink(const rack::Chain& chain) {
    const auto* fx = find(chain.fxGuid);
    if (!connected() || !fx) return;
    const int parameter = linkedParameter(*fx, rack::Switching::wetFade);
    if (parameter < 0 || !ownsLink(fx->address, parameter, rack::firstChainParameter + chain.number)) return;
    const double baseline = rack::chainFlipped(chain.number) ? 1 : 0;
    if (std::abs(api->config(fx->address, Api::key(parameter, "mod.baseline")).getDoubleValue() - baseline) > 1e-4)
        api->set(fx->address, Api::key(parameter, "mod.baseline"), String(baseline));
}
File ReaperHost::chainsFolder() const { return api ? File(String::fromUTF8(api->resources())).getChildFile("FXChains") : File(); }
File ReaperHost::racksFolder() const { return api ? chainsFolder().getChildFile("Racks") : File(); }
String ReaperHost::rackName() const {
    Path self;
    if (!nested() || !locate(effects[size_t(selfIndex)].guid.toStdString(), self)) return {};
    self.pop_back();
    return api->config(addressOf(self), "renamed_name");
}
String ReaperHost::saveRack(const String& name) {
    const auto container = parent();
    if (container.empty()) return "Rack Manager isn't in a rack";
    Path at;
    if (name != rackName() && locate(container, at)) {
        beginUndo();
        api->set(addressOf(at), "renamed_name", name);
        endUndo("Rack Manager: Save rack");
    }
    char* const text = api->stateText(api->track(), "");
    const auto file = text ? rack::rackFromTrack(text, container) : std::string();
    if (text) api->freeText(text);
    if (file.empty()) return "REAPER didn't give us the rack";
    const auto target = racksFolder().getChildFile(name + ".RfxChain");
    // Written beside the old file first, so a failure can't damage that one.
    if (!racksFolder().createDirectory() || !target.replaceWithData(file.data(), file.size())) return "Couldn't write " + target.getFullPathName();
    return {};
}
bool ReaperHost::addRack(const File& file) {
    Path self;
    if (!connected() || !locate(effects[size_t(selfIndex)].guid.toStdString(), self)) return false;
    beginUndo();
    const bool added = api->addFx(api->track(), file.getRelativePathFrom(chainsFolder()).replaceCharacter('\\', '/').toRawUTF8(), false, -1000 - (self[0] + 1)) >= 0;
    endUndo("Rack Manager: Add saved rack");
    return added;
}
void ReaperHost::rename(const std::string& guid, const String& name) const {
    if (const auto* fx = find(guid)) api->set(fx->address, "renamed_name", name);
}

std::string ReaperHost::guidAt(int address) const {
    char text[64] {};
    if (const auto* guid = api->fxGuid(api->track(), address)) api->guidToString(guid, text);
    return text;
}
int ReaperHost::childCount(const Path& container) const {
    return container.empty() ? api->count(api->track()) : api->config(addressOf(container), "container_count").getIntValue();
}
// REAPER packs the index at each level into one number, scaled by how many effects are there.
int ReaperHost::addressOf(const Path& path) const {
    if (path.size() == 1) return path[0];
    int address = insideContainer, scale = 1;
    Path above;
    for (int index : path) {
        address += (index + 1) * scale;
        if (above.size() + 1 == path.size()) break;
        scale *= childCount(above) + 1;
        above.push_back(index);
    }
    return address;
}
bool ReaperHost::locate(const std::string& guid, Path& path) const {
    const int count = childCount(path);
    for (int i = 0; i < count; ++i) {
        path.push_back(i);
        if (guidAt(addressOf(path)) == guid || locate(guid, path)) return true;
        path.pop_back();
    }
    return false;
}
bool ReaperHost::move(const std::string& guid, const std::string& container, int index) {
    // Every move renumbers the chain, so look both up again each time. REAPER counts places before the
    // effect leaves its old one, so a move towards the end of the same container can stop one short.
    for (int attempt = 0; attempt < 2; ++attempt) {
        Path from, to;
        if (!locate(guid, from) || (!container.empty() && !locate(container, to))) return false;
        const bool same = Path(from.begin(), from.end() - 1) == to;
        const int last = childCount(to) - (same ? 1 : 0), wanted = jlimit(0, last, index);
        if (same && from.back() == wanted) return true;
        to.push_back(wanted + attempt);
        api->moveFx(api->track(), addressOf(from), api->track(), addressOf(to), true);
        Path now, target;
        if (!locate(guid, now) || (!container.empty() && !locate(container, target))) return false;
        if (Path(now.begin(), now.end() - 1) == target && now.back() == wanted) return true;
    }
    return false;
}
std::string ReaperHost::parent() const {
    Path self;
    if (!nested() || !locate(effects[size_t(selfIndex)].guid.toStdString(), self)) return {};
    self.pop_back();
    return guidAt(addressOf(self));
}
std::vector<std::string> ReaperHost::order(const std::vector<rack::Chain>& chains) const {
    std::vector<std::string> result;
    for (const auto& fx : effects)
        if (std::any_of(chains.begin(), chains.end(), [&](const auto& c) { return c.fxGuid == fx.guid.toStdString(); })) result.push_back(fx.guid.toStdString());
    return result;
}

std::string ReaperHost::makeChain(const std::vector<std::string>& guids, const std::vector<rack::Chain>& others, const String& name) {
    if (!connected()) return {};
    auto* const track = api->track();
    const auto container = parent();
    const auto group = order(others);
    int index = selfIndex + 1;
    if (!group.empty()) index = find(group.back())->index + 1;
    else for (const auto& fx : effects) if (std::find(guids.begin(), guids.end(), fx.guid.toStdString()) != guids.end()) { index = jmax(index, fx.index); break; }
    // Effects that sit before the new place leave a gap there.
    for (const auto& fx : effects) if (fx.index < index && std::find(guids.begin(), guids.end(), fx.guid.toStdString()) != guids.end()) --index;
    std::map<std::string, bool> floating;
    for (const auto& guid : guids) if (const auto* fx = find(guid)) floating[guid] = api->window(track, fx->address) != nullptr;

    api->holdRefresh(1);
    std::string made;
    bool ok = true;
    if (guids.size() == 1 && api->config(find(guids[0])->address, "container_count").isNotEmpty()) made = guids[0]; // already a container
    else {
        const int at = api->addFx(track, "Container", false, -1);
        ok = at >= 0;
        if (ok) {
            made = guidAt(at);
            if (api->window(track, at)) api->show(track, at, 2);
            const String channels(int(api->trackInfo(track, "I_NCHAN")));
            for (const char* key : { "container_nch", "container_nch_in", "container_nch_out" }) api->set(at, key, channels);
            api->set(at, "renamed_name", name);
        }
    }
    for (size_t i = 0; ok && made != (guids.empty() ? std::string() : guids[0]) && i < guids.size(); ++i) ok = move(guids[i], made, int(i));
    ok = ok && move(made, container, index);
    // REAPER opens windows for what it moves. Keep only those that were open before.
    for (const auto& [guid, was] : floating) {
        Path path;
        if (!locate(guid, path)) continue;
        const int address = addressOf(path);
        if ((api->window(track, address) != nullptr) != was) api->show(track, address, was ? 3 : 2);
    }
    if (Path path; !made.empty() && !floating.count(made) && locate(made, path) && api->window(track, addressOf(path))) api->show(track, addressOf(path), 2);
    api->holdRefresh(-1);
    return ok ? made : std::string();
}

bool ReaperHost::chainsTidy(const std::vector<rack::Chain>& chains) const {
    const auto group = order(chains);
    for (size_t i = 0; i < group.size(); ++i) {
        const auto* fx = find(group[i]);
        if (fx->index != find(group[0])->index + int(i) || fx->index < selfIndex) return false;
        if ((api->config(fx->address, "parallel").getIntValue() != 0) != (i > 0)) return false;
    }
    return true;
}
void ReaperHost::tidyChains(const std::vector<rack::Chain>& chains) {
    const auto group = order(chains);
    if (group.empty()) return;
    const auto container = parent(), self = effects[size_t(selfIndex)].guid.toStdString();
    std::string previous = find(group[0])->index < selfIndex ? self : group[0];
    api->holdRefresh(1);
    for (size_t i = 0; i < group.size(); ++i) {
        if (Path before, now; group[i] != previous && locate(previous, before) && locate(group[i], now))
            move(group[i], container, before.back() + (now.back() > before.back() ? 1 : 0));
        previous = group[i];
        if (Path path; locate(group[i], path)) api->set(addressOf(path), "parallel", i > 0 ? "1" : "0");
    }
    api->holdRefresh(-1);
}
void ReaperHost::retireChain(const std::string& guid, const std::vector<rack::Chain>& others) {
    Path path;
    if (!connected() || !locate(guid, path)) return;
    const int address = addressOf(path);
    api->setEnabled(api->track(), address, false);
    api->set(address, "parallel", "0");
    if (const int wet = api->findParam(api->track(), address, ":wet"); wet >= 0) api->setValue(api->track(), address, wet, 1);
    const auto group = order(others);
    if (Path last; !group.empty() && locate(group.back(), last) && last.back() > path.back()) move(guid, parent(), last.back());
}

ReaperHost::Midi ReaperHost::midiPatterns() const {
    if (!connected()) return Midi::taken;
    const int self = effects[size_t(selfIndex)].address;
    const auto field = [&](const char* name) { return api->config(self, Api::key(rack::patternParameter, name)).getIntValue(); };
    if (api->modulated(self, rack::patternParameter))
        return field("plink.active") == 1 && field("plink.effect") == midiSource && field("plink.midi_msg") == programChange ? Midi::on : Midi::taken;
    return api->envelope(api->track(), self, rack::patternParameter, false) ? Midi::taken : Midi::off;
}
void ReaperHost::setMidiPatterns(bool on) {
    if (midiPatterns() != (on ? Midi::off : Midi::on)) return;
    const int self = effects[size_t(selfIndex)].address;
    beginUndo();
    if (on) {
        // Sixteen programs span the whole parameter, so stretch REAPER's 0 to 127 to fit.
        const std::pair<const char*, String> fields[] {
            { "mod.active", "1" }, { "mod.baseline", "0" }, { "plink.effect", String(midiSource) }, { "plink.param", "-1" },
            { "plink.midi_bus", "0" }, { "plink.midi_chan", "0" }, { "plink.midi_msg", String(programChange) }, { "plink.midi_msg2", "0" },
            { "plink.scale", String(127.0 / (rack::maxPatterns - 1), 6) }, { "plink.offset", "0" }, { "plink.active", "1" } };
        for (const auto& [name, value] : fields) api->set(self, Api::key(rack::patternParameter, name), value);
    } else for (const char* name : { "plink.active", "mod.active" }) api->set(self, Api::key(rack::patternParameter, name), "0");
    endUndo("Rack Manager: Patterns from MIDI");
}

ReaperHost::Song ReaperHost::song(rack::Tick atLeast) const {
    Song result;
    if (!api) return result;
    auto* project = api->project();
    const auto ticks = [](double quarters) { return rack::Tick(std::llround(quarters * double(rack::ticksPerQuarter))); };
    rack::Tick end = jmax(atLeast, ticks(api->toQuarters(project, api->projectLength(project))));
    for (int next = 0;;) {
        bool region = false; double from = 0, to = 0; const char* name = nullptr; int number = 0, native = 0;
        next = api->marker(project, next, &region, &from, &to, &name, &number, &native);
        if (next <= 0) break;
        if (!region) continue;
        int r = 0, g = 0, b = 0;
        if (native) api->colour(native & 0xffffff, &r, &g, &b);
        const auto text = String::fromUTF8(name ? name : "");
        result.regions.push_back({ ticks(api->toQuarters(project, from)), ticks(api->toQuarters(project, to)),
            text.isEmpty() ? "Region " + String(number) : text, native ? Colour(uint8(r), uint8(g), uint8(b)) : Colour(0xff778496) });
        end = jmax(end, result.regions.back().end);
    }
    constexpr int spare = 4, mostBars = 20000;
    for (int n = 0, extra = 0; n < mostBars && extra <= spare; ++n) {
        double from = 0, to = 0, tempo = 0; int beats = 4, unit = 4;
        api->measure(project, n, &from, &to, &beats, &unit, &tempo);
        const auto start = ticks(from);
        if (!result.bars.empty() && start <= result.bars.back().start) break;
        result.bars.push_back({ start, jmax(1, beats), rack::ticksPerQuarter * 4 / jmax(1, unit) });
        if (start >= end) ++extra;
    }
    return result;
}

void ReaperHost::beginUndo() const { if (api) api->undoBegin(api->project()); }
void ReaperHost::endUndo(const String& name) const { if (api) api->undoEnd(api->project(), name.toRawUTF8(), undoFx); }
