#include "WriterLink.h"
#include "../../Shared/ReaperChainApi.h"
using namespace juce;
using reaper::MediaTrack; using reaper::ReaProject;
using writer::Part;
struct MediaItem; struct MediaItem_Take; struct PCM_source;

namespace {
constexpr int applyAsMidi = 40436, deleteActiveTake = 40129;
constexpr double longestRing = 16;                          // quarter notes
constexpr const char* markKey = "P_EXT:GraymanWriter", *offKey = "P_EXT:GraymanWriterOff", *toKey = "P_EXT:GraymanWriterTo";
constexpr const char* nothingChosen = "Select a MIDI item on this track, or a time range", *nothingCame = "No MIDI came out of the effects, so nothing was written",
    *stopped = "REAPER stopped before it was done, so nothing was written", *refused = "REAPER couldn't write these notes. Undo to go back.";
String barsOf(int from, int to) { return from == to ? "Bar " + String(from) : "Bars " + String(from) + " to " + String(to); }
}

struct WriterLink::Api : ReaperChain::Api {
    using ReaperChain::Api::Api;
    REAPER_API(int, itemCount, "CountTrackMediaItems", MediaTrack*);
    REAPER_API(MediaItem*, itemAt, "GetTrackMediaItem", MediaTrack*, int);
    REAPER_API(int, selectedCount, "CountSelectedMediaItems", ReaProject*);
    REAPER_API(MediaItem*, selectedAt, "GetSelectedMediaItem", ReaProject*, int);
    REAPER_API(double, itemValue, "GetMediaItemInfo_Value", MediaItem*, const char*);
    REAPER_API(bool, setItemValue, "SetMediaItemInfo_Value", MediaItem*, const char*, double);
    REAPER_API(void, select, "SetMediaItemSelected", MediaItem*, bool);
    REAPER_API(bool, deleteItem, "DeleteTrackMediaItem", MediaTrack*, MediaItem*);
    REAPER_API(MediaItem*, newItem, "CreateNewMIDIItemInProj", MediaTrack*, double, double, const bool*);
    REAPER_API(int, takeCount, "CountTakes", MediaItem*);
    REAPER_API(MediaItem_Take*, takeAt, "GetTake", MediaItem*, int);
    REAPER_API(MediaItem_Take*, activeTake, "GetActiveTake", MediaItem*);
    REAPER_API(void, activate, "SetActiveTake", MediaItem_Take*);
    REAPER_API(bool, takeText, "GetSetMediaItemTakeInfo_String", MediaItem_Take*, const char*, char*, bool);
    REAPER_API(bool, trackText, "GetSetMediaTrackInfo_String", MediaTrack*, const char*, char*, bool);
    REAPER_API(double, takeValue, "GetMediaItemTakeInfo_Value", MediaItem_Take*, const char*);
    REAPER_API(bool, isMidi, "TakeIsMIDI", MediaItem_Take*);
    REAPER_API(int, countEvents, "MIDI_CountEvts", MediaItem_Take*, int*, int*, int*);
    REAPER_API(bool, getNote, "MIDI_GetNote", MediaItem_Take*, int, bool*, bool*, double*, double*, int*, int*, int*);
    REAPER_API(bool, getAll, "MIDI_GetAllEvts", MediaItem_Take*, char*, int*);
    REAPER_API(bool, setAll, "MIDI_SetAllEvts", MediaItem_Take*, const char*, int);
    REAPER_API(void, sort, "MIDI_Sort", MediaItem_Take*);
    REAPER_API(double, toTicks, "MIDI_GetPPQPosFromProjQN", MediaItem_Take*, double);
    REAPER_API(double, toQuarters, "MIDI_GetProjQNFromPPQPos", MediaItem_Take*, double);
    REAPER_API(PCM_source*, sourceOf, "GetMediaItemTake_Source", MediaItem_Take*);
    REAPER_API(double, sourceLength, "GetMediaSourceLength", PCM_source*, bool*);
    REAPER_API(double, timeOf, "TimeMap2_QNToTime", ReaProject*, double);
    REAPER_API(double, quartersOf, "TimeMap2_timeToQN", ReaProject*, double);
    REAPER_API(int, measure, "TimeMap_QNToMeasures", ReaProject*, double, double*, double*);
    REAPER_API(void, timeSelection, "GetSet_LoopTimeRange2", ReaProject*, bool, bool, double*, double*, bool);
    REAPER_API(int, playState, "GetPlayStateEx", ReaProject*);
    REAPER_API(double, playPosition, "GetPlayPosition2Ex", ReaProject*);
    REAPER_API(double, cursor, "GetCursorPositionEx", ReaProject*);
    REAPER_API(void, moveCursor, "SetEditCurPos2", ReaProject*, double, bool, bool);
    REAPER_API(void, startPlaying, "OnPlayButtonEx", ReaProject*);
    REAPER_API(void, stopPlaying, "OnStopButtonEx", ReaProject*);
    REAPER_API(void, command, "Main_OnCommandEx", int, int, ReaProject*);
    REAPER_API(int, changeCount, "GetProjectStateChangeCount", ReaProject*);
    REAPER_API(void, setEnabled, "TrackFX_SetEnabled", MediaTrack*, int, bool);
    REAPER_API(bool, setTrackInfo, "SetMediaTrackInfo_Value", MediaTrack*, const char*, double);
    REAPER_API(void, insertTrack, "InsertTrackAtIndex", int, bool);
    REAPER_API(void, deleteTrack, "DeleteTrack", MediaTrack*);
    REAPER_API(const void*, trackGuid, "GetTrackGUID", MediaTrack*);
    REAPER_API(void, adjustWindows, "TrackList_AdjustWindows", bool);
    REAPER_API(void, redraw, "UpdateArrange");
    REAPER_API(const char*, extState, "GetExtState", const char*, const char*);
    REAPER_API(void, setExtState, "SetExtState", const char*, const char*, const char*, bool);
    bool ready() const {
        return ReaperChain::Api::ready() && itemCount && itemAt && selectedCount && selectedAt && itemValue && setItemValue && select && deleteItem && newItem && takeCount && takeAt && activeTake && activate && takeText && takeValue && trackText
            && isMidi && countEvents && getNote && getAll && setAll && sort && toTicks && toQuarters && sourceOf && sourceLength && timeOf && quartersOf && measure && timeSelection && playState && playPosition && cursor && moveCursor
            && startPlaying && stopPlaying && command && changeCount && setEnabled && setTrackInfo && insertTrack && deleteTrack && trackGuid && adjustWindows && redraw && extState && setExtState;
    }
    // REAPER asks for room, and doesn't say how much is needed.
    template <class Get> static String textFrom(Get get) { HeapBlock<char> s(65536, true); return get(s.get()) ? String::fromUTF8(s.get()) : String(); }
    using Effects::text;
    String text(MediaItem_Take* t, const char* key) const { return textFrom([&](char* s) { return takeText(t, key, s, false); }); }
    String text(MediaTrack* t, const char* key) const { return textFrom([&](char* s) { return trackText(t, key, s, false); }); }
    void setText(MediaItem_Take* t, const char* key, const String& words) const { std::string s = words.toStdString(); takeText(t, key, s.data(), true); }
    void setText(MediaTrack* t, const char* key, const String& words) const { std::string s = words.toStdString(); trackText(t, key, s.data(), true); }
    std::optional<std::string> allOf(MediaItem_Take* take) const {
        for (int room = 1 << 16; room <= 1 << 28; room *= 4) {
            std::string s(size_t(room), 0); int size = room;
            if (getAll(take, s.data(), &size) && size >= 0 && size < room) { s.resize(size_t(size)); return s; }
        }
        return {};
    }
    bool put(MediaItem_Take* take, const std::string& list) const { if (!setAll(take, list.data(), int(list.size()))) return false; sort(take); return true; }
    double start(MediaItem* i) const { return itemValue(i, "D_POSITION"); }
    double length(MediaItem* i) const { return itemValue(i, "D_LENGTH"); }
    bool hasMidi(MediaItem* i) const { auto* t = activeTake(i); return t && isMidi(t); }
    double loopTicks(ReaProject* p, MediaItem* i, MediaItem_Take* t, double seconds) const { // the length of one round, or 0 if the item doesn't repeat
        bool quarters = false; const double size = sourceLength(sourceOf(t), &quarters), from = quartersOf(p, start(i)), rate = std::max(1e-3, takeValue(t, "D_PLAYRATE"));
        if (!quarters || size <= 0 || itemValue(i, "B_LOOPSRC") <= 0) return 0;
        const double ticks = std::round(size * (toTicks(t, from + 1) - toTicks(t, from)) / rate);
        return ticks > 0 && (toTicks(t, quartersOf(p, start(i) + seconds)) > ticks + 1 || toTicks(t, from) < -1) ? ticks : 0;
    }
    void read(MediaItem* item, MediaItem_Take* take, ReaProject* p, Part& out, double seconds = -1) const { // seconds: how much of it, if not all
        if (seconds < 0) seconds = length(item);
        const writer::Span s { quartersOf(p, start(item)), quartersOf(p, start(item) + seconds) };
        int n = 0; countEvents(take, &n, nullptr, nullptr);
        const double loop = loopTicks(p, item, take, seconds), from = toTicks(take, s.from), to = toTicks(take, s.to);
        const int first = loop > 0 ? int(std::floor(from / loop)) : 0, last = loop > 0 ? int(std::ceil(to / loop)) : 1;
        for (int k = 0; k < n; ++k) {
            bool chosen, muted; double a, b; int channel, pitch, velocity;
            if (!getNote(take, k, &chosen, &muted, &a, &b, &channel, &pitch, &velocity) || muted) continue;
            for (int round = first; round < last && out.notes.size() < 100000; ++round) {
                const double x = std::max(from, a + round * loop), y = std::min(to, b + round * loop);
                if (y > x) out.notes.push_back({ toQuarters(take, x), toQuarters(take, y), channel, pitch, velocity });
            }
        }
    }
    String guidOf(MediaTrack* t) const { return ReaperChain::Api::text(trackGuid(t)); }
    MediaTrack* byGuid(ReaProject* p, const String& guid) const { if (guid.isNotEmpty()) for (int i = 0; i < trackCount(p); ++i) if (auto* t = trackAt(p, i); guidOf(t) == guid) return t; return nullptr; }
};
std::unique_ptr<ReaperChain::Api> WriterLink::makeApi(Steinberg::FUnknown* context) { auto made = reaper::connect<Api>(context); api = made.get(); return made; }

