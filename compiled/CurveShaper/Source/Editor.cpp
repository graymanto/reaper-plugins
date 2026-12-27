#include "Editor.h"
using namespace juce;
namespace {
// Close to the CurveSuite Dark REAPER theme (reaperthemes/palette.json); cohesive, not bound to it.
const Colour bg(0xff15171e), panel(0xff1c2029), raised(0xff252b36), line(0xff394351), muted(0xffa5afbf), ink(0xffdee3eb), accent(0xff62e6cf);
// Funnel Sans when installed, scaled to the system font's text size; otherwise the system font.
Font font(float h,bool bold=false) {
    static const bool funnel=Font::findAllTypefaceNames().contains("Funnel Sans");
    if(!funnel) return Font(FontOptions(h,bold?Font::bold:Font::plain));
    return Font(FontOptions("Funnel Sans",bold?"SemiBold":"Regular",h*1.09f));
}
}
CurveCanvas::CurveCanvas(CurveProcessor& p):processor(p) {
    curve=processor.curves.read(&revision); setWantsKeyboardFocus(true);
    setMouseCursor(MouseCursor::CrosshairCursor);
    startTimerHz(60);
}
Rectangle<float> CurveCanvas::plot() const { return getLocalBounds().toFloat().withTrimmedLeft(42).withTrimmedRight(15).withTrimmedTop(14).withTrimmedBottom(29); }
Point<float> CurveCanvas::pixel(double x,double y) const { auto r=plot(); return {r.getX()+float((x-viewStart)/viewSpan)*r.getWidth(),r.getBottom()-float(y)*r.getHeight()}; }
Point<double> CurveCanvas::normalized(Point<float> p,bool snapX) const {
    auto r=plot(); double x=jlimit(0.,1.,viewStart+viewSpan*(p.x-r.getX())/r.getWidth());
    if(snapX && snap && grid>0) x=std::round(x*grid)/grid;
    return {x,jlimit(0.,1.,double((r.getBottom()-p.y)/r.getHeight()))};
}
int CurveCanvas::hit(Point<float> p) const {
    if(!plot().expanded(7).contains(p)) return -1;
    int best=-1; float distance=10;
    for(int i=0;i<curve.count;++i) {
        if(curve.points[i].x<viewStart || curve.points[i].x>viewStart+viewSpan) continue;
        float d=p.getDistanceFrom(pixel(curve.points[i].x,curve.points[i].y));
        if(d<distance) {best=i;distance=d;}
    }
    return best;
}
int CurveCanvas::segmentHit(Point<float> p) const {
    if(!plot().expanded(4).contains(p)) return -1;
    auto n=normalized(p,false);
    int i=curve.segment(n.x);
    return std::abs(pixel(n.x,curve.evaluate(n.x)).y-p.y)<15 ? i : -1;
}
Point<float> CurveCanvas::handlePixel(int handle) const {
    const auto& a=curve.points[handleSegment];
    const auto& b=curve.points[handleSegment+1];
    return handle==1?pixel(a.x+(b.x-a.x)*a.handle1X,a.handle1Y)
                    :pixel(a.x+(b.x-a.x)*a.handle2X,a.handle2Y);
}
void CurveCanvas::paint(Graphics& g) {
    auto r=plot(); g.setColour(panel); g.fillRoundedRectangle(r,7);
    g.setFont(font(11)); g.setColour(muted);
    for(int i=0;i<=4;++i) {
        auto y=r.getY()+r.getHeight()*i/4.f; g.setColour(line.withAlpha(i==2?0.9f:0.5f)); g.drawHorizontalLine(int(y),r.getX(),r.getRight());
        g.setColour(muted); g.drawText(String(100-i*25),0,int(y)-8,34,16,Justification::centredRight);
    }
    for(int j=0;j<=grid;++j) {
        float x=pixel(double(j)/grid,0).x;
        if(x<r.getX()||x>r.getRight())continue;
        g.setColour(line.withAlpha(j%std::max(1,grid/4)==0?0.95f:0.48f));g.drawVerticalLine(int(x),r.getY(),r.getBottom());
    }
    for(int j=0;j<=4;++j) {
        auto x=r.getX()+r.getWidth()*j/4.f; g.setColour(muted);
        g.drawText(String((viewStart+viewSpan*j/4)*100,viewSpan==1?0:1)+"%",int(x)-18,int(r.getBottom())+5,36,18,Justification::centred);
    }
    if(waveformVisible) {
        const auto centre=r.getCentreY();
        g.setColour(muted.withAlpha(.4f));
        for(int bin=0;bin<CurveProcessor::waveformBins;++bin) {
            const auto peak=std::min(1.0f,processor.waveformPeak(bin));
            if(peak<=0) continue;
            const auto x=pixel((double(bin)+.5)/CurveProcessor::waveformBins,0).x;
            if(x<r.getX()||x>r.getRight()) continue;
            const auto height=peak*r.getHeight()*.5f;
            g.drawLine(x,centre-height,x,centre+height);
        }
    }
    g.saveState();g.reduceClipRegion(r.getSmallestIntegerContainer());
    const auto viewEnd=viewStart+viewSpan;
    Path path; path.startNewSubPath(pixel(viewStart,curve.evaluate(viewStart)));
    for(int i=curve.segment(viewStart);i<curve.count-1;++i) {
        const auto& a=curve.points[i];const auto& b=curve.points[i+1];
        if(a.x>=viewEnd) break;
        const auto left=std::max(a.x,viewStart), right=std::min(b.x,viewEnd);
        if(a.shape==cs::Shape::step) {
            path.lineTo(pixel(right,a.y));
            if(b.x<=viewEnd) path.lineTo(pixel(b.x,b.y));
        } else if(a.shape==cs::Shape::bezier && left==a.x && right==b.x) {
            const auto width=b.x-a.x;
            path.cubicTo(pixel(a.x+width*a.handle1X,a.handle1Y),
                         pixel(a.x+width*a.handle2X,a.handle2Y),pixel(b.x,b.y));
        } else {
            const auto steps=std::max(2,int(std::ceil((right-left)*r.getWidth()/viewSpan)));
            for(int j=1;j<=steps;++j) {
                const auto x=left+(right-left)*j/steps;
                path.lineTo(pixel(x,curve.evaluate(x)));
            }
        }
    }
    Path fill=path;fill.lineTo(r.getBottomRight());fill.lineTo(r.getBottomLeft());fill.closeSubPath();
    g.setGradientFill(ColourGradient(accent.withAlpha(.29f),r.getTopLeft(),accent.withAlpha(.015f),r.getBottomLeft(),false));g.fillPath(fill);
    g.setColour(accent);g.strokePath(path,PathStrokeType(2.4f,PathStrokeType::curved,PathStrokeType::rounded));
    if(processor.displayActive.load()) {
        float x=pixel(processor.displayPhase.load(),0).x;
        g.setColour(ink.withAlpha(.7f));g.drawVerticalLine(int(x),r.getY(),r.getBottom());
        auto p=pixel(processor.displayPhase.load(),curve.evaluate(processor.displayPhase.load()));
        g.fillEllipse(p.x-3,p.y-3,6,6);
    }
    if(handleSegment>=0 && handleSegment<curve.count-1 && curve.points[handleSegment].shape==cs::Shape::bezier) {
        for(int handle=1;handle<=2;++handle) {
            const auto& point=curve.points[handleSegment+handle-1];
            const auto end=handlePixel(handle);
            g.setColour(muted);
            g.drawLine(Line<float>(pixel(point.x,point.y),end));
            g.fillRect(Rectangle<float>(8,8).withCentre(end));
        }
    }
    g.restoreState();
    for(int i=0;i<curve.count;++i) {
        if(curve.points[i].x<viewStart || curve.points[i].x>viewEnd) continue;
        auto p=pixel(curve.points[i].x,curve.points[i].y);
        float radius=selection[size_t(i)]?5.8f:4.2f;g.setColour(selection[size_t(i)]?accent:bg);g.fillEllipse(p.x-radius,p.y-radius,2*radius,2*radius);
        g.setColour(accent);g.drawEllipse(p.x-radius,p.y-radius,2*radius,2*radius,1.7f);
    }
}
void CurveCanvas::publish() { processor.curves.publish(curve); curve=processor.curves.read(&revision); repaint(); }
void CurveCanvas::commit() {
    if(!(before==curve)) {past.push_back(before); if(past.size()>64)past.pop_front();future.clear();}
}
void CurveCanvas::mouseDown(const MouseEvent& e) {
    grabKeyboardFocus(); if(!plot().expanded(9).contains(e.position))return;
    if(!pencil && !lineTool && !e.mods.isPopupMenu() && handleSegment>=0 && handleSegment<curve.count-1
       && curve.points[handleSegment].shape==cs::Shape::bezier) {
        for(int handle=1;handle<=2;++handle) {
            if(e.position.getDistanceFrom(handlePixel(handle))>=8) continue;
            before=curve;dragging=true;dragHandle=handle;
            return;
        }
    }
    selected=hit(e.position); segment=segmentHit(e.position);
    if(!e.mods.isPopupMenu() && selected>=0 && e.mods.isCommandDown()) {
        auto& marked=selection[size_t(selected)];
        marked=!marked;
        repaint();
        return;
    }
    if(selected<0 || !selection[size_t(selected)]) {
        selection.fill(false);
        if(selected>=0) selection[size_t(selected)]=true;
    }
    if(e.mods.isPopupMenu()) {menu(selected>=0?selected:segment);return;}
    before=curve; dragging=true; originalY=e.position.y;
    if(lineTool) {lineStart=e.position;selection.fill(false);handleSegment=-1;repaint();return;}
    if(pencil) {selection.fill(false);handleSegment=-1;pencilLast=-1;drawPencil(e.position,!e.mods.isAltDown());return;}
    handleSegment=selected>=0?selected:segment;
    if(selected>=0){repaint();return;}
    if(e.getNumberOfClicks()>1) {
        auto n=normalized(e.position,!e.mods.isAltDown());selected=curve.insert(n.x,n.y);segment=-1;if(selected>=0)selection[size_t(selected)]=true;publish();
    } else if(segment>=0) {
        originalTension=curve.points[segment].tension;
    }
    repaint();
}
void CurveCanvas::mouseDrag(const MouseEvent& e) {
    if(!dragging)return;
    if(dragHandle) {
        const auto n=normalized(e.position,false);
        auto& a=curve.points[handleSegment];
        const auto x=(n.x-a.x)/(curve.points[handleSegment+1].x-a.x);
        if(dragHandle==1) {a.handle1X=jlimit(0.,a.handle2X,x);a.handle1Y=n.y;}
        else {a.handle2X=jlimit(a.handle1X,1.,x);a.handle2Y=n.y;}
        publish();
        return;
    }
    if(lineTool) {
        curve=before;
        const auto start=normalized(lineStart,!e.mods.isAltDown());
        const auto end=normalized(e.position,!e.mods.isAltDown());
        const auto left=std::min(start.x,end.x), right=std::max(start.x,end.x);
        for(int i=curve.count-2;i>0;--i) {
            if(curve.points[i].x>=left && curve.points[i].x<=right) curve.erase(i);
        }
        const auto put=[this](Point<double> point) {
            const int segmentIndex=curve.segment(point.x);
            for(int i=segmentIndex;i<=segmentIndex+1;++i) {
                if(std::abs(curve.points[i].x-point.x)>=cs::Curve::separation) continue;
                curve.points[i].y=point.y;
                return i;
            }
            return curve.insert(point.x,point.y);
        };
        const auto first=put(start.x<=end.x?start:end), second=put(start.x<=end.x?end:start);
        if(first<0 || second<0) curve=before;
        else if(first!=second) curve.points[first].shape=cs::Shape::linear;
        publish();
        return;
    }
    if(pencil) {drawPencil(e.position,!e.mods.isAltDown());return;}
    if(selected>=0) {
        auto n=normalized(e.position,!e.mods.isAltDown()&&!e.mods.isShiftDown());
        if(e.mods.isShiftDown() && selected<before.count && before.count==curve.count) {
            auto start=before.points[selected];
            n.x=start.x+(e.position.x-e.getMouseDownPosition().toFloat().x)/plot().getWidth()*viewSpan*.1;
            n.y=start.y-(e.position.y-originalY)/plot().getHeight()*.1;
        }
        if(before.count!=curve.count || std::count(selection.begin(),selection.end(),true)==1) {
            curve.move(selected,n.x,n.y);
        } else {
            const auto& anchor=before.points[selected];
            double dx=n.x-anchor.x, dy=n.y-anchor.y;
            for(int i=0;i<before.count;++i) {
                if(!selection[size_t(i)])continue;
                const auto& point=before.points[i];
                dy=jlimit(-point.y,1-point.y,dy);
                if(i==0 || i==before.count-1) {dx=0;continue;}
                if(!selection[size_t(i-1)]) dx=std::max(dx,before.points[i-1].x+cs::Curve::separation-point.x);
                if(!selection[size_t(i+1)]) dx=std::min(dx,before.points[i+1].x-cs::Curve::separation-point.x);
            }
            for(int i=0;i<before.count;++i) {
                if(!selection[size_t(i)])continue;
                curve.points[i].x=before.points[i].x+dx;
                curve.points[i].y=before.points[i].y+dy;
            }
        }
    } else if(segment>=0 && curve.points[segment].shape!=cs::Shape::bezier
              && curve.points[segment].shape!=cs::Shape::sine) {
        auto& p=curve.points[segment]; if(p.shape==cs::Shape::linear||p.shape==cs::Shape::step)p.shape=cs::Shape::power;
        double direction=curve.points[segment+1].y>=p.y?1:-1;
        p.tension=jlimit(-1.,1.,originalTension+direction*(e.position.y-originalY)/100.);
    } else return;
    publish();
}
void CurveCanvas::mouseUp(const MouseEvent&) { if(dragging){dragging=false;dragHandle=0;commit();} }
void CurveCanvas::mouseMove(const MouseEvent& e) { setMouseCursor(hit(e.position)>=0?MouseCursor::DraggingHandCursor:segmentHit(e.position)>=0?MouseCursor::UpDownResizeCursor:MouseCursor::CrosshairCursor); }
void CurveCanvas::mouseWheelMove(const MouseEvent& e,const MouseWheelDetails& wheel) {
    if(dragging || !plot().contains(e.position)) return;
    if(e.mods.isShiftDown() || std::abs(wheel.deltaX)>std::abs(wheel.deltaY)) {
        const auto delta=std::abs(wheel.deltaX)>std::abs(wheel.deltaY)?wheel.deltaX:wheel.deltaY;
        viewStart=jlimit(0.,1-viewSpan,viewStart-double(delta)*viewSpan);
    } else {
        const auto anchor=(e.position.x-plot().getX())/plot().getWidth();
        const auto span=jlimit(.125,1.,viewSpan*std::exp(-double(wheel.deltaY)));
        viewStart=jlimit(0.,1-span,viewStart+anchor*(viewSpan-span));
        viewSpan=span;
    }
    repaint();
}
void CurveCanvas::drawPencil(Point<float> p,bool snapX) {
    int divisions=snap && snapX?grid:64;
    if(pencilDivisions!=divisions){pencilLast=-1;pencilDivisions=divisions;}
    auto n=normalized(p,false);int index=int(std::round(n.x*divisions));
    auto set=[&](int k,double y) {
        double x=double(k)/divisions;
        if(k==0){curve.points[0].y=y;return;}
        if(k==divisions){curve.points[curve.count-1].y=y;return;}
        int i=curve.segment(x);
        if(std::abs(curve.points[i].x-x)<cs::Curve::separation){curve.points[i].y=y;curve.points[i].shape=cs::Shape::linear;return;}
        if(std::abs(curve.points[i+1].x-x)<cs::Curve::separation){curve.points[i+1].y=y;return;}
        int added=curve.insert(x,y);if(added>=0)curve.points[added].shape=cs::Shape::linear;
    };
    if(pencilLast!=-1 && pencilLast!=index) {
        double previous=curve.evaluate(double(pencilLast)/divisions);
        int d=index>pencilLast?1:-1;
        for(int k=pencilLast+d;k!=index;k+=d) set(k,previous+(n.y-previous)*double(k-pencilLast)/(index-pencilLast));
    }
    set(index,n.y);pencilLast=index;publish();
}
void CurveCanvas::menu(int i) {
    PopupMenu m; if(i<0)return;
    if(i<curve.count-1) {
        m.addItem(1,"Linear",true,curve.points[i].shape==cs::Shape::linear);m.addItem(2,"Power / bend",true,curve.points[i].shape==cs::Shape::power);
        m.addItem(3,"S-curve",true,curve.points[i].shape==cs::Shape::smooth);m.addItem(4,"Step",true,curve.points[i].shape==cs::Shape::step);
        m.addItem(7,String::fromUTF8("B\xc3\xa9zier"),true,curve.points[i].shape==cs::Shape::bezier);
        m.addItem(5,"Reset tension");m.addSeparator();
    }
    m.addItem(6,"Delete point",i>0&&i<curve.count-1);
    auto safe=Component::SafePointer<CurveCanvas>(this);
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this),[safe,i](int result){
        if(!safe||!result||i>=safe->curve.count)return;
        safe->before=safe->curve;
        if(result==6){safe->curve.erase(i);safe->selected=-1;safe->selection.fill(false);safe->handleSegment=-1;}
        else if(result==7) {
            auto& a=safe->curve.points[i];
            if(a.shape!=cs::Shape::bezier) {
                const auto b=safe->curve.points[i+1].y;
                a.shape=cs::Shape::bezier;
                a.handle1X=1.0/3;a.handle2X=2.0/3;
                a.handle1Y=a.y+(b-a.y)/3;a.handle2Y=a.y+2*(b-a.y)/3;
            }
            safe->handleSegment=i;
        }
        else if(result==5)safe->curve.points[i].tension=0;
        else safe->curve.points[i].shape=static_cast<cs::Shape>(result-1);
        safe->publish();safe->commit();
    });
}
void CurveCanvas::undo(){if(past.empty())return;future.push_back(curve);curve=past.back();past.pop_back();selected=-1;selection.fill(false);handleSegment=-1;publish();}
void CurveCanvas::redo(){if(future.empty())return;past.push_back(curve);curve=future.back();future.pop_back();selected=-1;selection.fill(false);handleSegment=-1;publish();}
bool CurveCanvas::keyPressed(const KeyPress& k) {
    if(k==KeyPress::deleteKey||k==KeyPress::backspaceKey){before=curve;for(int i=curve.count-2;i>0;--i)if(selection[size_t(i)])curve.erase(i);selected=-1;selection.fill(false);handleSegment=-1;publish();commit();return true;}
    if(k.getModifiers().isCommandDown() && (k.getTextCharacter()=='z'||k.getTextCharacter()=='Z')){if(k.getModifiers().isShiftDown())redo();else undo();return true;}
    return false;
}
void CurveCanvas::preset(int id) {
    before=curve;curve=cs::Curve{};
    if(id==2){curve.points[0].y=0;curve.points[0].tension=-.5;curve.insert(.35,1);curve.points[1].shape=cs::Shape::linear;}
    if(id==3){curve.points[0].y=0;curve.points[0].tension=.3;}
    if(id==4){curve.points[0].y=0;curve.points[1].y=0;curve.insert(.5,1);}
    if(id==5){curve.points[0].y=0;curve.points[0].shape=cs::Shape::step;curve.insert(.5,1);curve.points[1].shape=cs::Shape::step;}
    if(id==7) {
        curve.points[0]={0,0,0,cs::Shape::sine};
        curve.points[1]={1,0};
        curve.insert(.5,1);
    }
    if(id==6){curve=before;for(int i=0;i<curve.count;++i) {
        auto& p=curve.points[i];p.y=1-p.y;
        if(p.shape==cs::Shape::bezier){p.handle1Y=1-p.handle1Y;p.handle2Y=1-p.handle2Y;}
    }}
    selected=-1;selection.fill(false);handleSegment=-1;publish();commit();
}
void CurveCanvas::timerCallback() {
    if(!dragging){unsigned v=0;auto c=processor.curves.read(&v);if(v!=revision){curve=c;revision=v;past.clear();future.clear();selected=-1;selection.fill(false);handleSegment=-1;}}
    repaint();
}

