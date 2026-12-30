#include "Project.h"
#include "../../Shared/Reaper.h"
using namespace juce;
using reaper::ReaProject;

namespace {
struct MediaItem; struct MediaItem_Take; struct AudioAccessor;
constexpr const char* section = "GraymanGroovePool";
}

struct Project::Api : reaper::ProjectText {
    using ProjectText::ProjectText;
    REAPER_API(bool, list, "EnumProjExtState", ReaProject*, const char*, int, char*, int, char*, int);
    REAPER_API(void, tempoNow, "GetProjectTimeSignature2", ReaProject*, double*, double*);
    REAPER_API(int, tempoCount, "CountTempoTimeSigMarkers", ReaProject*);
    REAPER_API(bool, tempoAt, "GetTempoTimeSigMarker", ReaProject*, int, double*, int*, double*, double*, int*, int*, bool*);
    REAPER_API(MediaItem*, item, "GetSelectedMediaItem", ReaProject*, int);
    REAPER_API(MediaItem_Take*, take, "GetActiveTake", MediaItem*);
    REAPER_API(bool, isMidi, "TakeIsMIDI", MediaItem_Take*);
    REAPER_API(const char*, takeName, "GetTakeName", MediaItem_Take*);
    REAPER_API(double, itemValue, "GetMediaItemInfo_Value", MediaItem*, const char*);
    REAPER_API(double, toBeats, "TimeMap2_timeToQN", ReaProject*, double);
    REAPER_API(int, toBar, "TimeMap_QNToMeasures", ReaProject*, double, double*, double*);
    REAPER_API(int, count, "MIDI_CountEvts", MediaItem_Take*, int*, int*, int*);
    REAPER_API(bool, note, "MIDI_GetNote", MediaItem_Take*, int, bool*, bool*, double*, double*, int*, int*, int*);
    REAPER_API(double, noteTime, "MIDI_GetProjTimeFromPPQPos", MediaItem_Take*, double);
    REAPER_API(AudioAccessor*, open, "CreateTakeAudioAccessor", MediaItem_Take*);
    REAPER_API(void, close, "DestroyAudioAccessor", AudioAccessor*);
    REAPER_API(int, samples, "GetAudioAccessorSamples", AudioAccessor*, int, int, double, int, double*);
    bool ready() const { return ProjectText::ready() && list && tempoNow && tempoCount && tempoAt && item && take && isMidi && takeName && itemValue && toBeats && toBar && count && note && noteTime && open && close && samples; }
};

Project::Project() = default;
Project::~Project() = default;
void Project::setIHostApplication(Steinberg::FUnknown* context) { api = reaper::connect<Api>(context); }
// REAPER lists the ids in capitals, and finds them either way.
std::vector<Project::Shared> Project::all() const {
    std::vector<Shared> found;
    char id[64], text[2048];
    if (api) for (int i = 0; api->list(api->project(), section, i, id, int(sizeof id), text, int(sizeof text)); ++i) { Shared s; if (groove::fromText(text, s.groove)) { s.id = String(id).toLowerCase(); found.push_back(std::move(s)); } }
    std::sort(found.begin(), found.end(), [](const Shared& a, const Shared& b) { return String(CharPointer_UTF8(a.groove.name.c_str())).compareNatural(CharPointer_UTF8(b.groove.name.c_str())) < 0; });
    return found;
}
bool Project::read(const String& id, groove::Groove& into) const {
    char text[2048] {};
    return api && id.isNotEmpty() && api->get(api->project(), section, id.toRawUTF8(), text, int(sizeof text)) > 0 && groove::fromText(text, into);
}
void Project::write(const String& id, const groove::Groove& g) {
    if (!api) return;
    api->set(api->project(), section, id.toRawUTF8(), groove::toText(g).c_str());
    api->dirty(api->project());
}
void Project::remove(const String& id) { if (api) { api->set(api->project(), section, id.toRawUTF8(), ""); api->dirty(api->project()); } }
void Project::undoPoint(const String& what) const { if (api) api->undo(api->project(), ("Groove Pool: " + what).toRawUTF8(), 2, -1); } // UNDO_STATE_FX
double Project::slowest(double otherwise) const {
    if (!api) return otherwise;
    auto* project = api->project();
    double tempo = otherwise, other = 0;
    const int n = api->tempoCount(project);
    if (n == 0) { api->tempoNow(project, &tempo, &other); return tempo > 0 ? tempo : otherwise; }
    double low = 1e9;
    for (int i = 0; i < n; ++i) { double t, b; int m, up, down; bool linear; if (api->tempoAt(project, i, &t, &m, &b, &tempo, &up, &down, &linear) && tempo > 0) low = std::min(low, tempo); }
    return low < 1e9 ? low : otherwise;
}

