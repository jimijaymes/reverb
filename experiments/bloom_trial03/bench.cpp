#include "../bloom_trial02/BloomTrial2.hpp"
#include "BloomTrial3.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <vector>
struct Case {int mode,sr; float mod,hf,bass,diff,rise,decay; int bits; const char* name;};
const float scale[4]={1.10f,.51f,1.25f,1.f};
template<class S> S settings(const Case& c) {
    S s;s.modulation=c.mod;s.dampHz=c.hf;s.bassDecayRatio=c.bass;s.diffusion=c.diff;s.riseMs=c.rise;s.decaySeconds=c.decay;s.adc.bits=c.bits;s.adc.rateHz=24000;s.adc.bandwidthHz=8500;
    return s;
}
struct Input { float l,r; };
static_assert(sizeof(Input)==2*sizeof(float));
template<class E,class S,class T,class Out>
void render(const Case& c,const std::vector<Input>& in,std::vector<Input>& out) {
    E engine(static_cast<T>(c.mode)); engine.prepare(static_cast<float>(c.sr),settings<S>(c),scale[c.mode]);
    for(size_t i=0;i<in.size();++i) {
        auto y=engine.process({in[i].l,in[i].r});out[i]={y.l,y.r};
    }
}
template<class E,class S,class T>
double timeRun(const Case& c,const std::vector<Input>& in,std::vector<Input>& out) {
    E engine(static_cast<T>(c.mode));engine.prepare(static_cast<float>(c.sr),settings<S>(c),scale[c.mode]);
    auto start=std::chrono::steady_clock::now();
    for(size_t i=0;i<in.size();++i) {
        const auto y=engine.process({in[i].l,in[i].r});
        out[i]={y.l,y.r};
    }
    double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    return 100.*seconds/(static_cast<double>(in.size())/c.sr);
}
using B=bloom::Engine;using BS=bloom::Settings;using BT=bloom::Topology;
using O=bloom_opt::Engine;using OS=bloom_opt::Settings;using OT=bloom_opt::Topology;
bool finiteEqual(const std::vector<Input>& a,const std::vector<Input>& b) {
    for(size_t i=0;i<a.size();++i){
        if(!std::isfinite(a[i].l)||!std::isfinite(a[i].r)||!std::isfinite(b[i].l)||!std::isfinite(b[i].r))return false;
    }
    return std::memcmp(a.data(),b.data(),a.size()*sizeof(Input))==0;
}
int main(int argc,char** argv) {
    std::vector<Case> cases;
    for(int m=0;m<4;++m) {
        cases.push_back({m,48000,.65f,8500,1,.5f,300,2.5f,0,"reference"});
        cases.push_back({m,48000,0,8500,1,.5f,300,2.5f,0,"fixed"});
        cases.push_back({m,48000,2,3000,.4f,.8f,300,2.5f,12,"all_controls"});
        cases.push_back({m,96000,.65f,8500,1,.5f,300,2.5f,0,"96k"});
    }
    if(argc>1&&std::string(argv[1])=="quick")cases.resize(12);
    else {
      for(int m=0;m<4;++m) {
        cases.push_back({m,44100,.65f,0,1,.2f,30,.1f,0,"short"});
        cases.push_back({m,48000,2,3000,.4f,.8f,2000,20,12,"long"});
      }
    }
    std::cout<<"mode,case,sr,baseline_pct,optimized_pct,saving_pct,bit_exact\n";
    for(auto& c:cases) {
        auto count=static_cast<size_t>(c.sr)*12;
        std::vector<Input> in(count),base(count),opt(count);
        std::mt19937 rng(4321);std::uniform_real_distribution<float> dist(-.1f,.1f);
        for(auto& x:in)x={dist(rng),dist(rng)};
        // Repeated interleaved timings avoid comparing different CPU conditions.
        std::array<double,5> t0{},t1{};
        bool exact=true;
        for(size_t pass=0;pass<t0.size();++pass) {
            if(pass%2==0) {
                t0[pass]=timeRun<B,BS,BT>(c,in,base);
                t1[pass]=timeRun<O,OS,OT>(c,in,opt);
            } else {
                t1[pass]=timeRun<O,OS,OT>(c,in,opt);
                t0[pass]=timeRun<B,BS,BT>(c,in,base);
            }
            if(!finiteEqual(base,opt))exact=false;
        }
        // Regression using impulse, sine waves, stereo-isolated noise and tail.
        for(auto& x:in)x={0,0};
        in[0]={.70710678f,.70710678f};
        render<B,BS,BT,Input>(c,in,base);render<O,OS,OT,Input>(c,in,opt);
        exact &= finiteEqual(base,opt);
        const double omega=6.2831853071795864769*997/c.sr;
        for(size_t i=0;i<count;++i)in[i]={static_cast<float>(.3*std::sin(omega*i)),static_cast<float>(.1*std::sin(3*omega*i))};
        render<B,BS,BT,Input>(c,in,base);render<O,OS,OT,Input>(c,in,opt);
        exact &= finiteEqual(base,opt);
        // A stereo-isolated signal followed by silence exercises asymmetric routes and tail.
        for(size_t i=0;i<count;++i)in[i]={i<count/4?dist(rng):0.f,0.f};
        render<B,BS,BT,Input>(c,in,base);render<O,OS,OT,Input>(c,in,opt);
        exact &= finiteEqual(base,opt);
        std::sort(t0.begin(),t0.end());std::sort(t1.begin(),t1.end());
        std::cout<<c.mode<<","<<c.name<<","<<c.sr<<","<<std::fixed<<std::setprecision(5)
                 <<t0[2]<<","<<t1[2]<<","<<100.*(1-t1[2]/t0[2])<<","<<(exact?"yes":"NO")<<std::endl;
        if(!exact)return 2;
    }
}
