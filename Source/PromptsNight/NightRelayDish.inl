// Relay dish art. Included by NightHunt.inl in place of the original RelayDish.
// Coordinates are local to the island root, in centimetres.
namespace NightRelayDish
{
using FVec=FVector;
using FPts=TArray<FVector2D>;
using FPath=TArray<FVector>;
using FSkin=TArray<TArray<FVector>>;
using FInk=Reef::FPaint;

const double RPi=3.14159265358979323846;
const double RTau=6.28318530717958647692;
const double DishRad=1194.0;
const double DishDeep=450.0;
const double DishK=DishDeep/(DishRad*DishRad);
const double ShellT=24.0;
const int32 RibCount=12;

inline double Mn(double L,double R){return L<R?L:R;}
inline double Mx(double L,double R){return L>R?L:R;}
inline double Sat(double X){return X<0?0:(X>1?1:X);}
inline double Mix(double L,double R,double T){return L+(R-L)*T;}
inline double Sn(double X){return FMath::Sin(X);}
inline double Cs(double X){return FMath::Cos(X);}
inline FVector2D P2(double X,double Y){return FVector2D(X,Y);}
inline double Sag(double Rad){return DishK*Rad*Rad;}

inline FInk Shade(const FInk& Src,float Gain,float InRough,float InMetal)
{
    return FInk(FLinearColor(Src.Color.R*Gain,Src.Color.G*Gain,Src.Color.B*Gain,Src.Color.A),InRough,InMetal);
}

struct FRelayFrame
{
    FVec O,X,Y,Z;
    FRelayFrame():O(0,0,0),X(1,0,0),Y(0,1,0),Z(0,0,1){}
    FRelayFrame(const FVec& InO,const FVec& InX,const FVec& InY,const FVec& InZ):O(InO),X(InX),Y(InY),Z(InZ){}
    FVec Pt(double A,double B,double C)const{return O+X*A+Y*B+Z*C;}
    FVec Dr(double A,double B,double C)const{return X*A+Y*B+Z*C;}
    FRelayFrame Moved(double A,double B,double C)const{return FRelayFrame(Pt(A,B,C),X,Y,Z);}
};

// A frame whose Z runs along Dir.
inline FRelayFrame Along(const FVec& Org,const FVec& Dir,const FVec& Ref)
{
    const FVec Fz=Dir.GetSafeNormal();
    FVec Fx=(Ref-Fz*(Ref|Fz)).GetSafeNormal();
    if(Fx.SizeSquared()<.5)
    {
        const FVec Alt=FMath::Abs(Fz.Z)<.9?FVec(0,0,1):FVec(1,0,0);
        Fx=(Alt-Fz*(Alt|Fz)).GetSafeNormal();
    }
    return FRelayFrame(Org,Fx,(Fz^Fx).GetSafeNormal(),Fz);
}

inline double Area2(const FPts& Poly)
{
    double Sum=0;
    for(int32 J=0;J<Poly.Num();++J)
    {
        const FVector2D& L=Poly[J];
        const FVector2D& R=Poly[(J+1)%Poly.Num()];
        Sum+=L.X*R.Y-R.X*L.Y;
    }
    return Sum*.5;
}

inline void MakeCcw(FPts& Poly)
{
    if(Area2(Poly)>=0)return;
    for(int32 J=0,E=Poly.Num()-1;J<E;++J,--E)
    {
        const FVector2D Keep=Poly[J];Poly[J]=Poly[E];Poly[E]=Keep;
    }
}

inline FVector2D Unit2(double X,double Y)
{
    const double Len=FMath::Sqrt(X*X+Y*Y);
    return Len>1.e-9?P2(X/Len,Y/Len):P2(0,0);
}

// Outward normal of edge J of a counter-clockwise outline.
inline FVector2D EdgeOut(const FPts& Poly,int32 J)
{
    const FVector2D& L=Poly[J];
    const FVector2D& R=Poly[(J+1)%Poly.Num()];
    return Unit2(R.Y-L.Y,-(R.X-L.X));
}

inline FPts Grow(const FPts& Poly,double By)
{
    FPts Out;
    const int32 Num=Poly.Num();
    for(int32 J=0;J<Num;++J)
    {
        const FVector2D N0=EdgeOut(Poly,(J+Num-1)%Num),N1=EdgeOut(Poly,J);
        const FVector2D Bis=Unit2(N0.X+N1.X,N0.Y+N1.Y);
        const double Len=By/Mx(Bis.X*N1.X+Bis.Y*N1.Y,.45);
        Out.Add(P2(Poly[J].X+Bis.X*Len,Poly[J].Y+Bis.Y*Len));
    }
    return Out;
}

inline FPts BoxPts(double X0,double Y0,double X1,double Y1,double Cut=0)
{
    FPts Out;
    if(Cut<=0)
    {
        Out.Add(P2(X0,Y0));Out.Add(P2(X1,Y0));Out.Add(P2(X1,Y1));Out.Add(P2(X0,Y1));
        return Out;
    }
    Out.Add(P2(X0+Cut,Y0));Out.Add(P2(X1-Cut,Y0));Out.Add(P2(X1,Y0+Cut));Out.Add(P2(X1,Y1-Cut));
    Out.Add(P2(X1-Cut,Y1));Out.Add(P2(X0+Cut,Y1));Out.Add(P2(X0,Y1-Cut));Out.Add(P2(X0,Y0+Cut));
    return Out;
}

inline void AddDisc(FPts& Out,double CX,double CY,double Rad,int32 Num)
{
    for(int32 J=0;J<Num;++J)
    {
        const double Ang=RTau*J/Num;
        Out.Add(P2(CX+Rad*Cs(Ang),CY+Rad*Sn(Ang)));
    }
}

// Convex outline around a cloud of points.
inline FPts Hull(FPts In)
{
    const int32 Num=In.Num();
    for(int32 J=1;J<Num;++J)
    {
        const FVector2D Key=In[J];
        int32 E=J-1;
        while(E>=0&&(In[E].X>Key.X||(In[E].X==Key.X&&In[E].Y>Key.Y))){In[E+1]=In[E];--E;}
        In[E+1]=Key;
    }
    auto Turn=[](const FVector2D& O,const FVector2D& L,const FVector2D& R){return (L.X-O.X)*(R.Y-O.Y)-(L.Y-O.Y)*(R.X-O.X);};
    FPts Out;
    Out.SetNum(Num*2);
    int32 Cnt=0;
    for(int32 J=0;J<Num;++J)
    {
        while(Cnt>=2&&Turn(Out[Cnt-2],Out[Cnt-1],In[J])<=1.e-6)--Cnt;
        Out[Cnt++]=In[J];
    }
    const int32 Floor=Cnt+1;
    for(int32 J=Num-2;J>=0;--J)
    {
        while(Cnt>=Floor&&Turn(Out[Cnt-2],Out[Cnt-1],In[J])<=1.e-6)--Cnt;
        Out[Cnt++]=In[J];
    }
    Out.SetNum(Cnt-1);
    return Out;
}

struct FRelayArt
{
    Reef::FReefMesh Geo;
    FInk Ivory,IvoryB,Iron,Steel,Chrome,Dark,Trim,TrimB,Lamp,Glow;
    FRelayFrame DishF,MountF,BaseF,MastF;
    FQuat DishQ;
    double ElC=0,ElS=0;      // vertical and horizontal parts of the dish axis
    double PivF=0,PivU=0;    // elevation pivot in the mount frame