// What we leave on a take we wrote, to know it again. REAPER saves it with the project, and its undo covers it.
struct WriterLink::Mark {
    String stamp, source;                                   // source: the take with the original notes
    int index = 0; bool made = false;                       // made: we made the item too
    double was = 0, is = 0;                                 // the item's length before and after
    String text() const { return StringArray { "1", stamp, source.isEmpty() ? "-" : source, String(index), made ? "1" : "0", String(was, 9), String(is, 9) }.joinIntoString(" "); }
    static std::optional<Mark> read(const String& s) {
        const auto w = StringArray::fromTokens(s, " ", "");
        if (w.size() < 7 || w[0] != "1") return {};
        return Mark { w[1], w[2], w[3].getIntValue(), w[4] == "1", w[5].getDoubleValue(), w[6].getDoubleValue() };
    }
    struct Found;
    static std::optional<Found> in(const Api&, MediaItem*, bool alone = false); // the newest one. alone: it needs no original beside it
    MediaItem_Take* original(const Api& a, MediaItem* item) const {
        for (int i = 0; i < a.takeCount(item); ++i) if (auto* t = a.takeAt(item, i); t && a.text(t, "GUID") == source) return t;
        if (auto* t = a.takeAt(item, index); t && !read(a.text(t, markKey))) return t; // a copied or split item has new ids
        for (int i = 0; i < a.takeCount(item); ++i) if (auto* t = a.takeAt(item, i); t && !read(a.text(t, markKey))) return t;
        return nullptr;
    }
};

