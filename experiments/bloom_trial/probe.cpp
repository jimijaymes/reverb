#include "BloomTrial.hpp"
#include <fstream>
#include <iostream>
#include <cstdlib>
int main(int argc,char** argv) {
    if(argc!=8) return 1;
    bloom::Engine e(static_cast<bloom::Topology>(std::atoi(argv[1])));
    bloom::Settings s;
    s.riseMs=300;s.decaySeconds=2.5f;s.modulation=std::stof(argv[2]);
    const float sr=std::stof(argv[3]);
    e.prepare(sr,s,std::stof(argv[4]));
    std::ifstream in(argv[5],std::ios::binary);
    std::ofstream out(argv[6],std::ios::binary);
    if(!in||!out)return 2;
    bloom::Stereo x;
    int count=0;
    while(in.read(reinterpret_cast<char*>(&x),sizeof(x))) {
        bloom::Stereo y=e.process(x);
        if(!std::isfinite(y.l)||!std::isfinite(y.r))return 3;
        out.write(reinterpret_cast<const char*>(&y),sizeof(y));++count;
    }
    for(int i=0;i<static_cast<int>(sr*std::stof(argv[7]));++i) {
        const auto y=e.process({});
        out.write(reinterpret_cast<const char*>(&y),sizeof(y));
    }
    std::cout<<count<<" input frames processed\n";
    return out?0:4;
}