    FRelayArt(const FVec& Hub,const FVec& Foot,const FVec& Post,bool bWest)
        :Ivory(0xf4ead0,.58f),IvoryB(0xe8dcc0,.62f),Iron(0x28334d,.55f,.15f),Steel(0x46536f,.42f,.45f),
         Chrome(0xa9b0bf,.34f,.6f),Dark(0x151b2b,.7f),Trim(bWest?0xee663e:0x269caf,.5f),
         TrimB(bWest?0xee663e:0x269caf,.5f),Lamp(0x9af7ff,.3f,0,2),Glow(0x9af7ff,.3f,0,1.4f),DishQ(FQuat::Identity)
    {
        TrimB=Shade(Trim,.62f,.55f,0.f);
        const FVec Up(0,0,1);
        const FVec Axis=FVec(-.75,-.32,.68).GetSafeNormal();
        DishQ=FQuat::FindBetweenNormals(FVec::UpVector,Axis);
        const FVec Fwd=FVec(Axis.X,Axis.Y,0).GetSafeNormal();
        const FVec Side=(Up^Fwd).GetSafeNormal();
        const FVec Lift=(Axis^Side).GetSafeNormal();
        ElC=Axis.Z;
        ElS=(Axis|Fwd);
        DishF=FRelayFrame(Hub,Side,Lift,Axis);
        MountF=FRelayFrame(Hub,Fwd,Side,Up);
        BaseF=FRelayFrame(Foot,FVec(1,0,0),FVec(0,1,0),Up);
        MastF=FRelayFrame(Post,FVec(1,0,0),FVec(0,1,0),Up);
        PivF=-50;PivU=-270;
    }

    // ---------- kernel ----------
    int32 Vt(const FVec& Pos,const FVec& Nrm,const FInk& Ink)
    {
        Geo.Vertex(Pos,Nrm,Ink);
        return Geo.P.Num()-1;
    }
    // Reef front faces wind clockwise, so the index order opposes the normal.
    void Tri(int32 I0,int32 I1,int32 I2)
    {
        const FVec G=(Geo.P[I1]-Geo.P[I0])^(Geo.P[I2]-Geo.P[I0]);
        if(G.SizeSquared()<1.e-4)return;
        if((G|(Geo.N[I0]+Geo.N[I1]+Geo.N[I2]))<0)Geo.Tri(I0,I1,I2);
        else Geo.Tri(I0,I2,I1);
    }
    void Tri4(int32 I0,int32 I1,int32 I2,int32 I3){Tri(I0,I1,I2);Tri(I0,I2,I3);}
    void Face(const FVec& A,const FVec& B,const FVec& C,const FVec& D,const FVec& Hint,const FInk& Ink)
    {
        FVec Nrm=((C-A)^(D-B)).GetSafeNormal();
        if(Nrm.SizeSquared()<.5)return;
        if((Nrm|Hint)<0)Nrm=Nrm*-1.0;
        Tri4(Vt(A,Nrm,Ink),Vt(B,Nrm,Ink),Vt(C,Nrm,Ink),Vt(D,Nrm,Ink));
    }
    void Fan(const FPath& Loop,const FVec& Nrm,const FInk& Ink)
    {
        FVec Mid(0,0,0);
        for(const FVec& Pos:Loop)Mid+=Pos;
        Mid=Mid*(1.0/Loop.Num());
        const int32 C0=Vt(Mid,Nrm,Ink);
        const int32 First=Geo.P.Num();
        for(const FVec& Pos:Loop)Vt(Pos,Nrm,Ink);
        for(int32 J=0;J<Loop.Num();++J)Tri(C0,First+J,First+(J+1)%Loop.Num());
    }

    // Skin across a stack of convex loops with equal counts.
    void Loft(const FSkin& Rings,const FInk& Ink,bool bCapA=true,bool bCapB=true,double Soft=.75)
    {
        const int32 NR=Rings.Num(),NV=Rings[0].Num();
        FPath Mids;
        for(const FPath& Loop:Rings)
        {
            FVec Mid(0,0,0);
            for(const FVec& Pos:Loop)Mid+=Pos;
            Mids.Add(Mid*(1.0/NV));
        }
        FPath FN;
        FN.SetNum((NR-1)*NV);
        double Vote=0;
        for(int32 J=0;J<NR-1;++J)for(int32 E=0;E<NV;++E)
        {
            const int32 E1=(E+1)%NV;
            const FVec& A=Rings[J][E];const FVec& B=Rings[J][E1];
            const FVec& C=Rings[J+1][E1];const FVec& D=Rings[J+1][E];
            const FVec G=(C-A)^(D-B);
            FN[J*NV+E]=G.GetSafeNormal();
            Vote+=G|((A+C)*.5-(Mids[J]+Mids[J+1])*.5);
        }
        const double Flip=Vote<0?-1.0:1.0;
        for(FVec& Nrm:FN)Nrm=Nrm*Flip;
        for(int32 J=0;J<NR-1;++J)for(int32 E=0;E<NV;++E)
        {
            const FVec Own=FN[J*NV+E];
            if(Own.SizeSquared()<.5)continue;
            int32 Id[4];
            for(int32 Q=0;Q<4;++Q)
            {
                const int32 RJ=J+(Q>=2?1:0);
                const int32 RE=(E+((Q==1||Q==2)?1:0))%NV;
                FVec Sum(0,0,0);
                for(int32 BJ=RJ-1;BJ<=RJ;++BJ)
                {
                    if(BJ<0||BJ>=NR-1)continue;
                    for(int32 BE=RE-1;BE<=RE;++BE)
                    {
                        const FVec& Other=FN[BJ*NV+(BE+NV)%NV];
                        if((Other|Own)>Soft)Sum+=Other;
                    }
                }
                Sum+=Own*.01;
                Id[Q]=Vt(Rings[RJ][RE],Sum.GetSafeNormal(),Ink);
            }
            Tri4(Id[0],Id[1],Id[2],Id[3]);
        }
        auto CapN=[&](const FPath& Loop)
        {
            FVec Nrm(0,0,0);
            for(int32 E=0;E<NV;++E)
            {
                const FVec A=Loop[E]-Loop[0],B=Loop[(E+1)%NV]-Loop[0];
                Nrm+=A^B;
            }
            return (Nrm*Flip).GetSafeNormal();
        };
        if(bCapA)Fan(Rings[0],CapN(Rings[0])*-1.0,Ink);
        if(bCapB)Fan(Rings[NR-1],CapN(Rings[NR-1]),Ink);
    }

    // Convex outline in the frame XY plane, pushed along Z.
    void Prism(const FRelayFrame& Fr,FPts Poly,double W0,double W1,double Bev,const FInk& Ink,double Soft=.75)
    {
        MakeCcw(Poly);
        auto Ring=[&](const FPts& Src,double W)
        {
            FPath Loop;
            for(const FVector2D& Q:Src)Loop.Add(Fr.Pt(Q.X,Q.Y,W));
            return Loop;
        };
        FSkin Rings;
        if(Bev>0)
        {
            const FPts In=Grow(Poly,-Bev);
            Rings.Add(Ring(In,W0));Rings.Add(Ring(Poly,W0+Bev));
            Rings.Add(Ring(Poly,W1-Bev));Rings.Add(Ring(In,W1));
        }
        else{Rings.Add(Ring(Poly,W0));Rings.Add(Ring(Poly,W1));}
        Loft(Rings,Ink,true,true,Soft);
    }

