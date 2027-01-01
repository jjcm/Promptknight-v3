// Standalone deterministic checks and an optional original audio preview.
// Compile as C++20 with Source/PromptsNight on the include path.
#include "NightCanopy.h"
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>

#ifdef NDEBUG
#error Run this test with assertions enabled
#endif

using namespace NightCanopy;
using Buffer=std::array<int16_t,1200>;

int main(int argc,char** argv)
{
    for(int Bits=0;Bits<8;++Bits)
        assert(Accompany(Bits&1,Bits&2,Bits&4?.54f:0.f)==(Bits==5));
    // The game can refill at uneven intervals without changing the music.
    FScene Scene;
    Scene.Region[1]=1.f;
    FScore Whole,Split;
    FCalls First,Second;
    Buffer A,B;
    for(int I=0;I<360;++I)
    {
        Whole.Fill(Scene,A.data(),1200);
        Split.Fill(Scene,B.data(),379);
        Split.Fill(Scene,B.data()+379,821);
        assert(A==B);
        First.Fill(Scene,A.data(),1200);
        Second.Fill(Scene,B.data(),173);
        Second.Fill(Scene,B.data()+173,1027);
        assert(A==B);
    }
    auto Start=std::chrono::steady_clock::now();
    int Peak=0;
    for(int Region=0;Region<8;++Region)
    {
        Scene={}; Scene.Region[Region]=1.f;
        FScore Score;
        FCalls Birds;
        Scene.Surf=Region==6;
        for(int I=0;I<1200;++I)
        {
            Scene.Heat=I>600;Scene.Threat=I>450;Scene.Speed=I>200;
            Score.Fill(Scene,A.data(),1200);
            Birds.Fill(Scene,B.data(),1200);
            if(I==100)assert(Score.Region==Region);
            for(int J=0;J<1200;++J)Peak=std::max({Peak,std::abs(int(A[J])),std::abs(int(B[J]))});
        }
        if(Region==1 || Region==5 || Region==6 || Region==7)assert(Birds.Base>0.f);
    }
    const double Ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-Start).count();
    assert(Peak>1000 && Peak<32765);
    std::printf("480 seconds, both generators %.2f ms total, %.4f ms per 50 ms, peak %d\n",Ms,Ms/9600.,Peak);
    // Isolate each input. Compare with a clone starting on the same sample.
    for(int K=0;K<4;++K)
    {
        FScene Calm,Active;
        Calm.Region[5]=1.f;Active=Calm;
        if(K==0)Active.Speed=1;
        if(K==1)Active.Heat=1;
        if(K==2)Active.Threat=1;
        if(K==3){Active.Region[5]=0;Active.Region[7]=1;}
        FScore L,R;
        int Changed=0;
        for(int I=0;I<180;++I)
        {
            L.Fill(Calm,A.data(),1200);
            R.Fill(Active,B.data(),1200);
            Changed+=int(A!=B);
        }
        assert(Changed>80);
        if(K==0)assert(R.Step>L.Step);
    }
    if(argc!=2)return 0;
    auto* File=std::fopen(argv[1],"wb");assert(File);
    FScore Score;
    Score.Draw.State=1324u^0xd10be39b;
    for(int I=0;I<900;++I)
    {
        FScene Mix;
        Mix.Region[I<640?5:7]=1.f;
        Mix.Speed=I>=160 && I<320;
        Mix.Threat=I>=320 && I<640;
        Mix.Heat=I>=480 && I<640;
        Score.Fill(Mix,A.data(),1200);
        if(std::fwrite(A.data(),sizeof(int16_t),A.size(),File)!=A.size())return 2;
    }
    return std::fclose(File);
}
