#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <cstddef>
#include <cstdint>
#include "../bloom_trial02/VintageAdc.hpp"

namespace bloom_opt {
using bloom::AdcSettings;
using bloom::VintageAdc;
constexpr float pi = 3.14159265358979323846f;
struct Stereo { float l{}, r{}; };
enum class Topology { Cascade, Hybrid, Staged, StagedDense };
struct Settings {
    float riseMs = 300.f;
    float decaySeconds = 2.5f;
    float modulation = 0.65f; // depth multiplier; 0 = fixed delays
    float dampHz = 8500.f;       // 0 = no high-frequency damping
    float bassDampHz = 180.f;
    float bassDecayRatio = 1.f;    // LF T60 relative to nominal T60, 1 = off
    float diffusion = .5f;        // baseline coefficient setting
    AdcSettings adc{};            // bypass by default

};
inline float gainForRT60(float seconds, float rt60) {
    return std::pow(10.f, -3.f * seconds / std::max(0.05f, rt60));
}

class LoopDamping {
    float hfPole=0,lfPole=0,lfLoss=0,hfState=0,lfState=0,hfFeed=1,lfFeed=1;
    bool hf=false,lf=false;
public:
    void prepare(float sr,float hfHz,float lfHz,float lfRatio,float delaySeconds,float rt) noexcept {
        hf=hfHz>0;
        lf=lfRatio<.9999f;
        hfState=lfState=0;
        hfPole=hf?std::exp(-2*pi*std::clamp(hfHz,100.f,sr*.45f)/sr):0.f;
        lfPole=lf?std::exp(-2*pi*std::clamp(lfHz,40.f,1000.f)/sr):0.f;
        hfFeed=1-hfPole;lfFeed=1-lfPole;
        lfLoss=lf ? 1.f-gainForRT60(delaySeconds,
                         rt/(1.f/std::clamp(lfRatio,.1f,1.f)-1.f)) : 0.f;
    }
    float process(float d) noexcept {
        if(hf) {
            hfState=hfFeed*d+hfPole*hfState;
            d=hfState;
        }
        if(lf) {
            lfState=lfFeed*d+lfPole*lfState;
            d-=lfLoss*lfState;
        }
        return d;
    }
};
// The modulation states are independent between delay lines. Store each
// state component contiguously so the compiler can vectorize the exact same
// per-lane rotation and cubic interpolation, without changing update rate or
// arithmetic order. The rare random-target updates remain scalar.
template<size_t N>
class ModulationBank {
    std::array<float,N> base{},depth{},x{},y{},c{},s{};
    std::array<float,N> wanderFrom{},wanderTo{},wanderT{},wanderStep{},current{};
    std::array<uint32_t,N> rng{};
    bool active=false;
    float randomBipolar(size_t i) noexcept {
        rng[i]=1664525u*rng[i]+1013904223u;
        return (static_cast<float>(rng[i]>>8)/8388608.f)-1.f;
    }
public:
    void reset() noexcept {active=false;}
    void prepareLane(size_t i,float sampleRate,float milliseconds,float depthMs,
                     float rateHz,float phase) noexcept {
        base[i]=std::max(2.f,milliseconds*sampleRate*.001f);
        depth[i]=std::clamp(depthMs*sampleRate*.001f,0.f,base[i]-2.f);
        active|=depth[i]>0.f;
        x[i]=std::sin(phase);y[i]=std::cos(phase);
        const float w=2*pi*rateHz/sampleRate;
        c[i]=std::cos(w);s[i]=std::sin(w);
        rng[i]=static_cast<uint32_t>(1000.f+std::abs(phase)*100003.f);
        wanderFrom[i]=randomBipolar(i);wanderTo[i]=randomBipolar(i);
        wanderT[i]=0;
        wanderStep[i]=(.11f+rateHz*.61f)/sampleRate;
        current[i]=base[i];
    }
    float baseSamples(size_t i)const noexcept {return base[i];}
    float depthSamples(size_t i)const noexcept {return depth[i];}
    bool isActive()const noexcept {return active;}
    const std::array<float,N>& advance() noexcept {
        for(size_t i=0;i<N;++i) {
            const float a=c[i]*x[i]+s[i]*y[i],b=c[i]*y[i]-s[i]*x[i];
            const float n=1.5f-.5f*(a*a+b*b);
            x[i]=a*n;y[i]=b*n;
            wanderT[i]+=wanderStep[i];
        }
        for(size_t i=0;i<N;++i) {
            if(wanderT[i]>=1.f) {
                wanderT[i]-=1.f;wanderFrom[i]=wanderTo[i];wanderTo[i]=randomBipolar(i);
            }
        }
        for(size_t i=0;i<N;++i) {
            const float u=wanderT[i]*wanderT[i]*(3.f-2.f*wanderT[i]);
            const float wander=wanderFrom[i]+u*(wanderTo[i]-wanderFrom[i]);
            current[i]=base[i]+depth[i]*(.65f*x[i]+.35f*wander);
        }
        return current;
    }
};

class Delay {
    std::vector<float> buffer;
    size_t writeIndex=0,mask=0,fixedD=0;
    float fixedF=0;
public:
    void prepare(float base,float depth) {
        const size_t needed=static_cast<size_t>(std::ceil(base+depth))+4;
        size_t len=1;while(len<needed)len*=2;
        buffer.assign(len,0.f);mask=len-1;writeIndex=0;
        fixedD=static_cast<size_t>(static_cast<int>(base));fixedF=base-static_cast<float>(fixedD);
    }
    template<bool Modulated>
    float read(float samples=0.f) const noexcept {
        size_t d=fixedD;float f=fixedF;
        if constexpr(Modulated) {
            const int whole=static_cast<int>(samples);
            d=static_cast<size_t>(whole);f=samples-static_cast<float>(whole);
        }
        const size_t i=(writeIndex-d)&mask;
        const size_t j=(i-1)&mask;
        return buffer[i]+f*(buffer[j]-buffer[i]);
    }
    void push(float v) noexcept {
        buffer[writeIndex]=v;writeIndex=(writeIndex+1)&mask;
    }
};
class Allpass {
    Delay delay;
    float g=0;
    LoopDamping damping;
public:
    void prepare(float sr,float ms,float coefficient,float base,float depth,float hfHz=0,float lfHz=180,float lfRatio=1,float rt=2.5f) {
        g=std::clamp(coefficient,0.f,.97f);
        delay.prepare(base,depth);
        damping.prepare(sr,hfHz,lfHz,lfRatio,ms*.001f,rt);
    }
    template<bool Modulated,bool Damped>
    float process(float in,float delaySamples=0.f) noexcept {
        float delayed=delay.read<Modulated>(delaySamples);
        if constexpr(Damped)delayed=damping.process(delayed);
        float out=delayed-g*in;
        delay.push(in+g*out);
        return out;
    }
};

template<size_t N,size_t DampFrom=N>
class Diffuser {
    std::array<Allpass,N> left,right;
    ModulationBank<2*N> modulation;
    float directL=1,directR=1;
public:
    void prepare(float sr,const std::array<float,N>& delayMs,
                 const std::array<float,N>& coeff,float mod,
                 const Settings& set) {
        directL=directR=1.f;modulation.reset();
        for(size_t i=0;i<N;++i) {
            float g=std::clamp(coeff[i],0.f,.97f);
            const bool damp=i>=DampFrom;
            const int idL=static_cast<int>(i),idR=static_cast<int>(i+N);
            float stereoScale=1.f+((i%2)?-.117f:.093f);
            float rightMs=delayMs[i]*stereoScale;
            modulation.prepareLane(i,sr,delayMs[i],mod*(.20f+.045f*(idL%7)),.071f+.019f*(idL%11),.91f*idL);
            modulation.prepareLane(i+N,sr,rightMs,mod*(.20f+.045f*(idR%7)),.071f+.019f*(idR%11),.91f*idR);
            left[i].prepare(sr,delayMs[i],g,modulation.baseSamples(i),modulation.depthSamples(i),
                damp?set.dampHz:0.f,set.bassDampHz,damp?set.bassDecayRatio:1.f,set.decaySeconds);
            right[i].prepare(sr,rightMs,g,modulation.baseSamples(i+N),modulation.depthSamples(i+N),
                damp?set.dampHz:0.f,set.bassDampHz,damp?set.bassDecayRatio:1.f,set.decaySeconds);
            directL*=-g; directR*=-g;
        }
    }
    template<bool Modulated>
    Stereo processImpl(Stereo input,const std::array<float,2*N>* offsets=nullptr) noexcept {
        float l=input.l, r=input.r;
        for(size_t i=0;i<DampFrom;++i) {
            l=left[i].template process<Modulated,false>(l,Modulated?(*offsets)[i]:0.f);
            r=right[i].template process<Modulated,false>(r,Modulated?(*offsets)[i+N]:0.f);
        }
        for(size_t i=DampFrom;i<N;++i) {
            l=left[i].template process<Modulated,true>(l,Modulated?(*offsets)[i]:0.f);
            r=right[i].template process<Modulated,true>(r,Modulated?(*offsets)[i+N]:0.f);
        }
        // Remove only the algebraic zero-delay path. Leave the delayed
        // energy intact; this is a wet-only bloom rather than an allpass EQ.
        return {l-directL*input.l,r-directR*input.r};
    }
    Stereo process(Stereo input) noexcept {
        if(modulation.isActive())return processImpl<true>(input,&modulation.advance());
        return processImpl<false>(input);
    }
};

class FdnDampingBank {
    float hfPole=0,lfPole=0,hfFeed=1,lfFeed=1;
    bool hf=false,lf=false;
    std::array<float,8> lfLoss{},hfState{},lfState{},loopGain{};
public:
    void prepare(float sr,const Settings& set,const std::array<float,8>& ms,float rt) noexcept {
        hf=set.dampHz>0;
        lf=set.bassDecayRatio<.9999f;
        hfState.fill(0);lfState.fill(0);
        hfPole=hf?std::exp(-2*pi*std::clamp(set.dampHz,100.f,sr*.45f)/sr):0.f;
        lfPole=lf?std::exp(-2*pi*std::clamp(set.bassDampHz,40.f,1000.f)/sr):0.f;
        hfFeed=1-hfPole;lfFeed=1-lfPole;
        for(size_t i=0;i<8;++i) {
            const float seconds=ms[i]*.001f;
            loopGain[i]=gainForRT60(seconds,rt);
            lfLoss[i]=lf?1.f-gainForRT60(seconds,rt/(1.f/std::clamp(set.bassDecayRatio,.1f,1.f)-1.f)):0.f;
        }
    }
    void process(std::array<float,8>& d) noexcept {
        if(hf) {
            for(size_t i=0;i<8;++i) {
                hfState[i]=hfFeed*d[i]+hfPole*hfState[i];
                d[i]=hfState[i];
            }
        }
        if(lf) {
            for(size_t i=0;i<8;++i) {
                lfState[i]=lfFeed*d[i]+lfPole*lfState[i];
                d[i]-=lfLoss[i]*lfState[i];
            }
        }
        for(size_t i=0;i<8;++i)d[i]=loopGain[i]*d[i];
    }
};

class FDN8 {
    std::array<Delay,8> delays;
    ModulationBank<8> modBank;
    FdnDampingBank damping;
    static constexpr std::array<float,8> inL{1,1,-1,-1,1,1,-1,-1};
    static constexpr std::array<float,8> inR{1,-1,1,-1,1,-1,1,-1};
    static constexpr std::array<float,8> outL{1,1,1,1,-1,-1,-1,-1};
    static constexpr std::array<float,8> outR{1,-1,-1,1,-1,1,1,-1};
    static constexpr float norm=.3535533905932738f;
public:
    void prepare(float sr,const std::array<float,8>& ms,float rt,
                 float modulation,const Settings& set,int seed) {
        modBank.reset();
        for(size_t i=0;i<8;++i) {
            int id=seed+static_cast<int>(i);
            modBank.prepareLane(i,sr,ms[i],modulation*(.40f+.057f*(id%9)),
                              .069f+.023f*(id%13),.73f*id);
            delays[i].prepare(modBank.baseSamples(i),modBank.depthSamples(i));
        }
        damping.prepare(sr,set,ms,rt);
    }
    template<bool Modulated>
    Stereo processImpl(Stereo input,const std::array<float,8>* offsets=nullptr) noexcept {
        std::array<float,8> x{};
        Stereo out;
        for(size_t i=0;i<8;++i) {
            const float d=delays[i].template read<Modulated>(Modulated?(*offsets)[i]:0.f);
            out.l += outL[i]*d*norm; out.r += outR[i]*d*norm;
            x[i]=d;
        }
        damping.process(x);
        // Orthogonal normalized Walsh-Hadamard mixing, O(N log N).
        for(size_t h=1;h<8;h*=2)
            for(size_t i=0;i<8;i+=2*h)
                for(size_t j=i;j<i+h;++j) {
                    const float a=x[j],b=x[j+h];
                    x[j]=a+b;x[j+h]=a-b;
                }
        for(size_t i=0;i<8;++i)
            delays[i].push(norm*(x[i]+inL[i]*input.l+inR[i]*input.r));
        return out;
    }
    Stereo process(Stereo input) noexcept {
        if(modBank.isActive())return processImpl<true>(input,&modBank.advance());
        return processImpl<false>(input);
    }
};

class Engine {
    Topology mode;
    Diffuser<10,6> cascade;
    Diffuser<7> injection;
    Diffuser<5> microDiffusion;
    FDN8 early,late;
    VintageAdc adc;
public:
    explicit Engine(Topology t):mode(t) {}
    // These are fixed settings for trials, not yet live-automatable plugin controls.
    void prepare(float sr,Settings set,float riseScale=1.f) {
        float r=std::clamp(set.riseMs,30.f,2000.f)*riseScale;
        float rt=std::clamp(set.decaySeconds,.1f,20.f);
        const float mod=std::clamp(set.modulation,0.f,2.f);
        set.decaySeconds=rt;
        adc.prepare(sr,set.adc);
        const float diff=std::clamp(set.diffusion,0.f,1.f);
        auto diffusionCoefficient=[diff](float base) {
            // Center reproduces the baseline. Changes coefficient structure,
            // not a guaranteed monotonic echo-density control.
            if(diff==.5f)return base;
            return diff<.5f ? .18f+(base-.18f)*2*diff
                             : base+(.78f-base)*2*(diff-.5f);
        };
        if(mode==Topology::Cascade) {
            std::array<float,10> d{.09f,.123f,.153f,.197f,.223f,.162f,
                                  .109f,.139f,.181f,.207f};
            std::array<float,10> g{};
            for(size_t i=0;i<d.size();++i) {
                d[i]*=r;
                g[i]=(i<6)? diffusionCoefficient(.58f) : gainForRT60(d[i]*.001f,rt);
            }
            cascade.prepare(sr,d,g,mod,set);
        } else if(mode==Topology::Hybrid) {
            std::array<float,7> d{.091f,.137f,.179f,.201f,.249f,.285f,.331f};
            std::array<float,7> g{.57f,.61f,.55f,.60f,.57f,.59f,.56f};
            for(auto& v:d)v*=r;
            for(auto& v:g)v=diffusionCoefficient(v);
            injection.prepare(sr,d,g,mod*.7f,set);
            late.prepare(sr,{29.7f,37.1f,43.9f,51.7f,59.3f,67.9f,75.1f,89.3f},
                         rt,mod,set,17);
        } else {
            std::array<float,8> d{.31f,.36f,.43f,.49f,.55f,.59f,.67f,.73f};
            for(auto& v:d)v*=r;
            if(mode==Topology::StagedDense) {
                std::array<float,5> g{.61f,.63f,.57f,.62f,.59f};
                for(auto& v:g)v=diffusionCoefficient(v);
                microDiffusion.prepare(sr,{4.7f,8.9f,13.7f,19.9f,23.3f},
                                       g,mod*.5f,set);
            }
            early.prepare(sr,d,std::max(.15f,r*.001f*1.6f),
                          mod*.65f,set,31);
            late.prepare(sr,{31.3f,39.1f,44.9f,53.3f,61.7f,71.9f,83.3f,97.1f},
                         rt,mod,set,43);
        }
    }
    Stereo process(Stereo x) noexcept {
        adc.process(x.l,x.r);
        if(mode==Topology::Cascade)return cascade.process(x);
        if(mode==Topology::Hybrid)return late.process(injection.process(x));
        if(mode==Topology::StagedDense)x=microDiffusion.process(x);
        return late.process(early.process(x));
    }
};
}