    // Convex section carried along a path. Section X follows Ref.
    void Sweep(const FPath& Path,const FPts& Sec,const FVec& Ref,const FInk& Ink,bool bCaps=true,double Soft=.75)
    {
        const int32 NP=Path.Num();
        FSkin Rings;
        for(int32 J=0;J<NP;++J)
        {
            const FVec Ta=(Path[J>0?J:1]-Path[J>0?J-1:0]).GetSafeNormal();
            const FVec Tb=(Path[J<NP-1?J+1:NP-1]-Path[J<NP-1?J:NP-2]).GetSafeNormal();
            const FVec T=(Ta+Tb).GetSafeNormal();
            const FVec Sx=(Ref-T*(Ref|T)).GetSafeNormal();
            const FVec Sy=(T^Sx).GetSafeNormal();
            const double Miter=1.0/Mx(T|Tb,.6);
            FVec Bend=Tb-Ta;
            Bend=(Bend-T*(Bend|T)).GetSafeNormal();
            FPath Loop;
            for(const FVector2D& Q:Sec)
            {
                FVec Off=Sx*Q.X+Sy*Q.Y;
                Off+=Bend*((Off|Bend)*(Miter-1));
                Loop.Add(Path[J]+Off);
            }
            Rings.Add(Loop);
        }
        Loft(Rings,Ink,bCaps,bCaps,Soft);
    }

    // Eight corners: one loop of four, then the matching loop.
    void Hexa(const FVec& A,const FVec& B,const FVec& C,const FVec& D,const FVec& E,const FVec& F,const FVec& G,const FVec& H,const FInk& Ink)
    {
        const FVec Mid=(A+B+C+D+E+F+G+H)*.125;
        auto Side4=[&](const FVec& P0,const FVec& P1,const FVec& P2,const FVec& P3){Face(P0,P1,P2,P3,(P0+P2)*.5-Mid,Ink);};
        Side4(A,B,C,D);Side4(E,F,G,H);Side4(A,B,F,E);Side4(B,C,G,F);Side4(C,D,H,G);Side4(D,A,E,H);
    }
    void Block(const FRelayFrame& Fr,double X0,double X1,double Y0,double Y1,double Z0,double Z1,const FInk& Ink)
    {
        Hexa(Fr.Pt(X0,Y0,Z0),Fr.Pt(X1,Y0,Z0),Fr.Pt(X1,Y1,Z0),Fr.Pt(X0,Y1,Z0),
             Fr.Pt(X0,Y0,Z1),Fr.Pt(X1,Y0,Z1),Fr.Pt(X1,Y1,Z1),Fr.Pt(X0,Y1,Z1),Ink);
    }
    // Chamfered upright block.
    void Slab(const FRelayFrame& Fr,double X0,double X1,double Y0,double Y1,double Z0,double Z1,double Cut,double Bev,const FInk& Ink)
    {
        Prism(Fr,BoxPts(X0,Y0,X1,Y1,Cut),Z0,Z1,Bev,Ink,.8);
    }

    // Surface of revolution about frame Z. Profile is (radius,height), counter-clockwise.
    void Spin(const FRelayFrame& Fr,FPts Prof,int32 Segs,const FInk& Ink,bool bLoop=false,double Ang0=0,double Ang1=RTau,double Soft=.72)
    {
        const int32 Num=Prof.Num();
        const bool bArc=Ang1-Ang0<RTau-1.e-6;
        if(bLoop||(Prof[0].X<1.e-6&&Prof[Num-1].X<1.e-6))MakeCcw(Prof);
        const int32 NS=bLoop?Num:Num-1;
        FPts SN;
        for(int32 J=0;J<NS;++J)
        {
            const FVector2D& L=Prof[J];const FVector2D& R=Prof[(J+1)%Num];
            SN.Add(Unit2(R.Y-L.Y,-(R.X-L.X)));
        }
        auto NrmAt=[&](int32 J,int32 Other)
        {
            if(!bLoop&&(Other<0||Other>=NS))return SN[J];
            const FVector2D& O2=SN[(Other+NS)%NS];
            if(O2.X*SN[J].X+O2.Y*SN[J].Y>Soft)return Unit2(O2.X+SN[J].X,O2.Y+SN[J].Y);
            return SN[J];
        };
        for(int32 J=0;J<NS;++J)
        {
            const FVector2D Ends[2]={Prof[J],Prof[(J+1)%Num]};
            const FVector2D Ens[2]={NrmAt(J,J-1),NrmAt(J,J+1)};
            const int32 First=Geo.P.Num();
            for(int32 E=0;E<=Segs;++E)
            {
                const double Ang=Mix(Ang0,Ang1,double(E)/Segs),Ca=Cs(Ang),Sa=Sn(Ang);
                for(int32 W=0;W<2;++W)
                    Vt(Fr.Pt(Ends[W].X*Ca,Ends[W].X*Sa,Ends[W].Y),Fr.Dr(Ens[W].X*Ca,Ens[W].X*Sa,Ens[W].Y).GetSafeNormal(),Ink);
            }
            for(int32 E=0;E<Segs;++E)
            {
                const int32 K0=First+E*2;
                Tri4(K0,K0+2,K0+3,K0+1);
            }
        }
        if(bLoop&&bArc)
        {
            for(int32 W=0;W<2;++W)
            {
                const double Ang=W?Ang1:Ang0,Ca=Cs(Ang),Sa=Sn(Ang),Sg=W?1.0:-1.0;
                FPath Loop;
                for(const FVector2D& Q:Prof)Loop.Add(Fr.Pt(Q.X*Ca,Q.X*Sa,Q.Y));
                Fan(Loop,Fr.Dr(-Sa*Sg,Ca*Sg,0),Ink);
            }
        }
    }
    // Chamfered solid cylinder along frame Z.
    void Can(const FRelayFrame& Fr,double Rad,double Z0,double Z1,double Bev,int32 Segs,const FInk& Ink)
    {
        FPts Prof;
        Prof.Add(P2(0,Z0));
        if(Bev>0){Prof.Add(P2(Rad-Bev,Z0));Prof.Add(P2(Rad,Z0+Bev));Prof.Add(P2(Rad,Z1-Bev));Prof.Add(P2(Rad-Bev,Z1));}
        else{Prof.Add(P2(Rad,Z0));Prof.Add(P2(Rad,Z1));}
        Prof.Add(P2(0,Z1));
        Spin(Fr,Prof,Segs,Ink);
    }
    // Bolt head rising from frame Z=0; its foot is left open and buried.
    void Stud(const FRelayFrame& Fr,double Rad,double Tall,const FInk& Ink,int32 Segs=6)
    {
        FPts Prof;Prof.Add(P2(Rad,-4));Prof.Add(P2(Rad*.8,Tall));Prof.Add(P2(0,Tall));
        Spin(Fr,Prof,Segs,Ink,false,0,RTau,.5);
    }
    // Closed rectangular-section ring.
    void Hoop4(const FRelayFrame& Fr,double R0,double R1,double Z0,double Z1,double Cut,int32 Segs,const FInk& Ink)
    {
        Spin(Fr,BoxPts(R0,Z0,R1,Z1,Cut),Segs,Ink,true);
    }

    template<int32 Count>
    static FPts Pf(const double (&Vals)[Count])
    {
        FPts Out;
        for(int32 J=0;J+1<Count;J+=2)Out.Add(P2(Vals[J],Vals[J+1]));
        return Out;
    }