struct WriterLink::Mark::Found { MediaItem_Take* take; Mark mark; bool edited; };
std::optional<WriterLink::Mark::Found> WriterLink::Mark::in(const Api& a, MediaItem* item, bool alone) {
    for (int i = a.takeCount(item); --i >= 0;) if (auto* t = a.takeAt(item, i); t && a.isMidi(t)) if (const auto m = read(a.text(t, markKey))) {
        if (!alone && !m->original(a, item)) continue; // someone kept only what was written, so it's theirs now
        const auto now = a.allOf(t); return Found { t, *m, !now || String(writer::stampOf(*now)) != m->stamp };
    }
    return {};
}

// Changes for a moment, all put back in the end: the selection, playing, and REAPER's drawing. One undo step around it.
struct WriterLink::Visit {
    Visit(const Api& a, String undoName) : api(a), project(a.project()), name(std::move(undoName)) {
        api.holdRefresh(1); api.undoBegin(project);
        for (int i = 0; i < api.selectedCount(project); ++i) chosen.push_back(api.selectedAt(project, i));
        cursor = api.cursor(project); position = api.playPosition(project);
        playing = (api.playState(project) & 3) == 1;
        if (playing) api.stopPlaying(project);
    }
    ~Visit() {
        choose(api, chosen);
        api.undoEnd(project, name.toRawUTF8(), -1);
        if (playing) { api.moveCursor(project, position, false, false); api.startPlaying(project); }
        api.moveCursor(project, cursor, false, false);
        api.holdRefresh(-1); api.adjustWindows(false); api.redraw();
    }
    static void choose(const Api& api, const std::vector<MediaItem*>& items) {
        auto* project = api.project();
        std::vector<MediaItem*> now; for (int i = 0; i < api.selectedCount(project); ++i) now.push_back(api.selectedAt(project, i));
        for (auto* i : now) api.select(i, false);
        for (auto* i : items) if (api.valid(project, i, "MediaItem*")) api.select(i, true);
    }
    static void removeTake(const Api& api, MediaItem* item, MediaItem_Take* take) { api.activate(take); choose(api, { item }); api.command(deleteActiveTake, 0, api.project()); }
    const Api& api; ReaProject* const project; String name;
    std::vector<MediaItem*> chosen;
    double cursor = 0, position = 0; bool playing = false;
    JUCE_DECLARE_NON_COPYABLE(Visit)
};

// ---- The effects before this one ----

