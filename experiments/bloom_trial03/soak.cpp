#include "../bloom_trial02/BloomTrial2.hpp"
#include "BloomTrial3.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <random>
#include <type_traits>

static bool equal(float a,float b) noexcept {
    return std::isfinite(a)&&std::isfinite(b)&&std::memcmp(&a,&b,sizeof(float))==0;
}
int main() {
    const float scales[4]={1.10f,.51f,1.25f,1.f};
    // Extended runs include many oscillator/random-target updates, and a long
    // silent tail. Reset/reprepare is also tested without constructing engines.
    for(int mode=0;mode<4;++mode) {
        bloom::Engine baseline(static_cast<bloom::Topology>(mode));
        bloom_opt::Engine optimized(static_cast<bloom_opt::Topology>(mode));
        for(int pass=0;pass<3;++pass) {
            const float sr=pass==0?48000.f:pass==1?96000.f:44100.f;
            bloom::Settings a;
            bloom_opt::Settings b;
            a.riseMs=b.riseMs=pass==0?2000.f:pass==1?300.f:30.f;
            a.decaySeconds=b.decaySeconds=pass==0?20.f:pass==1?2.5f:.1f;
            a.modulation=b.modulation=pass==0?2.f:pass==1?.65f:0.f;
            a.dampHz=b.dampHz=pass==0?3000.f:pass==1?8500.f:0.f;
            a.bassDecayRatio=b.bassDecayRatio=pass==0?.4f:1.f;
            a.diffusion=b.diffusion=pass==0?.8f:pass==1?.5f:.2f;
            a.adc.bits=b.adc.bits=pass==0?12:pass==1?16:0;
            a.adc.rateHz=b.adc.rateHz=pass==1?32000.f:24000.f;
            a.adc.bandwidthHz=b.adc.bandwidthHz=pass==1?11000.f:8500.f;
            baseline.prepare(sr,a,scales[mode]);optimized.prepare(sr,b,scales[mode]);
            const size_t count=static_cast<size_t>(sr)*(pass==0?75:pass==1?30:12);
            std::mt19937 gen(90134);std::uniform_real_distribution<float> dist(-.1f,.1f);
            for(size_t i=0;i<count;++i) {
                float l=0,r=0;
                if(i<static_cast<size_t>(sr)*15){l=dist(gen);r=dist(gen);}
                auto x=baseline.process({l,r});
                auto y=optimized.process({l,r});
                if(!equal(x.l,y.l)||!equal(x.r,y.r)) {
                    std::cerr<<"Mismatch mode="<<mode<<" pass="<<pass<<" sample="<<i<<'\n';return 2;
                }
            }
            std::cout<<"mode "<<mode<<" "<<sr<<" Hz "<<count/static_cast<size_t>(sr)
                     <<" seconds; exact stereo, finite, reset verified"<<std::endl;
        }
    }
}