    // ---------- dish frame helpers ----------
    static double RibAng(int32 J){return RTau*J/RibCount;}
    static bool HasStrut(int32 J){return J%4==3;}
    FVec OnDish(double Ang,double Rad,double Off)const{return DishF.Pt(Rad*Cs(Ang),Rad*Sn(Ang),Sag(Rad)+Off);}
    FVec DishUp(double Ang,double Rad)const{return DishF.Dr(-2*DishK*Rad*Cs(Ang),-2*DishK*Rad*Sn(Ang),1).GetSafeNormal();}
    // Radial frame on the dish: X outward, Y tangential, Z along the axis.
    FRelayFrame Spoke(double Ang)const
    {
        return FRelayFrame(DishF.O,DishF.Dr(Cs(Ang),Sn(Ang),0),DishF.Dr(-Sn(Ang),Cs(Ang),0),DishF.Z);
    }
    // Depth of the truss underside below the reflector surface.
    static double TrussD(double Rad){const double T=Sat((Rad-240)/900);return 146-84*T*(.45+.55*T);}

    // Smooth paraboloid band.
    void Bowl(const double* Rads,int32 NRad,int32 Segs,double Off,bool bBack,const FInk& Ink)
    {
        const int32 First=Geo.P.Num();
        for(int32 J=0;J<NRad;++J)for(int32 E=0;E<=Segs;++E)
        {
            const double Ang=RTau*(E%Segs)/Segs;
            const FVec Nrm=DishUp(Ang,Rads[J]);
            Vt(OnDish(Ang,Rads[J],Off),bBack?Nrm*-1.0:Nrm,Ink);
        }
        for(int32 J=0;J+1<NRad;++J)for(int32 E=0;E<Segs;++E)
        {
            const int32 K0=First+J*(Segs+1)+E;
            Tri4(K0,K0+1,K0+Segs+2,K0+Segs+1);
        }
    }

    // One raised reflector panel. Outline is (arc length, radius) about angle Mid.
    void Panel(double Mid,FPts Outline,double Rise,bool bFine,const FInk& Ink)
    {
        MakeCcw(Outline);
        const int32 Num=Outline.Num();
        FVector2D Cen=P2(0,0);
        for(const FVector2D& Q:Outline){Cen.X+=Q.X/Num;Cen.Y+=Q.Y/Num;}
        const FPts Top=Grow(Outline,-11);
        auto Pos=[&](const FVector2D& Q,double Off){return OnDish(Mid+Q.X/Q.Y,Q.Y,Off);};
        auto Up=[&](const FVector2D& Q){return DishUp(Mid+Q.X/Q.Y,Q.Y);};
        // Bevelled skirt, its foot buried in the backing.
        const int32 S0=Geo.P.Num();
        for(int32 J=0;J<Num;++J)
        {
            const FVector2D N0=EdgeOut(Outline,(J+Num-1)%Num),N1=EdgeOut(Outline,J);
            const FVector2D Bis=Unit2(N0.X+N1.X,N0.Y+N1.Y);
            const FVector2D& Q=Outline[J];
            const FVec Out=(Pos(P2(Q.X+Bis.X*5,Q.Y+Bis.Y*5),0)-Pos(Q,0)).GetSafeNormal();
            const FVec Nrm=(Out+Up(Q)*.8).GetSafeNormal();
            Vt(Pos(Q,-8),Nrm,Ink);
            Vt(Pos(Top[J],Rise),Nrm,Ink);
        }
        for(int32 J=0;J<Num;++J)
        {
            const int32 K0=S0+J*2,K1=S0+((J+1)%Num)*2;
            Tri4(K0,K1,K1+1,K0+1);
        }
        const int32 T0=Geo.P.Num();
        for(int32 J=0;J<Num;++J)Vt(Pos(Top[J],Rise),Up(Top[J]),Ink);
        int32 Inner=T0;
        if(bFine)
        {
            Inner=Geo.P.Num();
            for(int32 J=0;J<Num;++J)
            {
                const FVector2D Q=P2(Mix(Top[J].X,Cen.X,.5),Mix(Top[J].Y,Cen.Y,.5));
                Vt(Pos(Q,Rise),Up(Q),Ink);
            }
            for(int32 J=0;J<Num;++J)
            {
                const int32 J1=(J+1)%Num;
                Tri4(T0+J,T0+J1,Inner+J1,Inner+J);
            }
        }
        const int32 C0=Vt(Pos(Cen,Rise),Up(Cen),Ink);
        for(int32 J=0;J<Num;++J)Tri(C0,Inner+J,Inner+(J+1)%Num);
    }

    static double HalfW(double Rad){return Rad*(RPi/RibCount)-10;}

    static FPts TilePts(double R0,double R1,double Cut,int32 Across)
    {
        FPts Out;
        const double Rm=(R0+R1)*.5;
        for(int32 J=0;J<=Across;++J)Out.Add(P2(Mix(-HalfW(R0)+Cut,HalfW(R0)-Cut,double(J)/Across),R0));
        Out.Add(P2(HalfW(R0+Cut),R0+Cut));Out.Add(P2(HalfW(Rm),Rm));Out.Add(P2(HalfW(R1-Cut),R1-Cut));
        for(int32 J=0;J<=Across;++J)Out.Add(P2(Mix(HalfW(R1)-Cut,-HalfW(R1)+Cut,double(J)/Across),R1));
        Out.Add(P2(-HalfW(R1-Cut),R1-Cut));Out.Add(P2(-HalfW(Rm),Rm));Out.Add(P2(-HalfW(R0+Cut),R0+Cut));
        return Out;
    }
    // Outer petal: square shoulders sweeping into a soft point.
    static FPts PetalPts(double R0,double Rs,double R1,double Cut)
    {
        FPts Out;
        for(int32 J=0;J<=4;++J)Out.Add(P2(Mix(-HalfW(R0)+Cut,HalfW(R0)-Cut,J/4.0),R0));
        const double Arch[5][2]={{1,0},{.9,.3},{.66,.62},{.34,.86},{0,1}};
        Out.Add(P2(HalfW(R0+Cut),R0+Cut));
        Out.Add(P2(HalfW((R0+Rs)*.5),(R0+Rs)*.5));
        for(int32 J=0;J<5;++J){const double Rad=Mix(Rs,R1,Arch[J][1]);Out.Add(P2(HalfW(Rad)*Arch[J][0],Rad));}
        for(int32 J=3;J>=0;--J){const double Rad=Mix(Rs,R1,Arch[J][1]);Out.Add(P2(-HalfW(Rad)*Arch[J][0],Rad));}
        Out.Add(P2(-HalfW((R0+Rs)*.5),(R0+Rs)*.5));
        Out.Add(P2(-HalfW(R0+Cut),R0+Cut));
        return Out;
    }

    void BuildReflector()
    {
        const double Grout[]={150,340,530,720,930};
        const double Band[]={930,1050,1168};
        const double Rear[]={200,380,560,740,900,1040,1168};
        Bowl(Grout,5,48,0,false,Iron);
        Bowl(Band,3,48,0,false,Trim);
        Bowl(Rear,7,48,-ShellT,true,IvoryB);
        const FPts T1=TilePts(200,452,26,2),T2=TilePts(472,726,32,3);
        const FPts T3=PetalPts(746,925,1066,34);
        for(int32 J=0;J<RibCount;++J)
        {
            const double Mid=RibAng(J)+RPi/RibCount;
            Panel(Mid,T1,13,false,J%2?IvoryB:Ivory);
            Panel(Mid,T2,13,false,J%2?Ivory:IvoryB);
            Panel(Mid,T3,13,true,J%2?IvoryB:Ivory);
        }
        // Centre boss with a recessed signal ring.
        const double Boss[]={186,-12, 186,24, 172,38, 128,42, 120,34, 92,34, 84,46, 50,56, 0,60};
        Spin(DishF,Pf(Boss),32,Iron);
        const double Halo[]={116,30, 116,40, 96,40, 96,30};
        Spin(DishF,Pf(Halo),32,Glow);
    }

