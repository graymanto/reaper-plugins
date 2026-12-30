#include "ReaperLink.h"
#include <pluginterfaces/base/funknown.h>

namespace reaper {
using namespace Steinberg;
#include "reaper_vst3_interfaces.h"
}
using namespace juce;
namespace {
struct MediaTrack;
struct ReaProject;
}

struct ReaperLink::Api {
    explicit Api(reaper::IReaperHostApplication* h) : host(h) {}
    ~Api() { host->release(); }
    reaper::IReaperHostApplication* const host;
    template <class T> T load(const char* name) { return reinterpret_cast<T>(host->getReaperApi(name)); }

#define LINK_API(result, member, name, ...) result (*member) (__VA_ARGS__) = load<decltype(member)>(name)
    LINK_API(int, count, "TrackFX_GetCount", MediaTrack*);
    LINK_API(bool, fxName, "TrackFX_GetFXName", MediaTrack*, int, char*, int);
    LINK_API(const void*, fxGuid, "TrackFX_GetFXGUID", MediaTrack*, int);
    LINK_API(void, guidToString, "guidToString", const void*, char*);
    LINK_API(bool, getConfig, "TrackFX_GetNamedConfigParm", MediaTrack*, int, const char*, char*, int);
    LINK_API(bool, setConfig, "TrackFX_SetNamedConfigParm", MediaTrack*, int, const char*, const char*);
    LINK_API(bool, valueText, "TrackFX_GetFormattedParamValue", MediaTrack*, int, int, char*, int);
    LINK_API(int, findParam, "TrackFX_GetParamFromIdent", MediaTrack*, int, const char*);
    LINK_API(double, getValue, "TrackFX_GetParamNormalized", MediaTrack*, int, int);
    LINK_API(bool, setValue, "TrackFX_SetParamNormalized", MediaTrack*, int, int, double);
    LINK_API(bool, getEnabled, "TrackFX_GetEnabled", MediaTrack*, int);
    LINK_API(void, show, "TrackFX_Show", MediaTrack*, int, int);
    LINK_API(void*, envelope, "GetFXEnvelope", MediaTrack*, int, int, bool);
    LINK_API(int, paramCount, "TrackFX_GetNumParams", MediaTrack*, int);
    LINK_API(bool, paramName, "TrackFX_GetParamName", MediaTrack*, int, int, char*, int);
    LINK_API(double, paramRange, "TrackFX_GetParam", MediaTrack*, int, int, double*, double*);
    LINK_API(bool, format, "TrackFX_FormatParamValueNormalized", MediaTrack*, int, int, double, char*, int);
    LINK_API(bool, touched, "GetTouchedOrFocusedFX", int, int*, int*, int*, int*, int*);
    LINK_API(int, getPins, "TrackFX_GetPinMappings", MediaTrack*, int, int, int, int*);
    LINK_API(bool, setPins, "TrackFX_SetPinMappings", MediaTrack*, int, int, int, int, int);
    LINK_API(int, inOut, "TrackFX_GetIOSize", MediaTrack*, int, int*, int*);
    LINK_API(ReaProject*, projectAt, "EnumProjects", int, char*, int);
    LINK_API(int, trackCount, "CountTracks", ReaProject*);
    LINK_API(MediaTrack*, trackAt, "GetTrack", ReaProject*, int);
    LINK_API(MediaTrack*, master, "GetMasterTrack", ReaProject*);
    LINK_API(MediaTrack*, parent, "GetParentTrack", MediaTrack*);
    LINK_API(const void*, trackGuid, "GetTrackGUID", MediaTrack*);
    LINK_API(bool, trackName, "GetTrackName", MediaTrack*, char*, int);
    LINK_API(int, trackColour, "GetTrackColor", MediaTrack*);
    LINK_API(void, colour, "ColorFromNative", int, int*, int*, int*);
    LINK_API(double, trackInfo, "GetMediaTrackInfo_Value", MediaTrack*, const char*);
    LINK_API(bool, setTrackInfo, "SetMediaTrackInfo_Value", MediaTrack*, const char*, double);
    LINK_API(int, sendCount, "GetTrackNumSends", MediaTrack*, int);
    LINK_API(void*, send, "GetSetTrackSendInfo", MediaTrack*, int, int, const char*, void*);
    LINK_API(double, sendInfo, "GetTrackSendInfo_Value", MediaTrack*, int, int, const char*);
    LINK_API(bool, setSendInfo, "SetTrackSendInfo_Value", MediaTrack*, int, int, const char*, double);
    LINK_API(int, addSend, "CreateTrackSend", MediaTrack*, MediaTrack*);
    LINK_API(bool, removeSend, "RemoveTrackSend", MediaTrack*, int, int);
    LINK_API(void, holdRefresh, "PreventUIRefresh", int);
    LINK_API(void, adjustWindows, "TrackList_AdjustWindows", bool);
    LINK_API(bool, valid, "ValidatePtr2", ReaProject*, void*, const char*);
    LINK_API(void, undoBegin, "Undo_BeginBlock2", ReaProject*);
    LINK_API(void, undoEnd, "Undo_EndBlock2", ReaProject*, const char*, int);
    LINK_API(const char*, canUndo, "Undo_CanUndo2", ReaProject*); // these four aren't needed for anything else
    LINK_API(const char*, canRedo, "Undo_CanRedo2", ReaProject*);
    LINK_API(int, doUndo, "Undo_DoUndo2", ReaProject*);
    LINK_API(int, doRedo, "Undo_DoRedo2", ReaProject*);
#undef LINK_API

