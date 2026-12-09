#include "ReaperMapping.h"
#include <pluginterfaces/base/funknown.h>

namespace reaper {
using namespace Steinberg;
#include "reaper_vst3_interfaces.h"
}

namespace {
struct MediaTrack;
struct ReaProject;
using Host = reaper::IReaperHostApplication;
}

struct ReaperMapping::Api {
    explicit Api(Host* application):host(application) {}
    ~Api() { host->release(); }
    Host* const host;

    template<class T>
    T load(const char* name) { return reinterpret_cast<T>(host->getReaperApi(name)); }

    bool (*getTouched)(int,int*,int*,int*,int*,int*)=load<decltype(getTouched)>("GetTouchedOrFocusedFX");
    ReaProject* (*enumProjects)(int,char*,int)=load<decltype(enumProjects)>("EnumProjects");
    MediaTrack* (*master)(ReaProject*)=load<decltype(master)>("GetMasterTrack");
    MediaTrack* (*getTrack)(ReaProject*,int)=load<decltype(getTrack)>("GetTrack");
    int (*countTracks)(ReaProject*)=load<decltype(countTracks)>("CountTracks");
    int (*countParams)(MediaTrack*,int)=load<decltype(countParams)>("TrackFX_GetNumParams");
    int (*countFx)(MediaTrack*)=load<decltype(countFx)>("TrackFX_GetCount");
    const void* (*getTrackGuid)(MediaTrack*)=load<decltype(getTrackGuid)>("GetTrackGUID");
    const void* (*getFxGuid)(MediaTrack*,int)=load<decltype(getFxGuid)>("TrackFX_GetFXGUID");
    void (*guidToString)(const void*,char*)=load<decltype(guidToString)>("guidToString");
    bool (*getIdent)(MediaTrack*,int,int,char*,int)=load<decltype(getIdent)>("TrackFX_GetParamIdent");
    int (*findParam)(MediaTrack*,int,const char*)=load<decltype(findParam)>("TrackFX_GetParamFromIdent");
    bool (*getName)(MediaTrack*,int,int,char*,int)=load<decltype(getName)>("TrackFX_GetParamName");
    bool (*getConfig)(MediaTrack*,int,const char*,char*,int)=load<decltype(getConfig)>("TrackFX_GetNamedConfigParm");
    double (*getValue)(MediaTrack*,int,int)=load<decltype(getValue)>("TrackFX_GetParamNormalized");
    bool (*setValue)(MediaTrack*,int,int,double)=load<decltype(setValue)>("TrackFX_SetParamNormalized");
    void* (*envelope)(MediaTrack*,int,int,bool)=load<decltype(envelope)>("GetFXEnvelope");
    bool (*validate)(ReaProject*,void*,const char*)=load<decltype(validate)>("ValidatePtr2");

    bool ready() const {
        return getTouched && enumProjects && master && getTrack && countTracks && countParams && countFx && getTrackGuid
            && getFxGuid && guidToString && getIdent && findParam && getName && getConfig && getValue
            && setValue && envelope && validate;
    }

    ReaProject* project() const {
        auto* project=static_cast<ReaProject*>(host->getReaperParent(3));
        return project && project==enumProjects(-1,nullptr,0)?project:nullptr;
    }

    juce::String guid(const void* ptr) const {
        char text[64]{};
        if(ptr) guidToString(ptr,text);
        return text;
    }

    bool writable(MediaTrack* track,int fx,int parameter) const {
        if(envelope(track,fx,parameter,false)) return false;
        const auto key="param."+juce::String(parameter)+".mod.active";
        char value[32]{};
        return !getConfig(track,fx,key.toRawUTF8(),value,int(sizeof value)) || juce::String(value).getIntValue()==0;
    }

    MediaTrack* resolveTrack(ReaProject* project,const juce::String& id) {
        if(cachedTrack && validate(project,cachedTrack,"MediaTrack*") && guid(getTrackGuid(cachedTrack))==id)
            return cachedTrack;
        cachedTrack=nullptr;
        const auto count=countTracks(project);
        for(int i=-1;i<count;++i) {
            auto* track=i==-1?master(project):getTrack(project,i);
            if(track && guid(getTrackGuid(track))==id) return cachedTrack=track;
        }
        return nullptr;
    }

