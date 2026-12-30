#include "ReaperLink.h"
#include "ReaperChainApi.h"
using namespace juce;
using reaper::MediaTrack;
using reaper::ReaProject;

struct ReaperLink::Api : ReaperChain::Api {
    using ReaperChain::Api::Api;
    REAPER_API(int, getPins, "TrackFX_GetPinMappings", MediaTrack*, int, int, int, int*);
    REAPER_API(bool, setPins, "TrackFX_SetPinMappings", MediaTrack*, int, int, int, int, int);
    REAPER_API(int, inOut, "TrackFX_GetIOSize", MediaTrack*, int, int*, int*);
    REAPER_API(MediaTrack*, parent, "GetParentTrack", MediaTrack*);
    REAPER_API(const void*, trackGuid, "GetTrackGUID", MediaTrack*);
    REAPER_API(int, trackColour, "GetTrackColor", MediaTrack*);
    REAPER_API(bool, setTrackInfo, "SetMediaTrackInfo_Value", MediaTrack*, const char*, double);
    REAPER_API(int, sendCount, "GetTrackNumSends", MediaTrack*, int);
    REAPER_API(void*, send, "GetSetTrackSendInfo", MediaTrack*, int, int, const char*, void*);
    REAPER_API(double, sendInfo, "GetTrackSendInfo_Value", MediaTrack*, int, int, const char*);
    REAPER_API(bool, setSendInfo, "SetTrackSendInfo_Value", MediaTrack*, int, int, const char*, double);
    REAPER_API(int, addSend, "CreateTrackSend", MediaTrack*, MediaTrack*);
    REAPER_API(bool, removeSend, "RemoveTrackSend", MediaTrack*, int, int);
    REAPER_API(void, adjustWindows, "TrackList_AdjustWindows", bool);
    REAPER_API(const char*, canUndo, "Undo_CanUndo2", ReaProject*); // these four aren't needed for anything else
    REAPER_API(const char*, canRedo, "Undo_CanRedo2", ReaProject*);
    REAPER_API(int, doUndo, "Undo_DoUndo2", ReaProject*);
    REAPER_API(int, doRedo, "Undo_DoRedo2", ReaProject*);
    bool ready() const { return ReaperChain::Api::ready() && touched && getPins && setPins && inOut && parent && trackGuid && trackColour && setTrackInfo && sendCount && send && sendInfo && setSendInfo && addSend && removeSend && adjustWindows; }

    uint64 pins(int fx, bool output, int pin) const {
        int high = 0; const int low = getPins(track(), fx, output, pin, &high);
        return uint64(uint32(low)) | uint64(uint32(high)) << 32;
    }
    void wire(int fx, int pin, uint64 channels) const { if (pins(fx, false, pin) != channels) setPins(track(), fx, 0, pin, int(uint32(channels)), int(uint32(channels >> 32))); }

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

std::unique_ptr<ReaperChain::Api> ReaperLink::makeApi(Steinberg::FUnknown* context) {
    auto made = reaper::connect<Api>(context);
    api = made.get();
    return made;
}

// ---- Listening to other tracks ----

uint64 ReaperLink::heardChannels(int input) const {
    if (!connected()) return 0;
    const int me = self().address;
    uint64 channels = api->pins(me, false, firstPin(input)) | api->pins(me, false, firstPin(input) + 1);
    for (auto box = containers().rbegin(); box != containers().rend(); ++box) { // from the inside out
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
        std::vector<MediaTrack*> seen;
        result.push_back({ api->text(api->trackGuid(t)), api->nameOf(t), api->colourOf(api->trackColour(t), Colour()), api->reaches(own, t, seen) });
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
    for (int box : containers()) {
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
    const int me = self().address;
    api->wire(me, firstPin(input), uint64(1) << (inner * 2));
    api->wire(me, firstPin(input) + 1, uint64(1) << (inner * 2 + 1));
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
    // Anything else on the track that hears those channels, other than the containers containers() us
    const int ours = containers().empty() ? self().address : containers().front();
    for (int fx = 0; fx < api->count(own); ++fx) {
        int ins = 0;
        if (fx == ours) continue;
        api->inOut(own, fx, &ins, nullptr);
        for (int pin = 0; pin < jmin(64, ins); ++pin) if (api->pins(fx, false, pin) & channels) return;
    }
    if (containers().size() > 1 && chain().size() > 1) return; // hard to tell in nested containers, so leave it
    if (!containers().empty()) {
        const int me = self().address;
        const auto inside = (api->pins(me, false, firstPin(input)) | api->pins(me, false, firstPin(input) + 1)) & ~uint64(3);
        for (const auto& fx : chain()) if (!fx.self) {
            int ins = 0;
            api->inOut(own, fx.address, &ins, nullptr);
            for (int pin = 0; pin < jmin(64, ins); ++pin) if (api->pins(fx.address, false, pin) & inside) return;
        }
    }
    for (const auto& r : api->receives(own)) if ((r.channels & channels) == r.channels && api->text(api->trackGuid(r.from)) == guid) { api->removeSend(own, -1, r.index); break; }
}

String ReaperLink::nextUndo(bool redo) const {
    const auto ask = !api ? nullptr : redo ? api->canRedo : api->canUndo;
    const char* name = ask ? ask(api->project()) : nullptr;
    return name ? String::fromUTF8(name) : String();
}
void ReaperLink::undo(bool redo) const { if (const auto go = !api ? nullptr : redo ? api->doRedo : api->doUndo) go(api->project()); }