bool WriterLink::holdsInstrument(int address) const {
    for (int inside : api->inside(address)) if (holdsInstrument(inside)) return true;
    const auto original = api->config(address, "original_name");
    return original.upToFirstOccurrenceOf(": ", false, false).endsWithChar('i') && original.indexOf(": ") <= 6;
}
bool WriterLink::follow(const std::vector<int>& addresses, size_t depth, std::vector<Effect>& out) const {
    auto* track = api->track();
    for (int address : addresses) {
        if (address == self().address) return true;
        if (depth < containers().size() && containers()[depth] == address) return follow(api->inside(address), depth + 1, out);
        char text[512] {}; api->fxName(track, address, text, int(sizeof text));
        auto name = String::fromUTF8(text);
        if (const int colon = name.indexOf(": "); colon > 0 && colon <= 6) name = name.substring(colon + 2);
        if (name.endsWithChar(')') && name.contains(" (")) name = name.upToLastOccurrenceOf(" (", false, false);
        name = name.fromLastOccurrenceOf("/", false, false); // a JSFX may show its folder
        out.push_back({ address, api->text(api->fxGuid(track, address)), name, api->getEnabled(track, address), holdsInstrument(address), false });
    }
    return false;
}
std::vector<WriterLink::Effect> WriterLink::before() const {
    std::vector<Effect> out;
    auto* track = connected() ? api->track() : nullptr;
    if (!track) return out;
    std::vector<int> top; for (int i = 0; i < api->count(track); ++i) top.push_back(i);
    follow(top, 0, out);
    const auto off = switchedOff();
    for (auto& e : out) e.switchedOff = !e.on && off.contains(e.guid);
    return out;
}
void WriterLink::show(const Effect& e) const { for (const auto& now : before()) if (now.guid == e.guid) { api->show(api->track(), now.address, 3); return; } }
StringArray WriterLink::switchedOff() const { return StringArray::fromTokens(api->text(api->track(), offKey), " ", ""); }
void WriterLink::rememberOff(const StringArray& guids) const { api->setText(api->track(), offKey, guids.joinIntoString(" ")); }

// ---- What to write ----

