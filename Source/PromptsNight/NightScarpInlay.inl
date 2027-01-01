// Weathered seams laid into the finished rock of one tile. Every seam family
// is a signed distance read at the rock's own vertices; each crossed triangle
// is cut along the iso lines of a soft profile whose outer stops are the
// untouched stone. Width, strength and lean are settled per rock vertex, so
// cuts on a shared edge agree on both sides and from tile to tile.
// Included inside namespace NightScarps.

struct FInlaySource
{
    TArray<FSeam> Seams;   // SeamSlots per rock vertex
    TArray<uint8> Region;
    TArray<float> Fade;
    uint32 Used=0;         // bit per slot that opened anywhere on the tile
};


struct FInlayStop
{
    double At=0.,Mix=0.,Gain=1.,Tilt=0.,Faint=1.,Hold=1.,Sky=0.;
    double R=0.,G=0.,B=0.;     // ink as given
    double HR=1.,HG=1.,HB=1.;  // ink hue at unit luminance
};

struct FInlayStyle
{
    FInlayStop Stops[6];
    int Count=0;
    double Lo=0.,Hi=0.,Grow=1.,Lift=0.,Stretch=3.;
    double Power=1.,Gate=0.,Taper=.5,Fade=.55,Fray=0.,Floor=.3;
    bool bKeyed=true,bBroad=false;
};

static double InlayLum(double R,double G,double B){return .2126*R+.7152*G+.0722*B;}
static double InlaySat(double X){return X<0.?0.:(X>1.?1.:X);}
static double InlaySm(double A,double B,double X){const double T=InlaySat((X-A)/(B-A));return T*T*(3.-2.*T);}

// Close range only. Seams already paid for sit nearer the rock so that their
// rims throw no hairline shadow, lose some of their faint outer shoulder,
// and take firmer shade and light.
static void HoneInlay(FInlayStyle& S)
{
    S.Lift=1.+(S.Lift-2.)*.6;
    for(int B=1;B<S.Count-1;++B)
    {
        FInlayStop& P=S.Stops[B];
        P.Gain=P.Gain<1.?FMath::Max(.3,1.-(1.-P.Gain)*1.3):FMath::Min(1.8,1.+(P.Gain-1.)*1.6);
        P.Faint=FMath::Max(P.Faint,.5*P.Faint+.25);
    }
    FInlayStop& Lo=S.Stops[0];
    FInlayStop& Hi=S.Stops[S.Count-1];
    Lo.At=S.Stops[1].At-FMath::Max(.02,(S.Stops[1].At-Lo.At)*.75);
    Hi.At=S.Stops[S.Count-2].At+FMath::Max(.02,(Hi.At-S.Stops[S.Count-2].At)*.75);
}

struct FInlayBook
{
    FInlayStyle Styles[8][SeamSlots];
    explicit FInlayBook(bool Distant)
    {
        static constexpr FStylist Stylists[]={TeaStyle,SnowStyle,BloomStyle,MapleStyle,DuneStyle,GoldStyle,MirrorStyle,MarshStyle};
        for(int R=0;R<8;++R)for(int S=0;S<SeamSlots;++S)
        {
            const FSeamStyle From=Stylists[R](S);
            FInlayStyle& To=Styles[R][S];
            To.Count=FMath::Clamp(int(Distant?From.FarCount:From.Count),0,Distant?4:6);
            if(To.Count<3){To.Count=0;continue;}
            To.Grow=Distant?double(From.FarGrow):1.;
            To.Power=Distant?double(From.FarPower):1.;
            To.Gate=Distant?FMath::Clamp(double(From.FarGate),0.,.8):0.;
            To.Lift=(Distant?5.5:2.)+double(From.Order)*(Distant?1.3:.6)+.1*S;
            To.Stretch=FMath::Max(1.5,double(From.Stretch));
            To.Taper=FMath::Clamp(double(From.Taper)+(Distant?.15:0.),.2,1.);
            To.Fade=FMath::Clamp(double(From.Fade),.15,1.);
            To.Fray=FMath::Clamp(double(From.Fray),0.,1.);
            To.bBroad=From.FrayScale>6.5f;
            To.bKeyed=From.bKeyed;
            for(int B=0;B<To.Count;++B)
            {
                const FSeamBand& In=Distant?From.FarStops[B]:From.Stops[B];
                FInlayStop& Out=To.Stops[B];
                Out.At=In.At;
                if(B>0 && Out.At<To.Stops[B-1].At+.01)Out.At=To.Stops[B-1].At+.01;
                const C Hue=Dye(In.Ink,0.f)*.89f;
                Out.R=Hue.R; Out.G=Hue.G; Out.B=Hue.B;
                const double L=FMath::Max(InlayLum(Out.R,Out.G,Out.B),1.e-3);
                // Borrowed hue, reined in so that no tint turns garish.
                Out.HR=FMath::Clamp(Out.R/L,.45,1.9); Out.HG=FMath::Clamp(Out.G/L,.45,1.9); Out.HB=FMath::Clamp(Out.B/L,.45,1.9);
                const bool bRim=B==0 || B==To.Count-1;
                Out.Mix=bRim?0.:InlaySat(In.Mix);
                Out.Gain=bRim?1.:FMath::Clamp(double(In.Gain),.3,1.6);
                Out.Tilt=bRim?0.:FMath::Clamp(double(In.Tilt),-.6,.6);
                Out.Sky=bRim?0.:FMath::Clamp(double(In.Sky),-.5,.6);
                Out.Faint=InlaySat(In.Faint);
                Out.Hold=InlaySat(In.Hold);
            }
            if(!Distant)HoneInlay(To);
            To.Lo=To.Stops[0].At; To.Hi=To.Stops[To.Count-1].At;
            // No profile is drawn narrower than the eye can resolve cleanly.
            const double Extent=FMath::Max(To.Hi-To.Lo,.05);
            To.Floor=FMath::Min(1.5*To.Grow,(Distant?.75:.26)/Extent);
        }
    }
};

inline const FInlayBook& InlayBook(bool Distant)
{
    static const FInlayBook NearBook(false);
    static const FInlayBook FarBook(true);
    return Distant?FarBook:NearBook;
}

struct FInlayCorner
{
    double B1,B2;
};

struct FInlayPoly
{
    FInlayCorner P[10];
    int Num=0;
};

// Keeps the part where G>=0. G is linear in the corner weights.
struct FInlayCut
{
    double G0,G1,G2;
    double At(const FInlayCorner& Q) const {return G0+(G1-G0)*Q.B1+(G2-G0)*Q.B2;}
};

