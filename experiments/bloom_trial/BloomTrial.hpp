#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace bloom {
constexpr float pi = 3.14159265358979323846f;
struct Stereo { float l{}, r{}; };
enum class Topology { Cascade, Hybrid, Staged, StagedDense };
struct Settings {
    float riseMs = 300.f;
    float decaySeconds = 2.5f;
    float modulation = 0.65f; // depth multiplier; 0 = fixed delays
    float dampHz = 8500.f;
};
inline float gainForRT60(float seconds, float rt60) {
    return std::pow(10.f, -3.f * seconds / std::max(0.05f, rt60));
}

// Fractional delay with bounded, independently phased slow modulation.
// No allocations or coefficient calculations in the audio loop.
class Delay {
    std::vector<float> buffer;
    size_t writeIndex = 0;
    float base = 1, depth = 0, x = 0, y = 1, c = 1, s = 0;
    uint32_t rng=1;
    float wanderFrom=0,wanderTo=0,wanderT=0,wanderStep=0;
    float randomBipolar() noexcept {
        rng = 1664525u*rng + 1013904223u;
        return (static_cast<float>(rng>>8)/8388608.f)-1.f;
    }
public:
    void prepare(float sampleRate, float milliseconds, float depthMs,
                 float rateHz, float phase) {
        base = std::max(2.f, milliseconds * sampleRate * .001f);
        depth = std::clamp(depthMs * sampleRate * .001f, 0.f, base-2.f);
        buffer.assign(static_cast<size_t>(std::ceil(base+depth))+4, 0.f);
        writeIndex = 0;
        x = std::sin(phase); y = std::cos(phase);
        const float w = 2*pi*rateHz/sampleRate;
        c=std::cos(w); s=std::sin(w);
        rng=static_cast<uint32_t>(1000.f+std::abs(phase)*100003.f);
        wanderFrom=randomBipolar();wanderTo=randomBipolar();wanderT=0;
        wanderStep=(.11f+rateHz*.61f)/sampleRate;
    }
    float read() noexcept {
        float delay = base;
        if (depth > 0) {
            // Rotation oscillator, with inexpensive amplitude renormalisation
            // to avoid drift over very long runs.
            float a = c*x+s*y, b=c*y-s*x;
            float n = 1.5f-0.5f*(a*a+b*b);
            x=a*n; y=b*n;
            wanderT+=wanderStep;
            if(wanderT>=1.f) {
                wanderT-=1.f;wanderFrom=wanderTo;wanderTo=randomBipolar();
            }
            const float u=wanderT*wanderT*(3.f-2.f*wanderT);
            const float wander=wanderFrom+u*(wanderTo-wanderFrom);
            delay += depth*(.65f*x+.35f*wander);
        }
        const size_t d = static_cast<size_t>(delay);
        const float f = delay-static_cast<float>(d);
        size_t i = writeIndex + buffer.size() - d;
        if(i>=buffer.size()) i-=buffer.size();
        const size_t j = i ? i-1 : buffer.size()-1;
        return buffer[i]+f*(buffer[j]-buffer[i]);
    }
    void push(float v) noexcept {
        buffer[writeIndex]=v;
        if(++writeIndex==buffer.size()) writeIndex=0;
    }
};
class Allpass {
    Delay delay;
    float g=0;
public:
    void prepare(float sr,float ms,float coefficient,float modulation,int id) {
        g=std::clamp(coefficient,0.f,.97f);
        delay.prepare(sr,ms,modulation*(.20f+.045f*(id%7)),
                      .071f+.019f*(id%11),.91f*id);
    }
    float process(float in) noexcept {
        float out=delay.read()-g*in;
        delay.push(in+g*out);
        return out;
    }
};

template<size_t N>
class Diffuser {
    std::array<Allpass,N> left,right;
    float directL=1,directR=1;
public:
    void prepare(float sr,const std::array<float,N>& delayMs,
                 const std::array<float,N>& coeff,float mod) {
        directL=directR=1.f;
        for(size_t i=0;i<N;++i) {
            float g=std::clamp(coeff[i],0.f,.97f);
            left[i].prepare(sr,delayMs[i],g,mod,static_cast<int>(i));
            float stereoScale=1.f+((i%2)?-.117f:.093f);
            right[i].prepare(sr,delayMs[i]*stereoScale,g,mod,static_cast<int>(i+N));
            directL*=-g; directR*=-g;
        }
    }
    Stereo process(Stereo input) noexcept {
        float l=input.l, r=input.r;
        for(size_t i=0;i<N;++i) {
            l=left[i].process(l); r=right[i].process(r);
        }
        // Remove only the algebraic zero-delay path. Leave the delayed
        // energy intact; this is a wet-only bloom rather than an allpass EQ.
        return {l-directL*input.l,r-directR*input.r};
    }
};

