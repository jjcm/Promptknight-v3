#pragma once
#include <array>
#include <cstdint>

/**
 * A selective-repeat window for one costume. UE owns the transport.
 * Keep every piece in one bunch so one missing packet costs one piece.
 * The offer and final verdict travel on the ordered controller channel.
 * Neither a picture nor a skin can be installed by an intermediate report.
 */
namespace NightStream
{
    constexpr int Bytes=880;
    constexpr int Limit=44*1024*1024+128*128*4+4;
    // Remember at least two round trips of delivered parts. While the first
    // hole is on its way back, receipts for later arrivals free space for
    // fresh data. The connection still enforces its packet history limit.
    constexpr int Span=512;
    constexpr int InFlight=208;
    // At 60 Hz the rate target takes 60 packets. A slow lobby host may
    // service the stream only once per 2–4 frames. Let it use the extra
    // elapsed time, but never accumulate credits or borrow from a match.
    constexpr int Budget(float Seconds,bool Room)
    {
        const int Max=Room?128:62;
        const float Parts=Seconds*3130000.f/Bytes;
        if(!(Parts>1.f))return 1;
        if(Parts>=Max)return Max;
        const int Whole=static_cast<int>(Parts);
        return Whole+(Parts>Whole);
    }
    static_assert(Span%64==0 && Span>2*InFlight);
    constexpr int Blocks(int Size) { return (Size+Bytes-1)/Bytes; }
    constexpr int Length(int Size,int Index)
    {
        return Index<0 || Index>=Blocks(Size)?0:Size-Index*Bytes<Bytes?Size-Index*Bytes:Bytes;
    }
    static_assert(Blocks(Limit)<65536 && InFlight<Span);
    using FBits=std::array<std::uint64_t,Span/64>;

    // First is the lowest missing index, followed by Span receipt bits.
    // An old report can add information but can never undo a receipt.
    struct FReport
    {
        std::uint16_t First=0;
        FBits Seen{};
    };

    struct FWindow
    {
        int First=0;
        FBits Live{};

        static std::uint64_t Bit(int Index){return std::uint64_t(1)<<(Index%64);}
        bool Has(int Index) const {return (Live[Index%Span/64]&Bit(Index))!=0;}
        void Mark(int Index){Live[Index%Span/64]|=Bit(Index);}
        void Advance()
        {
            while(Has(First))
            {
                Live[First%Span/64]&=~Bit(First);
                ++First;
            }
        }
    };

    struct FReceiver : FWindow
    {
        bool Dirty=false;
        double Last=0;
        bool Take(int Size,int Index,int Count)
        {
            if(Count<=0 || Count!=Length(Size,Index) || Index<First || Index>=First+Span || Has(Index))return false;
            Mark(Index);
            Advance();
            Dirty=true;
            return true;
        }
        bool Report(double Now,FReport& Out)
        {
            // A final hole or a lost feedback packet must not deadlock.
            if(!Dirty && Now<Last+.105)return false;
            Last=Now;
            Dirty=false;
            Out.First=static_cast<std::uint16_t>(First);
            for(int Word=0;Word<Span/64;++Word)
            {
                const int Start=(First/64+Word)%(Span/64);
                const int Shift=First%64;
                Out.Seen[Word]=Live[Start]>>Shift;
                if(Shift)Out.Seen[Word]|=Live[(Start+1)%(Span/64)]<<(64-Shift);
            }
            return true;
        }
    };

    struct FSender : FWindow
    {
        struct FPart
        {
            double Sent=0;
            int Newer=0;
        };
        std::array<FPart,Span> Pending{};
        int Next=0,Highest=-1,Acknowledged=0,Outstanding=0,Repeated=0;
        bool Accepted=false;
        double Rtt=.092;
        // A reliable completion is required even if every data bit has
        // been reported. The receiver still has to validate and rename.
        bool Confirm(int Size,const FReport& Report,double Now)
        {
            if(!Accepted || Report.First>Next || Next<=First)return false;
            int Old=First;
            int LastSample=-1;
            const int End=Report.First+Span;
            for(int I=First;I<Next && I<End;++I)
            {
                const int Relative=I-Report.First;
                if(Has(I) || (Relative>=0 && !(Report.Seen[Relative/64]&Bit(Relative))))continue;
                Mark(I);
                Acknowledged+=Length(Size,I);
                --Outstanding;
                if(I>Highest)Highest=I;
                if(Pending[I%Span].Newer==I)LastSample=I;
            }
            if(LastSample>=0)
            {
                const double Delay=Now-Pending[LastSample%Span].Sent;
                if(Delay>.001 && Delay<5.)Rtt+=(Delay-Rtt)*.16;
            }
            Advance();
            return First!=Old || LastSample>=0;
        }

        /** Visit retries once before filling new space, in order. A gap
         *  followed by multiple later arrivals can be recovered within
         *  one round trip. Do not interpret a duplicate report as a loss. */
        template<class TEmit>
        void Pump(int Size,int Budget,double Now,TEmit&& Emit)
        {
            if(!Accepted || Budget<=0)return;
            const double Timeout=Rtt>.105?Rtt*1.8+.04:.229;
            for(int I=First;I<Next && Budget>0;++I)
            {
                if(Has(I))continue;
                auto& Part=Pending[I%Span];
                const double Age=Now-Part.Sent;
                if(Age<Timeout && !(Age>.018 && Highest>=Part.Newer+4))continue;
                if(!Emit(I))return;
                Part={Now,Next};
                ++Repeated;
                --Budget;
            }
            const int Count=Blocks(Size);
            while(Budget>0 && Next<Count && Next<First+Span && Outstanding<InFlight)
            {
                if(!Emit(Next))break;
                Pending[Next%Span]={Now,Next};
                ++Next;
                ++Outstanding;
                --Budget;
            }
        }
    };
}