static void InlayClip(const FInlayPoly& In,const FInlayCut& Cut,FInlayPoly& Out)
{
    Out.Num=0;
    if(In.Num<3)return;
    FInlayCorner Prev=In.P[In.Num-1];
    double GP=Cut.At(Prev);
    for(int K=0;K<In.Num;++K)
    {
        const FInlayCorner Here=In.P[K];
        const double GH=Cut.At(Here);
        if((GH>=0.)!=(GP>=0.))
        {
            const double T=GP/(GP-GH);
            if(Out.Num<10)Out.P[Out.Num++]={Prev.B1+(Here.B1-Prev.B1)*T,Prev.B2+(Here.B2-Prev.B2)*T};
        }
        if(GH>=0. && Out.Num<10)Out.P[Out.Num++]=Here;
        Prev=Here; GP=GH;
    }
}

// Gradient of a seam gathered at one rock vertex from the triangles on which
// its feature is whole.
struct FInlayFlow
{
    float X=0.f,Y=0.f,Z=0.f,W=0.f;
};

// Everything a corner contributes to one seam.
struct FInlayEnd
{
    double Gap=0.,Open=0.,Tone=1.,Wide=1.,Trust=1.;
    V Lean=V::ZeroVector;
};

constexpr double InlayShut=.05;

static void InlayPaint(const FInlayStop& S,double Pw,const double* Base,double BaseL,double* Out,double& Tilt,double& Sky)
{
    const double M=S.Mix*Pw,K=1.+(S.Gain-1.)*Pw;
    const double TR=S.R+(S.HR*BaseL-S.R)*S.Hold;
    const double TG=S.G+(S.HG*BaseL-S.G)*S.Hold;
    const double TB=S.B+(S.HB*BaseL-S.B)*S.Hold;
    Out[0]=(Base[0]+(TR-Base[0])*M)*K;
    Out[1]=(Base[1]+(TG-Base[1])*M)*K;
    Out[2]=(Base[2]+(TB-Base[2])*M)*K;
    Tilt=S.Tilt*Pw; Sky=S.Sky*Pw;
}

