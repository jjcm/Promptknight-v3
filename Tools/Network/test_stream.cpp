// clang++ -std=c++20 -O2 -I Source/PromptsNight Tools/Network/test_stream.cpp -o Saved/check-stream
#include "NightStream.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace NightStream;

// Sweep the entire usable tick range. Check both caps, including a long
// stall, and make sure ordinary 60+ Hz frames retain their prior sizes.
static void FrameSizes()
{
    static_assert(Budget(0.f,true)==1 && Budget(0.f,false)==1);
    static_assert(Budget(1.f/60,true)==60 && Budget(1.f/120,true)==30);
    static_assert(Budget(1.f/12,true)==128 && Budget(1.f/12,false)==62);
    static_assert(Budget(5.f,true)<InFlight);
    for(int n=0;n<=200000;++n)
    {
        const float dt=n*1.e-6f;
        int ideal=std::max(1,int(std::ceil(dt*3130000.f/Bytes)));
        const int lobby=Budget(dt,true);
        assert(lobby==std::min(128,ideal));
        assert(Budget(dt,false)==std::min(62,ideal));
        if(dt<=1.f/60)assert(lobby==Budget(dt,false));
    }
}

static void Example()
{
    FReceiver input;
    constexpr int last=Span*2+68;
    constexpr int size=Bytes*last+1;
    assert(!input.Take(size,-1,Bytes));
    assert(!input.Take(size,0,Bytes-1));
    assert(!input.Take(size,Span,Bytes));
    assert(!input.Take(size,65535,Bytes));
    assert(!input.Take(size,0,0));
    for(int i=1;i<Span;++i)assert(input.Take(size,i,Bytes));
    assert(!input.Take(size,101,Bytes));
    FReport got;
    assert(input.Report(1.,got));
    assert(!input.Report(1.02,got));
    assert(input.Report(1.15,got));
    assert(got.First==0 && got.Seen[0]==~std::uint64_t(1) && got.Seen.back()==~std::uint64_t(0));
    for(int i=0;i<=last;++i)
    {
        const int len=i==last?1:Bytes;
        if(!i || i>=Span)assert(input.Take(size,i,len));
        assert(!input.Take(size,i,len));
    }
    assert(input.First==last+1);
    FSender output;
    bool sent=false;
    output.Pump(size,5,0,[&](int){sent=true;return true;});
    assert(!sent);
    output.Accepted=true;
    output.Pump(size,129,1,[&](int i){return i<70;});
    assert(output.Next==70 && output.Outstanding==70);
    got.First=71;
    assert(!output.Confirm(size,got,1.2));
    assert(output.Outstanding==70 && output.Acknowledged==0);
    got.First=45;
    got.Seen.fill(0);
    assert(output.Confirm(size,got,1.25));
    assert(output.Outstanding==25 && output.Acknowledged==45*Bytes);
    got.First=17;
    got.Seen.fill(~std::uint64_t(0));
    output.Confirm(size,got,1.26);
    assert(output.Outstanding==0 && output.Acknowledged==70*Bytes);
}

template<typename Item>
struct Message
{
    int time;
    Item data;
};
static void Simulate(int size,int loss,int lag,int variation,unsigned seed,int verbose,int hertz=60,bool variable=false)
{
    std::mt19937 rng(seed);
    FReceiver rx;
    FSender tx;
    std::vector<Message<FReport>> back;
    std::vector<Message<int>> wire;
    std::vector<unsigned char> received(Blocks(size));
    int committed=0;
    int f=0,maxPending=0,total=0,duplicates=0;
    auto send=[&](auto& line,auto value)
    {
        ++total;
        if(int(rng()%1000)<loss)return;
        line.push_back({f+lag+int(rng()%(variation+1)),value});
        if(rng()%17==0)
        {
            ++duplicates;
            line.push_back({f+lag+int(rng()%(variation+6)),value});
        }
    };
    double elapsed=0.;
    tx.Accepted=true;
    for(;f<60000 && tx.Acknowledged!=size;++f)
    {
        const int rate=variable && f%160<65?55:hertz;
        const double now=elapsed;
        elapsed+=1./rate;
        // The same receiver and sender are exercised in the game.
        std::erase_if(back,[&](const auto& item)
        {
            if(item.time>f)return false;
            tx.Confirm(size,item.data,now);
            return true;
        });
        std::erase_if(wire,[&](const auto& item)
        {
            if(item.time>f)return false;
            int i=item.data;
            int bytes=Length(size,i);
            if(rx.Take(size,i,bytes))
            {
                assert(!received[i]);
                received[i]=1;
                committed+=bytes;
            }
            return true;
        });
        FReport rep;
        if(rx.Report(now,rep))send(back,rep);
        // The simulation also exercises a congested channel and a gap
        // longer than our per-block timeout.
        int available=f%79==7?0:7+int(rng()%74);
        int budget=variable?Budget(1.f/rate,true):59;
        if(variable && f%6)available=150;
        int sent=0;
        tx.Pump(size,budget,now,[&](int i)
        {
            if(available--<=0)return false;
            assert(i>=0 && i<Blocks(size));
            ++sent;
            if(total>=61 && total<=194)++total;
            else send(wire,i);
            return true;
        });
        assert(sent<=budget);
        maxPending=std::max(maxPending,tx.Outstanding);
        assert(tx.Next-tx.First<=Span && tx.First<=rx.First);
        assert(tx.Acknowledged<=committed && tx.Outstanding>=0 && maxPending<=InFlight);
    }
    assert(committed==size && tx.Acknowledged==size && tx.Outstanding==0);
    assert(rx.First==Blocks(size) && tx.First==Blocks(size));
    assert(std::count(received.begin(),received.end(),1)==Blocks(size));
    if(verbose)std::printf("%d bytes, %.1f%% loss, %d+%d frames each way, %d repeats, %d duplicates, %.2f s\n",
        size,loss*.1,lag,variation,tx.Repeated,duplicates,f/60.);
}
int main()
{
    FrameSizes();
    Example();
    Simulate(Limit,0,1,0,1,1);
    Simulate(Limit,20,3,1,3,1);
    Simulate(Limit,120,8,4,5,1);
    for(int i=1;i<=700;++i)
    {
        int size=i<32?1024+i:i<66?Bytes*i:i<340?Bytes*i-1:Bytes*(i*7)+1;
        Simulate(size,(i%11)*17,1+i%6,i%4,i*35083,0);
    }
    for(int h:{8,12,18,24,30,36,45,55,60,90,120,165})
        for(int seed=1;seed<=10;++seed)
            Simulate(12600879,seed*14,1+h/20,h/50,seed*70231,0,h,true);
    std::puts("823 network simulations and 200001 tick intervals passed.");
}