    int resolveFx(MediaTrack* track,const juce::String& id) {
        const auto count=countFx(track);
        if(cachedFx>=0 && cachedFx<count && guid(getFxGuid(track,cachedFx))==id) return cachedFx;
        for(int i=0;i<count;++i) {
            if(guid(getFxGuid(track,i))==id) return cachedFx=i;
        }
        return -1;
    }

    struct Destination {
        MediaTrack* track;
        int fx, param;
    };

    std::optional<Destination> resolveDestination(const Target& destination) {
        auto* current=project();
        if(!current) return {};
        auto* track=resolveTrack(current,destination.track);
        if(!track) return {};
        const auto fx=resolveFx(track,destination.fx);
        if(fx<0) return {};
        int param=-1;
        if(destination.parameter.startsWith("index:")) {
            const auto index=destination.parameter.fromFirstOccurrenceOf(":",false,false);
            if(index.isEmpty() || !index.containsOnly("0123456789")) return {};
            param=index.getIntValue();
            char name[512]{};
            if(param<0 || param>=countParams(track,fx) || !getName(track,fx,param,name,int(sizeof name))
               || destination.name!=juce::String(name)) return {};
        } else {
            param=findParam(track,fx,destination.parameter.toRawUTF8());
        }
        if(param<0 || !writable(track,fx,param)) return {};
        return Destination{track,fx,param};
    }

    MediaTrack* cachedTrack=nullptr;
    int cachedFx=-1;
};

ReaperMapping::~ReaperMapping()=default;

void ReaperMapping::setIHostApplication(Steinberg::FUnknown* context) {
    std::shared_ptr<Api> replacement;
    void* queried=nullptr;
    if(context && context->queryInterface(reaper::IReaperHostApplication_iid,&queried)==Steinberg::kResultOk) {
        replacement=std::make_shared<Api>(static_cast<Host*>(queried));
        if(!replacement->ready()) replacement.reset();
    }
    const juce::ScopedLock guard(lock);
    api=std::move(replacement);
}

std::shared_ptr<ReaperMapping::Api> ReaperMapping::host() const {
    const juce::ScopedLock guard(lock);
    return api;
}

bool ReaperMapping::available() const { return host()!=nullptr; }

bool ReaperMapping::hasTarget() const {
    const juce::ScopedLock guard(lock);
    return target.valid();
}

juce::String ReaperMapping::targetName() const {
    const juce::ScopedLock guard(lock);
    return target.name;
}

ReaperMapping::Touch ReaperMapping::lastTouched() const {
    auto h=host();
    auto* project=h?h->project():nullptr;
    if(!project) return {};
    int trackIndex,item,take,fx,param;
    if(!h->getTouched(0,&trackIndex,&item,&take,&fx,&param) || item!=-1 || trackIndex< -1 || fx<0 || param<0) return {};
    auto* track=trackIndex==-1?h->master(project):h->getTrack(project,trackIndex);
    if(!track || fx>=h->countFx(track) || param>=h->countParams(track,fx)) return {};
    char fxName[512]{}, name[512]{}, identifier[512]{};
    if(!h->getConfig(track,fx,"fx_name",fxName,int(sizeof fxName))
       || juce::String(fxName).containsIgnoreCase("CurveShaper")
       || !h->getName(track,fx,param,name,int(sizeof name))
       || !h->writable(track,fx,param)) return {};
    const bool identified=h->getIdent(track,fx,param,identifier,int(sizeof identifier)) && identifier[0];
    const auto key=identified?juce::String(identifier):"index:"+juce::String(param);
    return {{h->guid(h->getTrackGuid(track)),h->guid(h->getFxGuid(track,fx)),key,name},
            h->getValue(track,fx,param)};
}

void ReaperMapping::setTarget(Target next) {
    const juce::ScopedLock guard(lock);
    target=std::move(next);
    capturedRange.reset();
    lastOutput=-1;
}