Project::Source Project::selected(const groove::Filter& filter) const {
    Source s;
    const auto fail = [&s](const char* why) { s.problem = why; return s; };
    if (!api) return fail("This needs REAPER");
    auto* project = api->project();
    auto* item = api->item(project, 0);
    auto* take = item ? api->take(item) : nullptr;
    if (!take) return fail("Select an item in the arrangement first");
    s.name = CharPointer_UTF8(api->takeName(take));
    if (const auto stem = s.name.upToLastOccurrenceOf(".", false, false); stem.isNotEmpty() && s.name.length() - stem.length() <= 5) s.name = stem;
    if (s.name.isEmpty()) s.name = "Groove";
    const double start = api->itemValue(item, "D_POSITION"), end = start + api->itemValue(item, "D_LENGTH");
    // A note a little before the bar belongs to it, so look slightly ahead.
    double from = 0, to = 4;
    api->toBar(project, api->toBeats(project, start) + .125, &from, &to);
    s.bar = to > from ? to - from : 4;
    s.length = api->toBeats(project, end) - api->toBeats(project, start);
    // Bars are counted from the start of the project, as they are when it plays, so the groove lines up with its item.
    from -= double(std::llround(from / s.bar)) * s.bar;
    if (api->isMidi(take)) {
        int notes = 0, others = 0, texts = 0;
        api->count(take, &notes, &others, &texts);
        for (int i = 0; i < notes; ++i) {
            bool chosen, muted; double on, off; int channel, pitch, velocity;
            if (!api->note(take, i, &chosen, &muted, &on, &off, &channel, &pitch, &velocity) || muted || !filter.has(channel + 1, pitch)) continue;
            const double at = api->noteTime(take, on);
            if (at >= start - 1e-6 && at < end) s.hits.push_back({ api->toBeats(project, at) - from, double(velocity) });
        }
        return s.hits.empty() ? fail(filter.any() ? "The selected item has none of the chosen notes" : "The selected item has no notes") : s;
    }
    constexpr int rate = 44100, piece = 65536;
    std::vector<float> audio;
    auto* reader = api->open(take);
    if (!reader) return fail("The selected item can't be read");
    std::vector<double> buffer(size_t(piece) * 2);
    const auto total = size_t(std::min(60.0, end - start) * rate);
    audio.reserve(total);
    while (audio.size() < total) {
        std::fill(buffer.begin(), buffer.end(), 0.0);
        const int n = int(std::min<size_t>(size_t(piece), total - audio.size()));
        if (api->samples(reader, rate, 2, double(audio.size()) / rate, n, buffer.data()) < 0) break;
        for (int i = 0; i < n; ++i) audio.push_back(float(buffer[size_t(i) * 2] + buffer[size_t(i) * 2 + 1]) * .5f);
    }
    api->close(reader);
    for (const auto& o : groove::onsets(audio, rate)) s.hits.push_back({ api->toBeats(project, start + o.seconds) - from, o.strength });
    return s.hits.empty() ? fail("No clear hits were found in the selected item") : s;
}
