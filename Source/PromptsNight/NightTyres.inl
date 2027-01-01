// Tyre impressions share the footprint canvas and the terrain's material
// weights. One element represents one lug all the way round the wheel.
// Spacing follows distance, so a stationary wheel leaves no stack of marks.
class FTyreTrails
{
    static constexpr double Pitch=Round*40./15.; // NightMotorArt::Wheel
    static constexpr int PageCount=12,Count=40,Limit=PageCount*Count,Width=6;
    static constexpr int Dots=2*Width+8;
    static constexpr int Base=Leaves*NumSheets+1;
    static constexpr int MistCount=112,Wings=8;
    struct FLane
    {
        TWeakObjectPtr<const AActor> Car;
        V At=V::ZeroVector,Side=V::ZeroVector;
        uint64 Frame=0;
        double Last=-1.,Next=0.;
        bool Right=false,Back=false;
    };
    struct FStripe
    {
        double End=0.;
        int Serial=0;
        float Alpha[Dots]{};
        int Fade=0;
    };
    struct FBatch
    {
        FStripe Tracks[Count];
        Reef::FReefMesh Sheet;
        bool Used=false,Changed=false;
    };
    struct FDust
    {
        V Origin=V::ZeroVector,Velocity=V::ZeroVector;
        C Hue=C::Black;
        double Born=-1.,Life=.1,R=0.,Roll=0.;
    };
    FBatch Pages[PageCount];
    FDust Plumes[MistCount];
    Reef::FReefMesh Haze;
    TArray<FLane,TInlineAllocator<4>> Lanes;
    FRandomStream Noise{318417};
    int Number=0,Puff=0;
    double Alive=-1.,FloatUntil=-1.;
    bool Floating=false;

    static void Prepare(UProceduralMeshComponent& Canvas,int Id,Reef::FReefMesh& Sheet)
    {
        Sheet.Section(&Canvas,Id,TEXT("Glass"));
        Canvas.SetMeshSectionVisible(Id,false);
        Sheet.I.Empty();Sheet.UV.Empty();Sheet.N.Empty();
    }
    FLane& Find(const AActor& Car,bool Right)
    {
        for(auto& Lane:Lanes)if(Lane.Car.Get()==&Car && Lane.Right==Right)return Lane;
        Lanes.RemoveAllSwap([](const FLane& Lane){return !Lane.Car.IsValid();},EAllowShrinking::No);
        auto& Lane=Lanes.AddDefaulted_GetRef();
        Lane.Car=&Car;
        Lane.Right=Right;
        return Lane;
    }

public:
    explicit FTyreTrails(UProceduralMeshComponent& Canvas)
    {
        const C Empty(0.f,0.f,0.f,0.f);
        for(int J=0;J<PageCount;++J)
        {
            auto& Mesh=Pages[J].Sheet;
            for(int H=0;H<Count;++H)
            {
                const int N=Mesh.P.Num();
                for(int K=0;K<Dots;++K)Mesh.Vertex(V::ZeroVector,V::UpVector,Empty);
                for(int I=0;I<Width-1;++I)
                {
                    const int A=N+I;
                    Mesh.Tri(A,A+1,A+Width);
                    Mesh.Tri(A+1,A+1+Width,A+Width);
                }
                for(int I=0;I<2;++I)
                {
                    const int A=N+2*Width+4*I;
                    Mesh.Tri(A,A+1,A+2);
                    Mesh.Tri(A+1,A+3,A+2);
                }
            }
            Prepare(Canvas,Base+J,Mesh);
        }
        for(int H=0;H<MistCount;++H)
        {
            const int N=Haze.P.Num();
            for(int J=0;J<=Wings;++J)Haze.Vertex(V::ZeroVector,V::UpVector,Empty);
            for(int J=0;J<Wings;++J)Haze.Tri(N,N+1+J,N+1+(J+1)%Wings);
        }
        Prepare(Canvas,Base+PageCount,Haze);
    }