void ReaperMapping::beginLearn() { initialTouch=lastTouched(); }

bool ReaperMapping::pollLearn() {
    const auto touch=lastTouched();
    if(!touch.target.valid() || (touch.target.sameParameter(initialTouch.target) && std::abs(touch.value-initialTouch.value)<1e-8))
        return false;
    {
        const juce::ScopedLock guard(lock);
        if(touch.target.sameParameter(target)) return false;
    }
    setTarget(touch.target);
    return true;
}

bool ReaperMapping::mapLastTouched() {
    auto touch=lastTouched();
    if(!touch.target.valid()) return false;
    {
        const juce::ScopedLock guard(lock);
        if(touch.target.sameParameter(target)) return true;
    }
    setTarget(std::move(touch.target));
    return true;
}

void ReaperMapping::clear() { setTarget({}); }

bool ReaperMapping::beginRangeCapture() {
    const juce::ScopedLock guard(lock);
    if(!target.valid()) return false;
    capturedRange=target.range;
    return true;
}

std::optional<std::array<double,2>> ReaperMapping::pendingRange() const {
    const juce::ScopedLock guard(lock);
    return capturedRange;
}

bool ReaperMapping::captureRangeEndpoint(bool atMaximum) {
    auto h=host();
    if(!h) return false;
    Target destination;
    {
        const juce::ScopedLock guard(lock);
        if(!capturedRange) return false;
        destination=target;
    }
    const auto resolved=h->resolveDestination(destination);
    if(!resolved) return false;
    const auto& [track,fx,param]=*resolved;
    const auto value=h->getValue(track,fx,param);
    if(!std::isfinite(value) || value<0 || value>1) return false;
    const juce::ScopedLock guard(lock);
    if(!capturedRange || target!=destination) return false;
    (*capturedRange)[atMaximum?1:0]=value;
    return true;
}

bool ReaperMapping::endRangeCapture(bool apply) {
    const juce::ScopedLock guard(lock);
    if(!capturedRange) return false;
    const bool changed=apply && target.range!=*capturedRange;
    if(changed) target.range=*capturedRange;
    capturedRange.reset();
    lastOutput=-1;
    return changed;
}

void ReaperMapping::update(float value) {
    auto h=host();
    if(!h) return;
    Target destination;
    double mappedValue;
    {
        const juce::ScopedLock guard(lock);
        if(!target.valid() || capturedRange) return;
        mappedValue=std::lerp(target.range[0],target.range[1],double(value));
        if(std::abs(lastOutput-mappedValue)<0.0001) return;
        destination=target;
    }
    const auto resolved=h->resolveDestination(destination);
    if(!resolved) return;
    const auto& [track,fx,param]=*resolved;
    if(h->setValue(track,fx,param,mappedValue)) {
        const juce::ScopedLock guard(lock);
        if(target==destination) lastOutput=mappedValue;
    }
}

void ReaperMapping::save(juce::ValueTree& root) const {
    const juce::ScopedLock guard(lock);
    juce::ValueTree mapping("ReaperMapping");
    mapping.setProperty("track",target.track,nullptr);
    mapping.setProperty("fx",target.fx,nullptr);
    mapping.setProperty("parameter",target.parameter,nullptr);
    mapping.setProperty("name",target.name,nullptr);
    mapping.setProperty("rangeStart",target.range[0],nullptr);
    mapping.setProperty("rangeEnd",target.range[1],nullptr);
    if(target.valid()) root.addChild(mapping,-1,nullptr);
}

void ReaperMapping::restore(const juce::ValueTree& mapping) {
    Target next{mapping["track"].toString(),mapping["fx"].toString(),mapping["parameter"].toString(),mapping["name"].toString()};
    const auto start=double(mapping.getProperty("rangeStart",0.0));
    const auto end=double(mapping.getProperty("rangeEnd",1.0));
    if(start>=0 && start<=1 && end>=0 && end<=1) next.range={start,end};
    setTarget(std::move(next));
}
