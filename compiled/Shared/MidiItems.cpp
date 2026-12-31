#include "MidiItems.h"
#include "Reaper.h"
using namespace juce;
struct MediaItem; struct MediaItem_Take; struct PCM_source;

struct MidiItems::Api : reaper::Connection {
    using Connection::Connection;
    using Project = reaper::ReaProject; using Track = reaper::MediaTrack;
    REAPER_API(Project*, projectAt, "EnumProjects", int, char*, int);
    REAPER_API(int, selected, "CountSelectedMediaItems", Project*);
    REAPER_API(MediaItem*, itemAt, "GetSelectedMediaItem", Project*, int);
    REAPER_API(Track*, trackOf, "GetMediaItem_Track", MediaItem*);
    REAPER_API(double, itemValue, "GetMediaItemInfo_Value", MediaItem*, const char*);
    REAPER_API(MediaItem_Take*, takeOf, "GetActiveTake", MediaItem*);
    REAPER_API(bool, isMidi, "TakeIsMIDI", MediaItem_Take*);
    REAPER_API(int, count, "MIDI_CountEvts", MediaItem_Take*, int*, int*, int*);
    REAPER_API(bool, getNote, "MIDI_GetNote", MediaItem_Take*, int, bool*, bool*, double*, double*, int*, int*, int*);
    REAPER_API(bool, deleteNote, "MIDI_DeleteNote", MediaItem_Take*, int);
    REAPER_API(bool, insertNote, "MIDI_InsertNote", MediaItem_Take*, bool, bool, double, double, int, int, int, const bool*);
    REAPER_API(void, sort, "MIDI_Sort", MediaItem_Take*);
    REAPER_API(double, fromTime, "MIDI_GetPPQPosFromProjTime", MediaItem_Take*, double);
    REAPER_API(double, fromQuarters, "MIDI_GetPPQPosFromProjQN", MediaItem_Take*, double);
    REAPER_API(double, toQuarters, "MIDI_GetProjQNFromPPQPos", MediaItem_Take*, double);
    REAPER_API(double, timeOf, "TimeMap2_QNToTime", Project*, double);
    REAPER_API(void, signature, "TimeMap_GetTimeSigAtTime", Project*, double, int*, int*, double*);
    REAPER_API(int, measure, "TimeMap_QNToMeasures", Project*, double, double*, double*);
    REAPER_API(PCM_source*, sourceOf, "GetMediaItemTake_Source", MediaItem_Take*);
    REAPER_API(double, lengthOf, "GetMediaSourceLength", PCM_source*, bool*);
    REAPER_API(int, fxCount, "TrackFX_GetCount", Track*);
    REAPER_API(bool, config, "TrackFX_GetNamedConfigParm", Track*, int, const char*, char*, int);
    REAPER_API(void, begin, "Undo_BeginBlock2", Project*);
    REAPER_API(void, end, "Undo_EndBlock2", Project*, const char*, int);
    REAPER_API(void, redraw, "UpdateArrange");
    REAPER_API(const char*, resources, "GetResourcePath");
    bool ready() const {
        return projectAt && selected && itemAt && trackOf && itemValue && takeOf && isMidi && count && getNote && deleteNote && insertNote && sort && fromTime && fromQuarters && toQuarters
            && timeOf && signature && measure && sourceOf && lengthOf && fxCount && config && begin && end && redraw && resources;
    }
    Track* track() const { return static_cast<Track*>(host->getReaperParent(1)); } // null in a container
    String configOf(Track* t, int fx, const String& name) const { char s[512] {}; return config(t, fx, name.toRawUTF8(), s, int(sizeof s)) ? String::fromUTF8(s) : String(); }
    bool holdsOne(Track* t, int container, const String& wanted) const {
        const int n = configOf(t, container, "container_count").getIntValue();
        for (int i = 0; i < n; ++i) { const int fx = configOf(t, container, "container_item." + String(i)).getIntValue(); if (configOf(t, fx, "original_name").contains(wanted) || holdsOne(t, fx, wanted)) return true; }
        return false;
    }
    // In a container REAPER doesn't say which track this is, so the selected items have to: they must be on one track with this plugin in a container.
    Track* trackByItems(Project* p, const String& wanted) const {
        Track* only = nullptr;
        for (int i = 0; i < selected(p); ++i) { auto* t = trackOf(itemAt(p, i)); if (only && t != only) return nullptr; only = t; }
        for (int i = 0; only && i < fxCount(only); ++i) if (holdsOne(only, i, wanted)) return only;
        return nullptr;
    }
};