// Other widget text (toggles, value boxes) uses the default typeface: make that Funnel Sans too.
CurveEditor::DialLook::DialLook() {
    if(Font::findAllTypefaceNames().contains("Funnel Sans")) setDefaultSansSerifTypefaceName("Funnel Sans");
}
Font CurveEditor::DialLook::getTextButtonFont(TextButton&,int height) { return font(std::min(15.f,height*.55f)); }
Font CurveEditor::DialLook::getComboBoxFont(ComboBox& box) { return font(std::min(15.f,box.getHeight()*.55f)); }
Font CurveEditor::DialLook::getPopupMenuFont() { return font(14.f); }
void CurveEditor::DialLook::drawRotarySlider(Graphics& g,int x,int y,int w,int h,float value,float start,float end,Slider&) {
    auto centre=Rectangle<float>(float(x),float(y),float(w),float(h)).getCentre();
    const float radius=std::max(4.f,std::min(23.f,float(std::min(w,h))*.36f));
    const float a=start+value*(end-start);
    g.setColour(raised);g.fillEllipse(centre.x-radius+4,centre.y-radius+4,(radius-4)*2,(radius-4)*2);
    g.setColour(line);g.drawEllipse(centre.x-radius+4,centre.y-radius+4,(radius-4)*2,(radius-4)*2,1);
    Path track;track.addCentredArc(centre.x,centre.y,radius,radius,0,start,end,true);
    g.strokePath(track,PathStrokeType(2.5f,PathStrokeType::curved,PathStrokeType::rounded));
    if(value>0.0001f) {
        Path filled;filled.addCentredArc(centre.x,centre.y,radius,radius,0,start,a,true);
        g.setColour(accent.withAlpha(.65f));g.strokePath(filled,PathStrokeType(2.5f,PathStrokeType::curved,PathStrokeType::rounded));
    }
    g.setColour(accent);
    auto vector=Point<float>(std::sin(a),-std::cos(a));
    g.drawLine(Line<float>(centre+vector*6.f,centre+vector*(radius-7.f)),2.5f);
}