static void LaySeams(FReefMesh& Mesh,const TArray<V>& Roots,const FInlaySource& Src,bool Distant,int RockIndices)
{
    const int RockVerts=Src.Region.Num();
    if(!Src.Used || RockVerts==0 || Src.Seams.Num()<RockVerts*SeamSlots || Roots.Num()<RockVerts)return;
    const FInlayBook& Book=InlayBook(Distant);

    int Slots[SeamSlots];
    int Active=0;
    for(int S=0;S<SeamSlots;++S)if(Src.Used&(1u<<S))Slots[Active++]=S;
    if(!Active)return;

    // ---- gradients per vertex
    TArray<FInlayFlow> Flow;
    Flow.SetNum(RockVerts*Active);
    const double Near=Distant?7.:4.5;
    for(int Idx=0;Idx+2<RockIndices;Idx+=3)
    {
        const int I0=Mesh.I[Idx],I1=Mesh.I[Idx+1],I2=Mesh.I[Idx+2];
        if(I0>=RockVerts || I1>=RockVerts || I2>=RockVerts)continue;
        const int Region=Src.Region[I0];
        if(Region>7 || Src.Region[I1]!=Region || Src.Region[I2]!=Region)continue;
        bool bFrame=false;
        V GA=V::ZeroVector,GB=V::ZeroVector;
        double Wt=0.;
        for(int A=0;A<Active;++A)
        {
            const int Slot=Slots[A];
            const FInlayStyle& Style=Book.Styles[Region][Slot];
            if(!Style.Count)continue;
            const FSeam& S0=Src.Seams[I0*SeamSlots+Slot];
            const FSeam& S1=Src.Seams[I1*SeamSlots+Slot];
            const FSeam& S2=Src.Seams[I2*SeamSlots+Slot];
            if(S0.Key==FSeam::Unset || S1.Key==FSeam::Unset || S2.Key==FSeam::Unset)continue;
            if(Style.bKeyed && (S0.Key!=S1.Key || S0.Key!=S2.Key))continue;
            const double G0=S0.Gap,G1=S1.Gap,G2=S2.Gap;
            if(FMath::Min3(G0,G1,G2)>Near || FMath::Max3(G0,G1,G2)<-Near)continue;
            if(FMath::Max3(S0.Open,S1.Open,S2.Open)<=0.f)continue;
            if(!bFrame)
            {
                const V E1=Roots[I1]-Roots[I0],E2=Roots[I2]-Roots[I0];
                const V FaceN=E2^E1;
                const double Area2=FaceN.SizeSquared();
                if(Area2<1.e-6)break;
                GA=(FaceN^E2)*(100./Area2); GB=(E1^FaceN)*(100./Area2);
                Wt=FMath::Sqrt(FMath::Sqrt(Area2));
                bFrame=true;
            }
            const V Grad=GA*(G1-G0)+GB*(G2-G0);
            const int Ids[3]={I0,I1,I2};
            for(int K=0;K<3;++K)
            {
                FInlayFlow& Fl=Flow[Ids[K]*Active+A];
                Fl.X+=float(Grad.X*Wt); Fl.Y+=float(Grad.Y*Wt); Fl.Z+=float(Grad.Z*Wt); Fl.W+=float(Wt);
            }
        }
    }

    // ---- weathering beats, read lazily at each vertex from world position
    TArray<FVector2D> Beats;
    Beats.Init(FVector2D(9.,9.),RockVerts);
    auto BeatAt=[&](int I)->FVector2D
    {
        FVector2D& Bt=Beats[I];
        if(Bt.X>4.)
        {
            const V Q=Roots[I]*.01;
            const double Fine=ShoalArt::Kit::N2(Q.X*.23+Q.Z*.17+3.1,Q.Y*.23-Q.Z*.19-7.7);
            const double Broad=ShoalArt::Kit::N2(Q.X*.09-Q.Z*.08+41.3,Q.Y*.09+Q.Z*.07+12.9);
            Bt=FVector2D(Fine,Broad);
        }
        return Bt;
    };

    auto EndAt=[&](const FInlayStyle& Style,int I,int A,int Slot)->FInlayEnd
    {
        const FSeam& S=Src.Seams[I*SeamSlots+Slot];
        FInlayEnd E;
        E.Gap=S.Gap; E.Tone=S.Tone;
        double O=double(S.Open)*double(Src.Fade[I]);
        if(Style.Gate>0.)O=FMath::Max(0.,(O-Style.Gate)/(1.-Style.Gate));
        E.Open=FMath::Min(O,1.8);
        const FInlayFlow& Fl=Flow[I*Active+A];
        double Comp=1.;
        if(Fl.W>0.f)
        {
            const V Grad=V(Fl.X,Fl.Y,Fl.Z)/double(Fl.W);
            const double Slope=Grad.Size();
            if(Slope>1.e-4)E.Lean=Grad/Slope;
            // Smeared or torn fields dissolve instead of smearing or tearing.
            E.Trust=InlaySm(.16,.42,Slope)*(1.-InlaySm(Style.Stretch*.65,Style.Stretch,Slope));
            Comp=1.+.65*(FMath::Clamp(Slope,.6,1.6)-1.);
        }
        double Wide=Style.Taper+(1.-Style.Taper)*InlaySat(E.Open);
        if(E.Open>1.)Wide+=.8*(E.Open-1.);
        if(Style.Fray>0. && E.Open>0.)
        {
            const FVector2D Bt=BeatAt(I);
            // Each family reads the beat its own way round.
            const double Sg=(Slot&1)?-1.:1.;
            const double F1=Sg*double(Style.bBroad?Bt.Y:Bt.X),F2=-Sg*double(Style.bBroad?Bt.X:Bt.Y);
            const double Mix2=(Slot&2)?.6*F1+.6*F2:F1-.35*F2;
            Wide*=1.+Style.Fray*.75*Mix2;
            E.Trust*=1.-Style.Fray*.55*InlaySm(.05,.6,-Mix2*(Slot%3==0?1.:.8)+.25*F2);
        }
        E.Wide=FMath::Max(Wide*Style.Grow*Comp,Style.Floor);
        return E;
    };

    // Only a freak tile meets this; ordinary ones stay far beneath.
    const int Ceiling=Mesh.I.Num()+FMath::Max(Distant?24000:90000,RockIndices);
    const double Deepest=Distant?.36:.28;

    FInlayPoly Whole;
    Whole.Num=3;
    Whole.P[0]={0.,0.}; Whole.P[1]={1.,0.}; Whole.P[2]={0.,1.};

    for(int Idx=0;Idx+2<RockIndices;Idx+=3)
    {
        if(Mesh.I.Num()>Ceiling)break;
        const int Id[3]={Mesh.I[Idx],Mesh.I[Idx+1],Mesh.I[Idx+2]};
        if(Id[0]>=RockVerts || Id[1]>=RockVerts || Id[2]>=RockVerts)continue;
        const int Region=Src.Region[Id[0]];
        if(Region>7 || Src.Region[Id[1]]!=Region || Src.Region[Id[2]]!=Region)continue;
        if(Src.Fade[Id[0]]+Src.Fade[Id[1]]+Src.Fade[Id[2]]<=.003f)continue;

        for(int A=0;A<Active;++A)
        {
            const int Slot=Slots[A];
            const FInlayStyle& Style=Book.Styles[Region][Slot];
            if(Style.Count==0)continue;
            const FSeam* S[3]={&Src.Seams[Id[0]*SeamSlots+Slot],&Src.Seams[Id[1]*SeamSlots+Slot],&Src.Seams[Id[2]*SeamSlots+Slot]};
            const double Most=FMath::Max3(double(S[0]->Open),double(S[1]->Open),double(S[2]->Open));
            if(Most<=InlayShut)continue;
            const bool bWhole=S[0]->Key!=FSeam::Unset && S[1]->Key!=FSeam::Unset && S[2]->Key!=FSeam::Unset &&
                (!Style.bKeyed || (S[0]->Key==S[1]->Key && S[0]->Key==S[2]->Key));
            const double Bound=FMath::Max(Style.Floor,(1.+.8*FMath::Max(FMath::Min(Most,1.8)-1.,0.))*Style.Grow*2.4);
            if(bWhole)
            {
                const double GMin=FMath::Min3(double(S[0]->Gap),double(S[1]->Gap),double(S[2]->Gap));
                const double GMax=FMath::Max3(double(S[0]->Gap),double(S[1]->Gap),double(S[2]->Gap));
                if(GMin>FMath::Max(Style.Hi*Bound,0.) || GMax<FMath::Min(Style.Lo*Bound,0.))continue;
            }

            for(int Lead=0;Lead<(bWhole?1:3);++Lead)
            {
                FInlayEnd E[3];
                if(bWhole)
                {
                    for(int K=0;K<3;++K)E[K]=EndAt(Style,Id[K],A,Slot);
                    // A last guard against a jump hidden under one key.
                    const V E1=Roots[Id[1]]-Roots[Id[0]],E2=Roots[Id[2]]-Roots[Id[0]];
                    const V FaceN=E2^E1;
                    const double Area2=FaceN.SizeSquared();
                    if(Area2<1.e-6)break;
                    const V Grad=((FaceN^E2)*(E[1].Gap-E[0].Gap)+(E1^FaceN)*(E[2].Gap-E[0].Gap))*(100./Area2);
                    if(Grad.SizeSquared()>FMath::Square(Style.Stretch*1.6))break;
                }
                else
                {
                    // Corners disagree: carry each live feature across on its own
                    // gradient and let it dissolve toward the foreign corners.
                    const int32 Key=S[Lead]->Key;
                    if(Key==FSeam::Unset)continue;
                    auto Owns=[&](int K){return S[K]->Key!=FSeam::Unset && (!Style.bKeyed || S[K]->Key==Key);};
                    bool bSeen=false;
                    for(int K=0;K<Lead;++K)if(Owns(K))bSeen=true;
                    if(bSeen)continue;
                    bool bLive=false;
                    for(int K=0;K<3;++K)if(Owns(K) && S[K]->Open>InlayShut && FMath::Abs(double(S[K]->Gap))<Near)bLive=true;
                    if(!bLive)continue;
                    V Sum=V::ZeroVector;
                    double WideSum=0.,ToneSum=0.,TrustSum=0.;
                    int Own=0,Known=0;
                    for(int K=0;K<3;++K)if(Owns(K))
                    {
                        E[K]=EndAt(Style,Id[K],A,Slot);
                        WideSum+=E[K].Wide; ToneSum+=E[K].Tone; TrustSum+=E[K].Trust; ++Own;
                        const FInlayFlow& Fl=Flow[Id[K]*Active+A];
                        if(Fl.W>0.f){Sum+=V(Fl.X,Fl.Y,Fl.Z)/double(Fl.W);++Known;}
                    }
                    if(!Known || !Own)continue;
                    V Grad=Sum/double(Known);
                    const double Mag=Grad.Size();
                    if(Mag<.16 || Mag>Style.Stretch)continue;
                    for(int K=0;K<3;++K)if(!Owns(K))
                    {
                        double G=0.;
                        for(int J=0;J<3;++J)if(Owns(J))G+=E[J].Gap+((Grad|(Roots[Id[K]]-Roots[Id[J]]))*.01);
                        E[K].Gap=G/Own; E[K].Open=0.; E[K].Tone=ToneSum/Own;
                        E[K].Wide=FMath::Max(Style.Floor,(WideSum/Own)*.8);
                        E[K].Trust=TrustSum/Own; E[K].Lean=Grad/Mag;
                    }
                }

                const double O0=E[0].Open,O1=E[1].Open,O2=E[2].Open;
                if(FMath::Max3(O0,O1,O2)<=InlayShut)continue;
                const double P0=InlaySm(InlayShut,Style.Fade,O0)*E[0].Trust;
                const double P1=InlaySm(InlayShut,Style.Fade,O1)*E[1].Trust;
                const double P2=InlaySm(InlayShut,Style.Fade,O2)*E[2].Trust;
                if(FMath::Max3(P0,P1,P2)*Style.Power<.03)continue;
                const double Reach=FMath::Max3(E[0].Wide,E[1].Wide,E[2].Wide);
                const double Slim=FMath::Min3(E[0].Wide,E[1].Wide,E[2].Wide);
                if(FMath::Min3(E[0].Gap,E[1].Gap,E[2].Gap)>Style.Hi*(Style.Hi<0.?Slim:Reach) ||
                   FMath::Max3(E[0].Gap,E[1].Gap,E[2].Gap)<Style.Lo*(Style.Lo>0.?Slim:Reach))continue;

                // Where the seam shuts inside this triangle, end it on the iso line.
                FInlayPoly Live=Whole;
                const FInlayCut Alive{O0-InlayShut,O1-InlayShut,O2-InlayShut};
                const bool bTip=Alive.G0<0. || Alive.G1<0. || Alive.G2<0.;
                if(bTip)InlayClip(Whole,Alive,Live);
                if(Live.Num<3)continue;

                const V PA=Mesh.P[Id[0]],PB=Mesh.P[Id[1]],PD=Mesh.P[Id[2]];
                const C CA=Mesh.Colors[Id[0]],CB=Mesh.Colors[Id[1]],CD=Mesh.Colors[Id[2]];

                for(int B=0;B+1<Style.Count;++B)
                {
                    const FInlayStop& SA=Style.Stops[B];
                    const FInlayStop& SB=Style.Stops[B+1];
                    const FInlayCut Above{E[0].Gap-SA.At*E[0].Wide,E[1].Gap-SA.At*E[1].Wide,E[2].Gap-SA.At*E[2].Wide};
                    const FInlayCut Below{SB.At*E[0].Wide-E[0].Gap,SB.At*E[1].Wide-E[1].Gap,SB.At*E[2].Wide-E[2].Gap};
                    if(Above.G0<0. && Above.G1<0. && Above.G2<0.)continue;
                    if(Below.G0<0. && Below.G1<0. && Below.G2<0.)continue;
                    // A band that neither stop would tint here costs nothing.
                    const double ToneMost=FMath::Max3(E[0].Tone,E[1].Tone,E[2].Tone);
                    const double ShowsA=(SA.Mix+FMath::Abs(SA.Gain-1.))*(SA.Faint+(1.-SA.Faint)*ToneMost);
                    const double ShowsB=(SB.Mix+FMath::Abs(SB.Gain-1.))*(SB.Faint+(1.-SB.Faint)*ToneMost);
                    if(ShowsA+ShowsB<.02)continue;
                    FInlayPoly Part,Chip;
                    InlayClip(Live,Above,Part);
                    InlayClip(Part,Below,Chip);
                    if(Chip.Num<3)continue;

                    V Spot[10];
                    for(int K=0;K<Chip.Num;++K)
                    {
                        const double W1=Chip.P[K].B1,W2=Chip.P[K].B2,W0=1.-W1-W2;
                        const V Nrm=(Mesh.N[Id[0]]*W0+Mesh.N[Id[1]]*W1+Mesh.N[Id[2]]*W2).GetSafeNormal();
                        Spot[K]=PA*W0+PB*W1+PD*W2+Nrm*Style.Lift;
                    }
                    bool bAny=false;
                    for(int K=1;K+1<Chip.Num;++K)
                        if(((Spot[K+1]-Spot[0])^(Spot[K]-Spot[0])).SizeSquared()>1.e-3){bAny=true;break;}
                    if(!bAny)continue;
                    const int First=Mesh.P.Num();
                    for(int K=0;K<Chip.Num;++K)
                    {
                        const double W1=Chip.P[K].B1,W2=Chip.P[K].B2,W0=1.-W1-W2;
                        const double Lo=Above.At(Chip.P[K]),Hi=Below.At(Chip.P[K]);
                        const double T=InlaySat(Lo/FMath::Max(Lo+Hi,1.e-9));
                        const double Tone=E[0].Tone*W0+E[1].Tone*W1+E[2].Tone*W2;
                        const double Op=O0*W0+O1*W1+O2*W2;
                        const double Pw=InlaySm(InlayShut,Style.Fade,Op)*(E[0].Trust*W0+E[1].Trust*W1+E[2].Trust*W2)*Style.Power;
                        const double Base[3]={CA.R*W0+CB.R*W1+CD.R*W2,CA.G*W0+CB.G*W1+CD.G*W2,CA.B*W0+CB.B*W1+CD.B*W2};
                        const double BaseL=InlayLum(Base[0],Base[1],Base[2]);
                        double ColA[3],ColB[3],TiltA,TiltB,SkyA,SkyB;
                        InlayPaint(SA,Pw*(SA.Faint+(1.-SA.Faint)*Tone),Base,BaseL,ColA,TiltA,SkyA);
                        InlayPaint(SB,Pw*(SB.Faint+(1.-SB.Faint)*Tone),Base,BaseL,ColB,TiltB,SkyB);
                        double Col[3]={ColA[0]+(ColB[0]-ColA[0])*T,ColA[1]+(ColB[1]-ColA[1])*T,ColA[2]+(ColB[2]-ColA[2])*T};
                        // Occlusion stays earthy: never far below the stone's own value.
                        const double L=InlayLum(Col[0],Col[1],Col[2]),Least=Deepest*BaseL;
                        if(L<Least && L>1.e-6){const double Up=Least/L;Col[0]*=Up;Col[1]*=Up;Col[2]*=Up;}
                        const C Paint(float(InlaySat(Col[0])),float(InlaySat(Col[1])),float(InlaySat(Col[2])),0.f);
                        const V Nrm=Mesh.N[Id[0]]*W0+Mesh.N[Id[1]]*W1+Mesh.N[Id[2]]*W2;
                        const V Across=E[0].Lean*W0+E[1].Lean*W1+E[2].Lean*W2;
                        const double Tilt=TiltA+(TiltB-TiltA)*T,Sky=SkyA+(SkyB-SkyA)*T;
                        V Lean=(Nrm+Across*Tilt+V(0.,0.,Sky)).GetSafeNormal();
                        if(Lean.IsNearlyZero())Lean=Mesh.N[Id[0]];
                        const int K0=Mesh.P.Num();
                        Mesh.Vertex(Spot[K],Lean,FPaint(Paint,.8f,0.f));
                        Mesh.UV[K0]=Mesh.UV[Id[0]]*W0+Mesh.UV[Id[1]]*W1+Mesh.UV[Id[2]]*W2;
                    }
                    for(int K=1;K+1<Chip.Num;++K)
                        if(((Spot[K+1]-Spot[0])^(Spot[K]-Spot[0])).SizeSquared()>1.e-3)
                            Mesh.Tri(First,First+K,First+K+1);
                }
            }
        }
    }
}

