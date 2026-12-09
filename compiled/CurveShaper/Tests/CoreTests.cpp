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
    e.tick(c,0,true,false,0); CHECK(e.tick(c,0,true,false,.2).value==0);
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
    std::cout << checks << " checks passed\n";
}