    void Roll(const AActor& Car,bool Right,V At,V Axis,double Pace,double Now,const FGround& Ground,bool Braking,bool Deep)
    {
        auto& Lane=Find(Car,Right);
        const bool Back=Pace<0;
        Axis=Axis.GetSafeNormal();
        if(Back)Axis=-Axis;
        const V Diff=At-Lane.At;
        const double Distance=Diff.Size(),Gap=Now-Lane.Last;
        // Even a single airborne frame or missing terrain contact splits
        // the strip. Never connect over a broken bridge or network warp.
        const bool Broken=GFrameCounter>Lane.Frame+1;
        Lane.Frame=GFrameCounter;
        if(Broken || Lane.Last<0. || Gap>.18 || Distance>FMath::Max(110.,3260.*Gap+48.) ||
            Back!=Lane.Back || (Axis|Lane.Side)<.74 || (Diff|(Axis^V::UpVector))<-.5)
        {
            Lane.At=At;
            Lane.Side=Axis;
            Lane.Last=Now;
            Lane.Back=Back;
            Lane.Next=Now;
            return;
        }
        Lane.Last=Now;
        if(Distance<Pitch)return;
        const auto Take=Ground.Take();
        const float Cold=float(Ground.Share[Snow]+Ground.Share[Salt]);
        const float Lawn=float(Ground.Share[Turf]);
        const float Soft=1.f-float(Ground.Share[Stone]);
        const float Loose=Soft*(1.f-.47f*Lawn);
        const float Rush=float(FMath::SmoothStep(160.,1890.,FMath::Abs(Pace)));
        const double Wet=Ground.Damp;
        const float Push=Braking?1.22f:1.f;
        const C Ink=FMath::Lerp(Ground.Tone*Take.Ink,Ground.Soil,float(.41*Lawn*Rush));
        const C Light=FMath::Lerp(Ground.Tone*.83f+Dye(0xffede1)*.19f,Dye(0xf2fcff),Cold);
        const float Yield=Deep?float(Ground.Share[Snow]+.74*Ground.Share[Sand]):0.f;
        const float Dark=float(Take.Dark)*(.6f+.37f*Soft)*Push*(1.f+.57f*Yield);
        const V Along=Diff/Distance;
        const int N=FMath::FloorToInt(Distance/Pitch);
        const V Before=Lane.Side;
        for(int J=1;J<=N;++J)
        {
            const V A=Lane.At,B=A+Along*Pitch;
            const V Left=Lane.Side,Next=FMath::Lerp(Before,Axis,(J*Pitch)/Distance).GetSafeNormal();
            Lane.At=B;
            Lane.Side=Next;
            if(Soft<.12f || FMath::Abs(ANightIsland::Height(B.X,B.Y)-B.Z)>8.)continue;
            const int Slot=Number%Limit,Offset=Slot%Count;
            auto& Page=Pages[Slot/Count];
            auto& Mark=Page.Tracks[Offset];
            Mark.Serial=++Number;
            Mark.End=Now+3.2+2.9*Loose+.88*Wet+3.*Yield;
            Mark.Fade=16;
            Alive=FMath::Max(Alive,Mark.End);
            Page.Changed=true;
            const int First=Offset*Dots;
            auto Point=[&](int I,double T,double S,double High,C Hue,float Alpha)
            {
                V P=FMath::Lerp(A+Left*S,B+Next*S,T);
                P.Z=ANightIsland::Height(P.X,P.Y)+High;
                Page.Sheet.P[First+I]=P;
                Hue.A=Mark.Alpha[I]=Alpha;
                Page.Sheet.Colors[First+I]=Hue;
            };
            // The two outside lips catch sky, the narrow hollows beneath
            // the shoulders stay dark. The centre compresses less.
            constexpr double Edge[Width]={-17.,-13.2,-10.,10.,13.2,17.};
            for(int K=0;K<2;++K)for(int I=0;I<Width;++I)
            {
                const int Rim=FMath::Min(I,Width-1-I);
                Point(K*Width+I,K,Edge[I],.74+.19*(Rim==1),Rim<2?Light:Ink,
                      Rim==0?0.f:Rim==1?(.23f+.14f*Yield)*Loose:Dark*.47f);
            }
            // Tread blocks are swept back and staggered half a pitch,
            // just like the moulded rubber on the axle.
            for(int K=0;K<2;++K)
            {
                const double Sign=K?1.:-1.;
                const double Start=K?.33:.03;
                for(int L=0;L<4;++L)
                {
                    const bool Outer=(L%2)==K;
                    Point(2*Width+4*K+L,Start+(L/2)*.35+(Outer?.0:.29),
                          Sign*(Outer?12.1:1.15),1.02,Ink,Dark*float(Take.Tread)*.94f);
                }
            }
        }
        if(Now<Lane.Next || Rush<.03f || Loose<.12f)return;
        Lane.Next=Now+.088-.052*Rush;
        const C Earth=FMath::Lerp(Dye(0xcd9e70),Ground.Tone,.41f);
        const C Clouds=FMath::Lerp(Earth,Dye(0xe2f2ff),Cold);
        const V Out=Axis*((Right!=Back)?1.:-1.);
        const float Lift=(65.f+74.f*Cold)*Rush;
        for(int K=0;K<2;++K)
        {
            auto& P=Plumes[(Puff++)%MistCount];
            P.Born=Now;
            P.Life=(.34+.29*Cold)*Noise.FRandRange(.72f,1.23f);
            P.R=(K?15.:28.)*(.67+.48*Rush)*Noise.FRandRange(.8f,1.24f);
            P.Velocity=Out*Noise.FRandRange(48.f,134.f)-Along*(FMath::Abs(Pace)*.079)+
                V::UpVector*Lift*Noise.FRandRange(.61f,1.39f);
            P.Origin=At+Out*Noise.FRandRange(-9.f,11.f)+V::UpVector*7.;
            P.Roll=Noise.FRandRange(-3.14f,3.14f);
            P.Hue=Clouds;
            P.Hue.A=(K?.39f:.26f)*Rush*Loose*Push*float(1.-.62*Wet);
            FloatUntil=FMath::Max(FloatUntil,Now+P.Life);
            Alive=FMath::Max(Alive,FloatUntil);
        }
    }

