#pragma once

#include "CoreMinimal.h"

// Millisecond timestamps wrap every 65.536 seconds. A live input is always
// less than a second from its acknowledgement. Only differences are used.
inline uint16 NightWheelTime(double Seconds)
{
    return uint16(FMath::RoundToInt64(Seconds*1000.));
}

// Local history of actual input changes. A snapshot identifies a point
// on this timeline, even when several updates were dropped during a turn.
struct FNightSteeringHistory
{
    struct FInput
    {
        double Start;
        uint8 Keys;
    };
    TArray<FInput,TInlineAllocator<8>> Changes;
    double LocalTime=0.;
    uint16 Ticket=0;
    static constexpr double Limit=.70;

    void Reset()
    {
        LocalTime=0.;
        Changes.Reset();
        Ticket=0;
    }

    void Record(uint16 Seat,uint8 Keys,double Rest=0.)
    {
        if(Ticket!=Seat){Reset();Ticket=Seat;}
        // Repeated datagrams keep the dead-man switch alive, but do not
        // move the boundary of a turn when a packet arrives out of order.
        if(!Changes.IsEmpty() && Changes.Last().Keys==Keys)return;
        while(Changes.Num()>=64 || (Changes.Num()>1 && Changes[1].Start<LocalTime-Limit))
            Changes.RemoveAt(0,1,EAllowShrinking::No);
        // The first throttle after a long frame starts at the end of
        // the idle span. Repeated packets retain the same boundary.
        Changes.Add({FMath::Max(AtInput(),LocalTime+Rest),Keys});
    }

    double AtInput() const
    {
        return Changes.IsEmpty()?LocalTime:FMath::Max(LocalTime,Changes.Last().Start);
    }

    uint16 HeldMs() const
    {
        return Changes.IsEmpty()?0:uint16(FMath::Clamp(FMath::RoundToInt(1000.*(LocalTime-Changes.Last().Start)),0,1000));
    }

    template <class F>
    bool Replay(uint16 Seat,uint16 Through,F Step) const
    {
        if(!Ticket || Changes.IsEmpty() || (Seat && Seat!=Ticket))return false;
        const double Age=Seat?.001*int16(NightWheelTime(LocalTime)-Through):LocalTime;
        double Cursor=LocalTime-FMath::Clamp(Age,0.,Limit);
        for(int J=0;J<Changes.Num();++J)
        {
            const double Begin=FMath::Max(Cursor,Changes[J].Start);
            const double End=J+1<Changes.Num()?FMath::Min(LocalTime,Changes[J+1].Start):LocalTime;
            if(End>Begin+1.e-6)Step(Changes[J].Keys,float(End-Begin));
        }
        return true;
    }
};

// Only the server advances the motor. Remote button transitions are played
// about four frames behind their arrival to absorb packet jitter. A repeat
// carries the age of the last change, recovering a lost first datagram.
// The client can never set vehicle pose, speed or the amount of simulation.
struct FNightSteeringBuffer
{
    struct FChange { double At; uint8 Keys; };
    TArray<FChange,TInlineAllocator<8>> Pending;
    double Cursor=0.;
    uint16 Ticket=0;
    static constexpr double Slack=.067;

    void Reset()
    {
        Pending.Reset();
        Ticket=0;
    }

    void Accept(uint16 Seat,uint16 Clock,uint16 Held,uint8 Buttons,uint8 Current)
    {
        const double Lead=.001*int16(Clock-NightWheelTime(Cursor));
        if(Ticket!=Seat || Lead<-.42 || Lead>.51)
        {
            // Reanchor after a long hitch. Never fast-forward server physics.
            Reset();
            Ticket=Seat;
            Cursor=.001*Clock-Slack;
        }
        if((Pending.IsEmpty()?Current:Pending.Last().Keys)==Buttons)return;
        const double Delay=.001*(int16(Clock-NightWheelTime(Cursor))-int(Held));
        const double Due=Cursor+FMath::Clamp(Delay,0.,.15);
        if(!Pending.IsEmpty() && (Due<=Pending.Last().At || Pending.Num()>=16))
            Pending.Last().Keys=Buttons;
        else Pending.Add({Due,Buttons});
    }