int WriterLink::changes() const { return connected() && api->project() ? api->changeCount(api->project()) : -1; }
uint64 WriterLink::glance() const {
    auto* track = connected() ? api->track() : nullptr; auto* project = track ? api->project() : nullptr;
    if (!project) return 0;
    uint64 h = 1469598103934665603ull;
    const auto mix = [&h](const auto& v) { uint64 bits = 0; static_assert(sizeof v <= 8); std::memcpy(&bits, &v, sizeof v); h = (h ^ bits) * 1099511628211ull; h ^= h >> 29; };
    double from = 0, to = 0; api->timeSelection(project, false, false, &from, &to, false);
    mix(api->changeCount(project)); mix(from); mix(to);
    for (int i = 0; i < api->itemCount(track); ++i) { auto* item = api->itemAt(track, i); mix(item); mix(api->start(item)); mix(api->length(item)); mix(api->itemValue(item, "B_UISEL")); mix(api->activeTake(item)); }
    for (const auto& e : before()) { mix(e.address); mix(e.on); mix(e.name.hash()); }
    return h;
}
std::vector<double> WriterLink::bars(writer::Span s, int& first) const {
    std::vector<double> out; first = 1;
    if (!connected()) return out;
    for (double at = s.from + 1e-6; at < s.to && out.size() < 5000;) {
        double from = 0, to = 0; const int n = api->measure(api->project(), at, &from, &to);
        if (out.empty()) first = n;
        out.push_back(from);
        if (!(to > from + 1e-6)) break;
        at = to + 1e-6;
    }
    return out;
}
void* WriterLink::destination(bool make) const {
    auto* project = api->project(); auto* track = api->track();
    if (auto* there = api->byGuid(project, api->text(track, toKey))) return there;
    if (!make) return nullptr;
    const int number = int(api->trackInfo(track, "IP_TRACKNUMBER")); // counts from 1, so this is the place below. 0 isn't found, and -1 is the master
    const int at = number > 0 ? number : 0;
    api->insertTrack(at, false);
    auto* made = api->trackAt(project, at);
    if (!made) return nullptr;
    api->setText(made, "P_NAME", api->nameOf(track) + " MIDI"); api->setText(track, toKey, api->guidOf(made));
    return made;
}
std::vector<void*> WriterLink::onDestination(writer::Span s) const { // what we wrote there, and nobody changed
    std::vector<void*> out;
    if (auto* there = static_cast<MediaTrack*>(destination(false))) for (int i = 0; i < api->itemCount(there); ++i) {
        auto* item = api->itemAt(there, i); const auto mark = Mark::in(*api, item, true);
        const double from = api->quartersOf(api->project(), api->start(item));
        if (mark && !mark->edited && from > s.from - .001 && from < s.to - .001) out.push_back(item);
    }
    return out;
}
WriterLink::Target WriterLink::target(Place place, std::optional<writer::Span> heard) const {
    Target t;
    auto* project = connected() ? api->project() : nullptr; auto* track = project ? api->track() : nullptr;
    if (!track) return t;
    std::vector<MediaItem*> all, chosen, inside;
    double from = 0, to = 0; api->timeSelection(project, false, false, &from, &to, false);
    for (int i = 0; i < api->itemCount(track); ++i) {
        auto* item = api->itemAt(track, i);
        if (!api->hasMidi(item) || !(api->length(item) > 0)) continue;
        all.push_back(item);
        if (api->itemValue(item, "B_UISEL") > 0) chosen.push_back(item);
        if (to > from && std::min(to, api->start(item) + api->length(item)) - std::max(from, api->start(item)) > .001) inside.push_back(item);
    }
    const auto take = [&](const std::vector<MediaItem*>& items) {
        for (auto* item : items) {
            Item x; x.item = item; double length = api->length(item);
            auto* source = api->activeTake(item);
            const auto mark = Mark::in(*api, item); const bool ours = mark && mark->take == source;
            if (ours) { source = mark->mark.original(*api, item); if (std::abs(length - mark->mark.is) < 1e-6) length = mark->mark.was; } // it may have grown, for what rings out
            x.span = { api->quartersOf(project, api->start(item)), api->quartersOf(project, api->start(item) + length) };
            x.repeats = api->loopTicks(project, item, source, length) > 0; x.end = api->quartersOf(project, api->start(item) + api->length(item));
            if (place == Place::item) x.written = ours; else x.written = !onDestination({ x.span.from, x.span.from + .002 }).empty();
            t.items.push_back(x);
        }
    };
    const auto makeNew = [&](writer::Span s, const String& what) { t.items.push_back({ nullptr, s, s.to, false, place == Place::track && !onDestination({ s.from, s.from + .002 }).empty() }); t.what = what; };
    if (!chosen.empty()) { take(chosen); t.what = chosen.size() == 1 ? String() : String(int(chosen.size())) + " selected items"; }
    else if (!inside.empty()) { take(inside); t.what = inside.size() == 1 ? String() : String(int(inside.size())) + " items in the time selection"; }
    else if (to > from) makeNew({ api->quartersOf(project, from), api->quartersOf(project, to) }, place == Place::item ? "A new item in the time selection" : "The time selection");
    else if (!all.empty()) { take(all); t.what = all.size() == 1 ? String() : "All " + String(int(all.size())) + " MIDI items on this track"; }
    else if (heard && heard->length() > writer::touching) {
        double a = 0, b = 0, unused = 0; api->measure(project, heard->from + 1e-3, &a, &unused); api->measure(project, heard->to - 1e-3, &unused, &b); // whole bars
        makeNew({ a, std::max(b, a + 1) }, "What you played");
    }
    if (t.items.empty()) return t;
    if (t.what.isEmpty()) { auto* item = static_cast<MediaItem*>(t.items[0].item); auto* named = api->activeTake(item); if (const auto mark = Mark::in(*api, item); mark && mark->take == named) named = mark->mark.original(*api, item); t.what = api->text(named, "P_NAME").upToFirstOccurrenceOf("\n", false, false); if (t.what.isEmpty()) t.what = "Unnamed item"; }
    t.span = t.items[0].span; t.allWritten = true;
    for (const auto& i : t.items) { t.span.from = std::min(t.span.from, i.span.from); t.span.to = std::max({ t.span.to, i.span.to, place == Place::item ? i.end : i.span.to }); t.anyWritten |= i.written; t.allWritten &= i.written; }
    { double a = 0, b = 0; const int from1 = api->measure(project, t.span.from + 1e-3, &a, &b), to1 = api->measure(project, t.span.to - 1e-3, &a, &b); t.where = barsOf(from1, to1); } // without room for the places, REAPER counts from 0
    if (place == Place::item) for (auto* item : all) { bool listed = false; for (const auto& i : t.items) listed = listed || i.item == item; if (!listed) { const auto mark = Mark::in(*api, item); t.others += !(mark && mark->take == api->activeTake(item)); } }
    return t;
}
Part WriterLink::original(const Target& t) const {
    Part out;
    if (connected()) for (const auto& i : t.items) if (auto* item = static_cast<MediaItem*>(i.item); item && api->valid(api->project(), item, "MediaItem*")) {
        auto* take = api->activeTake(item);
        if (const auto mark = Mark::in(*api, item); mark && mark->take == take) take = mark->mark.original(*api, item);
        if (take && api->isMidi(take)) api->read(item, take, api->project(), out, api->timeOf(api->project(), i.span.to) - api->start(item)); // not the part that rings out
    }
    return out;
}
Part WriterLink::written(const Target& t, Place place) const {
    Part out;
    if (!connected()) return out;
    for (const auto& i : t.items) {
        if (!i.written) continue;
        if (place == Place::track) { for (auto* p : onDestination({ i.span.from, i.span.from + .002 })) { auto* item = static_cast<MediaItem*>(p); api->read(item, api->activeTake(item), api->project(), out); } continue; }
        if (auto* item = static_cast<MediaItem*>(i.item); item && api->valid(api->project(), item, "MediaItem*")) api->read(item, api->activeTake(item), api->project(), out);
    }
    return out;
}

// ---- Doing it ----

