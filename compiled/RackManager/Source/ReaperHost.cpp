#include "ReaperHost.h"
#include "../Core/RackFile.h"
#include "../../Shared/ReaperChainApi.h"
using namespace juce;
using reaper::MediaTrack;
using reaper::ReaProject;
namespace {
constexpr int midiSource = -100, programChange = 0xC0; // for a parameter link that follows MIDI
}

struct ReaperHost::Api : ReaperChain::Api {
    using ReaperChain::Api::Api;
    REAPER_API(void, setEnabled, "TrackFX_SetEnabled", MediaTrack*, int, bool);
    REAPER_API(int, playState, "GetPlayStateEx", ReaProject*);
    REAPER_API(double, playPosition, "GetPlayPositionEx", ReaProject*);
    REAPER_API(double, cursor, "GetCursorPositionEx", ReaProject*);
    REAPER_API(double, toQuarters, "TimeMap2_timeToQN", ReaProject*, double);
    REAPER_API(double, toBeats, "TimeMap2_timeToBeats", ReaProject*, double, int*, int*, double*, int*);
    REAPER_API(void, meter, "TimeMap_GetTimeSigAtTime", ReaProject*, double, int*, int*, double*);
    REAPER_API(int, addFx, "TrackFX_AddByName", MediaTrack*, const char*, bool, int);
    REAPER_API(void, moveFx, "TrackFX_CopyToTrack", MediaTrack*, int, MediaTrack*, int, bool);
    REAPER_API(void*, window, "TrackFX_GetFloatingWindow", MediaTrack*, int);
    REAPER_API(double, measure, "TimeMap_GetMeasureInfo", ReaProject*, int, double*, double*, int*, int*, double*);
    REAPER_API(double, projectLength, "GetProjectLength", ReaProject*);
    REAPER_API(int, marker, "EnumProjectMarkers3", ReaProject*, int, bool*, double*, double*, const char**, int*, int*);
    REAPER_API(char*, stateText, "GetSetObjectState", void*, const char*);
    REAPER_API(void, freeText, "FreeHeapPtr", void*);
    REAPER_API(const char*, resources, "GetResourcePath");
    bool ready() const { return ReaperChain::Api::ready() && setEnabled && playState && playPosition && cursor && toQuarters && toBeats && meter && addFx && moveFx && window && measure && projectLength && marker && stateText && freeText && resources; }
};
std::unique_ptr<ReaperChain::Api> ReaperHost::makeApi(Steinberg::FUnknown* context) {
    auto made = reaper::connect<Api>(context);
    api = made.get();
    return made;
}

