// ProjectSong against a small stand-in for REAPER: what it reads from the project, and what changing the scale does to it.
#include "../ProjectSong.h"
#include "../Reaper.h"
#include <iostream>
#include <map>

static int passed = 0, failed = 0;
static void check(bool ok, const char* what) { if (ok) ++passed; else { ++failed; std::cerr << "Failed: " << what << '\n'; } }

struct MediaItem { double from, length; std::string text; bool muted = false; };
namespace reaper { struct MediaTrack { std::string mark; std::vector<MediaItem> items; bool muted = false; }; struct ReaProject {}; }
using reaper::MediaTrack; using reaper::ReaProject;

static struct { std::vector<MediaTrack> tracks; std::string key; double cursor = 0, play = 0; bool playing = false; int changes = 1; std::vector<std::string> undos; ReaProject project; } world;
static bool same(const char* a, const char* b) { return std::strcmp(a, b) == 0; }

// Two beats a second. Only what ProjectKey and ProjectSong ask for.
static const std::map<std::string, void*> functions {
#define FN(name, lambda) { name, reinterpret_cast<void*>(+lambda) }
    FN("EnumProjects", [](int, char*, int) { return &world.project; }),
    FN("GetProjectStateChangeCount", [](ReaProject*) { return world.changes; }),
    FN("CountTracks", [](ReaProject*) { return int(world.tracks.size()); }),
    FN("GetTrack", [](ReaProject*, int i) { return &world.tracks[size_t(i)]; }),
    FN("GetSetMediaTrackInfo_String", [](MediaTrack* t, const char*, char* out, bool) { std::strcpy(out, t->mark.c_str()); return !t->mark.empty(); }),
    FN("GetMediaTrackInfo_Value", [](MediaTrack* t, const char*) { return t->muted ? 1.0 : 0.0; }),
    FN("CountTrackMediaItems", [](MediaTrack* t) { return int(t->items.size()); }),
    FN("GetTrackMediaItem", [](MediaTrack* t, int i) { return &t->items[size_t(i)]; }),
    FN("GetMediaItemInfo_Value", [](MediaItem* m, const char* what) { return same(what, "B_MUTE") ? double(m->muted) : same(what, "D_LENGTH") ? m->length : m->from; }),
    FN("ULT_GetMediaItemNote", [](MediaItem* m) { return m->text.c_str(); }),
    FN("ULT_SetMediaItemNote", [](MediaItem* m, const char* text) { m->text = text; ++world.changes; }),
    FN("TimeMap2_timeToQN", [](ReaProject*, double t) { return t * 2; }),
    FN("GetPlayStateEx", [](ReaProject*) { return world.playing ? 1 : 0; }),
    FN("GetPlayPositionEx", [](ReaProject*) { return world.play; }),
    FN("GetCursorPositionEx", [](ReaProject*) { return world.cursor; }),
    FN("Undo_OnStateChangeEx2", [](ReaProject*, const char* what, int, int) { world.undos.push_back(what); ++world.changes; }),
    FN("UpdateArrange", []() {}),
    FN("MarkProjectDirty", [](ReaProject*) {}),
    FN("GetProjExtState", [](ReaProject*, const char*, const char*, char* out, int size) { std::snprintf(out, size_t(size), "%s", world.key.c_str()); return int(world.key.size()); }),
    FN("SetProjExtState", [](ReaProject*, const char*, const char*, const char* text) { world.key = text; ++world.changes; return 1; }),
#undef FN
};
struct FakeHost final : reaper::IReaperHostApplication {
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID id, void** out) override {
        if (!Steinberg::FUnknownPrivate::iidEqual(id, reaper::IReaperHostApplication_iid)) { *out = nullptr; return Steinberg::kNoInterface; }
        *out = this; ++references; return Steinberg::kResultOk;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return ++references; }
    Steinberg::uint32 PLUGIN_API release() override { return --references; }
    void* PLUGIN_API getReaperApi(Steinberg::CStringA name) override { const auto f = functions.find(name); return f == functions.end() ? nullptr : f->second; }
    void* PLUGIN_API getReaperParent(Steinberg::uint32) override { return nullptr; } // as in a container
    void* PLUGIN_API reaperExtended(Steinberg::uint32, void*, void*, void*) override { return nullptr; }
    Steinberg::uint32 references = 1;
};