// ===========================================================================
// Close-range patina. Runs for near tiles only and never moves the rock.

// Defined with the nests; keeps growth off routes and reserved ground.
static bool OffLimits(double X,double Y,double Slack);

namespace Patina=ShoalArt::Kit::Patina;

// Square metres of wall to one motif where weathering is at its fullest.
// This is the one knob for the cost of close detail.
constexpr double MotifArea=75.;

struct FPatinaInk
{
    double Dark[3],Light[3],Vein[3],Coat[3],Stain[3];
    double DarkHue[3],LightHue[3];
    double DarkGain=1.,LightGain=1.;
};

static void PatinaRGB(uint32 Hex,double* Out)
{
    const C Hue=Dye(Hex,0.f)*.89f;
    Out[0]=Hue.R; Out[1]=Hue.G; Out[2]=Hue.B;
}
static void PatinaHue(const double* In,double* Out)
{
    const double L=FMath::Max(InlayLum(In[0],In[1],In[2]),1.e-3);
    for(int J=0;J<3;++J)Out[J]=FMath::Clamp(In[J]/L,.5,1.8);
}
struct FPatinaBook
{
    FPatinaInk Inks[8];
    FPatinaBook()
    {
        for(int R=0;R<8;++R)
        {
            const Patina::FClimateLook& L=Patina::LookFor(R);
            FPatinaInk& K=Inks[R];
            PatinaRGB(L.Dark,K.Dark); PatinaRGB(L.Light,K.Light); PatinaRGB(L.Vein,K.Vein);
            PatinaRGB(L.Coat,K.Coat); PatinaRGB(L.Stain,K.Stain);
            PatinaHue(K.Dark,K.DarkHue); PatinaHue(K.Light,K.LightHue);
            K.DarkGain=L.DarkGain; K.LightGain=L.LightGain;
        }
    }
};
inline const FPatinaBook& PatinaBook(){static const FPatinaBook Book;return Book;}

