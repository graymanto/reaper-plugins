#include "ProjectSong.h"
#include "Reaper.h"
using namespace juce;
struct MediaItem;

struct ProjectSong::Api : reaper::Connection {
    using Connection::Connection;
    using Project = reaper::ReaProject; using Track = reaper::MediaTrack;
    REAPER_API(Project*, projectAt, "EnumProjects", int, char*, int);
    REAPER_API(int, changes, "GetProjectStateChangeCount", Project*);
    REAPER_API(int, trackCount, "CountTracks", Project*);
    REAPER_API(Track*, trackAt, "GetTrack", Project*, int);
    REAPER_API(bool, trackText, "GetSetMediaTrackInfo_String", Track*, const char*, char*, bool);
    REAPER_API(double, trackValue, "GetMediaTrackInfo_Value", Track*, const char*);
    REAPER_API(int, itemCount, "CountTrackMediaItems", Track*);
    REAPER_API(MediaItem*, itemAt, "GetTrackMediaItem", Track*, int);
    REAPER_API(double, itemValue, "GetMediaItemInfo_Value", MediaItem*, const char*);
    REAPER_API(const char*, note, "ULT_GetMediaItemNote", MediaItem*);
    REAPER_API(void, setNote, "ULT_SetMediaItemNote", MediaItem*, const char*);
    REAPER_API(double, toQuarters, "TimeMap2_timeToQN", Project*, double);
    REAPER_API(int, playState, "GetPlayStateEx", Project*);
    REAPER_API(double, playPosition, "GetPlayPositionEx", Project*);
    REAPER_API(double, cursor, "GetCursorPositionEx", Project*);
    REAPER_API(void, undo, "Undo_OnStateChangeEx2", Project*, const char*, int, int);
    REAPER_API(void, redraw, "UpdateArrange");
    bool ready() const { return projectAt && changes && trackCount && trackAt && trackText && trackValue && itemCount && itemAt && itemValue && note && setNote && toQuarters && playState && playPosition && cursor && undo && redraw; }
    Project* project() const { auto* own = ownProject(); return own ? own : projectAt(-1, nullptr, 0); }
    double beatNow() const { auto* p = project(); return toQuarters(p, (playState(p) & 1) != 0 ? playPosition(p) : cursor(p)); }
    // Marked by the script that makes it, so it can be renamed. A copy of the track doesn't count.
    Track* find(Project* p, const char* which) const {
        for (int i = 0, n = trackCount(p); i < n; ++i) { char text[4096] {}; auto* t = trackAt(p, i); if (trackText(t, "P_EXT:GraymanSong", text, false) && std::strcmp(text, which) == 0) return t; }
        return nullptr;
    }
    template <class Visit> void each(Track* t, Visit&& visit) const { // visit(item, its place, its text)
        if (!t || trackValue(t, "B_MUTE") > 0) return;
        auto* p = project();
        for (int i = 0, n = itemCount(t); i < n; ++i) {
            auto* item = itemAt(t, i);
            if (itemValue(item, "B_MUTE") > 0) continue;
            const double from = itemValue(item, "D_POSITION"); const char* text = note(item);
            if (text) visit(item, std::round(toQuarters(p, from) * 1e6) / 1e6, std::round(toQuarters(p, from + itemValue(item, "D_LENGTH")) * 1e6) / 1e6, text);
        }
    }
};

ProjectSong::ProjectSong() { model.reserve(); shared.reserve(); audio.reserve(); }
ProjectSong::~ProjectSong() = default;
void ProjectSong::connect(Steinberg::FUnknown* context) { project.setIHostApplication(context); api = reaper::connect<Api>(context); }

void ProjectSong::publish() { { const SpinLock::ScopedLockType l(lock); shared = model; } ++version; }
const song::Song& ProjectSong::live() {
    // Room for every part is set aside at the start, so this copy never asks for memory
    if (const int v = version.load(); v != liveVersion) if (const SpinLock::ScopedTryLockType l(lock); l.isLocked()) { audio.scales.assign(shared.scales.begin(), shared.scales.end()); audio.chords.assign(shared.chords.begin(), shared.chords.end()); liveVersion = v; }
    return audio;
}
void ProjectSong::show(double beat) {
    const auto* s = song::partAt(model.scales, beat + 1e-6); const auto* c = song::partAt(model.chords, beat + 1e-6);
    here = s != nullptr; shownKey = s ? pack(s->what) : baseKey.load();
    shownChord = c ? (1 << 14 | (c->what.bass + 1) << 10 | c->what.type << 4 | c->what.root) : 0;
}
void ProjectSong::poll() {
    if (!project.connected()) return;
    baseKey = pack(project.read());
    if (!api) { shownKey = baseKey.load(); return; }
    auto* now = api->project();
    // REAPER counts the changes to a project. Looking again now and then catches any that it doesn't count.
    if (const int count = api->changes(now); now != lastProject || count != lastCount || ++sinceLook > 10) {
        lastProject = now; lastCount = count; sinceLook = 0;
        song::Song next;
        api->each(api->find(now, "scales"), [&](MediaItem*, double from, double to, const char* text) { if (const auto s = song::readScale(text)) next.scales.push_back({ from, to, *s }); });
        api->each(api->find(now, "chords"), [&](MediaItem*, double from, double to, const char* text) { if (const auto c = song::readChord(text)) next.chords.push_back({ from, to, *c }); });
        next.tidy();
        if (!(next == model)) { model = std::move(next); publish(); }
    }
    show(api->beatNow());
}
void ProjectSong::setKey(const notes::Scale& key) {
    if (api && key.valid()) {
        const double beat = api->beatNow() + 1e-6; MediaItem* found = nullptr;
        api->each(api->find(api->project(), "scales"), [&](MediaItem* item, double from, double to, const char* text) { if (beat >= from && beat < to && song::readScale(text)) found = item; });
        if (found) {
            std::string text = api->note(found); // whatever is written under the name stays
            text.replace(0, std::min(text.find_first_of("\r\n"), text.size()), song::nameOf(key));
            api->setNote(found, text.c_str());
            api->undo(api->project(), "Change scale", 4, -1); // 4 is REAPER's UNDO_STATE_ITEMS
            api->redraw(); lastCount = -1; poll();
            return;
        }
    }
    project.write(key); baseKey = pack(key); shownKey = baseKey.load(); here = false;
}
void ProjectSong::save(XmlElement& xml) const {
    if (const auto k = base()) xml.setAttribute("projectKey", String(notes::keyText(*k)));
    if (!model.scales.empty()) xml.setAttribute("songScales", String(song::write(model.scales)));
    if (!model.chords.empty()) xml.setAttribute("songChords", String(song::write(model.chords)));
}
void ProjectSong::load(const XmlElement& xml) {
    if (lastProject) return; // it has seen the project itself, which knows better
    if (notes::Scale k; notes::readKey(xml.getStringAttribute("projectKey").toRawUTF8(), k)) baseKey = shownKey = pack(k);
    model = song::read(xml.getStringAttribute("songScales").toStdString(), xml.getStringAttribute("songChords").toStdString());
    publish();
}
