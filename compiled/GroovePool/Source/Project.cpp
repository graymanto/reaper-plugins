#include "Project.h"
#include <pluginterfaces/base/funknown.h>
using namespace juce;

namespace reaper {
using namespace Steinberg;
#include "reaper_vst3_interfaces.h"
}
namespace {
struct ReaProject; struct MediaItem; struct MediaItem_Take; struct AudioAccessor;
constexpr const char* section = "GraymanGroovePool";
}

struct Project::Api {
    explicit Api(reaper::IReaperHostApplication* h) : host(h) {}
    ~Api() { host->release(); }
    reaper::IReaperHostApplication* const host;
    template <class T> T load(const char* name) { return reinterpret_cast<T>(host->getReaperApi(name)); }
    int (*get)(ReaProject*, const char*, const char*, char*, int) = load<decltype(get)>("GetProjExtState");
    int (*set)(ReaProject*, const char*, const char*, const char*) = load<decltype(set)>("SetProjExtState");
    bool (*list)(ReaProject*, const char*, int, char*, int, char*, int) = load<decltype(list)>("EnumProjExtState");
    void (*dirty)(ReaProject*) = load<decltype(dirty)>("MarkProjectDirty");
    ReaProject* (*projectAt)(int, char*, int) = load<decltype(projectAt)>("EnumProjects");
    void (*undo)(ReaProject*, const char*, int, int) = load<decltype(undo)>("Undo_OnStateChangeEx2");
    void (*tempoNow)(ReaProject*, double*, double*) = load<decltype(tempoNow)>("GetProjectTimeSignature2");
    int (*tempoCount)(ReaProject*) = load<decltype(tempoCount)>("CountTempoTimeSigMarkers");
    bool (*tempoAt)(ReaProject*, int, double*, int*, double*, double*, int*, int*, bool*) = load<decltype(tempoAt)>("GetTempoTimeSigMarker");
    MediaItem* (*item)(ReaProject*, int) = load<decltype(item)>("GetSelectedMediaItem");
    MediaItem_Take* (*take)(MediaItem*) = load<decltype(take)>("GetActiveTake");
    bool (*isMidi)(MediaItem_Take*) = load<decltype(isMidi)>("TakeIsMIDI");
    const char* (*takeName)(MediaItem_Take*) = load<decltype(takeName)>("GetTakeName");
    double (*itemValue)(MediaItem*, const char*) = load<decltype(itemValue)>("GetMediaItemInfo_Value");
    double (*toBeats)(ReaProject*, double) = load<decltype(toBeats)>("TimeMap2_timeToQN");
    int (*toBar)(ReaProject*, double, double*, double*) = load<decltype(toBar)>("TimeMap_QNToMeasures");
    int (*count)(MediaItem_Take*, int*, int*, int*) = load<decltype(count)>("MIDI_CountEvts");
    bool (*note)(MediaItem_Take*, int, bool*, bool*, double*, double*, int*, int*, int*) = load<decltype(note)>("MIDI_GetNote");
    double (*noteTime)(MediaItem_Take*, double) = load<decltype(noteTime)>("MIDI_GetProjTimeFromPPQPos");
    AudioAccessor* (*open)(MediaItem_Take*) = load<decltype(open)>("CreateTakeAudioAccessor");
    void (*close)(AudioAccessor*) = load<decltype(close)>("DestroyAudioAccessor");
    int (*samples)(AudioAccessor*, int, int, double, int, double*) = load<decltype(samples)>("GetAudioAccessorSamples");
    bool ready() const { return get && set && list && dirty && projectAt && undo && tempoNow && tempoCount && tempoAt && item && take && isMidi && takeName && itemValue && toBeats && toBar && count && note && noteTime && open && close && samples; }
    ReaProject* project() const {
        if (auto* own = static_cast<ReaProject*>(host->getReaperParent(3))) return own;
        return projectAt(-1, nullptr, 0); // REAPER doesn't say which project a plugin in a container belongs to
    }
};

Project::Project() = default;
Project::~Project() = default;
void Project::setIHostApplication(Steinberg::FUnknown* context) {
    api.reset();
    void* found = nullptr;
    if (context && context->queryInterface(reaper::IReaperHostApplication_iid, &found) == Steinberg::kResultOk) {
        api = std::make_unique<Api>(static_cast<reaper::IReaperHostApplication*>(found));
        if (!api->ready()) api.reset();
    }
}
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