int main() {
    juce::ScopedJuceInitialiser_GUI gui;
    FakeHost host;
    {
        ProjectSong s;
        s.poll(); check(!s.key() && !s.chord(), "nothing outside REAPER");
        s.connect(&host); s.poll(); check(!s.key(), "a project without a key");
        s.setKey({ 5, 0x5ad }); check(world.key == "5 1453" && s.key() == notes::Scale({ 5, 0x5ad }) && !s.onTrack(), "with no Scales track, the project's key changes");
        // Beats 0-4 C major, 4-8 D dorian with a remark, 12-16 muted; chords Am and G/B
        world.tracks = { { "", { { 0, 9, "E major" } } }, { "scales", { { 0, 2, "C major" }, { 2, 2, "D dorian\r\nthe bridge" }, { 6, 2, "E major", true }, { 5, .5, "what?" } } }, { "chords", { { 0, 1, "Am" }, { 1, 1, "G/B" } } } };
        ++world.changes; s.poll();
        check(s.song().scales.size() == 2 && s.song().chords.size() == 2, "reads what is marked, readable and not muted");
        check(s.key() == notes::Scale({ 0, 0xab5 }) && s.onTrack() && s.chord() && s.chord()->root == 9, "the scale and chord at the edit cursor");
        world.cursor = 1.5; s.poll(); check(s.chord() && s.chord()->root == 7 && s.chord()->bass == 11, "which follows it");
        world.cursor = 2; s.poll(); check(s.key() == notes::Scale({ 2, 0x6ad }) && !s.chord(), "an edge belongs to what comes after it");
        world.cursor = 5; s.poll(); check(s.key() == notes::Scale({ 5, 0x5ad }) && !s.onTrack(), "the project's key in a gap");
        world.playing = true; world.play = 3; s.poll(); check(s.key() == notes::Scale({ 2, 0x6ad }), "the play cursor while playing"); world.playing = false;
        const auto& live = s.live(); check(live == s.song(), "the audio thread's copy");
        check(s.keyAt(true, 1) == notes::Scale({ 0, 0xab5 }) && s.keyAt(true, 9) == notes::Scale({ 5, 0x5ad }) && !s.chordAt(true, 6), "asked for a place");

        world.cursor = 3; s.poll(); world.undos.clear();
        s.setKey({ 9, 0x9ad });
        check(world.tracks[1].items[1].text == "A harmonic minor\r\nthe bridge", "changing the scale rewrites its name, and leaves the rest of the text");
        check(world.tracks[1].items[0].text == "C major" && world.key == "5 1453", "and nothing else");
        check(world.undos == std::vector<std::string>({ "Change scale" }) && s.key() == notes::Scale({ 9, 0x9ad }), "with one undo, shown at once");
        world.cursor = 5; s.poll(); s.setKey({ 7, 0xab5 }); check(world.key == "7 2741" && world.tracks[1].items[3].text == "what?", "in a gap, the project's key changes");

        world.tracks[1].muted = true; ++world.changes; world.cursor = 0; s.poll(); check(s.key() == notes::Scale({ 7, 0xab5 }) && s.song().scales.empty(), "a muted track doesn't count");
        world.tracks[1].muted = false; for (int i = 0; i < 12; ++i) s.poll();
        check(s.song().scales.size() == 2, "a change REAPER doesn't count is still seen");
        juce::XmlElement saved("state"); s.save(saved);
        ProjectSong other; other.load(saved); check(other.song() == s.song() && other.base() == s.base(), "saved and loaded, for a render without REAPER's functions");
        s.load(juce::XmlElement("state")); check(s.song().scales.size() == 2, "the project itself knows better than a saved copy");
    }
    check(host.references == 1, "lets go of REAPER");
    std::cout << passed << " checks passed, " << failed << " failed\n";
    return failed != 0;
}
