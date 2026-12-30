#include "Host.h"
#include "../../Shared/Reaper.h"
using namespace juce;
struct MediaItem; struct MediaItem_Take; struct PCM_source;

struct Host::Api : reaper::Connection {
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
    REAPER_API(PCM_source*, sourceOf, "GetMediaItemTake_Source", MediaItem_Take*);
    REAPER_API(double, lengthOf, "GetMediaSourceLength", PCM_source*, bool*);
    REAPER_API(int, fxCount, "TrackFX_GetCount", Track*);
    REAPER_API(bool, config, "TrackFX_GetNamedConfigParm", Track*, int, const char*, char*, int);
    REAPER_API(void, begin, "Undo_BeginBlock2", Project*);
    REAPER_API(void, end, "Undo_EndBlock2", Project*, const char*, int);
    REAPER_API(void, redraw, "UpdateArrange");
    REAPER_API(const char*, resources, "GetResourcePath");
    bool ready() const { return projectAt && selected && itemAt && trackOf && itemValue && takeOf && isMidi && count && getNote && deleteNote && insertNote && sort && fromTime && fromQuarters && sourceOf && lengthOf && fxCount && config && begin && end && redraw && resources; }
    Track* track() const { return static_cast<Track*>(host->getReaperParent(1)); } // null in a container
    String configOf(Track* t, int fx, const String& name) const { char s[512] {}; return config(t, fx, name.toRawUTF8(), s, int(sizeof s)) ? String::fromUTF8(s) : String(); }
    bool holdsOne(Track* t, int container) const {
        const int n = configOf(t, container, "container_count").getIntValue();
        for (int i = 0; i < n; ++i) { const int fx = configOf(t, container, "container_item." + String(i)).getIntValue(); if (configOf(t, fx, "original_name").contains("Chord Pads") || holdsOne(t, fx)) return true; }
        return false;
    }
    // In a container REAPER doesn't say which track this is, so the selected items have to: they must be on one track with a Chord Pads in a container.
    Track* trackByItems(Project* p) const {
        Track* only = nullptr;
        for (int i = 0; i < selected(p); ++i) { auto* t = trackOf(itemAt(p, i)); if (only && t != only) return nullptr; only = t; }
        for (int i = 0; only && i < fxCount(only); ++i) if (holdsOne(only, i)) return only;
        return nullptr;
    }
};

Host::Host() = default;
Host::~Host() = default;
void Host::setIHostApplication(Steinberg::FUnknown* context) { key.setIHostApplication(context); api = reaper::connect<Api>(context); }
File Host::setsFolder() const { return api ? File(String::fromUTF8(api->resources())).getChildFile("Data/Grayman_ChordSets") : File(); }

std::pair<bool, String> Host::write(const chords::Set& set, const chords::Settings& settings, const std::function<void()>& done) {
    if (!api) return { false, "This needs REAPER" };
    auto* project = api->ownProject() ? api->ownProject() : api->projectAt(-1, nullptr, 0);
    auto* track = api->track() ? api->track() : api->trackByItems(project);
    struct Job { MediaItem_Take* take; std::vector<chords::Written> notes; std::vector<int> old; };
    std::vector<Job> jobs;
    int here = 0, turned = 0;
    for (int i = 0; i < api->selected(project); ++i) {
        auto* item = api->itemAt(project, i);
        if (!track || api->trackOf(item) != track) continue;
        auto* take = api->takeOf(item);
        if (!take || !api->isMidi(take)) continue;
        ++here;
        Job job { take, {}, {} };
        int n = 0; api->count(take, &n, nullptr, nullptr);
        std::vector<chords::Written> in;
        bool any = false;
        for (int k = 0; k < n; ++k) {
            bool chosen, muted; double from, to; int channel, pitch, velocity;
            if (!api->getNote(take, k, &chosen, &muted, &from, &to, &channel, &pitch, &velocity) || muted) continue; // a muted note stays as it is
            in.push_back({ from, to, channel, pitch, velocity }); job.old.push_back(k);
            if (set[size_t(pitch)].on()) { any = true; ++turned; }
        }
        if (!any) continue;
        const double at = api->itemValue(item, "D_POSITION");
        double end = api->fromTime(take, at + api->itemValue(item, "D_LENGTH"));
        bool quarters = false;
        if (const double length = api->lengthOf(api->sourceOf(take), &quarters); quarters && api->itemValue(item, "B_LOOPSRC") > 0) end = std::min(end, length * (api->fromQuarters(take, 1) - api->fromQuarters(take, 0)));
        job.notes = chords::write(std::move(in), set, settings, end);
        jobs.push_back(std::move(job));
    }
    if (here == 0) return { false, "Select a MIDI item on this track first" };
    if (jobs.empty()) return { false, "None of the notes in the selected item is on a key with a chord" };
    api->begin(project);
    for (auto& job : jobs) {
        for (size_t k = job.old.size(); k-- > 0;) api->deleteNote(job.take, job.old[k]);
        const bool unsorted = true;
        for (const auto& n : job.notes) api->insertNote(job.take, false, false, n.start, n.end, n.channel, n.pitch, n.velocity, &unsorted);
        api->sort(job.take);
    }
    done();
    api->end(project, "Chord Pads: Write chords", -1);
    api->redraw();
    return { true, String(turned) + (turned == 1 ? " chord" : " chords") + " written. Chords are off now, so they don't play twice." };
}
