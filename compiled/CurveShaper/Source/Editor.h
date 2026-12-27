#pragma once
#include "Processor.h"
#include <deque>

class CurveCanvas final : public juce::Component, private juce::Timer {
public:
    explicit CurveCanvas(CurveProcessor&);
    ~CurveCanvas() override { stopTimer(); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void undo(); void redo(); void preset(int);
    void setGrid(int n) { grid=n; repaint(); }
    void setSnap(bool on) { snap=on; }
    void setPencil(bool on) { pencil=on; }
    void setLine(bool on) { lineTool=on; }
    void setWaveformVisible(bool on) { waveformVisible=on; repaint(); }
private:
    CurveProcessor& processor;
    cs::Curve curve, before;
    unsigned revision=0;
    std::deque<cs::Curve> past,future;
    int selected=-1, segment=-1, grid=16;
    bool snap=true,pencil=false,dragging=false;
    bool waveformVisible=false, lineTool=false;
    juce::Point<float> lineStart;
    std::array<bool,cs::Curve::capacity> selection{};
    int handleSegment=-1, dragHandle=0;
    juce::Point<float> handlePixel(int handle) const;
    double viewStart=0, viewSpan=1;
    int pencilLast=-1, pencilDivisions=0;
    float originalY=0; double originalTension=0;
    juce::Rectangle<float> plot() const;
    juce::Point<float> pixel(double x,double y) const;
    juce::Point<double> normalized(juce::Point<float>,bool snapX) const;
    int hit(juce::Point<float>) const;
    int segmentHit(juce::Point<float>) const;
    void publish(); void commit(); void timerCallback() override;
    void drawPencil(juce::Point<float>,bool);
    void menu(int);
};

class CurveEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit CurveEditor(CurveProcessor&);
    ~CurveEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    using ComboAttachment=juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment=juce::AudioProcessorValueTreeState::SliderAttachment;
    CurveProcessor& processor;
    struct DialLook final : juce::LookAndFeel_V4 {
        DialLook();
        void drawRotarySlider(juce::Graphics&, int,int,int,int,float,float,float,juce::Slider&) override;
        juce::Font getTextButtonFont(juce::TextButton&, int height) override;
        juce::Font getComboBoxFont(juce::ComboBox&) override;
        juce::Font getPopupMenuFont() override;
    } look;
    int lastTriggerUI=-1;
    int dividerY=0;
    juce::uint32 learnUntil=0;
    void updateMappingControls();
    void showMappingMenu();
    CurveCanvas canvas;
    juce::ComboBox trigger,playback,length,mode,grid,presets;
    juce::Slider speed,depth,offset,phase,smooth,threshold,cc;
    juce::TextButton undoButton{"Undo"},redoButton{"Redo"},learnButton{"Learn"},targetButton{"Target"};
    juce::ToggleButton snap{"Snap"},pencil{"Pencil"},lineButton{"Line"},waveform{"Waveform"};
    juce::Label title,readout;
    std::array<juce::Label,7> labels;
    std::vector<std::unique_ptr<ComboAttachment>> comboAttachments;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    void timerCallback() override;
};
