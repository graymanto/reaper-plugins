#include "Processor.h"
#include "Editor.h"
using namespace juce;
AudioProcessorValueTreeState::ParameterLayout CurveProcessor::layout() {
    AudioProcessorValueTreeState::ParameterLayout p;
    auto choice=[&](const char* id,const char* name,StringArray choices,int def){
        p.add(std::make_unique<AudioParameterChoice>(ParameterID{id,1},name,choices,def));
    };
    auto value=[&](const char* id,const char* name,float lo,float hi,float step,float def,float skew=1){
        p.add(std::make_unique<AudioParameterFloat>(ParameterID{id,1},name,NormalisableRange<float>(lo,hi,step,skew),def));
    };
    choice("trigger","Trigger",{"Transport","Free","MIDI note","MIDI CC","Sidechain"},0);
    choice("playback","Playback",{"Loop","One-shot","Ping-pong"},0);
    choice("beats","Sync length",{"1/16 beat","1/8 beat","1/4 beat","1/2 beat","1 beat","2 beats","4 beats","8 beats","16 beats","32 beats"},6);
    // Fractions are labelled in the UI as beats, not note durations.
    value("rate","Rate (Hz)",0.01f,20,0.01f,1,0.35f);
    value("depth","Depth",0,100,0.1f,100);
    value("offset","Offset",-100,100,0.1f,0);
    value("phase","Phase",0,360,0.1f,0);
    value("smooth","Smooth (ms)",0,100,0.1f,5,0.5f);
    value("threshold","Sidechain threshold",0.001f,1,0.001f,0.15f,0.5f);
    p.add(std::make_unique<AudioParameterInt>(ParameterID{"cc",1},"Trigger CC",0,127,1));
    choice("mode","Output mode",{"Parameter only","Volume"},0);
    // Keep the legacy slot so existing REAPER links still resolve Modulation Output by index.
    p.add(std::make_unique<AudioParameterBool>(ParameterID{"publish",1},"Legacy output switch (unused)",false,
        AudioParameterBoolAttributes().withAutomatable(false)));
    return p;
}
CurveProcessor::CurveProcessor()
    : AudioProcessor(BusesProperties().withInput("Input",AudioChannelSet::stereo(),true)
          .withOutput("Output",AudioChannelSet::stereo(),true)
          .withInput("Sidechain",AudioChannelSet::stereo(),false)),
      state(*this,nullptr,"CurveShaperState",layout()) {
    const char* ids[]={"trigger","playback","beats","rate","depth","offset","phase","smooth","threshold","cc","mode"};
    for (size_t i=0;i<parameters.size();++i) parameters[i]=state.getRawParameterValue(ids[i]);
    output=new AudioParameterFloat(ParameterID{"modout",1},"Modulation Output",0.0f,1.0f,1.0f);
    addParameter(output);
    startTimerHz(60);
}
bool CurveProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    auto main=l.getMainInputChannelSet();
    return (main==AudioChannelSet::mono() || main==AudioChannelSet::stereo())
        && main==l.getMainOutputChannelSet()
        && (l.getChannelSet(true,1).isDisabled() || l.getChannelSet(true,1)==AudioChannelSet::mono()
            || l.getChannelSet(true,1)==AudioChannelSet::stereo());
}
void CurveProcessor::prepareToPlay(double sr,int) {
    lastProcessTime.store(0,std::memory_order_relaxed);
    rate=sr>0?sr:44100; engine.prepare(rate); curveRevision=0; lastTriggerSelection=-1;
    for(auto& bin:waveform) bin.store(0,std::memory_order_relaxed);
    captureBin=-1;
    capturePeak=0;
    displayActive.store(false); displayValue.store(1); displayPhase.store(0);
}
void CurveProcessor::processBlock(AudioBuffer<float>& buffer,MidiBuffer& midi) {
    ScopedNoDenormals noDenormals;
    curves.tryRead(audioCurve,curveRevision);
    cs::Settings s;
    const auto trigger=int(param(triggerP));
    if(trigger!=lastTriggerSelection){
        engine.reset();lastTriggerSelection=trigger;
        for(auto& bin:waveform) bin.store(0,std::memory_order_relaxed);
        captureBin=-1;
        capturePeak=0;
    }
    s.trigger=trigger==0?cs::Trigger::transport:trigger==1?cs::Trigger::free:trigger==4?cs::Trigger::audio:cs::Trigger::midi;
    s.playback=static_cast<cs::Playback>(int(param(playbackP)));
    static constexpr double beats[]={.0625,.125,.25,.5,1,2,4,8,16,32};
    s.beats=beats[jlimit(0,9,int(param(beatsP)))];
    s.hz=param(rateP); s.depth=param(depthP)*.01; s.offset=param(offsetP)*.01;
    s.phase=param(phaseP)/360.; s.smoothMs=param(smoothP); s.threshold=param(thresholdP);
    engine.begin(s);
    double ppq=0,bpm=120; bool playing=false;
    if(auto* head=getPlayHead()) if(auto pos=head->getPosition()) {
        if(auto v=pos->getBpm()) bpm=*v;
        if(auto v=pos->getPpqPosition()) { ppq=*v; playing=pos->getIsPlaying(); }
    }
    const auto perSample=bpm/(60*rate);
    const bool volume=param(modeP)>.5f;
    const int cc=int(param(ccP));
    auto main=getBusBuffer(buffer,false,0);
    auto side=getBusBuffer(buffer,true,1);
    auto it=midi.begin(), end=midi.end();
    cs::Frame frame{0,1,false};
    for(int i=0;i<main.getNumSamples();++i) {
        bool fire=false;
        while(it!=end && (*it).samplePosition<=i) {
            const auto m=*it; ++it;
            if(m.numBytes==3) {
                const int status=m.data[0]&0xf0;
                if(trigger==2 && status==0x90 && m.data[2]>0) fire=true;
                if(trigger==3 && status==0xb0 && m.data[1]==cc && m.data[2]>0) fire=true;
            }
        }
        double peak=0;
        if(trigger==4) for(int ch=0;ch<side.getNumChannels();++ch) peak=std::max(peak,double(std::abs(side.getSample(ch,i))));
        frame=engine.tick(audioCurve,ppq+perSample*i,playing,fire,peak);
        if(frame.active) {
            const int bin=std::min(waveformBins-1,int(frame.phase*waveformBins));
            if(bin!=captureBin || fire) {
                if(captureBin>=0) waveform[size_t(captureBin)].store(capturePeak,std::memory_order_relaxed);
                captureBin=bin;
                capturePeak=0;
            }
        } else if(captureBin>=0) {
            waveform[size_t(captureBin)].store(capturePeak,std::memory_order_relaxed);
            captureBin=-1;
        }
        for(int ch=0;ch<main.getNumChannels();++ch) {
            const auto sample=main.getSample(ch,i);
            if(frame.active) capturePeak=std::max(capturePeak,std::abs(sample));
            if(volume) main.setSample(ch,i,sample*float(frame.value));
        }
    }
    if(captureBin>=0) waveform[size_t(captureBin)].store(capturePeak,std::memory_order_relaxed);
    if(main.getNumSamples()>0) {
        displayPhase.store(float(frame.phase),std::memory_order_relaxed);
        displayValue.store(float(frame.value),std::memory_order_relaxed);
        displayActive.store(frame.active,std::memory_order_relaxed);
        if(!isNonRealtime())
            lastProcessTime.store(Time::getMillisecondCounter(),std::memory_order_relaxed);
    }
}
void CurveProcessor::timerCallback() {
    // Notify the host at control rate on the message thread.
    float v=displayValue.load(std::memory_order_relaxed);
    if(std::abs(output->get()-v)>0.0001f) output->setValueNotifyingHost(v);
    const auto processed=lastProcessTime.load(std::memory_order_relaxed);
    if(processed && Time::getMillisecondCounter()-processed<250) mapping.update(v);
}
void CurveProcessor::getStateInformation(MemoryBlock& data) {
    auto root=state.copyState();
    ValueTree curve("Curve"); curve.setProperty("version",2,nullptr);
    auto c=curves.read();
    for(int i=0;i<c.count;++i) {
        const auto& p=c.points[i]; ValueTree node("Point");
        node.setProperty("x",p.x,nullptr); node.setProperty("y",p.y,nullptr);
        node.setProperty("tension",p.tension,nullptr); node.setProperty("shape",int(p.shape),nullptr);
        node.setProperty("handle1X",p.handle1X,nullptr);node.setProperty("handle2X",p.handle2X,nullptr);
        node.setProperty("handle1Y",p.handle1Y,nullptr);node.setProperty("handle2Y",p.handle2Y,nullptr);
        curve.addChild(node,-1,nullptr);
    }
    root.addChild(curve,-1,nullptr);
    mapping.save(root);
    if(auto xml=root.createXml()) copyXmlToBinary(*xml,data);
}
void CurveProcessor::setStateInformation(const void* data,int size) {
    auto xml=getXmlFromBinary(data,size); if(!xml) return;
    auto root=ValueTree::fromXml(*xml); if(!root.hasType(state.state.getType())) return;
    auto tree=root.getChildWithName("Curve");
    cs::Curve c;
    if(tree.isValid()) {
        const int version=int(tree.getProperty("version",0));
        if((version!=1 && version!=2) || tree.getNumChildren()<2 || tree.getNumChildren()>cs::Curve::capacity) return;
        c.count=tree.getNumChildren();
        for(int i=0;i<c.count;++i) {
            auto n=tree.getChild(i);
            if(!n.hasType("Point") || !n.hasProperty("x") || !n.hasProperty("y") || !n.hasProperty("tension") || !n.hasProperty("shape")) return;
            c.points[i]={double(n["x"]),double(n["y"]),double(n["tension"]),static_cast<cs::Shape>(int(n["shape"]))};
            if(version==2) {
                auto& p=c.points[i];
                p.handle1X=double(n.getProperty("handle1X",p.handle1X));
                p.handle2X=double(n.getProperty("handle2X",p.handle2X));
                p.handle1Y=double(n.getProperty("handle1Y",p.handle1Y));
                p.handle2Y=double(n.getProperty("handle2Y",p.handle2Y));
            } else if(int(c.points[i].shape)>int(cs::Shape::step)) return;
        }
        if(!c.valid()) return;
        root.removeChild(tree,nullptr);
    }
    const auto mappingTree=root.getChildWithName("ReaperMapping");
    mapping.restore(mappingTree);
    if(mappingTree.isValid()) root.removeChild(mappingTree,nullptr);
    state.replaceState(root); curves.publish(c);
}
AudioProcessorEditor* CurveProcessor::createEditor() { return new CurveEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CurveProcessor(); }
