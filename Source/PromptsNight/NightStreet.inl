// A single local sheet for nearby shop fronts and startled birds. The
// topology stays fixed. Pin locations and damage belong to the building.
struct FStreet
{
    static constexpr int Limit=320;
    Reef::FReefMesh Mesh;
    int Used=0,Last=0;
    V Eye=V::ZeroVector;
    using ETrim=FNightArchitecture::ETrim;

    void Begin(UProceduralMeshComponent& Canvas)
    {
        if(Mesh.I.IsEmpty())
        {
            for(int I=0;I<Limit;++I)
                Mesh.Quad(V::ZeroVector,V::ZeroVector,V::ZeroVector,V::ZeroVector,Reef::FPaint(0));
        }
        Mesh.Section(&Canvas,3,TEXT("Lacquer"));
        Canvas.SetMeshSectionVisible(3,false);
        Last=0;
    }

    void Publish(UProceduralMeshComponent* Canvas)
    {
        if(!Canvas || (!Used && !Last))return;
        if(Used)
        {
            for(int J=Used*4;J<Last*4;++J)Mesh.P[J]=V::ZeroVector;
            Canvas->UpdateMeshSection_LinearColor(3,Mesh.P,Mesh.N,Mesh.UV,Mesh.Colors,{},false);
        }
        if(!Used || !Last)Canvas->SetMeshSectionVisible(3,Used>0);
        // A hidden section can retain a larger previous upload. Clear its
        // unused tail before any subsequent reveal.
        if(!Used)for(int J=0;J<Last*4;++J)Mesh.P[J]=V::ZeroVector;
        Last=Used;
        Used=0;
    }

    void Face(V A,V B,V D,V E,C Upper,C Lower)
    {
        if(Used>=Limit)return;
        V N=((B-A)^(D-A)).GetSafeNormal();
        if((N|(Eye-A))<0.){Swap(A,B);Swap(D,E);N=-N;}
        const int K=4*Used++;
        Mesh.P[K]=A;Mesh.P[K+1]=B;Mesh.P[K+2]=D;Mesh.P[K+3]=E;
        for(int J=0;J<4;++J)
        {
            Mesh.N[K+J]=N;
            Mesh.Colors[K+J]=J<2?Upper:Lower;
        }
    }

    void Band(V A,V B,V Half,C Tone)
    {
        Face(A-Half,A+Half,B+Half,B-Half,Tone,Tone);
    }

    // Advect short crests along the baked channel. Reuse the local cloth
    // budget and let the scenery switch silence the extra movement.
    void Current(double Time)
    {
        for(int K=0;K<NightBrooks::RunCount;++K)
        {
            const auto& Run=NightBrooks::Runs()[K];
            if(!Run.Box.ExpandBy(4100.).IsInside(XY(Eye)))continue;
            const auto& Rows=Run.Rows;
            for(int I=2;I+6<Rows.Num();I+=4)
            {
                if((Rows[I].P-XY(Eye)).SizeSquared()>FMath::Square(4200.))continue;
                const double Speed=Rows[I+2].Pace();
                const double Beat=Time*Speed*(Run.Kind==NightBrooks::Reed?.39:.87)+I*.633;
                const double U=Beat-FMath::FloorToDouble(Beat);
                const double D=I+4.*U;
                const int J=int(D);
                const double Lane=.64*FMath::Sin(I*13.);
                const XY P=FMath::Lerp(Rows[J].Across(Lane),Rows[J+1].Across(Lane),D-J);
                const double Scale=FMath::Sin(UE_DOUBLE_PI*U);
                auto Crest=[&](const NightBrooks::FRow& R)
                {
                    const XY Q=R.Across(Lane);
                    return R.Surface(ANightIsland::Height(Q.X,Q.Y),24.+12.*R.Rapids()+35.*R.Curtain+24.*R.Foam,Lane);
                };
                const double Z=Crest(Rows[J]),Next=Crest(Rows[J+1]);
                if(Z<110. || Rows[J].Pool>0.)continue;
                const V Tip(P,FMath::Lerp(Z,Next,D-J)+Scale*6.);
                const V Side=(V::UpVector^V(Rows[J].Tangent,0.))*(Scale*26.);
                const V Glide=V(Rows[J+1].P-Rows[J].P,Next-Z)*(Scale*.125);
                const C White=Dye(Run.Kind==NightBrooks::Reed?0x8adbaa:0xc4ffff,.26f);
                Face(Tip-Side,Tip-Glide,Tip+Side,Tip+Glide,White,White);
                if(Rows[I].Foam<.5)continue;
                // Spray fans upward from the toe, then falls back into
                // the foam. Reuse the nearby-detail sheet and its limit.
                for(int N=0;N<22;++N)
                {
                    const double Phase=Time*(1.2+.013*N)+N*.618;
                    const double T=Phase-FMath::FloorToDouble(Phase);
                    const V Dir(Rows[I].Tangent,0.),Cross=V::UpVector^Dir;
                    const V Q=V(Rows[I].P,Crest(Rows[I]))+Cross*(FMath::Sin(N*8.3)*Rows[I].Width*(.6+.45*T))+
                        Dir*(T*(72.+N*4.))+V(0,0,4.*T*(1.-T)*(59.+39.*FMath::Cos(4.8*N)));
                    const double S=FMath::Sin(UE_DOUBLE_PI*T)*5.;
                    Face(Q-Cross*S,Q-V(0,0,1.7*S),Q+Cross*S,Q+V(0,0,1.7*S),White,White);
                }
            }
        }
    }