String WriterLink::cannot() const {
    if (!connected()) return "This needs REAPER";
    if (api->projectAt(-1, nullptr, 0) != api->project()) return "Another project is in front. Go to this one first.";
    if (api->playState(api->project()) & 4) return "REAPER is recording. Stop it first.";
    if (api->trackInfo(api->track(), "I_FXEN") < .5) return "All effects of this track are switched off. Switch them on first.";
    if (!api->getEnabled(api->track(), self().address)) return "MIDI Writer is switched off, so it hears nothing. Switch it on first.";
    for (int box : containers()) if (!api->getEnabled(api->track(), box)) return "The container around MIDI Writer is switched off. Switch it on first.";
    return {};
}
// Lets REAPER run the effects over these items. Each then has a new take on top, and everything else is as it was.
bool WriterLink::apply(const Target& t, bool ring, const Listen* listen, std::vector<Part>& out, StringArray& sources) const {
    auto* project = api->project(); auto* track = api->track();
    struct Was { MediaItem* item; int takes; double length, loops, muted; };
    std::vector<Was> was; std::vector<writer::Span> spans;
    // The effects we switched off have to work for this, on the original notes.
    std::vector<int> asleep; for (const auto& e : before()) if (e.switchedOff) { asleep.push_back(e.address); api->setEnabled(track, e.address, true); }
    const double trackMuted = api->trackInfo(track, "B_MUTE"); if (trackMuted > 0) api->setTrackInfo(track, "B_MUTE", 0);
    for (const auto& i : t.items) {
        auto* item = static_cast<MediaItem*>(i.item);
        if (const auto mark = Mark::in(*api, item); mark && mark->take == api->activeTake(item)) api->activate(mark->mark.original(*api, item));
        sources.add(api->text(api->activeTake(item), "GUID"));
        was.push_back({ item, api->takeCount(item), api->length(item), api->itemValue(item, "B_LOOPSRC"), api->itemValue(item, "B_MUTE") });
        if (was.back().muted > 0) api->setItemValue(item, "B_MUTE", 0);
        auto span = i.span;
        if (!i.repeats) { if (ring) span.to += longestRing; api->setItemValue(item, "B_LOOPSRC", 0); }
        api->setItemValue(item, "D_LENGTH", api->timeOf(project, span.to) - api->start(item));
        spans.push_back(span);
    }
    Visit::choose(*api, [&] { std::vector<MediaItem*> all; for (const auto& w : was) all.push_back(w.item); return all; }());
    const auto run = [this, project] { api->command(applyAsMidi, 0, project); };
    if (listen) out = writer::sortOut((*listen)(run), spans); else run();
    bool all = true;
    for (const auto& w : was) {
        all = all && api->takeCount(w.item) == w.takes + 1 && api->hasMidi(w.item);
        api->setItemValue(w.item, "D_LENGTH", w.length); api->setItemValue(w.item, "B_LOOPSRC", w.loops); if (w.muted > 0) api->setItemValue(w.item, "B_MUTE", w.muted);
    }
    if (trackMuted > 0) api->setTrackInfo(track, "B_MUTE", trackMuted);
    for (int address : asleep) api->setEnabled(track, address, false);
    if (!all) for (const auto& w : was) if (api->takeCount(w.item) > w.takes) { Visit::choose(*api, { w.item }); api->command(deleteActiveTake, 0, project); }
    return all;
}
// The same without the takes. Everything is as it was in the end, but REAPER may still add an undo step.
bool WriterLink::listenOnly(const Target& wanted, bool ring, const Listen& listen, std::vector<Part>& out) const {
    auto t = wanted; std::vector<MediaItem*> made; std::vector<MediaItem_Take*> active;
    bool good = true;
    for (auto& i : t.items) if (!i.item) { auto* item = api->newItem(api->track(), api->timeOf(api->project(), i.span.from), api->timeOf(api->project(), i.span.to), nullptr); if (!item) { good = false; break; } i.item = item; made.push_back(item); }
    if (good) {
        for (const auto& i : t.items) active.push_back(api->activeTake(static_cast<MediaItem*>(i.item)));
        StringArray sources; good = apply(t, ring, &listen, out, sources);
        for (size_t k = 0; k < t.items.size(); ++k) { auto* item = static_cast<MediaItem*>(t.items[k].item); if (good) Visit::removeTake(*api, item, api->activeTake(item)); api->activate(active[k]); }
    }
    for (auto* item : made) api->deleteItem(api->track(), item);
    return good;
}
WriterLink::Outcome WriterLink::work(const Target& wanted, bool ring, const Listen& listen, std::vector<Part>& out) {
    if (const auto why = cannot(); why.isNotEmpty()) return { false, why };
    if (!wanted) return { false, nothingChosen };
    Visit visit(*api, "MIDI Writer: Preview");
    return listenOnly(wanted, ring, listen, out) ? Outcome { true, {} } : Outcome { false, stopped };
}

