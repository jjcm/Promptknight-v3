#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Misc/FileHelper.h"

// Keep clean plates usable on their own. The review player can use the
// companion coordinates to redraw or hide the lab sight at any scale.
struct FNightRangePlate
{
    int Image=-1;
    FString File;
    FString Rows;
    bool Last=false;

    static FNightRangePlate& Session()
    {
        static FNightRangePlate Plate;
        return Plate;
    }

    void Cue(int Index,const FString& Folder,bool End)
    {
        if(Index==0)
        {
            File=Folder/TEXT("sight.csv");
            Rows=TEXT("frame,actor,surface,time,stroke,phase,gap,offset,u,v,aimX,aimY,tipX,tipY,markX,markY,handX,handY,ax,ay,bx,by,cx,cy,dx,dy\n");
        }
        Image=Index;
        Last=End;
    }

    template<class Project>
    void Sample(const FString& Id,int Station,float Time,int Stroke,float Phase,
        double Clearance,FVector Aim,FVector Across,FVector Up,FVector Tip,FVector Mark,FVector Grip,Project Screen)
    {
        if(Image<0)return;
        const auto Offset=Mark-Aim;
        Rows+=FString::Printf(TEXT("%d,%s,%d,%.7f,%d,%.6f,%.5f,%.4f,%.4f,%.4f"),
            Image,*Id,Station,Time,Stroke,Phase,Clearance,Offset.Size(),Offset|Across,Offset|Up);
        auto Record=[&](FVector Point)
        {
            const auto Pixel=Screen(Point);
            Rows+=FString::Printf(TEXT(",%.3f,%.3f"),Pixel.X,Pixel.Y);
        };
        Record(Aim);
        Record(Tip);
        Record(Mark);
        Record(Grip);
        for(int H:{-1,1})for(int W:{-1,1})
            Record(Aim+Across*(W*41.)+Up*(H*41.));
        Rows+=TEXT("\n");
        Image=-1;
        if(Last && !FFileHelper::SaveStringToFile(Rows,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        {
            UE_LOG(LogTemp,Error,TEXT("Cannot save projected strike positions"));
            FPlatformMisc::RequestExitWithStatus(false,11);
        }
    }
};
#endif
