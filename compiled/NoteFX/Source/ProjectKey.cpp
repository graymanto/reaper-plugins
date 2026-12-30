#include "ProjectKey.h"
#include "../../Shared/Reaper.h"

namespace { constexpr const char* section = "GraymanProjectKey"; }

struct ProjectKey::Api : reaper::ProjectText { using ProjectText::ProjectText; };

ProjectKey::ProjectKey() = default;
ProjectKey::~ProjectKey() = default;
void ProjectKey::setIHostApplication(Steinberg::FUnknown* context) { api = reaper::connect<Api>(context); }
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
