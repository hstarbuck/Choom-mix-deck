#include "choom_automix_ffi.h"
#include "src/engine/AutoMixCore.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>

static_assert(sizeof(ChoomState)==8, "Rust/C++ state ABI size mismatch");
static_assert(sizeof(ChoomStartupPlan)==20, "Rust/C++ startup ABI size mismatch");
static_assert(sizeof(ChoomTransitionWindow)==32, "Rust/C++ window ABI size mismatch");
static_assert(sizeof(ChoomHandoffPlan)==16, "Rust/C++ handoff ABI size mismatch");

using namespace choom;

static bool closeEnough(double a,double b)
{
    return std::abs(a-b)<=1.0e-10*std::max({1.0,std::abs(a),std::abs(b)});
}

static int verifyStateMachine()
{
    std::uint64_t cases=0;
    for(int length=1;length<=3;++length)
    {
        std::uint64_t total=1;
        for(int n=0;n<length;++n) total*=11;
        for(std::uint64_t code=0;code<total;++code)
        {
            AutoMixStateMachine cpp; ChoomState rust{};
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
        if(choom_automix_state_init(&rust)!=0) return 13;
        const int length=1+static_cast<int>((seed>>8)%12);
        for(int k=0;k<length;++k)
        {
            seed=1664525u*seed+1013904223u;
            const auto event=seed%11u;
            std::uint8_t accepted=0;
            if(choom_automix_state_apply(&rust,event,&accepted)!=0) return 14;
            const bool expected=cpp.apply(static_cast<AutoMixEvent>(event));
            if((accepted!=0)!=expected || rust.current!=static_cast<std::uint32_t>(cpp.state())) return 15;
        }
        ++cases;
    }
    ChoomState unchanged{3,4}; std::uint8_t untouched=9;
    if(choom_automix_state_apply(&unchanged,99,&untouched)!=2 || unchanged.current!=3 || unchanged.held_from!=4 || untouched!=9) return 16;
    if(choom_automix_state_init(nullptr)!=1 || choom_automix_state_apply(nullptr,0,nullptr)!=1) return 17;
    std::cout<<"STATE_CASES "<<cases<<"\n";
    return 0;
}

static int verifyStartup()
{
    const int indices[]={-1,0,1,2,49,50,60};
    const int sizes[]={0,1,2,50};
    std::uint64_t cases=0;
    for(int a:indices) for(int b:indices)
    for(int la=0;la<=1;++la) for(int lb=0;lb<=1;++lb)
    for(int pa=0;pa<=1;++pa) for(int pb=0;pb<=1;++pb)
    for(int size:sizes)
    {
        const int idx[]={a,b}; const bool loaded[]={la!=0,lb!=0}; const bool playing[]={pa!=0,pb!=0};
        const auto expected=chooseAutoMixStartupPlan(idx,loaded,playing,size);
        ChoomStartupPlan actual{};
        if(choom_automix_startup_plan(a,b,std::uint8_t(la),std::uint8_t(lb),std::uint8_t(pa),std::uint8_t(pb),size,&actual)!=0) return 20;
        if(actual.active_deck!=expected.activeDeck || actual.active_index!=expected.activeIndex
            || actual.incoming_deck!=expected.incomingDeck || actual.incoming_index!=expected.incomingIndex
            || (actual.valid!=0)!=expected.valid || (actual.incoming_already_loaded!=0)!=expected.incomingAlreadyLoaded) return 21;
        ++cases;
    }
    if(choom_automix_startup_plan(0,0,0,0,0,0,2,nullptr)!=1) return 22;
    std::cout<<"STARTUP_CASES "<<cases<<"\n";
    return 0;
}

static int verifyHandoff()
{
    std::uint64_t cases=0;
    for(int deck=-1;deck<=2;++deck) for(int current=-2;current<=52;++current) for(int size=0;size<=50;++size)
    {
        const auto expected=makeAutoMixHandoffPlan(deck,current,size);
        ChoomHandoffPlan actual{};
        if(choom_automix_handoff_plan(deck,current,size,&actual)!=0) return 30;
        if(actual.outgoing_deck!=expected.outgoingDeck || actual.incoming_deck!=expected.incomingDeck
            || actual.next_index!=expected.nextIndex || (actual.valid!=0)!=expected.valid
            || (actual.has_next!=0)!=expected.hasNext) return 31;
        ++cases;
    }
    if(choom_automix_handoff_plan(0,0,1,nullptr)!=1) return 32;
    std::cout<<"HANDOFF_CASES "<<cases<<"\n";
    return 0;
}

static int verifyWindows()
{
    const double special[]={-1.0,0.0,0.05,0.149,0.15,0.151,1.0,8.0,
        std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()};
    std::uint64_t cases=0;
    for(double remaining:special) for(double beat:special) for(double bpm:{19.0,20.0,120.0,400.0,401.0})
    for(double lead:{-1.0,0.0,0.01,0.15,0.5}) for(double out:{-1.0,0.05,0.15,1.0,8.0})
    {
        const auto expected=evaluateAutoMixTransitionWindow(remaining,beat,bpm,4,lead,out);
        ChoomTransitionWindow actual{};
        if(choom_automix_transition_window(remaining,beat,bpm,4,lead,out,&actual)!=0) return 40;
        if(!closeEnough(actual.delay_seconds,expected.delaySeconds)
            || !closeEnough(actual.available_out_seconds,expected.availableOutSeconds)
            || !closeEnough(actual.scheduled_out_seconds,expected.scheduledOutSeconds)
            || (actual.should_begin!=0)!=expected.shouldBegin
            || (actual.can_schedule!=0)!=expected.canSchedule)
        {
            std::cerr<<std::setprecision(17)<<"WINDOW_MISMATCH remaining="<<remaining
                <<" beat="<<beat<<" bpm="<<bpm<<" lead="<<lead<<" out="<<out
                <<" expected=("<<expected.delaySeconds<<","<<expected.availableOutSeconds
                <<","<<expected.scheduledOutSeconds<<","<<expected.shouldBegin<<","<<expected.canSchedule
                <<") actual=("<<actual.delay_seconds<<","<<actual.available_out_seconds
                <<","<<actual.scheduled_out_seconds<<","<<int(actual.should_begin)<<","<<int(actual.can_schedule)<<")\n";
            return 41;
        }
        ++cases;
    }
    if(choom_automix_transition_window(1.0,0.0,120.0,4,0.15,1.0,nullptr)!=1) return 42;
    std::cout<<"WINDOW_CASES "<<cases<<"\n";
    return 0;
}

#if defined(_MSC_VER)
#define CHOOM_NOINLINE __declspec(noinline)
#else
#define CHOOM_NOINLINE __attribute__((noinline))
#endif

// Match the exported Rust ABI call shape on the C++ side. Both implementations
// receive the same scalar inputs and write the same caller-owned result struct.
static CHOOM_NOINLINE int cpp_startup_reference(
    std::int32_t ia,std::int32_t ib,std::uint8_t la,std::uint8_t lb,
    std::uint8_t pa,std::uint8_t pb,std::int32_t size,ChoomStartupPlan* out)
{
    if(out==nullptr) return 1;
    const int indices[2]={ia,ib};
    const bool loaded[2]={la!=0,lb!=0};
    const bool playing[2]={pa!=0,pb!=0};
    const auto p=chooseAutoMixStartupPlan(indices,loaded,playing,size);
    out->active_deck=p.activeDeck; out->active_index=p.activeIndex;
    out->incoming_deck=p.incomingDeck; out->incoming_index=p.incomingIndex;
    out->valid=p.valid?1:0; out->incoming_already_loaded=p.incomingAlreadyLoaded?1:0;
    return 0;
}

static CHOOM_NOINLINE int cpp_transition_reference(
    double remaining,double beat,double bpm,std::int32_t beats,double lead,
    double out_seconds,ChoomTransitionWindow* out)
{
    if(out==nullptr) return 1;
    const auto p=evaluateAutoMixTransitionWindow(remaining,beat,bpm,beats,lead,out_seconds);
    out->delay_seconds=p.delaySeconds; out->available_out_seconds=p.availableOutSeconds;
    out->scheduled_out_seconds=p.scheduledOutSeconds;
    out->should_begin=p.shouldBegin?1:0; out->can_schedule=p.canSchedule?1:0;
    return 0;
}

struct Measurement { double seconds; double checksum; };

template<typename F> static Measurement measure(F&& fn,int iterations)
{
    volatile double checksum=0.0;
    const auto start=std::chrono::steady_clock::now();
    for(int i=0;i<iterations;++i) checksum=checksum+fn(i);
    const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    const double result=checksum;
    if(!std::isfinite(result)) std::abort();
    return {elapsed,result};
}

static int benchmark()
{
    constexpr int iterations=1000000, trials=7;
    for(int trial=0;trial<trials;++trial)
    {
        Measurement cppStartup{},rustStartup{},cppWindow{},rustWindow{};
        auto startupCpp=[&](int i){ChoomStartupPlan p{};if(cpp_startup_reference(i%50,(i*7)%50,std::uint8_t{1},std::uint8_t{1},std::uint8_t((i&1)!=0),std::uint8_t((i&2)!=0),50,&p)!=0)std::abort();return double(p.active_index+p.incoming_index)*1e-6;};
        auto startupRust=[&](int i){ChoomStartupPlan p{};if(choom_automix_startup_plan(i%50,(i*7)%50,1,1,(i&1)!=0,(i&2)!=0,50,&p)!=0)std::abort();return double(p.active_index+p.incoming_index)*1e-6;};
        auto windowCpp=[&](int i){ChoomTransitionWindow p{};if(cpp_transition_reference(0.5+(i%8000)/100.0,(i%100000)/1000.0,60.0+((i*17)%120000)/1000.0,4,0.15,1.0+(i%3200)/100.0,&p)!=0)std::abort();return p.delay_seconds*1e-3+p.scheduled_out_seconds*1e-3+(p.can_schedule?1e-5:0.0);};
        auto windowRust=[&](int i){ChoomTransitionWindow p{};if(choom_automix_transition_window(0.5+(i%8000)/100.0,(i%100000)/1000.0,60.0+((i*17)%120000)/1000.0,4,0.15,1.0+(i%3200)/100.0,&p)!=0)std::abort();return p.delay_seconds*1e-3+p.scheduled_out_seconds*1e-3+(p.can_schedule?1e-5:0.0);};
        if(trial&1){rustStartup=measure(startupRust,iterations);cppStartup=measure(startupCpp,iterations);rustWindow=measure(windowRust,iterations);cppWindow=measure(windowCpp,iterations);}
        else{cppStartup=measure(startupCpp,iterations);rustStartup=measure(startupRust,iterations);cppWindow=measure(windowCpp,iterations);rustWindow=measure(windowRust,iterations);}
        if(!closeEnough(cppStartup.checksum,rustStartup.checksum)
            || !closeEnough(cppWindow.checksum,rustWindow.checksum))
        {
            std::cerr<<"BENCH_CHECKSUM_MISMATCH trial="<<trial
                <<" startup_cpp="<<cppStartup.checksum<<" startup_rust="<<rustStartup.checksum
                <<" window_cpp="<<cppWindow.checksum<<" window_rust="<<rustWindow.checksum<<"\n";
            return 51;
        }
        std::cout<<std::setprecision(17)<<"BENCH "<<trial
            <<" startup_cpp_s="<<cppStartup.seconds<<" startup_ffi_s="<<rustStartup.seconds
            <<" startup_checksum="<<cppStartup.checksum
            <<" window_cpp_s="<<cppWindow.seconds<<" window_ffi_s="<<rustWindow.seconds
            <<" window_checksum="<<cppWindow.checksum<<"\n";
    }
    return 0;
}

int main(int argc,char**argv)
{
    if(choom_automix_abi_version()!=1){std::cerr<<"ABI_VERSION_MISMATCH\n";return 2;}
    if(argc>1 && std::string(argv[1])=="--bench") return benchmark();
    for(auto fn:{verifyStateMachine,verifyStartup,verifyHandoff,verifyWindows})
    {
        const int result=fn();
        if(result!=0){std::cerr<<"FAIL "<<result<<"\n";return result;}
    }
    std::cout<<"FFI_BOUNDARY_PASS\n";
    return 0;
}