    // Rim section, laid out along the slope (P) and the surface normal (Q).
    static FVector2D RimPt(double P,double Q)
    {
        const double Rc=1166,Sl=2*DishK*Rc,Inv=1/FMath::Sqrt(1+Sl*Sl);
        return P2(Rc+(P-Q*Sl)*Inv,Sag(Rc)+(P*Sl+Q)*Inv);
    }
    static FPts RimSec(double Swell)
    {
        const FPts Raw=BoxPts(-46-Swell,-64-Swell,44+Swell,42+Swell,17+Swell*.4);
        FPts Out;
        for(const FVector2D& E:Raw)Out.Add(RimPt(E.X,E.Y));
        return Out;
    }
    FVec RimAt(double Ang,double P,double Q)const{const FVector2D E=RimPt(P,Q);return DishF.Pt(E.X*Cs(Ang),E.X*Sn(Ang),E.Y);}

    void BuildRim()
    {
        Spin(DishF,RimSec(0),72,Trim,true);
        const FPts Clamp=RimSec(7);
        for(int32 J=0;J<RibCount;++J)
        {
            const double Ang=RibAng(J),Half=HasStrut(J)?.05:.032;
            Spin(DishF,Clamp,2,Iron,true,Ang-Half,Ang+Half);
            if(HasStrut(J))continue;
            // One stout bolt head through each clamp.
            const FVec Nrm=(RimAt(Ang,0,10)-RimAt(Ang,0,0)).GetSafeNormal();
            const FVec Tan=Spoke(Ang).Y;
            Stud(Along(RimAt(Ang,0,46),Nrm,Tan),15,13,Chrome);
            Stud(Along(RimAt(Ang,0,-68),Nrm*-1.0,Tan),15,13,Chrome);
        }
    }

    // Web member in a spoke plane, between two (radius,depth) joints. Each end is
    // cut parallel to the shell so that it stays buried in the shell or chord.
    void Web(const FRelayFrame& Fr,double Ra,double Da,double Rb,double Db,double Wide,double Thick,const FInk& Ink)
    {
        const double Dr=Rb-Ra,Dd=Da-Db;
        const double Za=Sag(Ra)-Da,Zb=Sag(Rb)-Db,Dz=Zb-Za,Len=FMath::Sqrt(Dr*Dr+Dz*Dz);
        const double Foot=Mn(Thick*.5*Len/Mx(FMath::Abs(Dd),1.0),Thick*1.6);
        const double W=Wide*.5,Ma=2*DishK*Ra,Mb=2*DishK*Rb;
        Hexa(Fr.Pt(Ra-Foot,-W,Za-Ma*Foot),Fr.Pt(Ra+Foot,-W,Za+Ma*Foot),Fr.Pt(Ra+Foot,W,Za+Ma*Foot),Fr.Pt(Ra-Foot,W,Za-Ma*Foot),
             Fr.Pt(Rb-Foot,-W,Zb-Mb*Foot),Fr.Pt(Rb+Foot,-W,Zb+Mb*Foot),Fr.Pt(Rb+Foot,W,Zb+Mb*Foot),Fr.Pt(Rb-Foot,W,Zb-Mb*Foot),Ink);
    }

    void BuildTruss()
    {
        const double Nodes[]={220,455,640,815,985,1176};
        const int32 NN=6;
        const FPts Chord=BoxPts(-30,-10,30,10);
        for(int32 J=0;J<RibCount;++J)
        {
            const FRelayFrame Fr=Spoke(RibAng(J));
            FPath Path;
            for(int32 E=0;E<=8;++E)
            {
                const double Rad=Mix(Nodes[0],Nodes[NN-1],E/8.0);
                Path.Add(Fr.Pt(Rad,0,Sag(Rad)-TrussD(Rad)+10));
            }
            Sweep(Path,Chord,Fr.Y,Steel,true,.75);
            for(int32 E=0;E+1<NN;++E)
            {
                // Pratt web: every diagonal climbs outward from the lower chord to the shell.
                const double Ra=Nodes[E]+(E?8:0),Rb=E+2==NN?1150:Nodes[E+1]-8;
                Web(Fr,Ra,TrussD(Ra)-10,Rb,ShellT*.5,26,22,Steel);
            }
            for(int32 E=1;E<NN-1;++E)
            {
                if(E==1||E==3)continue; // ring girders sit on these nodes
                const double Rad=Nodes[E];
                Web(Fr,Rad,TrussD(Rad)-10,Rad,ShellT*.5,32,30,Steel);
            }
        }
        Girder(455,24,TrussD(455)+12,Steel);
        Girder(815,24,TrussD(815)+14,Trim);
    }
    void Girder(double Rad,double Half,double Dep,const FInk& Ink)
    {
        const double R0=Rad-Half,R1=Rad+Half,Lo=Sag(Rad)-Dep;
        FPts Sec;
        Sec.Add(P2(R0,Sag(R0)-8));
        Sec.Add(P2(R0,Lo+10));
        Sec.Add(P2(R0+10,Lo));
        Sec.Add(P2(R1-10,Lo));
        Sec.Add(P2(R1,Lo+10));
        Sec.Add(P2(R1,Sag(R1)-8));
        Spin(DishF,Sec,48,Ink); // open side lies inside the shell
    }

    // ---------- elevation mount ----------
    // (lift,axial) on the dish to (forward,up) on the mount.
    FVector2D ToMount(double L,double A)const{return P2(-ElC*L+ElS*A,ElS*L+ElC*A);}
    // Frames for plates seen from the side: outline in (forward,up), thickness along the pivot.
    FRelayFrame SideF()const{return FRelayFrame(MountF.O,MountF.X,MountF.Z,MountF.Y);}
    // Frame on the pivot axis; Z runs outboard on the given hand.
    FRelayFrame PivAx(double Hand)const{return FRelayFrame(MountF.Pt(PivF,0,PivU),MountF.X,MountF.Z,MountF.Y*Hand);}
    double YokeU()const{return PivU-206;}

    void BuildCradle()
    {
        // Hub drum swallowing the truss roots.
        const double Drum[]={0,-152, 212,-152, 232,-142, 238,-124, 238,6, 120,-6, 0,-12};
        Spin(DishF,Pf(Drum),32,Iron);
        // Twin cheeks carry the drum down to the pivot.
        FPts Cloud;
        AddDisc(Cloud,PivF,PivU,66,16);
        const FVector2D K1=ToMount(-86,-90),K2=ToMount(86,-90);
        AddDisc(Cloud,K1.X,K1.Y,28,8);AddDisc(Cloud,K2.X,K2.Y,28,8);
        const FPts Cheek=Hull(Cloud);
        const double Boss[]={50,198, 50,212, 44,218, 0,218};
        for(int32 Hand=-1;Hand<=1;Hand+=2)
        {
            const double S0=Hand>0?158:-204;
            Prism(SideF(),Cheek,S0,S0+46,7,Steel);
            Spin(PivAx(Hand),Pf(Boss),16,Iron);
        }
        // Axle.
        Can(PivAx(1),34,-262,262,0,14,Chrome);

        // Toothed elevation quadrant on the centre plane.
        const double G0=RPi*1.08,G1=RPi*1.72,Gr=112;
        const FRelayFrame Gf=PivAx(1);
        Spin(Gf,BoxPts(Gr-34,-17,Gr,17,5),10,Ivory,true,G0,G1);
        const int32 Teeth=8;
        for(int32 J=0;J<Teeth;++J)
        {
            const double Ang=Mix(G0+.06,G1-.06,J/double(Teeth-1)),Ca=Cs(Ang),Sa=Sn(Ang);
            auto Tp=[&](double Rad,double Off,double W){return Gf.Pt(Rad*Ca-Off*Sa,Rad*Sa+Off*Ca,W);};
            Hexa(Tp(Gr-4,-10,-13),Tp(Gr-4,10,-13),Tp(Gr+15,6,-13),Tp(Gr+15,-6,-13),
                 Tp(Gr-4,-10,13),Tp(Gr-4,10,13),Tp(Gr+15,6,13),Tp(Gr+15,-6,13),Ivory);
        }
        // Solid web tying the quadrant back into the drum.
        FPts Hanger;AddDisc(Hanger,PivF,PivU,46,12);
        for(int32 J=0;J<=6;++J)
        {
            const double Ang=Mix(G0+.04,G1-.04,J/6.0);
            Hanger.Add(P2(PivF+(Gr-16)*Cs(Ang),PivU+(Gr-16)*Sn(Ang)));
        }
        const FVector2D H1=ToMount(-120,-112),H2=ToMount(60,-112);
        AddDisc(Hanger,H1.X,H1.Y,22,8);AddDisc(Hanger,H2.X,H2.Y,22,8);
        Prism(SideF(),Hull(Hanger),-11,11,0,Steel);
    }