MidiItems::MidiItems(String name) : plugin(std::move(name)) {}
MidiItems::~MidiItems() = default;
void MidiItems::connect(Steinberg::FUnknown* context) { api = reaper::connect<Api>(context); }
File MidiItems::dataFolder(const String& name) const { return api ? File(String::fromUTF8(api->resources())).getChildFile("Data/" + name) : File(); }

MidiItems::Result MidiItems::rewrite(const String& undoName, const std::function<std::optional<std::vector<ItemNote>>(const ItemNotes&)>& change, const std::function<void()>& done) {
    if (!api) return Result::notReaper;
    auto* project = api->ownProject() ? api->ownProject() : api->projectAt(-1, nullptr, 0);
    auto* track = api->track() ? api->track() : api->trackByItems(project, plugin);
    struct Job { MediaItem_Take* take; std::vector<ItemNote> notes; std::vector<int> old; };
    std::vector<Job> jobs;
    int here = 0;
    for (int i = 0; i < api->selected(project); ++i) {
        auto* item = api->itemAt(project, i);
        if (!track || api->trackOf(item) != track) continue;
        auto* take = api->takeOf(item);
        if (!take || !api->isMidi(take)) continue;
        ++here;
        Job job { take, {}, {} };
        ItemNotes in;
        int n = 0; api->count(take, &n, nullptr, nullptr);
        for (int k = 0; k < n; ++k) {
            bool chosen, muted; ItemNote note;
            if (!api->getNote(take, k, &chosen, &muted, &note.start, &note.end, &note.channel, &note.pitch, &note.velocity) || muted) continue;
            in.notes.push_back(note); job.old.push_back(k);
        }
        in.start = api->fromTime(take, api->itemValue(item, "D_POSITION"));
        in.end = api->fromTime(take, api->itemValue(item, "D_POSITION") + api->itemValue(item, "D_LENGTH"));
        bool quarters = false;
        if (const double length = api->lengthOf(api->sourceOf(take), &quarters); quarters && api->itemValue(item, "B_LOOPSRC") > 0) { const double loop = length * (api->fromQuarters(take, 1) - api->fromQuarters(take, 0)); in.loops = in.end > loop + 1; in.end = std::min(in.end, loop); }
        in.toQuarters = [this, take](double t) { return api->toQuarters(take, t); };
        in.toTicks = [this, take](double q) { return api->fromQuarters(take, q); };
        in.placeAt = [this, project](double q) {
            ItemNotes::Place p; int top = 4, low = 4; double from = 0, to = 4;
            api->signature(project, api->timeOf(project, q), &top, &low, &p.tempo);
            api->measure(project, q + 1e-6, &from, &to); p.barStart = from; p.barLength = to > from ? to - from : 4;
            return p;
        };
        if (auto next = change(in)) { job.notes = std::move(*next); jobs.push_back(std::move(job)); }
    }
    if (here == 0) return Result::noItem;
    if (jobs.empty()) return Result::nothingToDo;
    api->begin(project);
    for (auto& job : jobs) {
        for (size_t k = job.old.size(); k-- > 0;) api->deleteNote(job.take, job.old[k]);
        const bool unsorted = true;
        for (const auto& n : job.notes) api->insertNote(job.take, false, false, n.start, n.end, n.channel, n.pitch, n.velocity, &unsorted);
        api->sort(job.take);
    }
    done();
    api->end(project, undoName.toRawUTF8(), -1);
    api->redraw();
    return Result::done;
}