static C PatinaColor(const double* Col,float A=0.f)
{
    return C(float(InlaySat(Col[0])),float(InlaySat(Col[1])),float(InlaySat(Col[2])),A);
}

// W: dark, light, vein, coat.
static void PatinaPaint(const FPatinaInk& K,const double* Base,const double* W,double* Out)
{
    const double L=InlayLum(Base[0],Base[1],Base[2]);
    for(int J=0;J<3;++J)
    {
        double X=Base[J];
        const double Dk=(Base[J]*.5+K.DarkHue[J]*L*.5)*K.DarkGain;
        // Pale stone has little headroom, so its light also leans on the ink.
        const double Lt=FMath::Max((Base[J]*.6+K.LightHue[J]*L*.4)*K.LightGain,K.Light[J]*.6);
        X+=(Dk-X)*W[0];
        X+=(FMath::Min(Lt,1.)-X)*W[1];
        X+=(K.Vein[J]-X)*W[2]*.85;
        X+=(K.Coat[J]-X)*W[3]*.85;
        Out[J]=X;
    }
}

// Broad weathering in the rock's own vertex colours. Costs no triangles.
static void WeatherRock(FReefMesh& Mesh,const TArray<V>& Roots,const FInlaySource& Src)
{
    const FPatinaBook& Book=PatinaBook();
    for(int I=0;I<Src.Region.Num();++I)
    {
        const double Fade=Src.Fade[I];
        const int R=Src.Region[I];
        if(Fade<=.01 || R>7)continue;
        const Patina::FClimateLook& L=Patina::LookFor(R);
        const FPatinaInk& K=Book.Inks[R];
        const V Q=Roots[I]*.01;
        // Bedded stone streaks along the level, massive stone down the fall.
        const double FH=.16+.5*(1.-L.Strata)*.6,FV=.14+.62*L.Strata;
        const double Warp=Patina::Grain3(Q.X*.21,Q.Y*.21,Q.Z*.21,411)*.8;
        const double Body=Patina::Grain3(Q.X*FH+Warp*.3,Q.Y*FH,Q.Z*FV+Warp*.4,523);
        const double Fine=Patina::Grain3(Q.X*.62,Q.Y*.62,Q.Z*(.62+.5*L.Strata),631);
        const double Live=.45+.55*Patina::Gather(Q.X,Q.Y,Q.Z);
        // Relief already carved: hollows deepen, shoulders pale.
        const double Rise=InlaySat(((Mesh.P[I]-Roots[I]).Size()-9.)/51.);
        const double Relief=(Rise-.55)*.5;
        const double Gain=1.+Fade*(Relief+L.Mottle*1.6*(.6*Body+.6*Fine)*Live);
        const double Stain=Fade*L.StainAmt*Live*InlaySm(.12,.5,Body+.25*Fine);
        const C Was=Mesh.Colors[I];
        double Col[3]={Was.R,Was.G,Was.B};
        for(int J=0;J<3;++J)Col[J]=(Col[J]+(K.Stain[J]-Col[J])*Stain)*Gain;
        Mesh.Colors[I]=PatinaColor(Col,Was.A);
    }
}

// One motif in the world.
struct FPatinaSite
{
    V At,N,TX,TY;       // cm; unit axes
    uint32 Seed=0;
    int Region=0;
    double Shelter=0.;
};

struct FPatinaCorner { double B1,B2,W[5]; };

static int PatinaTrim(const FPatinaCorner* In,int Num,FPatinaCorner* Out,int Edge)
{
    auto Inside=[Edge](const FPatinaCorner& P){return Edge==0?P.B1:(Edge==1?P.B2:1.-P.B1-P.B2);};
    int N=0;
    for(int K=0;K<Num;++K)
    {
        const FPatinaCorner& A=In[K];
        const FPatinaCorner& B=In[(K+1)%Num];
        const double SA=Inside(A),SB=Inside(B);
        if(SA>=0. && N<8)Out[N++]=A;
        if((SA>=0.)!=(SB>=0.) && N<8)
        {
            const double T=SA/(SA-SB);
            FPatinaCorner& M=Out[N++];
            M.B1=A.B1+(B.B1-A.B1)*T; M.B2=A.B2+(B.B2-A.B2)*T;
            for(int J=0;J<5;++J)M.W[J]=A.W[J]+(B.W[J]-A.W[J])*T;
        }
    }
    return N;
}

// Height of the undisplaced ground on the same triangles the rock is cut from.
static double PatinaGround(double X,double Y)
{
    const int I=int(FMath::FloorToDouble(X/Cell)),J=int(FMath::FloorToDouble(Y/Cell));
    const double FX=X/Cell-I,FY=Y/Cell-J;
    auto H=[I,J](int A,int B){return NightReach::Height((I+A)*Cell,(J+B)*Cell);};
    if(NightReach::AcrossGrade(NightReach::Grid/2+I,NightReach::Grid/2+J))
    {
        const double H01=H(0,1),H10=H(1,0);
        if(FX+FY<=1.)return H(0,0)*(1.-FX-FY)+H01*FY+H10*FX;
        return H(1,1)*(FX+FY-1.)+H01*(1.-FX)+H10*(1.-FY);
    }
    const double H00=H(0,0),H11=H(1,1);
    if(FX>=FY)return H00*(1.-FX)+H(1,0)*(FX-FY)+H11*FY;
    return H00*(1.-FY)+H(0,1)*(FY-FX)+H11*FX;
}