    void BuildYoke()
    {
        const double Low=YokeU(),BendR=112,ArmS=300;
        // One continuous U from bearing to bearing.
        FPath Path;
        Path.Add(MountF.Pt(PivF,-ArmS,PivU+10));
        for(int32 E=0;E<=5;++E)
        {
            const double Ang=RPi*.5*E/5;
            Path.Add(MountF.Pt(PivF,-(ArmS-BendR)-BendR*Cs(Ang),Low+BendR-BendR*Sn(Ang)));
        }
        for(int32 E=5;E>=0;--E)
        {
            const double Ang=RPi*.5*E/5;
            Path.Add(MountF.Pt(PivF,(ArmS-BendR)+BendR*Cs(Ang),Low+BendR-BendR*Sn(Ang)));
        }
        Path.Add(MountF.Pt(PivF,ArmS,PivU+10));
        Sweep(Path,BoxPts(-58,-40,58,40,14),MountF.X,Iron,true,.8);

        for(int32 Hand=-1;Hand<=1;Hand+=2)
        {
            const FRelayFrame Ax=PivAx(Hand);
            const double House[]={0,250, 62,250, 78,264, 78,340, 70,350, 0,350};
            Spin(Ax,Pf(House),24,Iron);
            const double RingP[]={60,346, 60,360, 54,365, 0,365};
            Spin(Ax,Pf(RingP),24,Trim);
            const double Cap[]={38,362, 38,370, 28,378, 0,380};
            Spin(Ax,Pf(Cap),16,Ivory);
        }

        // Drive housing on the crossbar, closed over the quadrant teeth.
        FPts Drive;
        Drive.Add(P2(PivF-50,Low+20));Drive.Add(P2(PivF+50,Low+20));
        Drive.Add(P2(PivF+36,PivU-100));Drive.Add(P2(PivF-36,PivU-100));
        Prism(SideF(),Drive,-30,30,6,Steel,.8);
        Can(FRelayFrame(MountF.Pt(PivF,0,PivU-146),MountF.X,MountF.Z,MountF.Y),24,-44,44,5,12,Trim);

        // Saddle and azimuth turntable.
        const double Sad=Low-40,TableZ=Sad-34;
        // Tapered saddle spreading the crossbar load onto the turntable.
        {
            FSkin Rings;
            const FPts Lo=BoxPts(-92,-92,92,92,40),Hi=BoxPts(PivF-70,-150,PivF+74,150,24);
            const FPts* Src[3]={&Lo,&Hi,&Hi};
            const double Zs[3]={TableZ-6,Sad-6,Sad+16};
            for(int32 J=0;J<3;++J)
            {
                FPath Loop;
                for(const FVector2D& Q:*Src[J])Loop.Add(MountF.Pt(Q.X,Q.Y,Zs[J]));
                Rings.Add(Loop);
            }
            Loft(Rings,Steel,true,true,.8);
        }
        FPts Table;
        Table.Add(P2(0,TableZ-58));Table.Add(P2(96,TableZ-58));Table.Add(P2(136,TableZ-30));
        Table.Add(P2(136,TableZ-8));Table.Add(P2(128,TableZ+2));Table.Add(P2(0,TableZ+2));
        Spin(MountF,Table,28,Iron);
        FPts Belt;Belt.Add(P2(130,TableZ-27));Belt.Add(P2(143,TableZ-27));Belt.Add(P2(143,TableZ-11));Belt.Add(P2(130,TableZ-11));
        Spin(MountF,Belt,28,Trim);
    }
    double TableLow()const{return YokeU()-40-34-58;}

    // ---------- column and pedestal ----------
    static double ColR(double Z){return Mix(86.0,70.0,Sat((Z-170)/700));}
    FRelayFrame Around(const FRelayFrame& Fr,double Ang)const
    {
        return FRelayFrame(Fr.O,Fr.Dr(Cs(Ang),Sn(Ang),0),Fr.Dr(-Sn(Ang),Cs(Ang),0),Fr.Z);
    }
    // Tapered strip lying on the column.
    void ColStrip(double Ang,double Z0,double Z1,double W0,double W1,double Proud,const FInk& Ink)
    {
        const FRelayFrame Fr=Around(BaseF,Ang);
        const double R0=ColR(Z0),R1=ColR(Z1);
        Hexa(Fr.Pt(R0-14,-W0,Z0),Fr.Pt(R0+Proud,-W0*.8,Z0),Fr.Pt(R0+Proud,W0*.8,Z0),Fr.Pt(R0-14,W0,Z0),
             Fr.Pt(R1-14,-W1,Z1),Fr.Pt(R1+Proud,-W1*.8,Z1),Fr.Pt(R1+Proud,W1*.8,Z1),Fr.Pt(R1-14,W1,Z1),Ink);
    }
    void ColBand(double Z0,double Z1,double Proud,const FInk& Ink)
    {
        const double R0=ColR(Z0),R1=ColR(Z1),Ch=Mn(6,(Z1-Z0)*.3);
        FPts Sec;Sec.Add(P2(R0-8,Z0));Sec.Add(P2(R0+Proud-Ch,Z0));Sec.Add(P2(R0+Proud,Z0+Ch));
        Sec.Add(P2(R1+Proud,Z1-Ch));Sec.Add(P2(R1+Proud-Ch,Z1));Sec.Add(P2(R1-8,Z1));
        Spin(BaseF,Sec,20,Ink);
    }