    float Glide(V At,V Along,V Up,double Now,const FGround& Ground,float Strength)
    {
        const float White=float(Ground.Share[Snow]+.61*Ground.Share[Salt]);
        const float Powder=FMath::Clamp(.28f+.72f*White+.39f*float(Ground.Share[Sand])-.19f*float(Ground.Share[Stone]),.06f,1.f);
        const C Earth=FMath::Lerp(Dye(0xd8b183),Ground.Tone,.56f);
        const C Hue=FMath::Lerp(Earth,Dye(0xdeefff),White);
        const V Side=Up^Along;
        // Lay a continuous plume along the travelled stretch. A single
        // burst per frame leaves separate dots almost 60 cm apart on
        // steep powder. Stagger their ages and let the snow carry some
        // forward momentum as it comes off the shoes.
        const double Span=FMath::Clamp(30.33*Strength/FMath::Max(.47,Along.Size2D()),8.,68.);
        const int N=FMath::Clamp(FMath::CeilToInt(Span/8.5),2,8);
        for(int I=0;I<N;++I)
        {
            const double U=(I+Noise.FRandRange(.02f,.98f))/N;
            const double Sign=(Puff&1)?-1.:1.;
            auto& P=Plumes[(Puff++)%MistCount];
            P.Born=Now-U/30.;
            P.Life=(.188+.14*White)*Noise.FRandRange(.69f,1.26f);
            P.R=(23.+14.*White)*Noise.FRandRange(.71f,1.24f);
            P.Origin=At+Along*((.62-U)*Span)+Side*(Sign*Noise.FRandRange(2.f,13.f))+Up*2.;
            P.Velocity=Side*(Sign*Noise.FRandRange(22.f,101.f))+Along*Noise.FRandRange(74.f,256.f)
                +Up*Noise.FRandRange(67.f,141.f);
            P.Roll=Noise.FRandRange(-3.14f,3.14f);
            P.Hue=Hue;
            P.Hue.A=Noise.FRandRange(.127f,.245f)*Powder*Strength;
            FloatUntil=FMath::Max(FloatUntil,P.Born+P.Life);
        }
        Alive=FMath::Max(Alive,FloatUntil);
#if !UE_BUILD_SHIPPING
        static const bool LogPowder=FParse::Param(FCommandLine::Get(),TEXT("NightPowderTrace"));
        if(LogPowder)UE_LOG(LogTemp,Display,TEXT("Powder %.4f %.3f %.3f %.3f %.3f"),Now,White,Strength,Up.Z,Plumes[(Puff-1)%MistCount].Hue.A);
#endif
        return White;
    }

