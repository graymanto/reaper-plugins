#include "ReaperChainApi.h"
using namespace juce;
using reaper::MediaTrack;

ReaperChain::ReaperChain(String p, String t, int parameter) : product(std::move(p)), tag(std::move(t)), tagParameter(parameter) {}
ReaperChain::~ReaperChain() = default;

void ReaperChain::setIHostApplication(Steinberg::FUnknown* context) {
    effects.clear();
    selfIndex = -1;
    common = makeApi(context);
}

bool ReaperChain::scan() {
    effects.clear();
    selfIndex = -1;
    if (!common) return false;
    if (listTrack()) { searchAgain(); return true; }
    if (common->given()) return false;
    // Looking through every project is slow, so look less often once there is probably nothing to find.
    if (searchWait-- > 0) return false;
    searchWait = ++searches < 20 ? 1 : 40;
    for (int p = 0; auto* project = common->projectAt(p, nullptr, 0); ++p) {
        common->foundProject = project;
        for (int t = -1; t < common->trackCount(project); ++t) {
            common->foundTrack = t < 0 ? common->master(project) : common->trackAt(project, t);
            if (listTrack()) { searchAgain(); return true; }
        }
    }
    common->foundTrack = nullptr;
    common->foundProject = nullptr;
    return false;
}
bool ReaperChain::listTrack() {
    auto* track = common->track();
    if (!track) return false;
    std::vector<int> top, containers;
    for (int i = 0; i < common->count(track); ++i) top.push_back(i);
    return listChain(top, containers);
}
bool ReaperChain::listChain(const std::vector<int>& addresses, std::vector<int>& containers) {
    auto* track = common->track();
    std::vector<Fx> found;
    int own = -1;
    for (int address : addresses) {
        Fx fx;
        fx.address = address;
        fx.index = int(found.size());
        fx.guid = common->text(common->fxGuid(track, address));
        char text[512] {};
        common->fxName(track, address, text, int(sizeof text));
        // "VST3i: Name (Maker)" becomes a name and a kind. A renamed effect has no prefix.
        const auto full = String::fromUTF8(text), original = common->config(address, "original_name"), prefix = original.upToFirstOccurrenceOf(": ", false, false);
        const bool hasPrefix = original.contains(": ") && prefix.length() <= 6;
        fx.name = full.startsWith(prefix + ": ") ? full.fromFirstOccurrenceOf(": ", false, false) : full;
        const auto maker = fx.name.endsWithChar(')') ? fx.name.fromLastOccurrenceOf(" (", false, false).dropLastCharacters(1) : String();
        if (maker.isNotEmpty() && full != fx.name) fx.name = fx.name.upToLastOccurrenceOf(" (", false, false);
        fx.kind = (hasPrefix ? prefix : String("Container")) + (maker.isNotEmpty() ? " - " + maker : String());
        fx.enabled = common->getEnabled(track, address);
        fx.instrument = hasPrefix && prefix.endsWithChar('i');
        fx.sameKind = original.contains(product);
        char value[256] {};
        if (fx.sameKind && common->valueText(track, address, tagParameter, value, int(sizeof value)) && String::fromUTF8(value) == tag) { fx.self = true; own = fx.index; }
        found.push_back(std::move(fx));
    }
    if (own >= 0) { effects = std::move(found); selfIndex = own; around = containers; return true; }
    for (int address : addresses) {
        const auto inside = common->inside(address);
        if (inside.empty()) continue;
        containers.push_back(address);
        if (listChain(inside, containers)) return true;
        containers.pop_back();
    }
    return false;
}
const ReaperChain::Fx* ReaperChain::find(const std::string& guid) const {
    for (const auto& fx : effects) if (!guid.empty() && fx.guid.toStdString() == guid) return &fx;
    return nullptr;
}
void ReaperChain::open(const std::string& guid) const { if (const auto* fx = find(guid)) common->show(common->track(), fx->address, 3); }

// ---- Parameters ----