    void BuildColumn()
    {
        const double Top=1510+TableLow();
        FPts Shaft;
        Shaft.Add(P2(0,130));Shaft.Add(P2(104,130));Shaft.Add(P2(104,158));
        Shaft.Add(P2(ColR(176),176));Shaft.Add(P2(ColR(870),870));Shaft.Add(P2(ColR(870),Top+12));Shaft.Add(P2(0,Top+12));
        Spin(BaseF,Shaft,20,Iron);
        // Flared capital under the turntable.
        FPts Neck;Neck.Add(P2(0,Top-74));Neck.Add(P2(64,Top-74));Neck.Add(P2(80,Top-56));Neck.Add(P2(95,Top-8));Neck.Add(P2(95,Top+8));Neck.Add(P2(0,Top+8));
        Spin(BaseF,Neck,20,Steel);

        const double Girt=392;
        for(int32 J=0;J<4;++J)
        {
            const double Ang=RPi*.5*J;
            ColStrip(Ang,Girt+10,Top-96,27,22,7,Ivory);
            if(J!=2)ColStrip(Ang,170,Girt,29,27,7,Ivory);
            // Buttress on each diagonal, bolted down through a shoe plate.
            const FRelayFrame Fr=Around(BaseF,Ang+RPi*.25);
            const FRelayFrame Up(Fr.O,Fr.X,Fr.Z,Fr.Y);
            FPts Fin;
            Fin.Add(P2(60,140));Fin.Add(P2(146,140));Fin.Add(P2(146,166));Fin.Add(P2(76,376));Fin.Add(P2(60,376));
            Prism(Up,Fin,-10,10,0,Ivory,.8);
            Slab(Fr,96,152,-30,30,138,154,8,0,Steel);
            for(int32 Sd=-1;Sd<=1;Sd+=2)Stud(Fr.Moved(132,Sd*20,154),7,9,Chrome);
        }
        ColBand(Girt-8,Girt+22,13,Trim);
        ColBand(Top-112,Top-84,12,Trim);
        // Louvred service hatch on the approach side of the column.
        const FRelayFrame Hatch=Around(BaseF,RPi);
        const double Face0=ColR(240)+6;
        Block(Hatch,ColR(340)-16,Face0,-31,31,232,346,Iron);
        Louvre(FRelayFrame(Hatch.Pt(Face0,0,289),Hatch.Y,Hatch.Z,Hatch.X),21,46,5);
    }

    // Framed louvre on a wall. Frame X across, Y up, Z out of the wall.
    void Louvre(const FRelayFrame& Fr,double Hw,double Hh,int32 Slats)
    {
        Prism(Fr,BoxPts(-Hw-7,-Hh-7,Hw+7,Hh+7,5),-6,4,0,Ivory,.8);
        Block(Fr,-Hw,Hw,-Hh,Hh,0,5.5,Dark);
        const double Pitch=2*Hh/Slats;
        for(int32 J=0;J<Slats;++J)
        {
            const double Y0=-Hh+Pitch*J+Pitch*.16,Y1=Y0+Pitch*.66,X0=Hw-1.5;
            Hexa(Fr.Pt(-X0,Y0,5),Fr.Pt(X0,Y0,5),Fr.Pt(X0,Y0,10),Fr.Pt(-X0,Y0,10),
                 Fr.Pt(-X0,Y1,5),Fr.Pt(X0,Y1,5),Fr.Pt(X0,Y1,6.5),Fr.Pt(-X0,Y1,6.5),Ivory);
        }
    }
    // Wall frame on box face Hand (0:+X,1:+Y,2:-X,3:-Y) at distance Dist, centred Off across and Zc up.
    static FRelayFrame Wall(const FRelayFrame& Fr,int32 Hand,double Dist,double Off,double Zc)
    {
        const double Ang=RPi*.5*Hand;
        const FVec Out=Fr.Dr(Cs(Ang),Sn(Ang),0),Across=Fr.Dr(-Sn(Ang),Cs(Ang),0);
        return FRelayFrame(Fr.O+Out*Dist+Across*Off+Fr.Z*Zc,Across,Fr.Z,Out);
    }

    void BuildPedestal()
    {
        // Fills the collision box: 276 x 254, lid at 143.
        Slab(BaseF,-138,138,-127,127,-170,26,14,5,Dark);
        Slab(BaseF,-128,128,-117,117,20,126,10,0,Iron);
        for(int32 Sx=-1;Sx<=1;Sx+=2)for(int32 Sy=-1;Sy<=1;Sy+=2)
        {
            const double Cx=Sx*122,Cy=Sy*111;
            Slab(BaseF,Cx-15,Cx+15,Cy-15,Cy+15,22,126,5,0,Steel);
        }
        Slab(BaseF,-141,141,-130,130,121,144,16,5,Trim);
        // Twin louvred doors front and back, single vents on the flanks.
        for(int32 Hand=0;Hand<4;Hand+=2)for(int32 Sd=-1;Sd<=1;Sd+=2)
            Louvre(Wall(BaseF,Hand,128,Sd*50,74),30,34,4);
        for(int32 Hand=1;Hand<4;Hand+=2)
        {
            Louvre(Wall(BaseF,Hand,117,-34,74),44,30,4);
            const FRelayFrame Wf=Wall(BaseF,Hand,117,62,74);
            Prism(Wf,BoxPts(-24,-32,24,32,5),-4,8,2,Steel,.8);
            Block(Wf,-14,14,8,20,6,10,Trim);
            Stud(Wf.Moved(0,-12,8),8,3,Chrome,8);
        }
    }

    // ---------- control cabinet and mast ----------
    void BuildCabinet()
    {
        const FRelayFrame& Mf=MastF;
        // Fills the collision box: 206 x 260, roof near 186.
        Slab(Mf,-103,103,-130,130,-170,20,10,4,Dark);
        Slab(Mf,-70,94,-121,121,16,172,8,0,Iron);
        Slab(Mf,-112,112,-139,139,168,186,14,5,Trim);
        Slab(Mf,-98,98,-125,125,184,192,12,3,TrimB);

        // Door bay on the approach face.
        Slab(Mf,-95,-60,-123,6,18,170,4,0,Iron);
        for(int32 J=0;J<2;++J)
        {
            const double Yc=-88+J*60;
            const FRelayFrame Wf(Mf.Pt(-95,Yc,94),Mf.Y,Mf.Z,Mf.X*-1.0);
            Prism(Wf,BoxPts(-28,-62,28,62,4),-4,4,1.5,Ivory,.8);
            for(int32 E=0;E<5;++E)
            {
                const double Y0=E<3?22+E*11:-52+(E-3)*11;
                Block(Wf,-16,16,Y0,Y0+6,2,5.5,Dark);
            }
            const double Hx=J?-20:20;
            Block(Wf,Hx-2.5,Hx+2.5,-18,8,2,9,Steel);
        }

        // Recessed operator console.
        Slab(Mf,-102,-60,4,20,18,170,3,0,Steel);
        Slab(Mf,-102,-60,106,123,18,170,3,0,Steel);
        Block(Mf,-101,-60,18,108,154,170,Steel);
        Block(Mf,-99,-60,18,108,18,74,Iron);
        Block(Mf,-72,-66,18,108,72,156,Dark);
        // Sloped desk.
        Hexa(Mf.Pt(-68,19,72),Mf.Pt(-68,107,72),Mf.Pt(-68,107,98),Mf.Pt(-68,19,98),
             Mf.Pt(-100,19,72),Mf.Pt(-100,107,72),Mf.Pt(-100,107,84),Mf.Pt(-100,19,84),Steel);
        const FVec OutX=Mf.X*-1.0;
        // Round scope.
        const FRelayFrame Sc=Along(Mf.Pt(-72,50,126),OutX,Mf.Z);
        const double Bezel[]={23,-2, 23,7, 19,10, 0,10};
        Spin(Sc,Pf(Bezel),16,Chrome);
        const double Screen[]={16,8, 16,11, 9,13, 0,13.5};
        Spin(Sc,Pf(Screen),16,Glow);
        // Three chunky knobs beside it.
        for(int32 J=0;J<3;++J)
        {
            const FRelayFrame Kn=Along(Mf.Pt(-72,90,143-J*16),OutX,Mf.Z);
            Stud(Kn,6.5,8,J==1?Trim:Ivory,8);
        }
        // Two levers on the desk.
        for(int32 J=0;J<2;++J)
        {
            const double Yc=40+J*26;
            Block(Mf,-90,-78,Yc-6,Yc+6,86,97,Dark);
            Geo.Rod(Mf.Pt(-84,Yc,95),Mf.Pt(-90,Yc,113),2.6,Chrome,6);
            Geo.Globe(Mf.Pt(-90,Yc,114),FVec(5,5,5),J?Trim:Ivory,8);
        }
        Block(Mf,-92,-78,80,100,86,97,Trim);

        // Cooling louvres on the other three faces.
        Louvre(Wall(Mf,1,121,-16,96),46,40,5);
        Louvre(Wall(Mf,3,121,16,96),46,40,5);
        Louvre(Wall(Mf,0,94,0,96),70,44,5);
    }

