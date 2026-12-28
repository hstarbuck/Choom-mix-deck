#include "choom_automix_ffi.h"
#include "src/engine/AutoMixCore.h"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <vector>

static_assert(sizeof(ChoomState)==8, "Rust/C++ state ABI size mismatch");
static_assert(sizeof(ChoomStartupPlan)==20, "Rust/C++ startup ABI size mismatch");
static_assert(sizeof(ChoomTransitionWindow)==32, "Rust/C++ window ABI size mismatch");
static_assert(sizeof(ChoomHandoffPlan)==16, "Rust/C++ handoff ABI size mismatch");

using namespace choom;

static bool closeEnough(double a, double b)
{
    return std::abs(a-b) <= 1.0e-10 * std::max({1.0,std::abs(a),std::abs(b)});
}

static int verifyStateMachine()
{
    std::uint64_t cases=0;
    for (int length=1; length<=3; ++length)
    {
        std::uint64_t total=1;
        for(int n=0;n<length;++n) total*=11;
        for(std::uint64_t code=0;code<total;++code)
        {
            AutoMixStateMachine cpp;
            ChoomState rust{};
            if(choom_automix_state_init(&rust)!=0) return 10;
            auto v=code;
            for(int n=0;n<length;++n)
            {
                const auto event=static_cast<std::uint32_t>(v%11); v/=11;
                std::uint8_t accepted=0;
                if(choom_automix_state_apply(&rust,event,&accepted)!=0) return 11;
                const bool expected=cpp.apply(static_cast<AutoMixEvent>(event));
                if((accepted!=0)!=expected || rust.current!=static_cast<std::uint32_t>(cpp.state())) return 12;
            }
            ++cases;
        }
    }
    std::uint32_t seed=0xC001D00Du;
    for(int n=0;n<1200;++n)
    {
        AutoMixStateMachine cpp; ChoomState rust{};
        choom_automix_state_init(&rust);
        const int length=1+static_cast<int>((seed>>8)%12);
        for(int k=0;k<length;++k)
        {
            if(!closeEnough(cppStartup.checksum,rustStartup.checksum)
            || !closeEnough(cppWindow.checksum,rustWindow.checksum))
        {
            std::cerr<<"BENCH_CHECKSUM_MISMATCH trial="<<trial
                <<" startup_cpp="<<cppStartup.checksum<<" startup_rust="<<rustStartup.checksum
                <<" window_cpp="<<cppWindow.checksum<<" window_rust="<<rustWindow.checksum<<"\\n";
            return 51;
        }
        seed=1664525u*seed+1013904223u;
        std::cout<<std::setprecision(17)<<"BENCH "<<trial
            <<" startup_cpp_s="<<cppStartup.seconds<<" startup_ffi_s="<<rustStartup.seconds
            <<" startup_checksum="<<cppStartup.checksum
            <<" window_cpp_s="<<cppWindow.seconds<<" window_ffi_s="<<rustWindow.seconds
            <<" window_checksum="<<cppWindow.checksum<<" seed="<<seed<<"\\n";
    }
    return 0;
}

int main(int argc,char**argv)
{
    if(choom_automix_abi_version()!=1){std::cerr<<"ABI_VERSION_MISMATCH\n";return 2;}
    if(argc>1 && std::string(argv[1])=="--bench") return benchmark();
    for(auto fn:{verifyStateMachine,verifyStartup,verifyHandoff,verifyWindows}){const int r=fn();if(r!=0){std::cerr<<"FAIL "<<r<<"\n";return r;}}
    std::cout<<"FFI_BOUNDARY_PASS\n";
    return 0;
}
