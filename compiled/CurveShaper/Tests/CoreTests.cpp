#include "../Core/Edit.h"
#include "../Core/Engine.h"
#include <cstdlib>
#include <iostream>
#include <limits>
static int checks=0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { std::cerr << "Failed line " << __LINE__ << ": " << #__VA_ARGS__ << '\n'; std::exit(1); } } while(false)
static bool near(double a,double b) { return std::abs(a-b)<1e-7; }
int main() {
    cs::Curve sine;
    sine.points[0]={0,0,0,cs::Shape::sine};
    sine.points[1]={1,0};
    CHECK(sine.insert(.5,1)==1);
    CHECK(sine.valid());
    for(int i=0;i<=16;++i) {
        const double phase=i/16.0;
        CHECK(near(sine.evaluate(phase),.5*(1-std::cos(2*std::numbers::pi*phase))));
    }
    cs::Curve c; CHECK(c.valid()); CHECK(c.evaluate(.3)==1);
    c.points[0].y=0; CHECK(near(c.evaluate(.5),.5));
    c.points[0].tension=1; CHECK(near(c.evaluate(.5),1./256));
    c.points[0].shape=cs::Shape::smooth; CHECK(near(c.evaluate(.5),.5));
    c.points[0].shape=cs::Shape::bezier;
    c.points[0].handle1Y=1;c.points[0].handle2Y=1;
    CHECK(std::abs(c.evaluate(.5) - (.75 + .125*(c.points[0].y+c.points[1].y)))<.00001);
    c.points[0].shape=cs::Shape::step; CHECK(c.evaluate(.999)==0); CHECK(c.evaluate(1)==1);
    int i=c.insert(.5,.8); CHECK(i==1); CHECK(c.count==3); CHECK(c.valid()); CHECK(near(c.evaluate(.5),.8));
    CHECK(c.insert(.5,.4)==-1); c.move(i,5,-1); CHECK(c.valid()); CHECK(c.points[i].y==0);
    c.erase(0); CHECK(c.count==3); c.erase(i); CHECK(c.count==2);
    CHECK(c.insert(std::numeric_limits<double>::quiet_NaN(),1)==-1);
    cs::CurveExchange exchange; unsigned rev=0; cs::Curve received;
    CHECK(exchange.tryRead(received,rev)); CHECK(!exchange.tryRead(received,rev));
    c.points[0]={0,0,0,cs::Shape::linear}; exchange.publish(c);
    CHECK(exchange.tryRead(received,rev)); CHECK(received==c);
    auto bad=c; bad.count=1; exchange.publish(bad); CHECK(exchange.read()==c);
    cs::Engine e; e.prepare(1000); cs::Settings s; s.smoothMs=0; e.begin(s);
    CHECK(near(e.tick(c,2,true,false,0).value,.5)); CHECK(e.tick(c,1,false,false,0).value==1);
    CHECK(near(e.tick(c,-1,true,false,0).phase,.75));
    s.trigger=cs::Trigger::midi; s.playback=cs::Playback::oneShot; e.begin(s);
    CHECK(!e.tick(c,0,true,false,0).active); CHECK(e.tick(c,0,true,true,0).value==0);
    for(int k=0;k<1100;++k) e.tick(c,0,true,false,0);
    CHECK(near(e.tick(c,0,true,false,0).value,1)); CHECK(e.tick(c,0,true,true,0).value==0);
    s.trigger=cs::Trigger::audio; e.begin(s); CHECK(!e.tick(c,0,true,false,.1).active);
    CHECK(e.tick(c,0,true,false,.2).value==0); CHECK(e.tick(c,0,true,false,.2).value>0);
    for(int k=0;k<60;++k) e.tick(c,0,true,false,0); CHECK(e.tick(c,0,true,false,.2).value==0);
    s.trigger=cs::Trigger::free; s.playback=cs::Playback::pingPong; e.begin(s);
    CHECK(near(e.tick(c,0,true,false,0).phase,0));
    for(int k=0;k<1499;++k)e.tick(c,0,true,false,0);
    CHECK(near(e.tick(c,0,true,false,0).phase,.5));
    s.depth=.5; s.offset=-.1; e.begin(s); auto f=e.tick(c,0,true,false,0); CHECK(f.value>.64 && f.value<.66);
    cs::Curve dense;
    for(int k=1;k<255;++k) CHECK(dense.insert(double(k)/255,.2)>=0);
    CHECK(dense.count==cs::Curve::capacity); CHECK(dense.valid()); CHECK(dense.insert(.9999,.3)==-1);
    for(int k=0;k<=1000;++k) { auto v=dense.evaluate(double(k)/1000); CHECK(v>=0 && v<=1); }
    e.prepare(1000); s=cs::Settings{}; s.smoothMs=10; e.begin(s);
    double first=e.tick(c,0,true,false,0).value; CHECK(first>0 && first<1);
    for(int k=0;k<100;++k)e.tick(c,0,true,false,0);
    CHECK(e.tick(c,0,true,false,0).value<.0001);
    CHECK(e.tick(c,0,false,false,0).value>0);
    cs::CurveExchange concurrent; std::atomic<bool> done{false};
    std::thread writer([&] { for(int k=0;k<10000;++k) {
        cs::Curve t; t.points[0].y=t.points[1].y=double(k%101)/100;
        concurrent.publish(t);
    } done.store(true); });
    unsigned ver=0; cs::Curve snapshot;
    bool coherent=true;
    do { concurrent.tryRead(snapshot,ver); coherent &= snapshot.valid() && snapshot.points[0].y==snapshot.points[1].y; } while(!done.load());
    writer.join(); CHECK(coherent);
    // Drawing tools
    for (const auto& p : cs::presets()) { const auto shape=cs::curveOf(p); CHECK(shape.valid()); auto twice=shape; cs::invert(twice); CHECK(twice.valid()); cs::invert(twice); for(int k=0;k<=50;++k) CHECK(std::abs(twice.evaluate(k/50.)-shape.evaluate(k/50.))<1e-9); }
    {
        cs::Curve d; for(double x:{.2,.4,.6,.8}) CHECK(cs::add(d,x,.5)>0);
        auto l=d; cs::line(l,.7,1,.3,0); CHECK(l.valid() && l.count==6); CHECK(near(l.evaluate(.5),.5) && near(l.evaluate(.4),.25) && near(l.evaluate(.2),.5));
        l=d; cs::line(l,0,.2,1,.8); CHECK(l.count==2 && near(l.evaluate(.5),.5));
        l=d; cs::line(l,.4,.9,.4,.9); CHECK(l.valid() && l.count==6 && near(l.evaluate(.4),.9));
        auto s2=d; cs::sketch(s2,16,.25,0,.75,1); CHECK(s2.valid()); for(int k=0;k<=8;++k) CHECK(near(s2.evaluate(.25+k/16.),k/8.));
        cs::sketch(s2,16,1,.1,0,.1); CHECK(s2.count==17); for(int k=0;k<=40;++k) CHECK(near(s2.evaluate(k/40.),.1));
        cs::Marks marks{}; marks[1]=marks[2]=true;
        auto m=d; cs::shift(d,m,marks,1,.9,.7); CHECK(m.valid() && m.points[2].x<m.points[3].x && near(m.points[2].x-m.points[1].x,.2) && near(m.points[1].y,.7));
        cs::shift(d,m,marks,1,-5,9); CHECK(m.valid() && m.points[1].x>0 && m.points[1].y==1);
        marks[0]=true; cs::shift(d,m,marks,1,.3,0); CHECK(near(m.points[1].x,.2) && near(m.points[1].y,0)); // the ends stay at the ends
        marks.fill(true); cs::shift(d,m,marks,3,.1,.6); CHECK(m.valid() && near(m.points[3].x,.6) && near(m.points[0].y,1) && near(m.points[1].y,.5)); // no higher than the top one can go
        auto b=cs::curveOf(cs::presets()[3]); cs::bend(b,0,0,.5); CHECK(b.evaluate(.5)>.6); auto down=cs::curveOf(cs::presets()[4]); cs::bend(down,0,0,.5); CHECK(down.evaluate(.5)>.6);
        cs::setShape(b,0,cs::Shape::bezier); CHECK(std::abs(b.evaluate(.5)-.5)<.001); cs::bend(b,0,0,1); CHECK(b.points[0].shape==cs::Shape::bezier); cs::setShape(b,1,cs::Shape::step); CHECK(b.points[1].shape!=cs::Shape::step);
        auto w=cs::curveOf(cs::presets()[8]); cs::add(w,.25,.5); CHECK(w.points[0].shape==cs::Shape::smooth && w.points[2].shape==cs::Shape::sine);
    }
    { cs::Targets t; for(int n=0;n<cs::maxTargets;++n){CHECK(cs::freeOutput(t)==n);cs::Target one; one.output=n; t.push_back(one);} CHECK(cs::freeOutput(t)==-1); t.erase(t.begin()+4); CHECK(cs::freeOutput(t)==4); }
    CHECK(near(cs::lengthOf(4,cs::Feel::triplet),2./3) && near(cs::lengthOf(6,cs::Feel::dotted),6) && cs::lengthOf(99,cs::Feel::straight)==32);
    // Started by a note, and as long as the tempo says: one beat at 120 is half a second, and at 60 a whole one.
    for (double bpm : {120.,60.}) {
        cs::Engine t; t.prepare(1000); cs::Settings q; q.trigger=cs::Trigger::midi; q.playback=cs::Playback::oneShot; q.smoothMs=0; q.beats=1; q.inTempo=true; q.bpm=bpm; t.begin(q);
        const auto ramp=cs::curveOf(cs::presets()[3]); t.tick(ramp,0,true,true,0);
        const int half=int(30000/bpm); for(int k=1;k<half;++k) t.tick(ramp,0,true,false,0);
        CHECK(std::abs(t.tick(ramp,0,true,false,0).value-.5)<1e-6);
        CHECK(near(t.tick(ramp,0,true,true,0).value,0)); // again
    }
    // Started by a sound: once for each hit, however low the note and however long it rings, and again for a fast roll.
    for (double hz : {25.,50.,100.,1000.}) {
        cs::Engine t; t.prepare(48000); cs::Settings q; q.trigger=cs::Trigger::audio; q.playback=cs::Playback::oneShot; q.smoothMs=0; q.hz=.5; t.begin(q);
        const auto ramp=cs::curveOf(cs::presets()[3]); int starts=0; double last=1;
        const auto play=[&](double seconds,double loud){ for(int k=0;k<int(seconds*48000);++k){ const double v=t.tick(ramp,0,true,false,loud*std::abs(std::sin(2*3.14159265358979*hz*k/48000))).value; starts+=v<last; last=v; } };
        play(.4,.9); CHECK(starts==1); play(.1,0); play(.2,.9); CHECK(starts==2);
        for(int k=0;k<4;++k){ play(.06,0); play(.02,.9); } CHECK(starts==6);
    }
    // Stopping the song ends what a sound or a note started, and one that plays once is over at its end.
    for (auto trigger : {cs::Trigger::audio,cs::Trigger::midi}) for (auto playback : {cs::Playback::loop,cs::Playback::oneShot}) {
        cs::Engine t; t.prepare(1000); cs::Settings q; q.trigger=trigger; q.playback=playback; q.smoothMs=0; q.hz=2; t.begin(q);
        const auto ramp=cs::curveOf(cs::presets()[3]); const auto hit=[&](bool playing){ return t.tick(ramp,0,playing,true,1); }; const auto wait=[&](int n,bool playing){ cs::Frame f{}; while(n-->0) f=t.tick(ramp,0,playing,false,0); return f; };
        auto f=hit(true); CHECK(f.active && f.first && f.value==0); f=wait(100,true); CHECK(f.active && f.first);
        f=wait(1,false); CHECK(!f.active && f.value==1); CHECK(!wait(900,false).active); CHECK(!wait(100,true).active); // and it doesn't carry on when the song starts again
        CHECK(hit(true).active); f=wait(600,true); CHECK(f.active==(playback==cs::Playback::loop) && !f.first); CHECK(!wait(500,true).first); CHECK(playback==cs::Playback::loop || f.value==1);
        wait(1,false); CHECK(hit(false).active); CHECK(wait(100,false).active); // played by hand, with the song stopped
    }
    std::cout << checks << " checks passed\n";
}