    void BuildMast()
    {
        const FRelayFrame& Mf=MastF;
        const double Sock[]={0,188, 34,188, 34,197, 22,204, 17,218, 0,218};
        Spin(Mf,Pf(Sock),16,Iron);
        // Six alternating bands and crossbars on the original 79 cm pitch.
        for(int32 J=0;J<6;++J)
        {
            const double Z0=J?195.0+J*79:210.0,Z1=195.0+(J+1)*79,Zc=230.0+J*79;
            Geo.Lathe(Mf.O,Z0,Z1,13,13,J%2?Trim:Ivory,12);
            Geo.Rod(Mf.Pt(0,-74,Zc),Mf.Pt(0,74,Zc),6,Iron,8);
            Geo.Drum(Mf.Pt(0,0,Zc),16.5,18,Iron,8);
        }
        const double Cup[]={0,664, 15,664, 21,676, 21,682, 0,682};
        Spin(Mf,Pf(Cup),12,Iron);
        Geo.Globe(Mf.Pt(0,0,694),FVec(15,15,17),Lamp,12);
        const double Crown[]={0,708, 14,708, 15,713, 6,722, 0,724};
        Spin(Mf,Pf(Crown),12,Iron);
        for(int32 J=0;J<4;++J)
        {
            const double Ang=RPi*.5*J+RPi*.25,Ca=Cs(Ang)*18,Sa=Sn(Ang)*18;
            FPath Path;
            Path.Add(Mf.Pt(Ca*.8,Sa*.8,678));Path.Add(Mf.Pt(Ca,Sa,690));Path.Add(Mf.Pt(Ca,Sa,700));Path.Add(Mf.Pt(Ca*.6,Sa*.6,712));
            Sweep(Path,BoxPts(-2.2,-2.2,2.2,2.2),FVec(-Sn(Ang),Cs(Ang),0),Iron,false,.8);
        }
    }

    // ---------- feed and beacon ----------
    void BuildFeed()
    {
        // Corrugated feed horn looking back into the bowl. The profile starts in the throat.
        const double Horn[]={0,1140, 26,1136, 74,1072, 76,1058, 100,1058, 106,1070, 98,1084,
            90,1098, 99,1102, 99,1114, 82,1120, 76,1130, 84,1133, 84,1148, 70,1154, 0,1162};
        Spin(DishF,Pf(Horn),18,Steel);
        // Lens deep in the throat.
        const double Lens[]={0,1118, 44,1124};
        Spin(DishF,Pf(Lens),12,Glow);
        // Collar that gathers the three struts.
        const double Collar[]={0,1144, 86,1144, 92,1152, 92,1234, 82,1244, 0,1244};
        Spin(DishF,Pf(Collar),20,Iron);
        // Cup, glass and crown of the beacon.
        const double Cup[]={0,1238, 72,1238, 90,1254, 90,1268, 0,1268};
        Spin(DishF,Pf(Cup),20,Trim);
        const double Gz=1310,Gr=84;
        Geo.Globe(DishF.Pt(0,0,Gz),FVec(Gr,Gr,Gr),Lamp,16,DishQ);
        const double Crown[]={0,1376, 40,1376, 42,1392, 30,1406, 12,1412, 0,1424};
        Spin(DishF,Pf(Crown),12,Iron);
        // Six guard bars from cup to crown, and a waist hoop.
        const FPts Bar=BoxPts(-6,-6,6,6);
        for(int32 J=0;J<6;++J)
        {
            const FRelayFrame Fr=Spoke(RTau*J/6+RPi/6);
            FPath Path;
            Path.Add(Fr.Pt(74,0,1256));
            for(int32 E=0;E<=5;++E)
            {
                const double Lat=Mix(-.36,1.05,E/5.0),Rr=Gr+11;
                Path.Add(Fr.Pt(Rr*Cs(Lat),0,Gz+Rr*Sn(Lat)));
            }
            Path.Add(Fr.Pt(26,0,1394));
            Sweep(Path,Bar,Fr.Y,Iron,false,.8);
        }
        Hoop4(DishF.Moved(0,0,Gz),Gr+5,Gr+17,-7,7,0,24,Iron);
    }

    void BuildStruts()
    {
        for(int32 J=0;J<RibCount;++J)
        {
            if(!HasStrut(J))continue;
            const FRelayFrame Fr=Spoke(RibAng(J));
            const double R0=1110,Z0=Sag(R0)+50,R1=30,Z1=1240;
            const FVec A=Fr.Pt(R0,0,Z0),B=Fr.Pt(R1,0,Z1);
            const double Len=(B-A).Size();
            // Shoe bridging rim and band, on the line of the truss below.
            FPts Shoe;
            AddDisc(Shoe,R0,Z0,36,10);
            AddDisc(Shoe,1066,Sag(1066)+2,12,6);
            AddDisc(Shoe,1160,Sag(1160)+4,14,6);
            AddDisc(Shoe,1150,Sag(1150)+44,12,6);
            Prism(FRelayFrame(Fr.O,Fr.X,Fr.Z,Fr.Y),Shoe,-36,36,5,Iron,.6);
            // Tapered tube with a ferrule at each end.
            const FRelayFrame Ax=Along(A,B-A,Fr.Y);
            FPts Tube;Tube.Add(P2(24,40));Tube.Add(P2(19,Len-20));
            Spin(Ax,Tube,10,Iron);
            const double Cuff[]={0,0, 31,0, 31,84, 26,96, 0,96};
            Spin(Ax,Pf(Cuff),10,Ivory);
            const double Neck[]={0,0, 22,0, 26,10, 26,120, 0,120};
            Spin(Ax.Moved(0,0,Len-165),Pf(Neck),10,Ivory);
        }
    }

    void Build()
    {
        BuildReflector();BuildRim();BuildTruss();BuildCradle();BuildYoke();
        BuildFeed();BuildStruts();BuildColumn();BuildPedestal();BuildCabinet();BuildMast();
    }
};
}

static void RelayDish(ANightIsland& Island,FVector At,bool West)
{
    using namespace Reef;
    const V Hub=ANightIsland::At(At.X+900,At.Y+710,1510);
    const V Base=Hub-V(0,0,1510);
    const V Mast=At+V(380,-395,0);
    // 23.9 m aperture, including the rim, spars and receiver.
    if(FApp::CanEverRender())
    {
        NightRelayDish::FRelayArt Art(Hub,Base,Mast,West);
        Art.Build();
        Art.Geo.Render(Island.GetRootComponent());
    }
    for(auto Pad:{Base,Mast})
    {
        auto* Block=Make<UBoxComponent>(Island.GetRootComponent());
        Block->SetBoxExtent(Pad==Base?V(138,127,105):V(103,130,126));
        Block->SetWorldLocation(Pad+V(0,0,Pad==Base?38:60));
        Block->SetCollisionProfileName(TEXT("BlockAll"));
    }
}