    void Alarm(V Crown,double Age)
    {
        if(Age<0. || Age>4.)return;
        for(int J=0;J<6;++J)
        {
            const double T=Age-.065*J;
            if(T<=0.)continue;
            const XY Axis=Heading(XY(Crown)).GetRotated((J-2.5)*27.);
            const V Across(-Axis.Y,Axis.X,0.),Along(Axis,0.);
            const double Rise=420.*(1.-FMath::Exp(-2.*T))+207.*T;
            const V M=Crown+Along*(64.+T*(434.+31.*J))+Across*(40.*FMath::Sin(T*2.+J))+V::UpVector*(Rise+38.*J);
            const double Span=(.88+.14*(J%3))*FMath::SmoothStep(0.,.18,T)*(1.-FMath::SmoothStep(2.52,3.55,T));
            if(Span<.01)continue;
            const double Phase=(17.+.6*J)*T+.62*J;
            const V Up=V::UpVector*Span,Forward=Along*Span;
            const C Ink=Dye(0x302841,.025f),Pale=Dye(0xa68982,.032f);
            for(double S:{-1.,1.})
            {
                const V Elbow=M+Across*(S*16.*Span)+Up*(5.+10.*FMath::Sin(Phase));
                const V Tip=M+Across*(S*39.*Span)-Forward*11.+Up*(2.+27.*FMath::Sin(Phase-.57));
                Face(M+Forward*8.,Elbow+Forward*7.,Elbow-Forward*8.,M-Forward*9.,Ink,Ink);
                Face(Elbow+Forward*7.,Tip,Tip-Forward*2.,Elbow-Forward*8.,Ink,Pale);
            }
            Band(M+Forward*13.+Up*3.,M-Forward*16.,Across*(4.*Span),Ink);
            Face(M-Forward*9.,M-Forward*9.+Up,M-Forward*24.-Across*(8.*Span),M-Forward*24.+Across*(8.*Span),Ink,Ink);
        }
    }

