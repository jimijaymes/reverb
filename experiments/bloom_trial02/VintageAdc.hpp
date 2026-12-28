#pragma once
#include <algorithm>
#include <cmath>

namespace bloom {
// Front-end model for the wet signal only. This is deliberately generic:
// a bandwidth-limited converter, finite word length, optional input drive
// and a lower conversion clock. No particular hardware is being replicated.
struct AdcSettings {
    int bits = 0;                 // 0 bypasses the converter exactly
    float rateHz = 24000.f;
    float bandwidthHz = 8500.f;
    float driveDb = 0.f;
};

class AdcBiquad {
    float b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
public:
    void prepare(float sr,float cutoff,float q) noexcept {
        const float w=6.2831853071795864769f*cutoff/sr;
        const float c=std::cos(w),s=std::sin(w),alpha=s/(2*q);
        const float k=1/(1+alpha);
        b0=(1-c)*.5f*k; b1=2*b0;b2=b0;
        a1=-2*c*k;a2=(1-alpha)*k;z1=z2=0;
    }
    float process(float x) noexcept {
        const float y=b0*x+z1;
        z1=b1*x-a1*y+z2;z2=b2*x-a2*y;
        return y;
    }
};
class AdcChannel {
    AdcBiquad anti1,anti2,recon1,recon2;
    float prevAnalog=0,prevQuant=0,quant=0;
public:
    void prepare(float sr,float cutoff) noexcept {
        // Fourth-order Butterworth anti-alias and reconstruction filters.
        anti1.prepare(sr,cutoff,.5411961f);anti2.prepare(sr,cutoff,1.306563f);
        recon1.prepare(sr,cutoff,.5411961f);recon2.prepare(sr,cutoff,1.306563f);
        prevAnalog=prevQuant=quant=0;
    }
    float process(float x,bool sample,float crossing,float phase,
                  float levels,float drive,float invDrive) noexcept {
        float analog=anti2.process(anti1.process(x*drive));
        if(sample) {
            // Linearly estimate the analog value at the virtual ADC clock edge,
            // then quantize with signed uniform PCM steps and hard full-scale limits.
            const float v=prevAnalog+crossing*(analog-prevAnalog);
            prevQuant=quant;
            quant=std::clamp(std::round(v*levels),-levels,levels-1.f)/levels;
        }
        prevAnalog=analog;
        // Causal reconstruction, one virtual conversion interval behind the ADC.
        // Its delay is intentional in the wet branch; dry never traverses it.
        const float reconstructed=prevQuant+phase*(quant-prevQuant);
        return recon2.process(recon1.process(reconstructed))*invDrive;
    }
};
class VintageAdc {
    bool enabled=false;
    double phase=0,ratio=1;
    float levels=32768,drive=1,invDrive=1;
    AdcChannel left,right;
public:
    void prepare(float sr,AdcSettings settings) noexcept {
        enabled=settings.bits!=0;
        phase=0;
        if(!enabled)return;
        const float rate=std::clamp(settings.rateHz,8000.f,sr);
        ratio=static_cast<double>(rate)/sr;
        levels=std::ldexp(1.f,std::clamp(settings.bits,8,24)-1);
        drive=std::pow(10.f,std::clamp(settings.driveDb,-18.f,18.f)/20.f);
        invDrive=1.f/drive;
        const float fc=std::clamp(settings.bandwidthHz,1000.f,.40f*rate);
        left.prepare(sr,fc);right.prepare(sr,fc);
    }
    void process(float& l,float& r) noexcept {
        if(!enabled)return;
        const double old=phase;
        phase+=ratio;
        bool sample=phase>=1.0;
        float crossing=0;
        if(sample) {
            phase-=1.0;
            crossing=static_cast<float>((1.0-old)/ratio);
        }
        const float p=static_cast<float>(phase);
        l=left.process(l,sample,crossing,p,levels,drive,invDrive);
        r=right.process(r,sample,crossing,p,levels,drive,invDrive);
    }
};
}