String ReaperHost::trackName() const {
    auto* track = api ? api->track() : nullptr;
    return track ? api->nameOf(track) : String();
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

ReaperHost::Link ReaperHost::linkOf(const Fx* fx, int parameter, int source, bool attached) const {
    if (!fx) return Link::missing;
    if (parameter < 0) return Link::conflict;
    switch (stateOf(fx->guid.toStdString(), parameter, source)) {
        case State::ok: return attached ? Link::ok : Link::conflict; // still ours in REAPER, but not in the rack
        case State::missing: return Link::missing;
        case State::conflict: return Link::conflict;
        case State::lost: break;
    }
    return attached ? Link::lost : Link::released;
}
const ReaperHost::Fx* ReaperHost::linkedTo(rack::Switching switching, int source) const {
    if (connected()) for (const auto& fx : chain()) if (const int parameter = fx.self ? -1 : linkedParameter(fx, switching); parameter >= 0 && ownsLink(fx.address, parameter, source)) return &fx;
    return nullptr;
}

bool ReaperHost::attach(rack::Lane& lane) {
    const auto* fx = find(lane.fxGuid);
    if (!connected() || !fx || fx->sameKind) return false;
    auto* track = api->track();
    const int parameter = linkedParameter(*fx, lane.switching);
    if (parameter < 0) return false;
    if (ownsLink(fx->address, parameter, lane.output)) return true;
    // Someone else's automation or modulation is never replaced.
    if (api->taken(fx->address, parameter)) return false;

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

// REAPER counts every write as an edit, even one that changes nothing. After an undo or a redo that would add a step
// of its own and lose the ones to redo.
void ReaperHost::putBack(const Fx& fx, int parameter, double value) {
    if (std::abs(api->getValue(api->track(), fx.address, parameter) - value) > 1e-4) api->setValue(api->track(), fx.address, parameter, value);
}
void ReaperHost::release(const rack::Lane& lane) {
    const auto* fx = find(lane.fxGuid);
    const int parameter = fx ? linkedParameter(*fx, lane.switching) : -1;
    if (!unlink(fx, parameter, lane.output)) return;
    // Both have to be put back by hand.
    if (lane.switching == rack::Switching::wetFade) putBack(*fx, parameter, lane.restingWet);
    if (api->getEnabled(api->track(), fx->address) == lane.restingOff) api->setEnabled(api->track(), fx->address, !lane.restingOff);
}
ReaperHost::Link ReaperHost::linkOf(const rack::Lane& lane) const {
    const auto* fx = find(lane.fxGuid);
    const auto link = linkOf(fx, fx ? linkedParameter(*fx, lane.switching) : -1, lane.output, lane.attached);
    return link == Link::ok && fx->index < self().index ? Link::late : link;
}
bool ReaperHost::adoptLinked(rack::Lane& lane) const {
    const auto* fx = lane.attached && !find(lane.fxGuid) ? linkedTo(lane.switching, lane.output) : nullptr;
    if (!fx) return false;
    lane.fxGuid = fx->guid.toStdString();
    lane.fxName = fx->name.toStdString();
    return true;
}

void ReaperHost::keepWetRange(rack::Lane& lane) {
    const auto* fx = lane.switching == rack::Switching::wetFade ? find(lane.fxGuid) : nullptr;
    if (!connected() || !fx) return;
    const int parameter = linkedParameter(*fx, lane.switching);
    if (parameter < 0 || !ownsLink(fx->address, parameter, lane.output)) return;
    const double baseline = jlimit(0.0, 1.0, api->config(fx->address, Api::key(parameter, "mod.baseline")).getDoubleValue());
    const std::pair place { self().address, fx->address };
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

bool ReaperHost::attach(rack::Target& target) {
    const auto* fx = find(target.fxGuid);
    return fx && !fx->sameKind && ReaperChain::attach(target.fxGuid, target.param, rack::firstTargetParameter + target.output);
}
void ReaperHost::release(const rack::Target& target) { unlink(find(target.fxGuid), target.param, rack::firstTargetParameter + target.output); }
ReaperHost::Link ReaperHost::linkOf(const rack::Target& target) const {
    return target.param < 0 ? Link::missing : linkOf(find(target.fxGuid), target.param, rack::firstTargetParameter + target.output, target.attached);
}
bool ReaperHost::adoptLinked(rack::Target& target) const {
    const auto* fx = target.attached && !find(target.fxGuid) ? find(ReaperChain::linkedTo(target.param, rack::firstTargetParameter + target.output)) : nullptr;
    if (!fx) return false;
    target.fxGuid = fx->guid.toStdString();
    target.fxName = fx->name.toStdString();
    return true;
}
ReaperHost::Touched ReaperHost::lastTouched() const {
    const auto touched = ReaperChain::lastTouched();
    const auto* fx = touched.elsewhere ? nullptr : find(touched.guid);
    return fx && !fx->sameKind ? touched : Touched();
}

bool ReaperHost::isOn(const rack::Lane& lane) const {
    const auto* fx = find(lane.fxGuid);
    if (!connected() || !fx || !api->getEnabled(api->track(), fx->address)) return false;
    return lane.switching == rack::Switching::bypass
        || api->getValue(api->track(), fx->address, linkedParameter(*fx, lane.switching)) > 0.001;
}

bool ReaperHost::buildRack(const std::vector<std::string>& guids) {
    if (!connected() || nested()) return false;
    auto* const track = api->track();
    auto* const project = api->project();
    struct Moving { std::string guid; bool floating; };
    std::vector<Moving> moving { { self().guid.toStdString(), api->window(track, self().address) != nullptr } };
    int first = self().index;
    for (const auto& fx : chain()) {
        if (fx.sameKind || std::find(guids.begin(), guids.end(), fx.guid.toStdString()) == guids.end()) continue;
        moving.push_back({ fx.guid.toStdString(), api->window(track, fx.address) != nullptr });
        first = jmin(first, fx.index);
    }
    // Every move renumbers the chain, so look each effect up again just before using it.
    const auto place = [&](const std::string& guid) {
        for (int i = 0; i < api->count(track); ++i) if (guidAt(i) == guid) return i;
        return -1;
    };

    api->holdRefresh(1);
    api->undoBegin(project);
    // Once inside, REAPER no longer tells us our track, so remember it.
    api->foundTrack = track;
    api->foundProject = project;
    const int made = api->addFx(track, "Container", false, -1000 - first);
    const auto container = made >= 0 ? guidAt(made) : std::string();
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
            for (int address : api->inside(at)) {
                const auto guid = guidAt(address);
                const auto was = std::find_if(moving.begin(), moving.end(), [&](const auto& fx) { return fx.guid == guid; });
                if (was != moving.end() && (api->window(track, address) != nullptr) != was->floating) api->show(track, address, was->floating ? 3 : 2);
            }
        }
    }
    api->undoEnd(project, "Rack Manager: Build rack", fxChange);
    api->holdRefresh(-1);
    return moved == int(moving.size());
}

// ---- Parallel chains ----

bool ReaperHost::attach(rack::Chain& chain) {
    const auto* fx = find(chain.fxGuid);
    if (!connected() || !fx || fx->sameKind) return false;
    const int parameter = linkedParameter(*fx, rack::Switching::wetFade), source = rack::firstChainParameter + chain.number;
    if (parameter < 0) return false;
    if (ownsLink(fx->address, parameter, source)) return true;
    if (api->taken(fx->address, parameter)) return false;
    const bool flipped = rack::chainFlipped(chain.number);
    return writeLink(fx->address, parameter, source, flipped ? 1 : 0, flipped ? -1 : 1);
}
void ReaperHost::release(const rack::Chain& chain) {
    const auto* fx = find(chain.fxGuid);
    const int parameter = fx ? linkedParameter(*fx, rack::Switching::wetFade) : -1;
    const double level = parameter < 0 ? 0 : api->getValue(api->track(), fx->address, parameter);
    if (unlink(fx, parameter, rack::firstChainParameter + chain.number)) putBack(*fx, parameter, level);
}
ReaperHost::Link ReaperHost::linkOf(const rack::Chain& chain) const {
    const auto* fx = find(chain.fxGuid);
    return linkOf(fx, fx ? linkedParameter(*fx, rack::Switching::wetFade) : -1, rack::firstChainParameter + chain.number, chain.attached);
}
bool ReaperHost::adoptLinked(rack::Chain& chain) const {
    const auto* fx = chain.attached && !find(chain.fxGuid) ? linkedTo(rack::Switching::wetFade, rack::firstChainParameter + chain.number) : nullptr;
    if (!fx) return false;
    chain.fxGuid = fx->guid.toStdString();
    return true;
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
    Path own;
    if (!nested() || !locate(self().guid.toStdString(), own)) return {};
    own.pop_back();
    return api->config(addressOf(own), "renamed_name");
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
    Path own;
    if (!connected() || !locate(self().guid.toStdString(), own)) return false;
    beginUndo();
    const bool added = api->addFx(api->track(), file.getRelativePathFrom(chainsFolder()).replaceCharacter('\\', '/').toRawUTF8(), false, -1000 - (own[0] + 1)) >= 0;
    endUndo("Rack Manager: Add saved rack");
    return added;
}
void ReaperHost::rename(const std::string& guid, const String& name) const {
    if (const auto* fx = find(guid)) api->set(fx->address, "renamed_name", name);
}

std::string ReaperHost::guidAt(int address) const { return api->text(api->fxGuid(api->track(), address)).toStdString(); }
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
    Path own;
    if (!nested() || !locate(self().guid.toStdString(), own)) return {};
    own.pop_back();
    return guidAt(addressOf(own));
}
std::vector<std::string> ReaperHost::order(const std::vector<rack::Chain>& chains) const {
    std::vector<std::string> result;
    for (const auto& fx : chain())
        if (std::any_of(chains.begin(), chains.end(), [&](const auto& c) { return c.fxGuid == fx.guid.toStdString(); })) result.push_back(fx.guid.toStdString());
    return result;
}