    void House(const FNightArchitecture::FTrim& Piece,double Time,double Wind,double Evening)
    {
        const V P=Piece.Pin,Out=Piece.Out,Across=V::UpVector^Out,Up=V::UpVector;
        const double Offset=.007*P.X+.012*P.Y;
        const double Clock=Time*2.4+Offset;
        const double Gust=.62+.45*Wind+.30*FMath::Sin(Clock*.43);
        const V Flow(Heading(XY(P)),0.);
        const C Rope=Dye(0x724839),Cream=Dye(0xffdda1,.08f),Red=Dye(0xe7483b,.05f);
        if(Piece.Kind==ETrim::Screen)
        {
            if(((Eye-P)|Out)<=0.)return;
            // Neighbours switch on at different stages of twilight. Quantise
            // centre coordinates so the inner and outer panes share a wick.
            const V Center=P-Out*16.;
            const double Wick=.46+.34*FMath::Sin(.019*Center.X+.027*Center.Y);
            const float Light=float(FMath::SmoothStep(Wick-.04,Wick+.04,Evening));
            if(Light<=.001f)return;
            C Honey=FMath::Lerp(Dye(0xada4a3,.05f),Dye(0xffbf60,.45f),Light);
            const C Shade=FMath::Lerp(Dye(0x877b80,.03f),Dye(0xe58941,.14f),Light);
            const V X=Across*Piece.Width,Z=Up*Piece.Height;
            Face(P-X+Z,P+X+Z,P+X-Z,P-X-Z,Honey,Shade);
        }
        else if(Piece.Kind==ETrim::Pennant)
        {
            const V Cross=Up^Flow;
            auto Silk=[&](double T)
            {
                return P+Flow*(178.*T)+Cross*(Gust*T*28.*FMath::Sin(Clock*2.-7.*T))+
                    Up*T*(10.*Gust*FMath::Cos(Clock*1.77-6.*T)-17.);
            };
            for(int J=0;J<10;++J)
            {
                const double A=.1*J,B=.1*(J+1);
                const V X=Silk(A),Y=Silk(B);
                const V L=Up*(22.-16.*A),R=Up*(22.-16.*B);
                Face(X+L,Y+R,Y,X,J==1?Cream:Red,J==1?Cream:Red);
                Face(X,Y,Y-R,X-L,Cream,Cream);
            }
        }
        else if(Piece.Kind==ETrim::Sign)
        {
            const double Tilt=.19*Gust*FMath::Sin(Clock*1.4)+.115*(Flow|Out);
            const V Down=Out*FMath::Sin(Tilt)-Up*FMath::Cos(Tilt);
            for(double S:{-1.,1.})
                Band(P+Across*(24.*S),P+Across*(24.*S)+Down*23.,Across*1.4,Rope);
            const V Mid=P+Down*43.;
            auto Board=[&](double W,double H,double Front,C Paint)
            {
                const V M=Mid+(Out*FMath::Sign(Out|(Eye-Mid)))*Front;
                Face(M-Across*W-Down*H,M+Across*W-Down*H,M+Across*W+Down*H,M-Across*W+Down*H,Paint,Paint);
            };
            Board(40.,25.,0.,Rope);
            Board(36.,21.,.55,Cream);
            Board(33.,18.,1.,Dye(0x146364,.06f));
            const V M=Mid+Out*FMath::Sign(Out|(Eye-Mid))*1.55;
            Face(M-Across*15.,M+Across*15.,M+Across*9.+Down*10.,M-Across*9.+Down*10.,Cream,Cream);
            for(double S:{-1.,1.})Band(M+Across*(4.*S)-Down*3.,M+Across*(6.*S)-Down*12.,Across*1.45,Cream);
        }
        else if(Piece.Kind==ETrim::Laundry)
        {
            auto Line=[&](double X){return P+Across*X-Up*(16.*(1.-FMath::Square(X/191.)));};
            for(int J=0;J<12;++J)Band(Line((J-6)*191./6.),Line((J-5)*191./6.),Up*1.15,Rope);
            const C Dyes[]={Dye(0x268d9b,.04f),Cream,Dye(0xf38992,.04f),Dye(0x5355aa,.05f),Cream};
            for(int J=0;J<5;++J)
            {
                const double Shift=67.*(J-2),Half=J%2?22.:28.;
                auto Cloth=[&](double Side,double T)
                {
                    const double Bend=(.37*(Out|Flow)+.27*FMath::Sin(Clock+.53*J-3.*T)+.08*Side)*Gust;
                    const double Length=T*(J%2?56.:81.);
                    return Line(Shift+Side*Half)+(Out*FMath::Sin(Bend)-Up*FMath::Cos(Bend))*Length+Across*(T*Gust*9.*FMath::Sin(Clock+J));
                };
                for(int K=0;K<6;++K)
                {
                    const double A=K/6.,B=(K+1)/6.;
                    const C Hue=K==4?Dyes[(J+1)%5]:Dyes[J];
                    Face(Cloth(-1.,A),Cloth(1.,A),Cloth(1.,B),Cloth(-1.,B),Hue,Hue);
                }
                for(double S:{-1.,1.})Band(Line(Shift+S*(Half-3.))+Up*3.,Cloth(S,.1),Across*1.8,Rope);
            }
        }
        else
        {
            // Blossom catches where the wind meets the wall. Use the live
            // ground plane, even when the lot and terrain differ slightly.
            const double Lee=FMath::Clamp(.5-.5*(Flow|Out),0.,1.);
            const int N=14+int(Lee*23.);
            for(int J=0;J<N;++J)
            {
                const uint32 Pick=Mix(uint32(J+1)*173u);
                const double T=(Pick&255)/255.,U=((Pick>>8)&255)/255.;
                V Q=P+Across*(Piece.Width*(T*2.-1.))+Out*(5.+U*U*62.);
                Q.Z=ANightIsland::Height(Q.X,Q.Y)+2.+(J%4)*.54;
                if(FMath::Abs(Q.Z-P.Z)>24.)continue;
                const double A=6.28*U+.3*J;
                const V L=V(FMath::Cos(A),FMath::Sin(A),0.)*(5.+2.*T),R=(Up^L)*.61;
                const C Petal=Dye(J%3?0xff8bb3:0xffdae3,.08f);
                Face(Q-L,Q-R,Q+L+Up*(1.4+.7*FMath::Sin(Clock+J)),Q+R,Petal,Cream);
            }
        }
    }

    void Visit(const FSight& View,const ANightIsland& Island,double Time)
    {
        const auto& A=Island.Architecture;
        const auto Cell=FNightArchitecture::LampCell(Eye);
        for(int Y=-4;Y<=4;++Y)for(int X=-4;X<=4;++X)
        {
            const auto* Indices=A.TrimCells.Find(Cell+FIntPoint(X,Y));
            if(!Indices)continue;
            for(int Index:*Indices)
            {
                const auto& Piece=A.Trim[Index];
                const V Delta=Piece.Pin-Eye;
                if((Delta|View.Look)<-200. || Delta.SizeSquared()>FMath::Square(3960.) || !A.IsLive(Piece.Panel))continue;
                House(Piece,Time,Island.LightRig.Wind,Island.LightRig.Evening);
            }
        }
    }
};