WriterLink::Outcome WriterLink::write(const Target& wanted, Place place, bool ring, const Listen& listen, const std::vector<Part>* given) {
    if (const auto why = cannot(); why.isNotEmpty()) return { false, why };
    if (!wanted) return { false, nothingChosen };
    if (given && given->size() != wanted.items.size()) return { false, nothingCame };
    auto* track = api->track(); auto* project = api->project();
    std::vector<Part> parts; if (given) parts = *given;
    size_t notes = 0; bool any = false;
    const auto count = [&] { notes = 0; any = false; for (const auto& p : parts) { notes += p.notes.size(); any = any || !p.empty(); } return any; };
    if (given && !count()) return { false, nothingCame };
    // Where an item ends: as it was, or where the last note rings out. Never into the next item.
    const auto endOf = [&](size_t k, MediaTrack* on) {
        const auto& i = wanted.items[k]; double end = i.span.to;
        if (ring && !i.repeats) for (const auto& n : parts[k].notes) end = std::max(end, n.end);
        for (int j = 0; j < api->itemCount(on); ++j) if (auto* other = api->itemAt(on, j); other != i.item) if (const double at = api->quartersOf(project, api->start(other)); at > i.span.from + .001 && at < end) end = std::max(i.span.to, at);
        return end;
    };
    const auto put = [&](MediaItem_Take* take, size_t k, writer::Span s) {
        Part p; writer::take(p, { s, parts[k] }, s); writer::tidy(p);
        return api->put(take, writer::toList(p, [&](double q) { return api->toTicks(take, q); }, api->toTicks(take, s.to)));
    };
    const auto stamp = [&](MediaItem_Take* take) { return String(writer::stampOf(api->allOf(take).value_or(std::string()))); };
    const auto said = [&](const String& rest) { return Outcome { true, String(int(notes)) + (notes == 1 ? " note written" : " notes written") + rest }; };

    if (place == Place::track) {
        Visit visit(*api, "MIDI Writer: Write to another track");
        if (!given) { if (!listenOnly(wanted, ring, listen, parts)) return { false, stopped }; if (!count()) return { false, nothingCame }; }
        auto* there = static_cast<MediaTrack*>(destination(true));
        if (!there) return { false, "REAPER couldn't make a track" };
        for (const auto& i : wanted.items) for (auto* old : onDestination({ i.span.from, i.span.from + .002 })) api->deleteItem(there, static_cast<MediaItem*>(old));
        // Anything else in the way stays, and the notes go to one more track.
        bool taken = false;
        for (int j = 0; j < api->itemCount(there); ++j) { auto* other = api->itemAt(there, j); const writer::Span o { api->quartersOf(project, api->start(other)), api->quartersOf(project, api->start(other) + api->length(other)) }; for (const auto& i : wanted.items) taken = taken || std::min(o.to, i.span.to) - std::max(o.from, i.span.from) > .001; }
        if (taken) { api->setText(track, toKey, {}); there = static_cast<MediaTrack*>(destination(true)); if (!there) return { false, "REAPER couldn't make a track" }; }
        for (size_t k = 0; k < parts.size(); ++k) {
            const writer::Span s { wanted.items[k].span.from, endOf(k, there) };
            auto* item = api->newItem(there, api->timeOf(project, s.from), api->timeOf(project, s.to), nullptr); auto* take = item ? api->activeTake(item) : nullptr;
            if (!take || !put(take, k, s)) return { false, refused };
            auto* from = static_cast<MediaItem*>(wanted.items[k].item);
            api->setText(take, "P_NAME", from ? api->text(api->activeTake(from), "P_NAME") : api->nameOf(track));
            Mark mark; mark.made = true; mark.was = mark.is = api->length(item); mark.stamp = stamp(take);
            api->setText(take, markKey, mark.text());
        }
        return said(" to the track \"" + api->nameOf(there) + "\". The effects here still play.");
    }

    Visit visit(*api, wanted.allWritten ? "MIDI Writer: Write again" : "MIDI Writer: Write");
    auto t = wanted; std::vector<MediaItem*> made;
    for (auto& i : t.items) if (!i.item) {
        auto* item = api->newItem(track, api->timeOf(project, i.span.from), api->timeOf(project, i.span.to), nullptr);
        if (!item) return { false, "REAPER couldn't make an item here" };
        api->setText(api->activeTake(item), "P_NAME", api->nameOf(track)); i.item = item; made.push_back(item);
    }
    // REAPER makes the takes even when the notes are known, because nothing else makes a MIDI take that isn't tied to another one.
    StringArray sources;
    bool good = apply(t, ring && !given, given ? nullptr : &listen, parts, sources);
    if (!good || (!given && !count())) {
        for (const auto& i : t.items) if (auto* item = static_cast<MediaItem*>(i.item); good) Visit::removeTake(*api, item, api->activeTake(item));
        for (size_t k = 0; k < t.items.size(); ++k) if (auto* item = static_cast<MediaItem*>(t.items[k].item)) if (const auto mark = Mark::in(*api, item); mark && t.items[k].written) api->activate(mark->take);
        for (auto* item : made) api->deleteItem(track, item);
        return { false, good ? nothingCame : stopped };
    }
    int kept = 0;
    for (size_t k = 0; k < t.items.size(); ++k) {
        auto* item = static_cast<MediaItem*>(t.items[k].item); auto* fresh = api->activeTake(item);
        const writer::Span s { t.items[k].span.from, endOf(k, track) };
        Mark mark; mark.source = sources[int(k)]; mark.made = std::find(made.begin(), made.end(), item) != made.end();
        mark.was = api->timeOf(project, t.items[k].span.to) - api->start(item);
        // The one from last time goes, unless someone worked on it. Then it stays, as a take like any other.
        for (auto old = Mark::in(*api, item); old; old = Mark::in(*api, item)) { mark.made = mark.made || old->mark.made; if (old->edited) { api->setText(old->take, markKey, {}); ++kept; } else Visit::removeTake(*api, item, old->take); }
        api->activate(fresh);
        mark.is = api->timeOf(project, s.to) - api->start(item); if (std::abs(mark.is - api->length(item)) > 1e-9) api->setItemValue(item, "D_LENGTH", mark.is);
        if (!put(fresh, k, s)) return { false, refused };
        for (int i = 0; i < api->takeCount(item); ++i) if (auto* x = api->takeAt(item, i); x && api->text(x, "GUID") == mark.source) { mark.index = i; const auto name = api->text(x, "P_NAME"); api->setText(fresh, "P_NAME", (name.isEmpty() ? api->nameOf(track) : name) + " (written)"); }
        mark.stamp = stamp(fresh); mark.is = api->length(item);
        api->setText(fresh, markKey, mark.text());
    }
    // What made the notes would play them a second time. From the first instrument on, it's sound, and that stays.
    StringArray off;
    for (const auto& e : before()) { if (e.instrument) break; if (e.on) { api->setEnabled(track, e.address, false); off.add(e.guid); } else if (e.switchedOff) off.add(e.guid); }
    rememberOff(off);
    String rest = off.isEmpty() ? "." : off.size() == 1 ? ". The effect that made them is off now." : ". The effects that made them are off now.";
    if (kept > 0) rest = ". The notes you had changed are still there, as a take.";
    return said(rest);
}

