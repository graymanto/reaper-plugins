// Optional integration/screenshot smoke test, run with a desktop or Xvfb.
#include "../Source/Processor.h"
#include <iostream>
#include <stdexcept>
static void check(bool b,const char* error){if(!b)throw std::runtime_error(error);}
static void set(CurveProcessor& p,const char* id,float plain) {
    auto* param=p.state.getParameter(id); check(param!=nullptr,"missing parameter");
    param->setValueNotifyingHost(param->convertTo0to1(plain));
}
static void unity(juce::AudioBuffer<float>& b) {
    for(int ch=0;ch<b.getNumChannels();++ch)for(int i=0;i<b.getNumSamples();++i)b.setSample(ch,i,1);
}
int main(int argc,char** argv) {
    try {
        juce::ScopedJuceInitialiser_GUI app;
        constexpr float silenceTolerance=1.0e-6f;
        CurveProcessor p; p.prepareToPlay(1000,64);
        cs::Curve flat;flat.points[0].y=flat.points[1].y=0;p.curves.publish(flat);
        set(p,"trigger",1);set(p,"smooth",0);
        juce::AudioBuffer<float> buffer(2,64);juce::MidiBuffer midi;
        unity(buffer);p.processBlock(buffer,midi);check(buffer.getSample(0,20)==1,"parameter-only must pass audio unchanged");
        set(p,"mode",1);unity(buffer);p.processBlock(buffer,midi);check(std::abs(buffer.getSample(0,20))<silenceTolerance,"volume mode must multiply samples");
        check(p.waveformPeak(40)==1,"waveform captures input before volume shaping");
        set(p,"trigger",2);set(p,"playback",1);unity(buffer);
        midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(100)),10);
        p.processBlock(buffer,midi);
        check(buffer.getSample(0,9)==1 && std::abs(buffer.getSample(0,10))<silenceTolerance,"MIDI trigger must start at event sample");
        midi.clear();set(p,"trigger",3);set(p,"cc",74);unity(buffer);
        midi.addEvent(juce::MidiMessage::controllerEvent(1,74,127),20);
        p.processBlock(buffer,midi);
        check(buffer.getSample(0,19)==1 && std::abs(buffer.getSample(0,20))<silenceTolerance,"CC trigger must start at event sample");
        midi.clear();
        auto layout=p.getBusesLayout();layout.getChannelSet(true,1)=juce::AudioChannelSet::stereo();
        check(p.setBusesLayout(layout),"enable stereo sidechain");
        p.prepareToPlay(1000,64);set(p,"trigger",4);
        juce::AudioBuffer<float> side(4,64);side.clear();
        for(int c=0;c<2;++c)for(int i=0;i<64;++i)side.setSample(c,i,1);
        side.setSample(2,15,.8f);p.processBlock(side,midi);
        check(side.getSample(0,14)==1 && std::abs(side.getSample(0,15))<silenceTolerance,"sidechain trigger");
        juce::AudioProcessorParameter* output=nullptr;
        for(auto* a:p.getParameters()) if(a->getName(100)=="Modulation Output") output=a;
        check(output!=nullptr,"host output parameter");
        for(int n=0;n<10 && output->getValue()>.001f;++n){
            juce::Thread::sleep(25);juce::Timer::callPendingTimersSynchronously();
        }
        check(output->getValue()<.001f,"always-on message-thread output");
        flat.points[0].shape=cs::Shape::bezier;
        flat.points[0].handle1X=.1;flat.points[0].handle2X=.8;
        flat.points[0].handle1Y=.6;flat.points[0].handle2Y=.4;
        p.curves.publish(flat);
        juce::ValueTree mapping("ReaperMapping");
        mapping.setProperty("track","target-track",nullptr);
        mapping.setProperty("fx","target-fx",nullptr);
        mapping.setProperty("parameter","target-param",nullptr);
        mapping.setProperty("name","Test cutoff",nullptr);
        p.mapping.restore(mapping);
        check(p.mapping.beginRangeCapture(),"start range capture for stored target");
        check(p.mapping.pendingRange()==std::array<double,2>{0,1},"legacy target defaults to full range");
        p.mapping.endRangeCapture(false);
        mapping.setProperty("rangeStart",.8,nullptr);
        mapping.setProperty("rangeEnd",.2,nullptr);
        p.mapping.restore(mapping);
        juce::MemoryBlock data;p.getStateInformation(data);CurveProcessor restored;restored.setStateInformation(data.getData(),int(data.getSize()));
        check(restored.mapping.hasTarget() && restored.mapping.targetName()=="Test cutoff","REAPER target state round-trip");
        check(restored.mapping.beginRangeCapture(),"start range capture after state restore");
        check(restored.mapping.pendingRange()==std::array<double,2>{.8,.2},"reversed range state round-trip");
        restored.mapping.endRangeCapture(false);
        check(restored.curves.read()==flat,"curve state round-trip");
        check(restored.state.getRawParameterValue("trigger")->load()==4,"control state round-trip");
        cs::Curve example;example.points[0].y=.05;example.points[0].tension=.3;
        example.insert(.14,.96);example.insert(.38,.35);example.insert(.5,.83);example.insert(.63,.83);example.insert(.67,.14);example.insert(.82,.95);example.points[example.count-1].y=.05;
        restored.curves.publish(example);set(restored,"trigger",0);set(restored,"mode",0);set(restored,"playback",0);set(restored,"smooth",5);
        std::unique_ptr<juce::AudioProcessorEditor> editor(restored.createEditor());
        check(editor!=nullptr && editor->getWidth()==850,"editor creation");
        if(argc>1) {
            auto image=editor->createComponentSnapshot(editor->getLocalBounds(),true,1.0f);
            juce::File file=juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
            if(file.existsAsFile())check(file.deleteFile(),"replace screenshot");
            juce::FileOutputStream stream(file);check(stream.openedOk(),"open screenshot");
            check(juce::PNGImageFormat().writeImageToStream(image,stream),"write screenshot");
        }
        std::cout<<"Processor checks passed: pass-through, volume, MIDI sample offset, CC sample offset, sidechain, always-on output, state, editor creation.\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
