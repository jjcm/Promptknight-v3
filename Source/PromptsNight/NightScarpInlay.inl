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

static void LayInlay(FReefMesh& Mesh,const TArray<V>& Roots,const FInlaySource& Src,bool Distant)
{
    const int RockVerts=Src.Region.Num();
    const int RockIndices=Mesh.I.Num();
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
    const int Ceiling=RockIndices+FMath::Max(Distant?24000:90000,RockIndices);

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
                        const double L=InlayLum(Col[0],Col[1],Col[2]),Least=.36*BaseL;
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