WriterLink::Outcome WriterLink::clear(const Target& t, Place place) {
    if (const auto why = cannot(); why.isNotEmpty()) return { false, why };
    auto* track = api->track();
    if (place == Place::track) {
        std::vector<void*> ours; for (const auto& i : t.items) for (auto* x : onDestination({ i.span.from, i.span.from + .002 })) ours.push_back(x);
        if (ours.empty()) return { false, "There is nothing here that MIDI Writer wrote, or you changed it since" };
        auto* there = static_cast<MediaTrack*>(destination(false));
        Visit visit(*api, "MIDI Writer: Clear");
        for (auto* x : ours) api->deleteItem(there, static_cast<MediaItem*>(x));
        if (api->itemCount(there) == 0 && api->count(there) == 0) { api->deleteTrack(there); api->setText(track, toKey, {}); return { true, "Cleared, with the track they were on" }; }
        return { true, "Cleared" };
    }
    std::vector<MediaItem*> ours; for (const auto& i : t.items) if (auto* item = static_cast<MediaItem*>(i.item); item && Mark::in(*api, item)) ours.push_back(item);
    bool off = false; for (const auto& e : before()) off = off || e.switchedOff;
    if (ours.empty() && !off) return { false, "There is nothing here that MIDI Writer wrote" };
    Visit visit(*api, "MIDI Writer: Clear");
    int kept = 0;
    for (auto* item : ours) {
        const auto found = Mark::in(*api, item); auto* original = found->mark.original(*api, item);
        const auto guid = api->text(original, "GUID");
        const bool grown = std::abs(api->length(item) - found->mark.is) < 1e-6;
        if (found->edited) { api->setText(found->take, markKey, {}); ++kept; } else Visit::removeTake(*api, item, found->take);
        for (int i = 0; i < api->takeCount(item); ++i) if (auto* x = api->takeAt(item, i); x && api->text(x, "GUID") == guid) api->activate(x);
        if (grown && !found->edited) api->setItemValue(item, "D_LENGTH", found->mark.was);
        if (found->mark.made && !found->edited && api->takeCount(item) == 1) { int n = 1, c = 1, x = 1; api->countEvents(api->activeTake(item), &n, &c, &x); if (n + c + x == 0) api->deleteItem(track, item); }
    }
    int left = 0;
    for (int i = 0; i < api->itemCount(track); ++i) { auto* item = api->itemAt(track, i); if (const auto mark = Mark::in(*api, item)) left += mark->take == api->activeTake(item); }
    String words = ours.empty() ? "The effects play again" : kept ? "Cleared. The notes you had changed are still there, as a take." : "Cleared. The original notes are back, and the effects play again.";
    if (left == 0) { for (const auto& e : before()) if (e.switchedOff) api->setEnabled(track, e.address, true); rememberOff({}); }
    else words = "Cleared. The effects stay off, because " + String(left) + (left == 1 ? " more item here has" : " more items here have") + " written notes.";
    return { true, words };
}

String WriterLink::asked() {
    if (!api) return {};
    const auto words = StringArray::fromTokens(String::fromUTF8(api->extState("GraymanWriter", "ask")), " ", ""); // the track, then what to do
    if (words.size() != 2 || !scan() || words[0] != api->guidOf(api->track())) return {};
    api->setExtState("GraymanWriter", "ask", "", false);
    return words[1];
}
void WriterLink::answer(const Outcome& o) const { if (api) api->setExtState("GraymanWriter", "answer", ((o.good ? "1 " : "0 ") + o.words).toRawUTF8(), false); }
