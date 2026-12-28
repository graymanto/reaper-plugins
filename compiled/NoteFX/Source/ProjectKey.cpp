#include "ProjectKey.h"
#include <pluginterfaces/base/funknown.h>

namespace reaper {
using namespace Steinberg;
#include "reaper_vst3_interfaces.h"
}
namespace {
struct ReaProject;
constexpr const char* section = "GraymanProjectKey";
}

struct ProjectKey::Api {
    explicit Api(reaper::IReaperHostApplication* h) : host(h) {}
    ~Api() { host->release(); }
    reaper::IReaperHostApplication* const host;
    template <class T> T load(const char* name) { return reinterpret_cast<T>(host->getReaperApi(name)); }
    int (*get)(ReaProject*, const char*, const char*, char*, int) = load<decltype(get)>("GetProjExtState");
    int (*set)(ReaProject*, const char*, const char*, const char*) = load<decltype(set)>("SetProjExtState");
    void (*dirty)(ReaProject*) = load<decltype(dirty)>("MarkProjectDirty");
    ReaProject* (*projectAt)(int, char*, int) = load<decltype(projectAt)>("EnumProjects");
    void (*undo)(ReaProject*, const char*, int, int) = load<decltype(undo)>("Undo_OnStateChangeEx2");
    bool ready() const { return get && set && dirty && projectAt && undo; }
    ReaProject* project() const {
        if (auto* own = static_cast<ReaProject*>(host->getReaperParent(3))) return own;
        return projectAt(-1, nullptr, 0); // REAPER doesn't say which project a plugin in a container belongs to
    }
};

ProjectKey::ProjectKey() = default;
ProjectKey::~ProjectKey() = default;
void ProjectKey::setIHostApplication(Steinberg::FUnknown* context) {
    api.reset();
    void* found = nullptr;
    if (context && context->queryInterface(reaper::IReaperHostApplication_iid, &found) == Steinberg::kResultOk) {
        api = std::make_unique<Api>(static_cast<reaper::IReaperHostApplication*>(found));
        if (!api->ready()) api.reset();
    }
}
bool ProjectKey::connected() const { return api != nullptr; }
std::optional<notes::Scale> ProjectKey::read() const {
    char text[64] {};
    notes::Scale key;
    if (!api || api->get(api->project(), section, "key", text, int(sizeof text)) <= 0 || !notes::readKey(text, key)) return {};
    return key;
}
void ProjectKey::write(const notes::Scale& key) {
    if (!api || !key.valid()) return;
    auto* project = api->project();
    api->set(project, section, "key", notes::keyText(key).c_str());
    api->dirty(project);
}
void ProjectKey::undoPoint() const { if (api) api->undo(api->project(), "Note FX: Edit steps", 2, -1); } // 2 is REAPER's UNDO_STATE_FX