// Every motif rooted in one atlas square. A pure function of the square.
static void PatinaSites(int I,int J,const double* H4,TArray<FPatinaSite>& Out)
{
    using ShoalArt::Kit::FDice;
    const double GX=((H4[1]+H4[3])-(H4[0]+H4[2]))/(2.*Cell),GY=((H4[2]+H4[3])-(H4[0]+H4[1]))/(2.*Cell);
    const double Grade=FMath::Sqrt(GX*GX+GY*GY);
    const double NZ=1./FMath::Sqrt(1.+Grade*Grade);
    if(NZ>.66)return;
    const double X0=I*Cell,Y0=J*Cell;
    const double Area=FMath::Square(Cell*.01)/FMath::Max(NZ,.1);
    const auto Climate=NightReach::Climate(FP(X0+Cell*.5,Y0+Cell*.5));
    const int Region=Climate.Region();
    if(Region<0 || Region>7)return;
    const Patina::FClimateLook& L=Patina::LookFor(Region);
    const double Most=Area/MotifArea*L.Density;
    FDice D(ShoalArt::Kit::SeedOf(I,J,7717));
    const int Count=FMath::Min(12,int(Most+D.Next()));
    const double UX=GX/(Grade+1.e-9),UY=GY/(Grade+1.e-9);
    for(int K=0;K<Count;++K)
    {
        // Spread up the fall of the square, loose across it.
        const double Up=((K+D.In(.15,.85))/Count-.5)*.9,Over=D.Pm(.42);
        const uint32 Seed=ShoalArt::Kit::SeedOf(I,J,9000+K);
        const double Luck=D.Next();
        const double X=X0+Cell*FMath::Clamp(.5+UX*Up-UY*Over,.03,.97),Y=Y0+Cell*FMath::Clamp(.5+UY*Up+UX*Over,.03,.97);
        const double Z=PatinaGround(X,Y);
        if(Luck>=Patina::Gather(X*.01,Y*.01,Z*.01)*InlaySm(.66,.56,NZ))continue;
        const double E=160.;
        const double HW=NightReach::Height(X-E,Y),HE=NightReach::Height(X+E,Y),HS=NightReach::Height(X,Y-E),HN=NightReach::Height(X,Y+E);
        FPatinaSite S;
        S.At=V(X,Y,Z);
        S.N=V(HW-HE,HS-HN,2.*E).GetSafeNormal();
        if(S.N.Z>.7)continue;
        S.TX=V(-S.N.Y,S.N.X,0.).GetSafeNormal();
        if(S.TX.IsNearlyZero())continue;
        S.TY=(S.N^S.TX).GetSafeNormal();
        if(S.TY.Z<0.)S.TY=S.TY*-1.;
        const auto Here=NightReach::Climate(FP(X,Y));
        if(Here.Region()!=Region || Here.Weight[Region]<.7f)continue;
        // Ground standing above its surroundings is exposed; below, sheltered.
        const double F=450.;
        const double Around4=.25*(NightReach::Height(X-F,Y)+NightReach::Height(X+F,Y)+NightReach::Height(X,Y-F)+NightReach::Height(X,Y+F));
        S.Shelter=InlaySat(.4+(Around4-Z)/250.);
        S.Seed=Seed; S.Region=Region;
        Out.Add(S);
    }
}