    float Step(float Dt,uint8& Keys)
    {
        if(!Ticket)return Dt;
        while(!Pending.IsEmpty() && Pending[0].At<=Cursor+.00001)
        {
            Keys=Pending[0].Keys;
            Pending.RemoveAt(0,1,EAllowShrinking::No);
        }
        if(!Pending.IsEmpty())Dt=FMath::Min(Dt,float(Pending[0].At-Cursor));
        Cursor+=Dt;
        return Dt;
    }
};

// The chassis advances by the end speed of each wheel step. Compared
// with one full step, two half steps travel slightly less under throttle.
// Track the missing distance on the run-up so that splitting an input
// cannot buy extra acceleration room. Never change the physical sweep.
struct FNightRunUp
{
    static constexpr float Step=.016667f;
    float Gap=0.f;

    void Advance(float Before,float After,float Dt)
    {
        if(Before<=0.f || After<=Before)Gap=0.f;
        if(After>Before && Before>=0.f)
            Gap=FMath::Min(.5f*After*Step,Gap+.5f*(After-Before)*FMath::Max(0.f,Step-Dt));
    }
};

// Local to the remote driver. A replication callback can replay a whole
// approach before the HUD gets its first frame with the host's decision.
struct FNightRampPrediction
{
    int16 Shown=0,Ready=0;
    bool Easing=false;

    void Receive(int16 Call)
    {
        if(Shown!=Call)Shown=Ready=0;
    }

    void BeginTick(int16 Call)
    {
        // Several snapshots can arrive between driver ticks. Release
        // the last stretch only on the tick after the call was shown.
        Ready=Shown==Call?Call:0;
        Shown=Call;
    }

    float Travel(float Dt,double Room,double Closing)
    {
        // Ease the predicted bumper towards the lip over the final
        // 0.2 seconds. Leave the input clock and motor speed alone.
        if(Closing<=0. || Room>=.2*Closing)return Dt;
        Easing=true;
        return Dt*float(FMath::Max(0.,Room)/(.2*Closing));
    }
};

// Analytic critical damping. Retain the rate across packets so a correction
// doesn't produce a new kick in the seat camera every time a frame arrives.
struct FNightMotorSmoothing
{
    FVector Speed=FVector::ZeroVector;
    FRotator Turn=FRotator::ZeroRotator;

    void Reset()
    {
        Speed=FVector::ZeroVector;
        Turn=FRotator::ZeroRotator;
    }

    void Step(float Dt,FVector& Error,FRotator& Bank,bool Driving,double Closing=0.)
    {
        const double Rate=Driving?17.5:18.;
        const double Decay=FMath::Exp(-Rate*Dt);
        const auto Damp=[&](auto& Offset,auto& Velocity)
        {
            const auto B=Velocity+Offset*Rate;
            Offset=(Offset+B*double(Dt))*Decay;
            Velocity=(Velocity-B*(Rate*Dt))*Decay;
        };
        const FVector Before=Error;
        Damp(Error,Speed);
        if(Driving)
        {
            // A clipped packet train after a hitch can put the drawn car
            // several metres behind. Carry the unapplied part into later
            // frames instead of correcting it in one large camera step.
            const double Budget=FMath::Min(18.,double(Dt)*FMath::Clamp(246.+1.95*Before.Size(),246.,756.));
            const double Limit=FMath::Max(Budget,.7*Closing);
            const FVector Applied=Error-Before;
            if(Applied.SizeSquared()>Limit*Limit)
            {
                Error=Before+Applied.GetClampedToMaxSize(Limit);
                Speed=Speed.GetClampedToMaxSize(Limit/FMath::Max(.001,double(Dt)));
            }
        }
        Damp(Bank,Turn);
        if(Error.SizeSquared()<.0001 && Speed.SizeSquared()<.01)Error=Speed=FVector::ZeroVector;
        if(Bank.IsNearlyZero(.001) && Turn.IsNearlyZero(.01))Bank=Turn=FRotator::ZeroRotator;
    }
};