class FDN8 {
    std::array<Delay,8> delays;
    std::array<float,8> loopGain{}, damp{};
    float pole=0;
    static constexpr std::array<float,8> inL{1,1,-1,-1,1,1,-1,-1};
    static constexpr std::array<float,8> inR{1,-1,1,-1,1,-1,1,-1};
    static constexpr std::array<float,8> outL{1,1,1,1,-1,-1,-1,-1};
    static constexpr std::array<float,8> outR{1,-1,-1,1,-1,1,1,-1};
    static constexpr float norm=.3535533905932738f;
public:
    void prepare(float sr,const std::array<float,8>& ms,float rt,
                 float modulation,float dampHz,int seed) {
        damp.fill(0);
        pole=std::exp(-2*pi*std::clamp(dampHz,100.f,sr*.45f)/sr);
        for(size_t i=0;i<8;++i) {
            int id=seed+static_cast<int>(i);
            delays[i].prepare(sr,ms[i],modulation*(.40f+.057f*(id%9)),
                              .069f+.023f*(id%13),.73f*id);
            loopGain[i]=gainForRT60(ms[i]*.001f,rt);
        }
    }
    Stereo process(Stereo input) noexcept {
        std::array<float,8> x{};
        Stereo out;
        for(size_t i=0;i<8;++i) {
            const float d=delays[i].read();
            out.l += outL[i]*d*norm; out.r += outR[i]*d*norm;
            damp[i] = (1-pole)*d + pole*damp[i];
            x[i]=loopGain[i]*damp[i];
        }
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
};

class Engine {
    Topology mode;
    Diffuser<10> cascade;
    Diffuser<7> injection;
    Diffuser<5> microDiffusion;
    FDN8 early,late;
public:
    explicit Engine(Topology t):mode(t) {}
    // These are fixed settings for trials, not yet live-automatable plugin controls.
    void prepare(float sr,Settings set,float riseScale=1.f) {
        float r=std::clamp(set.riseMs,30.f,2000.f)*riseScale;
        float rt=std::clamp(set.decaySeconds,.1f,20.f);
        const float mod=std::clamp(set.modulation,0.f,2.f);
        if(mode==Topology::Cascade) {
            std::array<float,10> d{.09f,.123f,.153f,.197f,.223f,.162f,
                                  .109f,.139f,.181f,.207f};
            std::array<float,10> g{};
            for(size_t i=0;i<d.size();++i) {
                d[i]*=r;
                g[i]=(i<6)? .58f : gainForRT60(d[i]*.001f,rt);
            }
            cascade.prepare(sr,d,g,mod);
        } else if(mode==Topology::Hybrid) {
            std::array<float,7> d{.091f,.137f,.179f,.201f,.249f,.285f,.331f};
            std::array<float,7> g{.57f,.61f,.55f,.60f,.57f,.59f,.56f};
            for(auto& v:d)v*=r;
            injection.prepare(sr,d,g,mod*.7f);
            late.prepare(sr,{29.7f,37.1f,43.9f,51.7f,59.3f,67.9f,75.1f,89.3f},
                         rt,mod,set.dampHz,17);
        } else {
            std::array<float,8> d{.31f,.36f,.43f,.49f,.55f,.59f,.67f,.73f};
            for(auto& v:d)v*=r;
            if(mode==Topology::StagedDense)
                microDiffusion.prepare(sr,{4.7f,8.9f,13.7f,19.9f,23.3f},
                                       {.61f,.63f,.57f,.62f,.59f},mod*.5f);
            early.prepare(sr,d,std::max(.15f,r*.001f*1.6f),
                          mod*.65f,set.dampHz,31);
            late.prepare(sr,{31.3f,39.1f,44.9f,53.3f,61.7f,71.9f,83.3f,97.1f},
                         rt,mod,set.dampHz,43);
        }
    }
    Stereo process(Stereo x) noexcept {
        if(mode==Topology::Cascade)return cascade.process(x);
        if(mode==Topology::Hybrid)return late.process(injection.process(x));
        if(mode==Topology::StagedDense)x=microDiffusion.process(x);
        return late.process(early.process(x));
    }
};
}