static void LayPatina(FReefMesh& Mesh,const TArray<V>& Roots,const FInlaySource& Src,int RockIndices)
{
    const int RockVerts=Src.Region.Num();
    const int Tris=RockIndices/3;
    if(Tris<=0)return;

    // Which tile this is.
    V Mid=V::ZeroVector;
    bool bAnyRock=false;
    for(int I=0;I<RockVerts;++I){Mid+=Roots[I];if(Src.Fade[I]>.05f)bAnyRock=true;}
    if(!bAnyRock)return;
    Mid/=double(RockVerts);
    const int TileX=int(FMath::FloorToDouble(Mid.X/Span)),TileY=int(FMath::FloorToDouble(Mid.Y/Span));
    const double Left=TileX*Span,Bottom=TileY*Span;

    // Sites in this tile and one square beyond, whose motifs may reach in.
    constexpr int Ring=1,Cells=Side+2*Ring,Corners=Cells+1;
    double Heights[Corners*Corners];
    const int I0=TileX*Side-Ring,J0=TileY*Side-Ring;
    for(int B=0;B<Corners;++B)for(int A=0;A<Corners;++A)Heights[B*Corners+A]=NightReach::Height((I0+A)*Cell,(J0+B)*Cell);
    TArray<FPatinaSite> Sites;
    for(int B=0;B<Cells;++B)for(int A=0;A<Cells;++A)
    {
        const double* H=Heights+B*Corners+A;
        const double H4[4]={H[0],H[1],H[Corners],H[Corners+1]};
        PatinaSites(I0+A,J0+B,H4,Sites);
    }
    if(Sites.IsEmpty())return;

    // Rock triangles bucketed by where their middles lie.
    constexpr int Bins=16;
    const double BinW=Span/Bins;
    auto BinOf=[BinW](double X){return FMath::Clamp(int(FMath::FloorToDouble(X/BinW)),0,15);};
    TArray<int> Start,Order,Fill;
    Start.Init(0,Bins*Bins+1);
    TArray<int> BinFor;
    BinFor.Init(-1,Tris);
    double Slack=0.;
    for(int T=0;T<Tris;++T)
    {
        const V& A=Roots[Mesh.I[3*T]]; const V& B=Roots[Mesh.I[3*T+1]]; const V& E=Roots[Mesh.I[3*T+2]];
        const V M=(A+B+E)/3.;
        Slack=FMath::Max(Slack,FMath::Sqrt(FMath::Max3((M-A).SizeSquared2D(),(M-B).SizeSquared2D(),(M-E).SizeSquared2D())));
        const int Bin=BinOf(M.Y-Bottom)*Bins+BinOf(M.X-Left);
        BinFor[T]=Bin; ++Start[Bin+1];
    }
    for(int B=0;B<Bins*Bins;++B)Start[B+1]+=Start[B];
    Fill=Start;
    Order.Init(0,Tris);
    for(int T=0;T<Tris;++T)Order[Fill[BinFor[T]]++]=T;

    const FPatinaBook& Book=PatinaBook();
    const double Reach=Patina::MotifReach*100.;
    const int Ceiling=Mesh.I.Num()+FMath::Max(60000,RockIndices);
    ShoalArt::Kit::Flora::FFloraMesh Grown;
    TArray<int> GrownHost;

    struct FUnder { int T; double X[3],Y[3],F[3]; double Det,LX,LY,HX,HY; };
    struct FBox { float LX,LY,HX,HY; };
    TArray<FUnder> Under;
    TArray<FBox> Boxes;
    TArray<int> Stamp;
    Stamp.Init(-1,RockVerts);

    for(int SIdx=0;SIdx<Sites.Num();++SIdx)
    {
        if(Mesh.I.Num()>Ceiling)break;
        const FPatinaSite& S=Sites[SIdx];
        if(S.At.X<Left-Reach || S.At.X>Left+Span+Reach || S.At.Y<Bottom-Reach || S.At.Y>Bottom+Span+Reach)continue;

        // The rock beneath, carried into the motif's frame.
        Under.Reset();
        const double Q=Reach+Slack;
        for(int BY=BinOf(S.At.Y-Q-Bottom);BY<=BinOf(S.At.Y+Q-Bottom);++BY)
        for(int BX=BinOf(S.At.X-Q-Left);BX<=BinOf(S.At.X+Q-Left);++BX)
        for(int O=Start[BY*Bins+BX];O<Start[BY*Bins+BX+1];++O)
        {
            const int T=Order[O];
            const int Id[3]={int(Mesh.I[3*T]),int(Mesh.I[3*T+1]),int(Mesh.I[3*T+2])};
            if(FMath::Abs(Roots[Id[0]].Z-S.At.Z)>Reach+200.)continue;
            FUnder U; U.T=T;
            double Best=0.;
            for(int K=0;K<3;++K)
            {
                const V D=(Roots[Id[K]]-S.At)*.01;
                U.X[K]=D|S.TX; U.Y[K]=D|S.TY;
                const V Out=(Mesh.P[Id[K]]-Roots[Id[K]]).GetSafeNormal();
                // Dissolve where the wall bends away from the motif's plane.
                U.F[K]=Src.Fade[Id[K]]*(1.-InlaySm(1.4,2.8,FMath::Abs(D|S.N)))*InlaySm(.4,.7,Out|S.N);
                if(Src.Region[Id[K]]!=S.Region)U.F[K]=0.;
                Best=FMath::Max(Best,U.F[K]);
            }
            if(Best<.03)continue;
            U.LX=FMath::Min3(U.X[0],U.X[1],U.X[2]); U.HX=FMath::Max3(U.X[0],U.X[1],U.X[2]);
            U.LY=FMath::Min3(U.Y[0],U.Y[1],U.Y[2]); U.HY=FMath::Max3(U.Y[0],U.Y[1],U.Y[2]);
            if(U.LX>Patina::MotifReach || U.HX<-Patina::MotifReach || U.LY>Patina::MotifReach || U.HY<-Patina::MotifReach)continue;
            U.Det=(U.X[1]-U.X[0])*(U.Y[2]-U.Y[0])-(U.X[2]-U.X[0])*(U.Y[1]-U.Y[0]);
            if(FMath::Abs(U.Det)<1.e-6)continue;
            Under.Add(U);
        }
        if(Under.IsEmpty())continue;

        const Patina::FClimateLook& L=Patina::LookFor(S.Region);
        const FPatinaInk& Ink=Book.Inks[S.Region];
        Patina::FMotif M;
        Patina::Compose(M,L,S.Seed,S.Shelter);
        Patina::Bound(M);
        if(M.Facets.IsEmpty())continue;

        if(M.StainAmt>0.)
        {
            const double* Tone=M.bStainCoat?Ink.Coat:Ink.Vein;
            for(const FUnder& U:Under)for(int K=0;K<3;++K)
            {
                const int I=Mesh.I[3*U.T+K];
                if(Stamp[I]==SIdx)continue;
                Stamp[I]=SIdx;
                const double DX=(U.X[K]-M.StainX)/M.StainRX,DY=(U.Y[K]-M.StainY)/M.StainRY;
                const double Amt=M.StainAmt*U.F[K]*(1.-InlaySm(.3,1.,FMath::Sqrt(DX*DX+DY*DY)))
                    *(1.-InlaySm(Patina::MotifReach-.8,Patina::MotifReach,FMath::Sqrt(U.X[K]*U.X[K]+U.Y[K]*U.Y[K])))*.5;
                if(Amt<=.01)continue;
                const C Was=Mesh.Colors[I];
                const double Col[3]={Was.R+(Tone[0]-Was.R)*Amt,Was.G+(Tone[1]-Was.G)*Amt,Was.B+(Tone[2]-Was.B)*Amt};
                Mesh.Colors[I]=PatinaColor(Col,Was.A);
            }
        }

        Boxes.SetNum(M.Facets.Num());
        for(int F=0;F<M.Facets.Num();++F)
        {
            const Patina::FMark& A=M.Marks[M.Facets[F].A];
            const Patina::FMark& B=M.Marks[M.Facets[F].B];
            const Patina::FMark& E=M.Marks[M.Facets[F].C];
            Boxes[F]={FMath::Min3(A.X,B.X,E.X),FMath::Min3(A.Y,B.Y,E.Y),FMath::Max3(A.X,B.X,E.X),FMath::Max3(A.Y,B.Y,E.Y)};
        }

        for(const FUnder& U:Under)
        {
            if(U.HX<M.X0 || U.LX>M.X1 || U.HY<M.Y0 || U.LY>M.Y1)continue;
            const int Id[3]={int(Mesh.I[3*U.T]),int(Mesh.I[3*U.T+1]),int(Mesh.I[3*U.T+2])};
            const V P[3]={Mesh.P[Id[0]],Mesh.P[Id[1]],Mesh.P[Id[2]]};
            const V N[3]={Mesh.N[Id[0]],Mesh.N[Id[1]],Mesh.N[Id[2]]};
            const C Col[3]={Mesh.Colors[Id[0]],Mesh.Colors[Id[1]],Mesh.Colors[Id[2]]};
            const double E1X=U.X[1]-U.X[0],E1Y=U.Y[1]-U.Y[0],E2X=U.X[2]-U.X[0],E2Y=U.Y[2]-U.Y[0];
            for(int F=0;F<M.Facets.Num();++F)
            {
                const FBox& Bx=Boxes[F];
                if(Bx.HX<U.LX || Bx.LX>U.HX || Bx.HY<U.LY || Bx.LY>U.HY)continue;
                const Patina::FFacetMark& Fc=M.Facets[F];
                const int32 Ids[3]={Fc.A,Fc.B,Fc.C};
                FPatinaCorner One[8],Two[8];
                double Shows=0.;
                for(int K=0;K<3;++K)
                {
                    const Patina::FMark& Mk=M.Marks[Ids[K]];
                    const double DX=Mk.X-U.X[0],DY=Mk.Y-U.Y[0];
                    FPatinaCorner& Cn=One[K];
                    Cn.B1=(DX*E2Y-E2X*DY)/U.Det; Cn.B2=(E1X*DY-DX*E1Y)/U.Det;
                    Cn.W[0]=Mk.Dark; Cn.W[1]=Mk.Light; Cn.W[2]=Mk.Vein; Cn.W[3]=Mk.Coat; Cn.W[4]=Mk.Lift;
                    Shows=FMath::Max(Shows,Cn.W[0]+Cn.W[1]+Cn.W[2]+Cn.W[3]);
                }
                if(Shows<.03)continue;
                if((One[0].B1<0. && One[1].B1<0. && One[2].B1<0.) || (One[0].B2<0. && One[1].B2<0. && One[2].B2<0.))continue;
                if(One[0].B1+One[0].B2>1. && One[1].B1+One[1].B2>1. && One[2].B1+One[2].B2>1.)continue;
                const double Turn=(One[1].B1-One[0].B1)*(One[2].B2-One[0].B2)-(One[2].B1-One[0].B1)*(One[1].B2-One[0].B2);
                if(FMath::Abs(Turn)<1.e-12)continue;
                int Num=PatinaTrim(One,3,Two,0);
                if(Num<3)continue;
                Num=PatinaTrim(Two,Num,One,1);
                if(Num<3)continue;
                Num=PatinaTrim(One,Num,Two,2);
                if(Num<3)continue;

                // Rims lie all but on the rock; only the body stands off it.
                const double Stack=.06*FMath::Min(double(Fc.Layer),8.);
                V Spot[8];
                double Seen=0.;
                for(int K=0;K<Num;++K)
                {
                    const double W1=Two[K].B1,W2=Two[K].B2,W0=1.-W1-W2;
                    const double Fd=U.F[0]*W0+U.F[1]*W1+U.F[2]*W2;
                    Seen=FMath::Max(Seen,Fd*(Two[K].W[0]+Two[K].W[1]+Two[K].W[2]+Two[K].W[3]));
                    const double Lift=.35+Stack+1.1*InlaySat(Two[K].W[4]);
                    Spot[K]=P[0]*W0+P[1]*W1+P[2]*W2+(N[0]*W0+N[1]*W1+N[2]*W2).GetSafeNormal()*Lift;
                }
                if(Seen<.02)continue;
                bool bAny=false;
                for(int K=1;K+1<Num;++K)if(((Spot[K+1]-Spot[0])^(Spot[K]-Spot[0])).SizeSquared()>1.e-3){bAny=true;break;}
                if(!bAny)continue;
                const int First=Mesh.P.Num();
                for(int K=0;K<Num;++K)
                {
                    const double W1=Two[K].B1,W2=Two[K].B2,W0=1.-W1-W2;
                    const double Fd=U.F[0]*W0+U.F[1]*W1+U.F[2]*W2;
                    const double Base[3]={Col[0].R*W0+Col[1].R*W1+Col[2].R*W2,Col[0].G*W0+Col[1].G*W1+Col[2].G*W2,Col[0].B*W0+Col[1].B*W1+Col[2].B*W2};
                    double W[4],Res[3];
                    for(int J=0;J<4;++J)W[J]=InlaySat(Two[K].W[J]*Fd);
                    PatinaPaint(Ink,Base,W,Res);
                    V Lean=(N[0]*W0+N[1]*W1+N[2]*W2+S.TY*(.35*W[1]-.25*W[0])).GetSafeNormal();
                    if(Lean.IsNearlyZero())Lean=N[0];
                    const int K0=Mesh.P.Num();
                    Mesh.Vertex(Spot[K],Lean,FPaint(PatinaColor(Res),.8f,0.f));
                    Mesh.UV[K0]=Mesh.UV[Id[0]]*W0+Mesh.UV[Id[1]]*W1+Mesh.UV[Id[2]]*W2;
                }
                for(int K=1;K+1<Num;++K)
                    if(((Spot[K+1]-Spot[0])^(Spot[K]-Spot[0])).SizeSquared()>1.e-3)
                    {
                        if(Turn<0.)Mesh.Tri(First,First+K+1,First+K);
                        else Mesh.Tri(First,First+K,First+K+1);
                    }
            }
        }

        // Growth, rooted by the one tile that holds its junction.
        if(!M.bNest || L.Growth==Patina::Bare)continue;
        if(ShoalArt::Kit::Pick(S.Seed,91)>=L.GrowOdds*(.2+1.1*S.Shelter))continue;
        for(const FUnder& U:Under)
        {
            const double DX=M.NestX-U.X[0],DY=M.NestY-U.Y[0];
            const double E1X=U.X[1]-U.X[0],E1Y=U.Y[1]-U.Y[0],E2X=U.X[2]-U.X[0],E2Y=U.Y[2]-U.Y[0];
            const double W1=(DX*E2Y-E2X*DY)/U.Det,W2=(E1X*DY-DX*E1Y)/U.Det,W0=1.-W1-W2;
            if(W0<0. || W1<0. || W2<0.)continue;
            if(U.F[0]*W0+U.F[1]*W1+U.F[2]*W2<.6)break;
            const int A=Mesh.I[3*U.T],B=Mesh.I[3*U.T+1],E=Mesh.I[3*U.T+2];
            const V G=Roots[A]*W0+Roots[B]*W1+Roots[E]*W2;
            if(OffLimits(G.X,G.Y,0.) || OffLimits(G.X+S.N.X*150.,G.Y+S.N.Y*150.,0.))break;
            const V At=(Mesh.P[A]*W0+Mesh.P[B]*W1+Mesh.P[E]*W2)*.01;
            const int Before=Grown.P.Num();
            Patina::Sprouting(Grown,L,At,S.N,S.Seed);
            for(int K=Before;K<Grown.P.Num();++K)GrownHost.Add(A);
            break;
        }
    }

    const int Base=Mesh.P.Num();
    for(int K=0;K<Grown.P.Num();++K)
    {
        const C Col=Grown.C[K];
        Mesh.Vertex(Grown.P[K]*100.,Grown.N[K],FPaint(C(Col.R,Col.G,Col.B,0.f),.8f,0.f));
        const auto Kept=Mesh.UV[GrownHost[K]];
        Mesh.UV[Base+K]=Kept;
    }
    for(int K=0;K+2<Grown.I.Num();K+=3)
    {
        const int A=Base+Grown.I[K],B=Base+Grown.I[K+1],E=Base+Grown.I[K+2];
        if(((Mesh.P[E]-Mesh.P[A])^(Mesh.P[B]-Mesh.P[A])).SizeSquared()<1.e-6)continue;
        Mesh.Tri(A,B,E);
    }
}

static void LayInlay(FReefMesh& Mesh,const TArray<V>& Roots,const FInlaySource& Src,bool Distant)
{
    const int RockVerts=Src.Region.Num();
    const int RockIndices=Mesh.I.Num();
    if(!Distant && RockVerts>0 && Roots.Num()>=RockVerts && Src.Fade.Num()>=RockVerts)
    {
        // Patina first, so that seams crossing a stain take up its colour.
        WeatherRock(Mesh,Roots,Src);
        LayPatina(Mesh,Roots,Src,RockIndices);
    }
    LaySeams(Mesh,Roots,Src,Distant,RockIndices);
}