CurveEditor::CurveEditor(CurveProcessor& p):AudioProcessorEditor(&p),processor(p),canvas(p) {
    look.setColour(ComboBox::backgroundColourId,panel);look.setColour(ComboBox::outlineColourId,line);look.setColour(ComboBox::textColourId,ink);
    look.setColour(PopupMenu::backgroundColourId,panel);look.setColour(PopupMenu::textColourId,ink);
    look.setColour(PopupMenu::highlightedBackgroundColourId,accent.withAlpha(.24f));look.setColour(PopupMenu::highlightedTextColourId,ink);
    look.setColour(Slider::rotarySliderFillColourId,accent);look.setColour(Slider::rotarySliderOutlineColourId,line);look.setColour(Slider::thumbColourId,accent);
    look.setColour(Slider::textBoxTextColourId,ink);look.setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
    look.setColour(ToggleButton::textColourId,ink);look.setColour(ToggleButton::tickColourId,accent);look.setColour(ToggleButton::tickDisabledColourId,muted);
    look.setColour(TextButton::buttonColourId,panel);look.setColour(TextButton::textColourOffId,ink);setLookAndFeel(&look);
    auto combo=[&](ComboBox& c,const char* id,const StringArray& items) {
        c.addItemList(items,1);addAndMakeVisible(c);comboAttachments.push_back(std::make_unique<ComboAttachment>(p.state,id,c));
    };
    combo(trigger,"trigger",{"Transport","Free running","MIDI note","MIDI CC","Sidechain"});
    combo(playback,"playback",{"Loop","One-shot","Ping-pong"});
    combo(length,"beats",{"1/16 beat","1/8 beat","1/4 beat","1/2 beat","1 beat","2 beats","4 beats / 1 bar","8 beats","16 beats","32 beats"});
    combo(mode,"mode",{"Parameter only","Volume shaping"});
    for(auto* c:{&grid,&presets})addAndMakeVisible(*c);
    grid.addItemList({"Grid 1/4","Grid 1/8","Grid 1/16","Grid 1/32","Grid 1/64"},1);grid.setSelectedId(3);grid.onChange=[this]{canvas.setGrid(1<<(grid.getSelectedId()+1));};
    presets.addItemList({"Flat","Ducking","Ramp up","Triangle","Pulse","Invert curve","Sine"},1);presets.setTextWhenNothingSelected("Shapes");presets.onChange=[this]{if(presets.getSelectedId()>0)canvas.preset(presets.getSelectedId());presets.setSelectedId(0,dontSendNotification);};
    auto slider=[&](Slider& s,const char* id,const char* name,const char* suffix,int index) {
        s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);s.setTextBoxStyle(Slider::TextBoxBelow,false,78,19);s.setTextValueSuffix(suffix);
        if(index==6)s.setNumDecimalPlacesToDisplay(0);
        addAndMakeVisible(s);auto& l=labels[size_t(index)];l.setText(name,dontSendNotification);l.setFont(font(12));l.setColour(Label::textColourId,muted);l.setJustificationType(Justification::centred);addAndMakeVisible(l);
        sliderAttachments.push_back(std::make_unique<SliderAttachment>(p.state,id,s));
    };
    slider(depth,"depth","Depth","%",0);slider(offset,"offset","Offset","%",1);slider(phase,"phase","Phase"," deg",2);slider(smooth,"smooth","Smooth"," ms",3);
    slider(speed,"rate","Rate"," Hz",4);slider(threshold,"threshold","Threshold","",5);slider(cc,"cc","Trigger CC","",6);
    for(auto* c:std::initializer_list<Component*>{&canvas,&undoButton,&redoButton,&snap,&pencil,&lineButton,&waveform,&learnButton,&targetButton,&title,&readout})addAndMakeVisible(c);
    snap.setToggleState(true,dontSendNotification);snap.onClick=[this]{canvas.setSnap(snap.getToggleState());};
    pencil.onClick=[this]{
        canvas.setPencil(pencil.getToggleState());
        if(pencil.getToggleState()) {lineButton.setToggleState(false,dontSendNotification);canvas.setLine(false);}
    };
    lineButton.setTooltip("Drag to replace the points between two positions with a straight segment.");
    lineButton.onClick=[this]{
        canvas.setLine(lineButton.getToggleState());
        if(lineButton.getToggleState()) {pencil.setToggleState(false,dontSendNotification);canvas.setPencil(false);}
    };
    undoButton.onClick=[this]{canvas.undo();};redoButton.onClick=[this]{canvas.redo();};
    waveform.setTooltip("Show the main input peak envelope before volume shaping.");
    waveform.onClick=[this]{canvas.setWaveformVisible(waveform.getToggleState());};
    learnButton.onClick=[this] {
        if(learnUntil) learnUntil=0;
        else {
            processor.mapping.beginLearn();
            learnUntil=Time::getMillisecondCounter()+15000;
        }
        updateMappingControls();
    };
    targetButton.onClick=[this]{showMappingMenu();};
    title.setText("CURVE / SHAPER",dontSendNotification);title.setFont(font(18,true));title.setColour(Label::textColourId,ink);
    readout.setFont(font(13,true));readout.setColour(Label::textColourId,accent);readout.setJustificationType(Justification::centredRight);
    setResizable(true,true);setResizeLimits(720,420,1600,1000);setSize(850,555);timerCallback();startTimerHz(20);
}
CurveEditor::~CurveEditor() {
    stopTimer();
    processor.mapping.endRangeCapture(false);
    setLookAndFeel(nullptr);
}
void CurveEditor::paint(Graphics& g) {
    g.fillAll(bg);g.setColour(line);g.drawHorizontalLine(dividerY,16,float(getWidth()-16));
}
void CurveEditor::resized() {
    auto r=getLocalBounds().reduced(16);auto top=r.removeFromTop(34);
    title.setBounds(top.removeFromLeft(190));readout.setBounds(top.removeFromRight(120));
    waveform.setBounds(top.removeFromRight(100));
    targetButton.setBounds(top.removeFromRight(116).reduced(3,3));
    learnButton.setBounds(top.removeFromRight(76).reduced(3,3));
    auto settings=r.removeFromTop(38);int w=settings.getWidth()/4;
    for(auto* c:{&trigger,&length,&playback,&mode})c->setBounds(settings.removeFromLeft(w).reduced(3,4));
    auto controls=r.removeFromBottom(104);
    std::array<Slider*,7> ss{&depth,&offset,&phase,&smooth,&speed,&threshold,&cc};
    const int t=trigger.getSelectedId();
    std::array<bool,7> showing{true,true,true,true,t!=1,t==5,t==4};
    int cw=controls.getWidth()/int(std::count(showing.begin(),showing.end(),true));
    for(size_t i=0;i<ss.size();++i){
        labels[i].setVisible(showing[i]);ss[i]->setVisible(showing[i]);
        if(showing[i]) {auto cell=controls.removeFromLeft(cw);labels[i].setBounds(cell.removeFromTop(22));ss[i]->setBounds(cell.reduced(5,0));}
    }
    r.removeFromBottom(10);
    dividerY=r.removeFromBottom(1).getY();
    r.removeFromBottom(10);
    auto tools=r.removeFromBottom(35);
    undoButton.setBounds(tools.removeFromLeft(58).reduced(2,3));redoButton.setBounds(tools.removeFromLeft(58).reduced(2,3));
    pencil.setBounds(tools.removeFromLeft(85));lineButton.setBounds(tools.removeFromLeft(65));snap.setBounds(tools.removeFromRight(65));grid.setBounds(tools.removeFromRight(115).reduced(2,3));presets.setBounds(tools.removeFromLeft(125).reduced(2,3));
    canvas.setBounds(r);
}
void CurveEditor::updateMappingControls() {
    const auto available=processor.mapping.available();
    learnButton.setVisible(available);
    targetButton.setVisible(available);
    if(!available) return;
    const bool capturing=processor.mapping.pendingRange().has_value();
    learnButton.setEnabled(!capturing);
    learnButton.setButtonText(learnUntil?"Learning...":"Learn");
    learnButton.setTooltip(learnUntil?"Move a target FX parameter within 15 seconds. Click again to cancel.":"Learn the next FX parameter you move.");
    const auto name=processor.mapping.targetName();
    targetButton.setButtonText(capturing?"Capture range":name.isEmpty()?"Target":name);
    targetButton.setTooltip(capturing?"Turn the mapped knob, then capture its value here."
                                   :name.isEmpty()?"Map the last-touched REAPER FX parameter.":name);
}
void CurveEditor::showMappingMenu() {
    enum Choice { mapTouched=1, clearTarget, beginCapture, captureStart, captureEnd, applyRange, cancelRange };
    PopupMenu menu;
    if(const auto range=processor.mapping.pendingRange()) {
        menu.addItem(captureStart,"Capture at 0% ("+String((*range)[0]*100,1)+"%)");
        menu.addItem(captureEnd,"Capture at 100% ("+String((*range)[1]*100,1)+"%)");
        menu.addSeparator();
        menu.addItem(applyRange,"Apply range and resume");
        menu.addItem(cancelRange,"Cancel and resume");
    } else {
        const auto mapped=processor.mapping.hasTarget();
        menu.addItem(mapTouched,"Map last-touched parameter");
        menu.addItem(beginCapture,"Set target range",mapped);
        menu.addItem(clearTarget,"Clear target",mapped);
    }
    auto safe=Component::SafePointer<CurveEditor>(this);
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&targetButton),[safe](int choice) {
        if(!safe || !choice) return;
        auto& p=safe->processor;
        safe->learnUntil=0;
        bool changed=false;
        switch(choice) {
            case mapTouched:
                changed=p.mapping.mapLastTouched();
                if(!changed) AlertWindow::showMessageBoxAsync(MessageBoxIconType::InfoIcon,"CurveShaper",
                    "Move a parameter on another effect in the current project. Parameters with an envelope or active modulation are unavailable.");
                break;
            case clearTarget: p.mapping.clear(); changed=true; break;
            case beginCapture: p.mapping.beginRangeCapture(); break;
            case captureStart:
            case captureEnd:
                if(!p.mapping.captureRangeEndpoint(choice==captureEnd))
                    AlertWindow::showMessageBoxAsync(MessageBoxIconType::InfoIcon,"CurveShaper",
                        "The mapped parameter could not be read. Check that the target effect is present and the parameter is available.");
                break;
            case applyRange: changed=p.mapping.endRangeCapture(true); break;
            case cancelRange: p.mapping.endRangeCapture(false); break;
        }
        if(changed) p.updateHostDisplay(AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
        safe->updateMappingControls();
    });
}
void CurveEditor::timerCallback() {
    if(learnUntil) {
        if(static_cast<int32>(Time::getMillisecondCounter()-learnUntil)>=0) learnUntil=0;
        else if(processor.mapping.pollLearn()) {
            learnUntil=0;
            processor.updateHostDisplay(AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
        }
    }
    updateMappingControls();
    const auto t=trigger.getSelectedId();
    length.setEnabled(t==1);speed.setEnabled(t!=1);threshold.setEnabled(t==5);cc.setEnabled(t==4);
    if(lastTriggerUI!=t){lastTriggerUI=t;resized();}
    if(t==1 && playback.getSelectedId()==2) playback.setTooltip("Transport one-shot repeats at each cycle boundary."); else playback.setTooltip({});
    readout.setText(String(processor.displayValue.load()*100,1)+"% OUT",dontSendNotification);
}
