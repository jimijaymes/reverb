#include "BloomTrial2.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <random>
#include <iomanip>
#include <cstdlib>
#include <string>
int main(int argc,char** argv) {
    if(argc!=15) {
        std::cerr<<"usage: trial02 topology sample_rate rise_ms decay_s mod rise_scale hf_hz bass_ratio diffusion adc_bits adc_rate adc_bw adc_drive output.raw\n";
        return 1;
    }
    using namespace bloom;
    auto mode=static_cast<Topology>(std::atoi(argv[1]));
    const float sr=std::stof(argv[2]);
    Settings set;
    set.riseMs=std::stof(argv[3]);set.decaySeconds=std::stof(argv[4]);set.modulation=std::stof(argv[5]);
    const float scale=std::stof(argv[6]);
    set.dampHz=std::stof(argv[7]);set.bassDecayRatio=std::stof(argv[8]);
    set.diffusion=std::stof(argv[9]);set.adc.bits=std::stoi(argv[10]);set.adc.rateHz=std::stof(argv[11]);set.adc.bandwidthHz=std::stof(argv[12]);set.adc.driveDb=std::stof(argv[13]);
    const int count=static_cast<int>(sr*(set.decaySeconds*1.7f+set.riseMs*.003f+1.0f));
    Engine e(mode);e.prepare(sr,set,scale);
    std::vector<float> response(static_cast<size_t>(count)*2);
    for(int i=0;i<count;++i) {
        const float x=i?0.f:1.f;
        const auto y=e.process({x*.70710678f,x*.70710678f});
        if(!std::isfinite(y.l)||!std::isfinite(y.r))return 2;
        response[2*i]=y.l;response[2*i+1]=y.r;
    }
    std::ofstream f(argv[14],std::ios::binary);
    f.write(reinterpret_cast<const char*>(response.data()),static_cast<std::streamsize>(response.size()*sizeof(float)));
    if(!f)return 3;
    std::vector<Stereo> input(static_cast<size_t>(sr)*20);
    std::mt19937 gen(0x0b100);
    std::uniform_real_distribution<float> dist(-.1f,.1f);
    for(auto& a:input)a={dist(gen),dist(gen)};
    std::array<double,3> elapsed{};
    double checksum=0;
    for(auto& t:elapsed) {
        e.prepare(sr,set,scale);
        auto start=std::chrono::steady_clock::now();
        for(const auto& x:input) {
            auto y=e.process(x);
            if(!std::isfinite(y.l)||!std::isfinite(y.r))return 4;
            checksum+=y.l+y.r;
        }
        t=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    }
    std::sort(elapsed.begin(),elapsed.end());
    std::cout<<std::fixed<<std::setprecision(5)<<elapsed[1]/20.*100<<","<<checksum<<"\n";
}
