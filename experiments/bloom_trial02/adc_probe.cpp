#include "VintageAdc.hpp"
#include <fstream>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <iostream>
int main(int argc,char** argv) {
    if(argc!=8)return 1;
    float sr=std::stof(argv[1]), freq=std::stof(argv[2]), amp=std::stof(argv[3]);
    bloom::AdcSettings s;
    s.bits=std::atoi(argv[4]);s.rateHz=std::stof(argv[5]);s.bandwidthHz=std::stof(argv[6]);
    bloom::VintageAdc adc;adc.prepare(sr,s);
    std::vector<float> output(static_cast<size_t>(sr*2)*2);
    for(size_t n=0;n<output.size()/2;++n) {
        float l=amp*std::sin(6.2831853071795864769*freq*n/sr),r=0;
        adc.process(l,r);
        if(!std::isfinite(l)||r!=0)return 2;
        output[2*n]=l;output[2*n+1]=r;
    }
    std::ofstream f(argv[7],std::ios::binary);
    f.write(reinterpret_cast<const char*>(output.data()),static_cast<std::streamsize>(output.size()*sizeof(float)));
    return f?0:3;
}