std::vector<ReaperChain::Parameter> ReaperChain::parameters(const Fx& fx) const {
    std::vector<Parameter> result;
    auto* track = common ? common->track() : nullptr;
    if (!track) return result;
    // Switching an effect or its Delta by loudness makes no sense.
    const int skipped[] { common->findParam(track, fx.address, ":bypass"), common->findParam(track, fx.address, ":delta") };
    for (int p = 0; p < common->paramCount(track, fx.address); ++p) {
        if (p == skipped[0] || p == skipped[1]) continue;
        const auto name = parameterName(fx.guid.toStdString(), p);
        if (name.isEmpty() || (p < skipped[0] && name == "Bypass")) continue; // some plugins list their own copy
        result.push_back({ p, name, common->taken(fx.address, p) });
    }
    return result;
}
String ReaperChain::parameterName(const std::string& guid, int parameter) const {
    char text[512] {};
    const auto* fx = find(guid);
    return fx && common->paramName(common->track(), fx->address, parameter, text, int(sizeof text)) ? String::fromUTF8(text) : String();
}
double ReaperChain::value(const std::string& guid, int parameter) const {
    const auto* fx = find(guid);
    return fx && parameter >= 0 && parameter < common->paramCount(common->track(), fx->address) ? common->getValue(common->track(), fx->address, parameter) : -1.0;
}
String ReaperChain::describe(const std::string& guid, int parameter, double value) const {
    const auto* fx = find(guid);
    return fx ? common->describe(common->track(), fx->address, parameter, value) : Api::percent(value);
}
bool ReaperChain::ownsLink(int address, int parameter, int source) const {
    const auto field = [&](const char* name) { return common->config(address, Api::key(parameter, name)); };
    return field("mod.active").getIntValue() != 0 && field("plink.active").getIntValue() == 1 && field("plink.effect") == String(selfIndex) && field("plink.param") == String(source);
}
bool ReaperChain::attach(const std::string& guid, int parameter, int source) {
    const auto* fx = find(guid);
    if (!connected() || !fx || fx->self || parameter < 0 || parameter >= common->paramCount(common->track(), fx->address)) return false;
    if (ownsLink(fx->address, parameter, source)) return true;
    if (common->taken(fx->address, parameter)) return false; // someone else's automation is never replaced
    // REAPER takes the baseline in the parameter's own units but adds the source in normalized ones, and the two
    // don't always match up linearly. From the minimum at full scale, the parameter equals our output exactly.
    double low = 0, high = 1;
    common->paramRange(common->track(), fx->address, parameter, &low, &high);
    return writeLink(fx->address, parameter, source, low, 1);
}
bool ReaperChain::writeLink(int address, int parameter, int source, double baseline, double scale) {
    const std::pair<const char*, String> fields[] { { "mod.active", "1" }, { "mod.baseline", String(baseline, 9) }, { "plink.effect", String(selfIndex) },
        { "plink.param", String(source) }, { "plink.scale", String(scale, 6) }, { "plink.offset", "0" }, { "plink.active", "1" } };
    for (const auto& [field, value] : fields) common->set(address, Api::key(parameter, field), value);
    return ownsLink(address, parameter, source);
}
bool ReaperChain::unlink(const Fx* fx, int parameter, int source) {
    if (!connected() || !fx || parameter < 0 || !ownsLink(fx->address, parameter, source)) return false;
    for (const char* field : { "plink.active", "mod.active" }) common->set(fx->address, Api::key(parameter, field), "0");
    return true;
}
void ReaperChain::release(const std::string& guid, int parameter, int source, double rest) {
    const auto* fx = find(guid);
    if (!unlink(fx, parameter, source)) return;
    // REAPER leaves the last linked value behind. Setting one is a step in its undo list, so only do it if needed.
    if (std::abs(common->getValue(common->track(), fx->address, parameter) - rest) > 1e-4) common->setValue(common->track(), fx->address, parameter, rest);
}
ReaperChain::State ReaperChain::stateOf(const std::string& guid, int parameter, int source) const {
    const auto* fx = find(guid);
    if (!fx || parameter < 0 || parameter >= common->paramCount(common->track(), fx->address)) return State::missing;
    return ownsLink(fx->address, parameter, source) ? State::ok : common->taken(fx->address, parameter) ? State::conflict : State::lost;
}
std::string ReaperChain::linkedTo(int parameter, int source) const {
    if (connected() && parameter >= 0) for (const auto& fx : effects) if (!fx.self && ownsLink(fx.address, parameter, source)) return fx.guid.toStdString();
    return {};
}
ReaperChain::Touched ReaperChain::lastTouched() const {
    int track = -1, item = -1, take = -1, address = -1, parameter = -1;
    if (!connected() || !common->touched || !common->touched(0, &track, &item, &take, &address, &parameter)) return {};
    auto* owner = track < 0 ? common->master(common->project()) : common->trackAt(common->project(), track);
    if (item < 0 && owner == common->track())
        for (const auto& fx : effects) if (fx.address == address) return fx.self ? Touched() : Touched { fx.guid.toStdString(), parameter, value(fx.guid.toStdString(), parameter), false };
    Touched other; other.elsewhere = true; other.parameter = parameter;
    if (owner && item < 0) { other.guid = common->text(common->fxGuid(owner, address)).toStdString(); other.value = common->getValue(owner, address, parameter); }
    return other;
}

const void* ReaperChain::project() const { return connected() ? common->project() : nullptr; }
void ReaperChain::beginUndo() const { if (common) common->undoBegin(common->project()); }
void ReaperChain::endUndo(const String& name, int what) const { if (common) common->undoEnd(common->project(), name.toRawUTF8(), what); }