    bool ready() const {
        return count && fxName && fxGuid && guidToString && getConfig && setConfig && valueText && findParam && getValue && setValue && getEnabled
            && show && envelope && paramCount && paramName && paramRange && format && touched && getPins && setPins && inOut && projectAt && trackCount
            && trackAt && master && parent && trackGuid && trackName && trackColour && colour && trackInfo && setTrackInfo && sendCount && send && sendInfo
            && setSendInfo && addSend && removeSend && holdRefresh && adjustWindows && valid && undoBegin && undoEnd;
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

    String text(const void* guid) const { char s[64] {}; if (guid) guidToString(guid, s); return String::fromUTF8(s); }
    String nameOf(MediaTrack* t) const { char s[512] {}; return trackName(t, s, int(sizeof s)) ? String::fromUTF8(s) : String(); }
    String config(int fx, const String& key) const {
        char s[1024] {};
        auto* t = track();
        return t && getConfig(t, fx, key.toRawUTF8(), s, int(sizeof s)) ? String::fromUTF8(s) : String();
    }
    bool set(int fx, const String& key, const String& value) const { auto* t = track(); return t && setConfig(t, fx, key.toRawUTF8(), value.toRawUTF8()); }
    static String key(int parameter, const char* field) { return "param." + String(parameter) + "." + field; }
    bool taken(int fx, int parameter) const { return config(fx, key(parameter, "mod.active")).getIntValue() != 0 || envelope(track(), fx, parameter, false) != nullptr; }

    uint64 pins(int fx, bool output, int pin) const {
        int high = 0; const int low = getPins(track(), fx, output, pin, &high);
        return uint64(uint32(low)) | uint64(uint32(high)) << 32;
    }
    void wire(int fx, int pin, uint64 channels) const { if (pins(fx, false, pin) != channels) setPins(track(), fx, 0, pin, int(uint32(channels)), int(uint32(channels >> 32))); }
    std::vector<int> inside(int fx) const {
        std::vector<int> result;
        const int children = config(fx, "container_count").getIntValue();
        for (int i = 0; i < children; ++i) result.push_back(config(fx, "container_item." + String(i)).getIntValue());
        return result;
    }

    struct Receive { int index; MediaTrack* from; uint64 channels; int first; };
    std::vector<Receive> receives(MediaTrack* t) const {
        std::vector<Receive> result;
        for (int i = 0; i < sendCount(t, -1); ++i) {
            const int source = int(sendInfo(t, -1, i, "I_SRCCHAN")), to = int(sendInfo(t, -1, i, "I_DSTCHAN")), first = to & 1023, size = source >> 10;
            auto* from = static_cast<MediaTrack*>(send(t, -1, i, "P_SRCTRACK", nullptr));
            if (source < 0 || !from || first >= 64) continue;
            const int width = (to & 1024) || size == 1 ? 1 : size == 0 ? 2 : jmin(63, size * 2); // 0 is stereo, 1 mono, then pairs
            result.push_back({ i, from, ((uint64(1) << width) - 1) << first, first });
        }
        return result;
    }
    // Would sound from one track get to the other? Then sending it back would be feedback.
    bool reaches(MediaTrack* from, MediaTrack* to, std::vector<MediaTrack*>& seen) const {
        if (from == to) return true;
        if (std::find(seen.begin(), seen.end(), from) != seen.end()) return false;
        seen.push_back(from);
        if (trackInfo(from, "B_MAINSEND") != 0) if (auto* up = parent(from); up && reaches(up, to, seen)) return true;
        for (int i = 0; i < sendCount(from, 0); ++i) if (auto* next = static_cast<MediaTrack*>(send(from, 0, i, "P_DESTTRACK", nullptr)); next && reaches(next, to, seen)) return true;
        return false;
    }
};

ReaperLink::ReaperLink(String p, String t, int parameter) : product(std::move(p)), tag(std::move(t)), tagParameter(parameter) {}
ReaperLink::~ReaperLink() = default;

void ReaperLink::setIHostApplication(Steinberg::FUnknown* context) {
    api.reset();
    effects.clear();
    selfIndex = -1;
    void* found = nullptr;
    if (context && context->queryInterface(reaper::IReaperHostApplication_iid, &found) == Steinberg::kResultOk) {
        api = std::make_unique<Api>(static_cast<reaper::IReaperHostApplication*>(found));
        if (!api->ready()) api.reset();
    }
}

bool ReaperLink::scan() {
    effects.clear();
    selfIndex = -1;
    if (!api) return false;
    if (listTrack()) { searchAgain(); return true; }
    if (api->given()) return false;
    // Looking through every project is slow, so look less often once there is probably nothing to find.
    if (searchWait-- > 0) return false;
    searchWait = ++searches < 20 ? 1 : 40;
    for (int p = 0; auto* project = api->projectAt(p, nullptr, 0); ++p) {
        api->foundProject = project;
        for (int t = -1; t < api->trackCount(project); ++t) {
            api->foundTrack = t < 0 ? api->master(project) : api->trackAt(project, t);
            if (listTrack()) { searchAgain(); return true; }
        }
    }
    api->foundTrack = nullptr;
    api->foundProject = nullptr;
    return false;
}
bool ReaperLink::listTrack() {
    auto* track = api->track();
    if (!track) return false;
    std::vector<int> top, containers;
    for (int i = 0; i < api->count(track); ++i) top.push_back(i);
    return listChain(top, containers);
}
bool ReaperLink::listChain(const std::vector<int>& addresses, std::vector<int>& containers) {
    auto* track = api->track();
    std::vector<Fx> found;
    int self = -1;
    for (int address : addresses) {
        Fx fx;
        fx.address = address;
        fx.index = int(found.size());
        fx.guid = api->text(api->fxGuid(track, address));
        char text[512] {};
        api->fxName(track, address, text, int(sizeof text));
        // "VST3i: Name (Maker)" becomes a name and a kind. A renamed effect has no prefix.
        const auto full = String::fromUTF8(text), original = api->config(address, "original_name"), prefix = original.upToFirstOccurrenceOf(": ", false, false);
        const bool hasPrefix = original.contains(": ") && prefix.length() <= 6;
        fx.name = full.startsWith(prefix + ": ") ? full.fromFirstOccurrenceOf(": ", false, false) : full;
        const auto maker = fx.name.endsWithChar(')') ? fx.name.fromLastOccurrenceOf(" (", false, false).dropLastCharacters(1) : String();
        if (maker.isNotEmpty() && full != fx.name) fx.name = fx.name.upToLastOccurrenceOf(" (", false, false);
        fx.kind = (hasPrefix ? prefix : String("Container")) + (maker.isNotEmpty() ? " - " + maker : String());
        fx.enabled = api->getEnabled(track, address);
        char value[256] {};
        if (original.contains(product) && api->valueText(track, address, tagParameter, value, int(sizeof value)) && String::fromUTF8(value) == tag) { fx.self = true; self = fx.index; }
        found.push_back(std::move(fx));
    }
    if (self >= 0) { effects = std::move(found); selfIndex = self; around = containers; return true; }
    for (int address : addresses) {
        const auto inside = api->inside(address);
        if (inside.empty()) continue;
        containers.push_back(address);
        if (listChain(inside, containers)) return true;
        containers.pop_back();
    }
    return false;
}
const ReaperLink::Fx* ReaperLink::find(const std::string& guid) const {
    for (const auto& fx : effects) if (!guid.empty() && fx.guid.toStdString() == guid) return &fx;
    return nullptr;
}
void ReaperLink::open(const std::string& guid) const { if (const auto* fx = find(guid)) api->show(api->track(), fx->address, 3); }

// ---- Parameters ----

std::vector<ReaperLink::Parameter> ReaperLink::parameters(const Fx& fx) const {
    std::vector<Parameter> result;
    auto* track = api ? api->track() : nullptr;
    if (!track) return result;
    // Switching an effect or its Delta by loudness makes no sense.
    const int skipped[] { api->findParam(track, fx.address, ":bypass"), api->findParam(track, fx.address, ":delta") };
    for (int p = 0; p < api->paramCount(track, fx.address); ++p) {
        if (p == skipped[0] || p == skipped[1]) continue;
        const auto name = parameterName(fx.guid.toStdString(), p);
        if (name.isEmpty() || (p < skipped[0] && name == "Bypass")) continue; // some plugins list their own copy
        result.push_back({ p, name, api->taken(fx.address, p) });
    }
    return result;
}
String ReaperLink::parameterName(const std::string& guid, int parameter) const {
    char text[512] {};
    const auto* fx = find(guid);
    return fx && api->paramName(api->track(), fx->address, parameter, text, int(sizeof text)) ? String::fromUTF8(text) : String();
}
double ReaperLink::value(const std::string& guid, int parameter) const {
    const auto* fx = find(guid);
    return fx && parameter >= 0 && parameter < api->paramCount(api->track(), fx->address) ? api->getValue(api->track(), fx->address, parameter) : -1.0;
}
String ReaperLink::describe(const std::string& guid, int parameter, double value) const {
    char text[256] {};
    if (const auto* fx = find(guid); fx && api->format(api->track(), fx->address, parameter, value, text, int(sizeof text)) && text[0] != 0) {
        const auto words = String::fromUTF8(text).trim();
        // Some JSFX show every decimal of a bare number.
        const bool bare = words.containsOnly("+-.0123456789") && words.fromFirstOccurrenceOf(".", false, false).length() > 2;
        return bare ? String(words.getDoubleValue(), 2) : words;
    }
    return String(roundToInt(value * 100)) + "%";
}
bool ReaperLink::ownsLink(int address, int parameter, int source) const {
    const auto field = [&](const char* name) { return api->config(address, Api::key(parameter, name)); };
    return field("mod.active").getIntValue() != 0 && field("plink.active").getIntValue() == 1 && field("plink.effect") == String(selfIndex) && field("plink.param") == String(source);
}
bool ReaperLink::attach(const std::string& guid, int parameter, int source) {
    const auto* fx = find(guid);
    if (!connected() || !fx || fx->self || parameter < 0 || parameter >= api->paramCount(api->track(), fx->address)) return false;
    if (ownsLink(fx->address, parameter, source)) return true;
    if (api->taken(fx->address, parameter)) return false; // someone else's automation is never replaced
    // REAPER takes the baseline in the parameter's own units but adds the source in normalized ones, and the two
    // don't always match up linearly. From the minimum at full scale, the parameter equals our output exactly.
    double low = 0, high = 1;
    api->paramRange(api->track(), fx->address, parameter, &low, &high);
    const std::pair<const char*, String> fields[] { { "mod.active", "1" }, { "mod.baseline", String(low, 9) }, { "plink.effect", String(selfIndex) },
        { "plink.param", String(source) }, { "plink.scale", "1" }, { "plink.offset", "0" }, { "plink.active", "1" } };
    for (const auto& [field, value] : fields) api->set(fx->address, Api::key(parameter, field), value);
    return ownsLink(fx->address, parameter, source);
}
void ReaperLink::release(const std::string& guid, int parameter, int source, double rest) {
    const auto* fx = find(guid);
    if (!connected() || !fx || !ownsLink(fx->address, parameter, source)) return;
    api->set(fx->address, Api::key(parameter, "plink.active"), "0");
    api->set(fx->address, Api::key(parameter, "mod.active"), "0");
    // REAPER leaves the last linked value behind. Setting one is a step in its undo list, so only do it if needed.
    if (std::abs(api->getValue(api->track(), fx->address, parameter) - rest) > 1e-4) api->setValue(api->track(), fx->address, parameter, rest);
}
ReaperLink::State ReaperLink::stateOf(const std::string& guid, int parameter, int source) const {
    const auto* fx = find(guid);
    if (!fx || parameter < 0 || parameter >= api->paramCount(api->track(), fx->address)) return State::missing;
    return ownsLink(fx->address, parameter, source) ? State::ok : api->taken(fx->address, parameter) ? State::conflict : State::lost;
}
std::string ReaperLink::linkedTo(int parameter, int source) const {
    if (connected()) for (const auto& fx : effects) if (!fx.self && ownsLink(fx.address, parameter, source)) return fx.guid.toStdString();
    return {};
}
ReaperLink::Touched ReaperLink::lastTouched() const {
    int track = -1, item = -1, take = -1, address = -1, parameter = -1;
    if (!connected() || !api->touched(0, &track, &item, &take, &address, &parameter)) return {};
    auto* owner = track < 0 ? api->master(api->project()) : api->trackAt(api->project(), track);
    if (item < 0 && owner == api->track())
        for (const auto& fx : effects) if (fx.address == address) return fx.self ? Touched() : Touched { fx.guid.toStdString(), parameter, value(fx.guid.toStdString(), parameter), false };
    Touched other; other.elsewhere = true; other.parameter = parameter;
    if (owner && item < 0) { other.guid = api->text(api->fxGuid(owner, address)).toStdString(); other.value = api->getValue(owner, address, parameter); }
    return other;
}

// ---- Listening to other tracks ----

uint64 ReaperLink::heardChannels(int input) const {
    if (!connected()) return 0;
    const int self = effects[size_t(selfIndex)].address;
    uint64 channels = api->pins(self, false, firstPin(input)) | api->pins(self, false, firstPin(input) + 1);
    for (auto box = around.rbegin(); box != around.rend(); ++box) { // from the inside out
        uint64 outer = 0; int ins = 0;
        api->inOut(api->track(), *box, &ins, nullptr);
        for (int pin = 0; pin < jmin(64, ins); ++pin) if (channels >> pin & 1) outer |= api->pins(*box, false, pin);
        channels = outer;
    }
    const int width = int(api->trackInfo(api->track(), "I_NCHAN"));
    return width < 64 ? channels & ((uint64(1) << width) - 1) : channels;
}
std::vector<ReaperLink::Track> ReaperLink::tracks() const {
    std::vector<Track> result;
    auto* own = connected() ? api->track() : nullptr;
    if (!own) return result;
    for (int i = 0; i < api->trackCount(api->project()); ++i) {
        auto* t = api->trackAt(api->project(), i);
        if (t == own) continue;
        const int native = api->trackColour(t);
        int r = 0, g = 0, b = 0;
        if (native) api->colour(native & 0xffffff, &r, &g, &b);
        std::vector<MediaTrack*> seen;
        result.push_back({ api->text(api->trackGuid(t)), api->nameOf(t), native ? Colour(uint8(r), uint8(g), uint8(b)) : Colour(), api->reaches(own, t, seen) });
    }
    return result;
}
std::vector<ReaperLink::Track> ReaperLink::listening(int input) const {
    std::vector<Track> result;
    const auto channels = heardChannels(input) & ~uint64(3); // the track's own sound is on 1 and 2
    if (channels) for (const auto& r : api->receives(api->track())) if (r.channels & channels) result.push_back({ api->text(api->trackGuid(r.from)), api->nameOf(r.from), {}, false });
    return result;
}
String ReaperLink::listenTo(const String& guid, const String& instead, int input, bool* made) {
    auto* own = connected() ? api->track() : nullptr;
    if (!own) return "This needs REAPER";
    if (own == api->master(api->project())) return "Tracks can't send to the master";
    MediaTrack* from = nullptr;
    for (int i = 0; i < api->trackCount(api->project()); ++i) if (auto* t = api->trackAt(api->project(), i); api->text(api->trackGuid(t)) == guid) from = t;
    std::vector<MediaTrack*> seen;
    if (!from || from == own) return "That track is gone";
    if (api->reaches(own, from, seen)) return "That track already hears this one, so it would feed back";
    if (instead.isNotEmpty() && instead != guid) stopListening(instead, input); // only now that the new one is known to work

    constexpr int most = 32;
    const auto maskOf = [](int pair) { return uint64(3) << (pair * 2); }; // pairs count from 0
    uint64 used = 3;
    int pair = -1;
    const auto receives = api->receives(own);
    for (const auto& r : receives) used |= r.channels;
    for (int fx = 0; fx < api->count(own); ++fx) { int outs = 0; api->inOut(own, fx, nullptr, &outs); for (int pin = 0; pin < jmin(64, outs); ++pin) used |= api->pins(fx, true, pin); }
    bool already = false;
    for (const auto& r : receives) if (r.from == from && r.first >= 2 && r.first % 2 == 0 && r.channels == maskOf(r.first / 2)) {
        pair = r.first / 2; already = true; // unless something else is mixed in with it
        for (const auto& other : receives) if (other.index != r.index && (other.channels & r.channels)) { pair = -1; already = false; }
        if (already) break;
    }
    for (int p = 1; pair < 0 && p < most; ++p) if (!(used & maskOf(p))) pair = p;
    if (pair < 0) return "This track has no spare channels";

    api->holdRefresh(1);
    const int need = pair * 2 + 2, have = int(api->trackInfo(own, "I_NCHAN")), sent = int(api->trackInfo(own, "C_MAINSEND_NCH"));
    // The parent gets every channel unless told otherwise, and would then hear the other track twice.
    if (sent == 0 || sent > pair * 2) api->setTrackInfo(own, "C_MAINSEND_NCH", jmin(have, pair * 2));
    if (have < need) api->setTrackInfo(own, "I_NCHAN", need);
    int inner = pair;
    for (int box : around) {
        int ins = 0, next = -1;
        api->inOut(own, box, &ins, nullptr);
        const auto heard = [&](int p) { return api->pins(box, false, p * 2) | api->pins(box, false, p * 2 + 1); };
        for (int p = 1; next < 0 && p < ins / 2; ++p) if (heard(p) == maskOf(inner)) next = p;
        for (int p = 1; next < 0 && p < most; ++p) if (p * 2 + 1 >= ins || heard(p) == 0) next = p;
        if (next < 0) { api->holdRefresh(-1); return "The container has no spare channels"; }
        for (const char* key : { "container_nch", "container_nch_in" }) if (api->config(box, key).getIntValue() < next * 2 + 2) api->set(box, key, String(next * 2 + 2));
        api->wire(box, next * 2, uint64(1) << (inner * 2));
        api->wire(box, next * 2 + 1, uint64(1) << (inner * 2 + 1));
        inner = next;
    }
    const int self = effects[size_t(selfIndex)].address;
    api->wire(self, firstPin(input), uint64(1) << (inner * 2));
    api->wire(self, firstPin(input) + 1, uint64(1) << (inner * 2 + 1));
    bool ok = already;
    if (made) *made = !already;
    if (!already) if (const int send = api->addSend(from, own); send >= 0) {
        api->setSendInfo(from, 0, send, "I_SRCCHAN", 0);
        api->setSendInfo(from, 0, send, "I_DSTCHAN", pair * 2);
        ok = true;
    }
    api->holdRefresh(-1);
    api->adjustWindows(false);
    return ok ? String() : String("REAPER couldn't make the send");
}
void ReaperLink::stopListening(const String& guid, int input) {
    auto* own = connected() ? api->track() : nullptr;
    if (!own) return;
    const auto channels = heardChannels(input) & ~uint64(3);
    // Anything else on the track that hears those channels, other than the containers around us
    const int self = around.empty() ? effects[size_t(selfIndex)].address : around.front();
    for (int fx = 0; fx < api->count(own); ++fx) {
        int ins = 0;
        if (fx == self) continue;
        api->inOut(own, fx, &ins, nullptr);
        for (int pin = 0; pin < jmin(64, ins); ++pin) if (api->pins(fx, false, pin) & channels) return;
    }
    if (around.size() > 1 && effects.size() > 1) return; // hard to tell in nested containers, so leave it
    if (!around.empty()) {
        const int me = effects[size_t(selfIndex)].address;
        const auto inside = (api->pins(me, false, firstPin(input)) | api->pins(me, false, firstPin(input) + 1)) & ~uint64(3);
        for (const auto& fx : effects) if (!fx.self) {
            int ins = 0;
            api->inOut(own, fx.address, &ins, nullptr);
            for (int pin = 0; pin < jmin(64, ins); ++pin) if (api->pins(fx.address, false, pin) & inside) return;
        }
    }
    for (const auto& r : api->receives(own)) if ((r.channels & channels) == r.channels && api->text(api->trackGuid(r.from)) == guid) { api->removeSend(own, -1, r.index); break; }
}

const void* ReaperLink::project() const { return connected() ? api->project() : nullptr; }
void ReaperLink::beginUndo() const { if (api) api->undoBegin(api->project()); }
void ReaperLink::endUndo(const String& name, int what) const { if (api) api->undoEnd(api->project(), name.toRawUTF8(), what); }
String ReaperLink::nextUndo(bool redo) const {
    const auto ask = !api ? nullptr : redo ? api->canRedo : api->canUndo;
    const char* name = ask ? ask(api->project()) : nullptr;
    return name ? String::fromUTF8(name) : String();
}
void ReaperLink::undo(bool redo) const { if (const auto go = !api ? nullptr : redo ? api->doRedo : api->doUndo) go(api->project()); }