std::string ReaperHost::makeChain(const std::vector<std::string>& guids, const std::vector<rack::Chain>& others, const String& name) {
    if (!connected()) return {};
    auto* const track = api->track();
    const auto container = parent();
    const auto group = order(others);
    int index = self().index + 1;
    if (!group.empty()) index = find(group.back())->index + 1;
    else for (const auto& fx : chain()) if (std::find(guids.begin(), guids.end(), fx.guid.toStdString()) != guids.end()) { index = jmax(index, fx.index); break; }
    // Effects that sit before the new place leave a gap there.
    for (const auto& fx : chain()) if (fx.index < index && std::find(guids.begin(), guids.end(), fx.guid.toStdString()) != guids.end()) --index;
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
        if (fx->index != find(group[0])->index + int(i) || fx->index < self().index) return false;
        if ((api->config(fx->address, "parallel").getIntValue() != 0) != (i > 0)) return false;
    }
    return true;
}
void ReaperHost::tidyChains(const std::vector<rack::Chain>& chains) {
    const auto group = order(chains);
    if (group.empty()) return;
    const auto container = parent(), own = self().guid.toStdString();
    std::string previous = find(group[0])->index < self().index ? own : group[0];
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
    const int own = self().address;
    const auto field = [&](const char* name) { return api->config(own, Api::key(rack::patternParameter, name)).getIntValue(); };
    if (api->config(own, Api::key(rack::patternParameter, "mod.active")).getIntValue() != 0)
        return field("plink.active") == 1 && field("plink.effect") == midiSource && field("plink.midi_msg") == programChange ? Midi::on : Midi::taken;
    return api->envelope(api->track(), own, rack::patternParameter, false) ? Midi::taken : Midi::off;
}
void ReaperHost::setMidiPatterns(bool on) {
    if (midiPatterns() != (on ? Midi::off : Midi::on)) return;
    const int own = self().address;
    beginUndo();
    if (on) {
        // Sixteen programs span the whole parameter, so stretch REAPER's 0 to 127 to fit.
        const std::pair<const char*, String> fields[] {
            { "mod.active", "1" }, { "mod.baseline", "0" }, { "plink.effect", String(midiSource) }, { "plink.param", "-1" },
            { "plink.midi_bus", "0" }, { "plink.midi_chan", "0" }, { "plink.midi_msg", String(programChange) }, { "plink.midi_msg2", "0" },
            { "plink.scale", String(127.0 / (rack::maxPatterns - 1), 6) }, { "plink.offset", "0" }, { "plink.active", "1" } };
        for (const auto& [name, value] : fields) api->set(own, Api::key(rack::patternParameter, name), value);
    } else for (const char* name : { "plink.active", "mod.active" }) api->set(own, Api::key(rack::patternParameter, name), "0");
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
        const auto text = String::fromUTF8(name ? name : "");
        result.regions.push_back({ ticks(api->toQuarters(project, from)), ticks(api->toQuarters(project, to)),
            text.isEmpty() ? "Region " + String(number) : text, api->colourOf(native, Colour(0xff778496)) });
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