    void Tick(UProceduralMeshComponent& Mesh,double Now,V Eye)
    {
        if(Alive<0.)return;
        for(int J=0;J<PageCount;++J)
        {
            auto& Page=Pages[J];
            bool Show=false;
            for(int I=0;I<Count;++I)
            {
                auto& Mark=Page.Tracks[I];
                if(!Mark.Fade)continue;
                const double Tail=FMath::Min(Mark.End-Now,(Limit-Number+Mark.Serial)/133.);
                const int Fade=FMath::RoundToInt(16.*FMath::SmoothStep(.0,1.08,Tail));
                Show|=Fade>0;
                if(Mark.Fade==Fade)continue;
                Mark.Fade=Fade;
                for(int K=0;K<Dots;++K)Page.Sheet.Colors[I*Dots+K].A=Mark.Alpha[K]*(Fade/16.f);
                Page.Changed=true;
            }
            if(!Page.Changed)continue;
            if(Show)Mesh.UpdateMeshSection_LinearColor(Base+J,Page.Sheet.P,{},{},Page.Sheet.Colors,{},false);
            if(Show!=Page.Used)Mesh.SetMeshSectionVisible(Base+J,Show);
            Page.Used=Show;
            Page.Changed=false;
        }
        const bool Shown=FloatUntil>Now;
        if(Shown)
        {
            for(int J=0;J<MistCount;++J)
            {
                const auto& P=Plumes[J];
                const int First=J*(Wings+1);
                const double Age=Now-P.Born,T=Age/P.Life;
                if(P.Born<0. || T>=1.)
                {
                    Haze.Colors[First].A=0;
                    continue;
                }
                const V At=P.Origin+P.Velocity*(Age*(1.-.45*T))-V::UpVector*(64.*Age*Age);
                const V View=(Eye-At).GetSafeNormal();
                const V Side=(V::UpVector^View).GetSafeNormal(),Up=View^Side;
                const double Radius=P.R*(.38+T);
                Haze.P[First]=At;
                Haze.Colors[First]=P.Hue;
                Haze.Colors[First].A*=float(FMath::SmoothStep(.0,.09,T)*FMath::Square(1.-T));
                for(int K=0;K<Wings;++K)
                {
                    const int Index=First+1+K;
                    const double A=Round*K/Wings+P.Roll+T*.61;
                    Haze.P[Index]=At+Radius*(Side*cos(A)-Up*(.86*sin(A)));
                    Haze.Colors[Index]=C(P.Hue.R,P.Hue.G,P.Hue.B,0.f);
                }
            }
            Mesh.UpdateMeshSection_LinearColor(Base+PageCount,Haze.P,{},{},Haze.Colors,{},false);
        }
        if(Shown!=Floating)Mesh.SetMeshSectionVisible(Base+PageCount,Shown);
        Floating=Shown;
        if(Alive<=Now)Alive=-1.;
    }
};
