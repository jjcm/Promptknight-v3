// Guardian reward art: a hexagonal deco plinth and a double-sided medallion.
// Included at file scope after NightHunt.inl. Geometry only, in centimetres.

namespace NightGuardianReward
{
namespace NgrKit
{
constexpr double NgPi=3.14159265358979323846;

inline double NgMin(double L,double R){return L<R?L:R;}
inline double NgMax(double L,double R){return L>R?L:R;}
inline double NgSat(double Val){return Val<0.?0.:(Val>1.?1.:Val);}
inline double NgMix(double L,double R,double Wt){return L+(R-L)*Wt;}
inline double NgRad(double Deg){return Deg*(NgPi/180.);}
inline FVector NgCross(const FVector& L,const FVector& R)
{
    return FVector(L.Y*R.Z-L.Z*R.Y,L.Z*R.X-L.X*R.Z,L.X*R.Y-L.Y*R.X);
}
inline double NgDot(const FVector& L,const FVector& R){return L.X*R.X+L.Y*R.Y+L.Z*R.Z;}
inline double NgLen(const FVector& L){return FMath::Sqrt(NgDot(L,L));}
inline FVector NgUnit(const FVector& L,const FVector& Fallback)
{
    const double Len=NgLen(L);
    return Len>1.e-9?L*(1./Len):Fallback;
}

// ---------------------------------------------------------------- palette
inline Reef::FPaint NgInk(uint32 Hex,float Rough,float Metal,float Glow=0.f){return Reef::FPaint(Hex,Rough,Metal,Glow);}
inline Reef::FPaint NgGold(){return NgInk(0xE6B44C,.34f,.45f);}
inline Reef::FPaint NgGoldDeep(){return NgInk(0xC99236,.40f,.45f);}
inline Reef::FPaint NgBrass(){return NgInk(0xD3A043,.38f,.45f);}
inline Reef::FPaint NgBrassDark(){return NgInk(0x8E6428,.48f,.40f);}
inline Reef::FPaint NgEnamel(){return NgInk(0x26357A,.26f,.10f);}
inline Reef::FPaint NgIndigo(){return NgInk(0x2C3A86,.32f,.10f);}
inline Reef::FPaint NgSocket(){return NgInk(0x161C3C,.50f,0.f);}
inline Reef::FPaint NgRecess(){return NgInk(0x4A3320,.60f,.20f);}
inline Reef::FPaint NgGlow(){return NgInk(0x36D8FF,.30f,0.f,2.2f);}
inline Reef::FPaint NgGlowHot(){return NgInk(0xA6F4FF,.25f,0.f,3.0f);}
inline Reef::FPaint NgGlowSoft(){return NgInk(0x22B4F0,.30f,0.f,1.3f);}

// ---------------------------------------------------------------- emission
inline float NgChan(float Val){return Val>1.f?1.f:(Val<0.f?0.f:Val);}

inline int32 NgVert(Reef::FReefMesh& Geo,const FVector& At,const FVector& Nrm,const Reef::FPaint& Ink,float Lum)
{
    Reef::FPaint Tint=Ink;
    // Shaded metal drifts warm instead of grey.
    const float Deep=(Ink.Metal>.15f && Lum<1.f)?1.f-Lum:0.f;
    Tint.Color.R=NgChan(Ink.Color.R*Lum);
    Tint.Color.G=NgChan(Ink.Color.G*Lum*(1.f-.18f*Deep));
    Tint.Color.B=NgChan(Ink.Color.B*Lum*(1.f-.40f*Deep));
    Geo.Vertex(At,Nrm,Tint);
    return Geo.P.Num()-1;
}

// Ia,Ib,Ic follow the right-handed cross(Ib-Ia,Ic-Ia)=outward; Reef wants the reverse.
inline void NgIndex(Reef::FReefMesh& Geo,int32 Ia,int32 Ib,int32 Ic)
{
    const FVector Pa=Geo.P[Ia];
    const FVector Pb=Geo.P[Ib];
    const FVector Pc=Geo.P[Ic];
    const FVector Cr=NgCross(Pb-Pa,Pc-Pa);
    if(NgDot(Cr,Cr)<1.e-12){return;}
    Geo.Tri(Ia,Ic,Ib);
}

// One flat facet, turned to face along Ref.
inline void NgFacet(Reef::FReefMesh& Geo,const FVector& Pa,const FVector& Pb,const FVector& Pc,
    const FVector& Ref,const Reef::FPaint& Ink,float Lum=1.f)
{
    const FVector Cr=NgCross(Pb-Pa,Pc-Pa);
    if(NgDot(Cr,Cr)<1.e-12){return;}
    const bool bFlip=NgDot(Cr,Ref)<0.;
    const FVector Nrm=NgUnit(bFlip?Cr*-1.:Cr,FVector(0.,0.,1.));
    const int32 Ia=NgVert(Geo,Pa,Nrm,Ink,Lum);
    const int32 Ib=NgVert(Geo,bFlip?Pc:Pb,Nrm,Ink,Lum);
    const int32 Ic=NgVert(Geo,bFlip?Pb:Pc,Nrm,Ink,Lum);
    NgIndex(Geo,Ia,Ib,Ic);
}

// A sheet of Nr x Nc points. Hints only vote on which way the whole sheet faces.
// Sharp[c]=1 creases the line of column c.
struct FNgGrid
{
    int32 Nr=0;
    int32 Nc=0;
    bool bWrap=false;
    TArray<FVector> At;
    TArray<FVector> Hint;
    TArray<float> Lum;
    TArray<int32> Sharp;
};

inline void NgGridInit(FNgGrid& Grid,int32 Rows,int32 Cols,bool bClosed)
{
    Grid.Nr=Rows;Grid.Nc=Cols;Grid.bWrap=bClosed;
    Grid.At.Init(FVector(0.,0.,0.),Rows*Cols);
    Grid.Hint.Init(FVector(0.,0.,1.),Rows*Cols);
    Grid.Lum.Init(1.f,Rows*Cols);
    Grid.Sharp.Init(0,Cols);
}

inline void NgGridSet(FNgGrid& Grid,int32 Row,int32 Col,const FVector& At,const FVector& Hint,float Lum)
{
    const int32 Ix=Row*Grid.Nc+Col;
    Grid.At[Ix]=At;Grid.Hint[Ix]=Hint;Grid.Lum[Ix]=Lum;
}

inline void NgEmit(Reef::FReefMesh& Geo,const FNgGrid& Grid,const Reef::FPaint& Ink)
{
    const int32 Nr=Grid.Nr,Nc=Grid.Nc;
    if(Nr<2 || Nc<2){return;}
    const int32 Bands=Grid.bWrap?Nc:Nc-1;
    const int32 Cells=(Nr-1)*Bands;
    TArray<FVector> CellN;
    CellN.Init(FVector(0.,0.,0.),Cells);
    double Vote=0.;
    for(int32 Row=0;Row<Nr-1;++Row)
    {
        for(int32 Band=0;Band<Bands;++Band)
        {
            const int32 Cn=(Band+1)%Nc;
            const int32 Ia=Row*Nc+Band,Ib=Row*Nc+Cn,Ic=(Row+1)*Nc+Cn,Id=(Row+1)*Nc+Band;
            const FVector Cr=NgCross(Grid.At[Ic]-Grid.At[Ia],Grid.At[Id]-Grid.At[Ib]);
            CellN[Row*Bands+Band]=Cr;
            Vote+=NgDot(Cr,Grid.Hint[Ia]+Grid.Hint[Ib]+Grid.Hint[Ic]+Grid.Hint[Id]);
        }
    }
    const bool bFlip=Vote<0.;
    if(bFlip)
    {
        for(int32 Cell=0;Cell<Cells;++Cell){CellN[Cell]=CellN[Cell]*-1.;}
    }

    // Smoothing slots: two per grid point, one for each side of its column line.
    TArray<FVector> Acc;
    Acc.Init(FVector(0.,0.,0.),Nr*Nc*2);
    TArray<int32> Slot;
    Slot.Init(-1,Nr*Nc*2);
    auto SlotOf=[&Grid,Nc](int32 Row,int32 Col,int32 SideIx)->int32
    {
        return (Row*Nc+Col)*2+(Grid.Sharp[Col]?SideIx:0);
    };
    for(int32 Row=0;Row<Nr-1;++Row)
    {
        for(int32 Band=0;Band<Bands;++Band)
        {
            const int32 Cn=(Band+1)%Nc;
            const FVector& Cr=CellN[Row*Bands+Band];
            Acc[SlotOf(Row,Band,1)]+=Cr;
            Acc[SlotOf(Row+1,Band,1)]+=Cr;
            Acc[SlotOf(Row,Cn,0)]+=Cr;
            Acc[SlotOf(Row+1,Cn,0)]+=Cr;
        }
    }
    for(int32 Row=0;Row<Nr-1;++Row)
    {
        for(int32 Band=0;Band<Bands;++Band)
        {
            const FVector Cr=CellN[Row*Bands+Band];
            if(NgDot(Cr,Cr)<1.e-14){continue;}
            const int32 Cn=(Band+1)%Nc;
            const int32 QRow[4]={Row,Row,Row+1,Row+1};
            const int32 QCol[4]={Band,Cn,Cn,Band};
            const int32 QSide[4]={1,0,0,1};
            int32 Ids[4]={0,0,0,0};
            const FVector Face=NgUnit(Cr,FVector(0.,0.,1.));
            for(int32 K=0;K<4;++K)
            {
                const int32 Ix=QRow[K]*Nc+QCol[K];
                const int32 Key=SlotOf(QRow[K],QCol[K],QSide[K]);
                if(Slot[Key]<0)
                {
                    Slot[Key]=NgVert(Geo,Grid.At[Ix],NgUnit(Acc[Key],Face),Ink,Grid.Lum[Ix]);
                }
                Ids[K]=Slot[Key];
            }
            if(bFlip)
            {
                NgIndex(Geo,Ids[0],Ids[2],Ids[1]);
                NgIndex(Geo,Ids[0],Ids[3],Ids[2]);
            }
            else
            {
                NgIndex(Geo,Ids[0],Ids[1],Ids[2]);
                NgIndex(Geo,Ids[0],Ids[2],Ids[3]);
            }
        }
    }
}

// ---------------------------------------------------------------- relief pen
// Maps a 2D sketch (X right, Y up, in sketch units) plus a height in cm onto a face.
struct FNgPen
{
    Reef::FReefMesh* Geo=nullptr;
    FVector Org=FVector(0.,0.,0.);
    FVector Ex=FVector(1.,0.,0.);
    FVector Ey=FVector(0.,1.,0.);
    FVector Ez=FVector(0.,0.,1.);
    double Sc=1.;
    double Mir=1.;
    double OffX=0.,OffY=0.;
    double RotC=1.,RotS=0.,Zoom=1.;
    double Sink=.25;
    double Wx=0.,Wy=0.,Wrx=1.,Wry=1.,Wh=0.;
};

inline double NgWarp(const FNgPen& Pen,double X,double Y)
{
    if(Pen.Wh<=0.){return 0.;}
    const double Dx=(X-Pen.Wx)/Pen.Wrx,Dy=(Y-Pen.Wy)/Pen.Wry;
    const double Q=1.-Dx*Dx-Dy*Dy;
    if(Q<=0.){return 0.;}
    return Pen.Wh*(.45*Q+.55*FMath::Sqrt(Q));
}

inline FVector NgMap(const FNgPen& Pen,double X,double Y,double Z)
{
    const double Mx=X*Pen.Mir*Pen.Zoom,My=Y*Pen.Zoom;
    const double Fx=Mx*Pen.RotC-My*Pen.RotS+Pen.OffX,Fy=Mx*Pen.RotS+My*Pen.RotC+Pen.OffY;
    // The warp lifts raised work only, so every foot stays planted in the enamel.
    const double Lift=Pen.Wh>0.?NgWarp(Pen,Fx,Fy)*NgSat(Z/.6):0.;
    return Pen.Org+Pen.Ex*(Fx*Pen.Sc)+Pen.Ey*(Fy*Pen.Sc)+Pen.Ez*(Z+Lift);
}

// Places a whole motif: turn (degrees, counter-clockwise), scale, shift.
inline void NgPose(FNgPen& Pen,double Deg,double Zoom,double OffX,double OffY)
{
    Pen.RotC=FMath::Cos(NgRad(Deg));Pen.RotS=FMath::Sin(NgRad(Deg));
    Pen.Zoom=Zoom;Pen.OffX=OffX;Pen.OffY=OffY;
}

struct FNgPt { double X,Y; };
struct FNgKnot { double X,Y,W; };                 // centre and half width
struct FNgRail { double Ax,Ay,Bx,By,K; };         // two edge points and a height scale
struct FNgSec { double Ax,Ay,Bx,By,Ht; };

inline double NgSpline(double P0,double P1,double P2,double P3,double Tt)
{
    const double T2=Tt*Tt,T3=T2*Tt;
    return .5*(2.*P1+(P2-P0)*Tt+(2.*P0-5.*P1+4.*P2-P3)*T2+(3.*P1-P0-3.*P2+P3)*T3);
}
inline double NgDist(double Ax,double Ay,double Bx,double By)
{
    return FMath::Sqrt((Bx-Ax)*(Bx-Ax)+(By-Ay)*(By-Ay));
}

enum ENgCut : int32
{
    NgCutRidge,  // chiselled tent
    NgCutSlab,   // bevelled, flat top
    NgCutSoft,   // bevelled, softened
    NgCutGem,    // bevelled shoulders under a shallow roof
    NgCutFold,   // ridge pushed toward edge A
    NgCutPad,    // steep shoulders, gentle crown: stacks cleanly over other parts
    NgCutMount   // deep walls, chamfer, roof: for parts set into the plinth
};

struct FNgCol { double Fr,In,Up,Dn; float Lum; int32 bSharp; };

// Up is the share of the height; Dn lowers the column by that many chamfer depths.
inline int32 NgCutDef(int32 Cut,FNgCol* Cols)
{
    switch(Cut)
    {
    case NgCutRidge:
        Cols[0]={0.,0.,0.,0.,.60f,0};Cols[1]={.5,0.,1.,0.,1.08f,1};Cols[2]={1.,0.,0.,0.,.60f,0};
        return 3;
    case NgCutSlab:
        Cols[0]={0.,0.,0.,0.,.62f,0};Cols[1]={0.,1.,1.,0.,1.04f,1};Cols[2]={1.,-1.,1.,0.,1.04f,1};Cols[3]={1.,0.,0.,0.,.62f,0};
        return 4;
    case NgCutSoft:
        Cols[0]={0.,0.,0.,0.,.66f,0};Cols[1]={0.,1.,1.,0.,1.03f,0};Cols[2]={1.,-1.,1.,0.,1.03f,0};Cols[3]={1.,0.,0.,0.,.66f,0};
        return 4;
    case NgCutGem:
        Cols[0]={0.,0.,0.,0.,.60f,0};Cols[1]={0.,1.,.74,0.,.94f,1};Cols[2]={.5,0.,1.,0.,1.10f,1};
        Cols[3]={1.,-1.,.74,0.,.94f,1};Cols[4]={1.,0.,0.,0.,.60f,0};
        return 5;
    case NgCutFold:
        Cols[0]={0.,0.,0.,0.,.60f,0};Cols[1]={.30,0.,1.,0.,1.10f,1};Cols[2]={1.,-1.,.62,0.,.90f,1};Cols[3]={1.,0.,0.,0.,.60f,0};
        return 4;
    case NgCutPad:
        Cols[0]={0.,0.,0.,0.,.62f,0};Cols[1]={0.,1.,.80,0.,.93f,0};Cols[2]={.5,0.,1.,0.,1.08f,0};
        Cols[3]={1.,-1.,.80,0.,.93f,0};Cols[4]={1.,0.,0.,0.,.62f,0};
        return 5;
    default:
        Cols[0]={0.,0.,0.,0.,.55f,0};Cols[1]={0.,0.,1.,1.6,.80f,1};Cols[2]={0.,1.,1.,.7,1.0f,1};Cols[3]={.5,0.,1.,0.,1.10f,1};
        Cols[4]={1.,-1.,1.,.7,1.0f,1};Cols[5]={1.,0.,1.,1.6,.80f,1};Cols[6]={1.,0.,0.,0.,.55f,0};
        return 7;
    }
}

// Lofts a bevelled strip through the sections. Heights are cm above the pen plane.
inline void NgLoft(FNgPen& Pen,const TArray<FNgSec>& Secs,int32 Cut,double Bev,const Reef::FPaint& Ink)
{
    const int32 Nr=Secs.Num();
    if(Nr<2){return;}
    FNgCol Cols[8];
    const int32 Nc=NgCutDef(Cut,Cols);
    FNgGrid Grid;
    NgGridInit(Grid,Nr,Nc,false);
    for(int32 Col=0;Col<Nc;++Col){Grid.Sharp[Col]=Cols[Col].bSharp;}
    const double Lo=-Pen.Sink;
    const double Chamfer=Bev*Pen.Sc;
    for(int32 Row=0;Row<Nr;++Row)
    {
        const FNgSec& Sec=Secs[Row];
        const double Dx=Sec.Bx-Sec.Ax,Dy=Sec.By-Sec.Ay;
        const double Len=FMath::Sqrt(Dx*Dx+Dy*Dy);
        const double Bv=NgMin(Bev,Len*.36);
        const double Span=NgMax(Sec.Ht-Lo,0.);
        for(int32 Col=0;Col<Nc;++Col)
        {
            const FNgCol& Def=Cols[Col];
            const double Fr=Len>1.e-6?NgSat(Def.Fr+Def.In*Bv/Len):.5;
            double Z=Lo+Def.Up*Span-Def.Dn*Chamfer;
            if(Z<Lo){Z=Lo;}
            const double SideK=(Def.Fr+Def.In*.25)*2.-1.;
            const FVector Across=(Pen.Ex*(Dx*Pen.Mir)+Pen.Ey*Dy)*(Len>1.e-6?1./Len:0.);
            NgGridSet(Grid,Row,Col,NgMap(Pen,Sec.Ax+Dx*Fr,Sec.Ay+Dy*Fr,Z),Pen.Ez+Across*(SideK*.5),Def.Lum);
        }
    }
    NgEmit(*Pen.Geo,Grid,Ink);
}

enum ENgCap : int32
{
    NgOpen=0,NgCapA=1,NgCapB=2,NgCapAB=3,NgRoundA=4,NgRoundB=8,NgRoundAB=12
};

struct FNgSty
{
    int32 Cut;
    double Ht;
    int32 Sub;
    int32 Cap;
    double Bev;
    double Full;   // strip width that reaches full height
};

inline FNgSty NgSty(int32 Cut,double Ht,int32 Sub=2,int32 Cap=NgCapAB,double Bev=.42,double Full=1.5)
{
    FNgSty Sty;
    Sty.Cut=Cut;Sty.Ht=Ht;Sty.Sub=Sub<1?1:Sub;Sty.Cap=Cap;Sty.Bev=Bev;Sty.Full=Full;
    return Sty;
}

inline FNgSec NgSec(double Ax,double Ay,double Bx,double By,double Ht)
{
    FNgSec Sec;Sec.Ax=Ax;Sec.Ay=Ay;Sec.Bx=Bx;Sec.By=By;Sec.Ht=Ht;
    return Sec;
}

inline double NgTaper(const FNgPen& Pen,const FNgSty& Sty,double Len)
{
    const double Wt=NgSat(Len/NgMax(Sty.Full,.01));
    return NgMix(-Pen.Sink*.2,Sty.Ht,FMath::Sqrt(Wt));
}

// Builds the closing sections past End, travelling away from Prev.
inline void NgCapSecs(const FNgPen& Pen,const FNgSty& Sty,const FNgSec& End,const FNgSec& Prev,bool bRound,TArray<FNgSec>& Dst)
{
    const double Mx=(End.Ax+End.Bx)*.5,My=(End.Ay+End.By)*.5;
    const double Hx=(End.Bx-End.Ax)*.5,Hy=(End.By-End.Ay)*.5;
    const double Half=FMath::Sqrt(Hx*Hx+Hy*Hy);
    if(Half<.02){return;}
    double Tx=Mx-(Prev.Ax+Prev.Bx)*.5,Ty=My-(Prev.Ay+Prev.By)*.5;
    // Travel square to the end edge so slanted ends stay tidy.
    double Qx=-Hy/Half,Qy=Hx/Half;
    if(Qx*Tx+Qy*Ty<0.){Qx=-Qx;Qy=-Qy;}
    Tx=Qx;Ty=Qy;
    const double Lo=-Pen.Sink;
    if(bRound)
    {
        const double Ang[3]={.62,1.15,1.5707963};
        for(int32 St=0;St<3;++St)
        {
            const double Out1=FMath::Sin(Ang[St])*Half*.85,Nar=St==2?0.:FMath::Cos(Ang[St]);
            const double Cx=Mx+Tx*Out1,Cy=My+Ty*Out1;
            const double Ht=St==2?Lo:Lo+(End.Ht-Lo)*(.35+.65*Nar);
            Dst.Add(NgSec(Cx-Hx*Nar,Cy-Hy*Nar,Cx+Hx*Nar,Cy+Hy*Nar,Ht));
        }
        return;
    }
    const double Ext=NgMin(Sty.Bev,Half*.8);
    const double Nar=1.-.5*Ext/Half;
    const double Cx=Mx+Tx*Ext,Cy=My+Ty*Ext;
    Dst.Add(NgSec(Cx-Hx*Nar,Cy-Hy*Nar,Cx+Hx*Nar,Cy+Hy*Nar,Lo));
}

inline void NgFinish(FNgPen& Pen,TArray<FNgSec>& Secs,const FNgSty& Sty,const Reef::FPaint& Ink)
{
    const int32 Num=Secs.Num();
    if(Num<2){return;}
    TArray<FNgSec> Head,Tail,All;
    if(Sty.Cap&(NgCapA|NgRoundA)){NgCapSecs(Pen,Sty,Secs[0],Secs[1],(Sty.Cap&NgRoundA)!=0,Head);}
    if(Sty.Cap&(NgCapB|NgRoundB)){NgCapSecs(Pen,Sty,Secs[Num-1],Secs[Num-2],(Sty.Cap&NgRoundB)!=0,Tail);}
    for(int32 Ix=Head.Num()-1;Ix>=0;--Ix){All.Add(Head[Ix]);}
    for(int32 Ix=0;Ix<Num;++Ix){All.Add(Secs[Ix]);}
    for(int32 Ix=0;Ix<Tail.Num();++Ix){All.Add(Tail[Ix]);}
    NgLoft(Pen,All,Sty.Cut,Sty.Bev,Ink);
}

inline double NgKnotAt(const FNgKnot* Kn,int32 Num,int32 Ix,int32 Comp)
{
    // Reflected phantom knots keep the end tangents natural.
    const int32 Cl=Ix<0?0:(Ix>=Num?Num-1:Ix);
    const FNgKnot& K0=Kn[Cl];
    double Val=Comp==0?K0.X:(Comp==1?K0.Y:K0.W);
    if(Comp<2 && Ix!=Cl && Num>1)
    {
        const FNgKnot& K1=Kn[Ix<0?1:Num-2];
        Val=2.*Val-(Comp==0?K1.X:K1.Y);
    }
    return Val;
}

// Smooth strip along a centre line. Edge A lies to the left of travel.
inline void NgStrokeN(FNgPen& Pen,const Reef::FPaint& Ink,const FNgSty& Sty,const FNgKnot* Kn,int32 Num)
{
    if(Num<2){return;}
    TArray<FNgKnot> Path;
    for(int32 Ix=0;Ix<Num-1;++Ix)
    {
        for(int32 St=0;St<Sty.Sub;++St)
        {
            const double Tt=double(St)/double(Sty.Sub);
            double Val[3];
            for(int32 Comp=0;Comp<3;++Comp)
            {
                Val[Comp]=Sty.Sub==1?NgKnotAt(Kn,Num,Ix,Comp):
                    NgSpline(NgKnotAt(Kn,Num,Ix-1,Comp),NgKnotAt(Kn,Num,Ix,Comp),NgKnotAt(Kn,Num,Ix+1,Comp),NgKnotAt(Kn,Num,Ix+2,Comp),Tt);
            }
            FNgKnot Now={Val[0],Val[1],NgMax(Val[2],0.)};
            Path.Add(Now);
        }
    }
    Path.Add(Kn[Num-1]);
    const int32 Cnt=Path.Num();
    TArray<FNgSec> Secs;
    for(int32 Ix=0;Ix<Cnt;++Ix)
    {
        const FNgKnot& P0=Path[Ix>0?Ix-1:Ix];
        const FNgKnot& P1=Path[Ix];
        const FNgKnot& P2=Path[Ix<Cnt-1?Ix+1:Ix];
        double Ax=P1.X-P0.X,Ay=P1.Y-P0.Y,Bx=P2.X-P1.X,By=P2.Y-P1.Y;
        const double La=FMath::Sqrt(Ax*Ax+Ay*Ay),Lb=FMath::Sqrt(Bx*Bx+By*By);
        if(La>1.e-9){Ax/=La;Ay/=La;}
        if(Lb>1.e-9){Bx/=Lb;By/=Lb;}
        if(La<=1.e-9){Ax=Bx;Ay=By;}
        if(Lb<=1.e-9){Bx=Ax;By=Ay;}
        double Tx=Ax+Bx,Ty=Ay+By;
        const double Lt=FMath::Sqrt(Tx*Tx+Ty*Ty);
        if(Lt>1.e-9){Tx/=Lt;Ty/=Lt;}else{Tx=Bx;Ty=By;}
        const double Mit=1./NgMax(Tx*Bx+Ty*By,.55);
        const double Nx=-Ty*Mit,Ny=Tx*Mit;
        const double Wa=P1.W,Wb=P1.W;
        Secs.Add(NgSec(P1.X+Nx*Wa,P1.Y+Ny*Wa,P1.X-Nx*Wb,P1.Y-Ny*Wb,NgTaper(Pen,Sty,P1.W*2.)));
    }
    NgFinish(Pen,Secs,Sty,Ink);
}

inline double NgRailAt(const FNgRail* Rl,int32 Num,int32 Ix,int32 Comp)
{
    const int32 Cl=Ix<0?0:(Ix>=Num?Num-1:Ix);
    const FNgRail& R0=Rl[Cl];
    const FNgRail& R1=Rl[Ix==Cl?Cl:(Ix<0?1:Num-2)];
    const double V0[5]={R0.Ax,R0.Ay,R0.Bx,R0.By,R0.K};
    const double V1[5]={R1.Ax,R1.Ay,R1.Bx,R1.By,R1.K};
    return (Ix!=Cl && Comp<4)?2.*V0[Comp]-V1[Comp]:V0[Comp];
}

// Smooth patch between two authored edges.
inline void NgWebN(FNgPen& Pen,const Reef::FPaint& Ink,const FNgSty& Sty,const FNgRail* Rl,int32 Num)
{
    if(Num<2){return;}
    TArray<FNgSec> Secs;
    const int32 Total=(Num-1)*Sty.Sub;
    for(int32 Sm=0;Sm<=Total;++Sm)
    {
        const int32 Ix=Sm/Sty.Sub<Num-1?Sm/Sty.Sub:Num-2;
        const double Tt=double(Sm-Ix*Sty.Sub)/double(Sty.Sub);
        double Val[5];
        for(int32 Comp=0;Comp<5;++Comp)
        {
            const double P1=NgRailAt(Rl,Num,Ix,Comp),P2=NgRailAt(Rl,Num,Ix+1,Comp);
            Val[Comp]=Sty.Sub==1?NgMix(P1,P2,Tt):NgSpline(NgRailAt(Rl,Num,Ix-1,Comp),P1,P2,NgRailAt(Rl,Num,Ix+2,Comp),Tt);
        }
        const double Len=NgDist(Val[0],Val[1],Val[2],Val[3]);
        const double Lo=-Pen.Sink;
        Secs.Add(NgSec(Val[0],Val[1],Val[2],Val[3],Lo+(NgTaper(Pen,Sty,Len)-Lo)*Val[4]));
    }
    NgFinish(Pen,Secs,Sty,Ink);
}

inline void NgStroke(FNgPen& Pen,const Reef::FPaint& Ink,const FNgSty& Sty,std::initializer_list<FNgKnot> Kn)
{
    NgStrokeN(Pen,Ink,Sty,Kn.begin(),int32(Kn.size()));
}
inline void NgStroke2(FNgPen& Pen,const Reef::FPaint& Ink,const FNgSty& Sty,std::initializer_list<FNgKnot> Kn)
{
    const double Was=Pen.Mir;
    NgStrokeN(Pen,Ink,Sty,Kn.begin(),int32(Kn.size()));
    Pen.Mir=-Was;
    NgStrokeN(Pen,Ink,Sty,Kn.begin(),int32(Kn.size()));
    Pen.Mir=Was;
}
inline void NgWeb(FNgPen& Pen,const Reef::FPaint& Ink,const FNgSty& Sty,std::initializer_list<FNgRail> Rl)
{
    NgWebN(Pen,Ink,Sty,Rl.begin(),int32(Rl.size()));
}
inline void NgWeb2(FNgPen& Pen,const Reef::FPaint& Ink,const FNgSty& Sty,std::initializer_list<FNgRail> Rl)
{
    const double Was=Pen.Mir;
    NgWebN(Pen,Ink,Sty,Rl.begin(),int32(Rl.size()));
    Pen.Mir=-Was;
    NgWebN(Pen,Ink,Sty,Rl.begin(),int32(Rl.size()));
    Pen.Mir=Was;
}

// Straight bevelled bar.
inline void NgBar(FNgPen& Pen,const Reef::FPaint& Ink,int32 Cut,double Ht,double Ax,double Ay,double Bx,double By,double W,int32 Cap=NgCapAB)
{
    const FNgKnot Kn[2]={{Ax,Ay,W},{Bx,By,W}};
    NgStrokeN(Pen,Ink,NgSty(Cut,Ht,1,Cap,W*.6,.3),Kn,2);
}

// Arc strip around a centre; angles in degrees, counter-clockwise from +X. Ends taper by Pinch.
inline void NgArc(FNgPen& Pen,const Reef::FPaint& Ink,const FNgSty& Sty,double Cx,double Cy,double Rad,
    double Deg0,double Deg1,double W,int32 Steps,double Pinch)
{
    TArray<FNgKnot> Kn;
    for(int32 St=0;St<=Steps;++St)
    {
        const double Tt=double(St)/double(Steps);
        const double An=NgRad(NgMix(Deg0,Deg1,Tt));
        const double Edge=NgSat(NgMin(Tt,1.-Tt)*double(Steps)*.75);
        FNgKnot Now={Cx+Rad*FMath::Cos(An),Cy+Rad*FMath::Sin(An),W*NgMix(1.-Pinch,1.,Edge)};
        Kn.Add(Now);
    }
    FNgSty Flat=Sty;Flat.Sub=1;
    NgStrokeN(Pen,Ink,Flat,Kn.GetData(),Kn.Num());
}

// Incised line hugging part of an oval, for parting one form from another.
inline void NgSeam(FNgPen& Pen,double Ht,double Cx,double Cy,double Rx,double Ry,double Deg,double Deg0,double Deg1,double W,int32 Steps)
{
    const double Ca=FMath::Cos(NgRad(Deg)),Sa=FMath::Sin(NgRad(Deg));
    TArray<FNgKnot> Kn;
    for(int32 St=0;St<=Steps;++St)
    {
        const double Tt=double(St)/double(Steps);
        const double An=NgRad(NgMix(Deg0,Deg1,Tt));
        const double Lx=Rx*FMath::Cos(An),Ly=Ry*FMath::Sin(An);
        FNgKnot Now={Cx+Lx*Ca-Ly*Sa,Cy+Lx*Sa+Ly*Ca,W*FMath::Sin(NgPi*(.08+.84*Tt))};
        Kn.Add(Now);
    }
    NgStrokeN(Pen,NgRecess(),NgSty(NgCutSlab,Ht,1,NgCapAB,.12,.2),Kn.GetData(),Kn.Num());
}

enum ENgBoss : int32 { NgBossBead,NgBossPlate,NgBossTable,NgBossStud,NgBossPad,NgBossInlay };

// Fills a star-shaped outline with rings closing on (Cx,Cy).
inline void NgBoss(FNgPen& Pen,const Reef::FPaint& Ink,int32 Kind,double Ht,double Bev,const TArray<FNgPt>& Rim,double Cx,double Cy)
{
    const int32 Nc=Rim.Num();
    if(Nc<3){return;}
    // Each ring: share of the way in, extra inset in bevels, share of height, tone, crease.
    double Shr[5]={0.,0.,0.,0.,1.},Ins[5]={0.,0.,0.,0.,0.},Up[5]={0.,0.,0.,0.,1.};
    float Lum[5]={.64f,.95f,1.04f,1.06f,1.08f};
    int32 Crease=0,Rings=3;
    switch(Kind)
    {
    case NgBossBead:
        Shr[1]=.22;Up[1]=.68;Shr[2]=.55;Up[2]=.93;Rings=3;break;
    case NgBossPlate:
        Ins[1]=1.;Up[1]=.80;Shr[2]=.45;Ins[2]=.5;Up[2]=.97;Rings=3;Crease=1;break;
    case NgBossPad:
        Ins[1]=1.;Up[1]=.78;Shr[2]=.42;Ins[2]=.6;Up[2]=.96;Rings=3;Lum[1]=.92f;break;
    case NgBossTable:
        Ins[1]=1.;Up[1]=1.;Rings=2;Crease=1;Lum[1]=1.03f;Lum[4]=1.05f;break;
    case NgBossInlay:
        // Steep wall so a dark inlay keeps its drawn size where it pierces a raised face.
        Shr[1]=.12;Up[1]=.97;Rings=2;Lum[0]=.8f;Lum[1]=1.f;Lum[4]=1.f;break;
    default:
        Shr[1]=.30;Up[1]=.85;Rings=2;Lum[0]=.8f;Lum[1]=1.f;Lum[4]=1.f;break;
    }
    const double Lo=-Pen.Sink;
    // Rings run as rows; a creased shoulder splits the sheet in two.
    auto EmitRows=[&](int32 From,int32 To,bool bClose)
    {
        const int32 Rows=To-From+1+(bClose?1:0);
        FNgGrid Grid;
        NgGridInit(Grid,Rows,Nc,true);
        for(int32 Col=0;Col<Nc;++Col)
        {
            const double Dx=Cx-Rim[Col].X,Dy=Cy-Rim[Col].Y;
            const double Len=NgMax(FMath::Sqrt(Dx*Dx+Dy*Dy),1.e-6);
            for(int32 Rw=0;Rw<Rows;++Rw)
            {
                const int32 Rg=From+Rw;
                const bool bMid=bClose && Rw==Rows-1;
                const double Fr=bMid?1.:NgSat(Shr[Rg]+NgMin(Ins[Rg]*Bev/Len,.6));
                const double Z=Lo+(Ht-Lo)*(bMid?Up[4]:Up[Rg]);
                NgGridSet(Grid,Rw,Col,NgMap(Pen,Rim[Col].X+Dx*Fr,Rim[Col].Y+Dy*Fr,Z),Pen.Ez,bMid?Lum[4]:Lum[Rg]);
            }
        }
        NgEmit(*Pen.Geo,Grid,Ink);
    };
    if(Crease)
    {
        EmitRows(0,1,false);
        EmitRows(1,Rings-1,true);
    }
    else
    {
        EmitRows(0,Rings-1,true);
    }
}

inline void NgOvalRim(TArray<FNgPt>& Rim,double Cx,double Cy,double Rx,double Ry,double Deg,int32 Sides)
{
    const double Ca=FMath::Cos(NgRad(Deg)),Sa=FMath::Sin(NgRad(Deg));
    for(int32 Sd=0;Sd<Sides;++Sd)
    {
        const double An=2.*NgPi*double(Sd)/double(Sides);
        const double Lx=Rx*FMath::Cos(An),Ly=Ry*FMath::Sin(An);
        FNgPt Pt={Cx+Lx*Ca-Ly*Sa,Cy+Lx*Sa+Ly*Ca};
        Rim.Add(Pt);
    }
}

inline void NgOval(FNgPen& Pen,const Reef::FPaint& Ink,int32 Kind,double Ht,double Cx,double Cy,double Rx,double Ry,
    double Deg=0.,int32 Sides=12,double Bev=.35)
{
    TArray<FNgPt> Rim;
    NgOvalRim(Rim,Cx,Cy,Rx,Ry,Deg,Sides);
    NgBoss(Pen,Ink,Kind,Ht,Bev,Rim,Cx,Cy);
}
inline void NgOval2(FNgPen& Pen,const Reef::FPaint& Ink,int32 Kind,double Ht,double Cx,double Cy,double Rx,double Ry,
    double Deg=0.,int32 Sides=12,double Bev=.35)
{
    const double Was=Pen.Mir;
    NgOval(Pen,Ink,Kind,Ht,Cx,Cy,Rx,Ry,Deg,Sides,Bev);
    Pen.Mir=-Was;
    NgOval(Pen,Ink,Kind,Ht,Cx,Cy,Rx,Ry,Deg,Sides,Bev);
    Pen.Mir=Was;
}

// Outline boss; Sub>1 rounds the outline. The hub is the vertex average nudged by (Hx,Hy).
inline void NgBlob(FNgPen& Pen,const Reef::FPaint& Ink,int32 Kind,double Ht,double Bev,int32 Sub,
    std::initializer_list<FNgPt> Ctl,double Hx=0.,double Hy=0.)
{
    const FNgPt* Src=Ctl.begin();
    const int32 Num=int32(Ctl.size());
    if(Num<3){return;}
    TArray<FNgPt> Rim;
    double Cx=0.,Cy=0.;
    for(int32 Ix=0;Ix<Num;++Ix)
    {
        const FNgPt& P0=Src[(Ix+Num-1)%Num];
        const FNgPt& P1=Src[Ix];
        const FNgPt& P2=Src[(Ix+1)%Num];
        const FNgPt& P3=Src[(Ix+2)%Num];
        for(int32 St=0;St<(Sub<1?1:Sub);++St)
        {
            const double Tt=double(St)/double(Sub<1?1:Sub);
            FNgPt Pt={NgSpline(P0.X,P1.X,P2.X,P3.X,Tt),NgSpline(P0.Y,P1.Y,P2.Y,P3.Y,Tt)};
            Rim.Add(Pt);
            Cx+=Pt.X;Cy+=Pt.Y;
        }
    }
    NgBoss(Pen,Ink,Kind,Ht,Bev,Rim,Cx/double(Rim.Num())+Hx,Cy/double(Rim.Num())+Hy);
}

// ---------------------------------------------------------------- turned and solid parts
struct FNgTurn { double Rad,Dep; float Lum; };

// Revolves a profile about the medal axis. Walk the profile from the front centre
// outward, over the edge and back to the rear centre; that fixes the outside.
inline void NgRevolve(Reef::FReefMesh& Geo,const Reef::FPaint& Ink,int32 Sides,std::initializer_list<FNgTurn> Prof,bool bBoth=true)
{
    const FNgTurn* Src=Prof.begin();
    const int32 Num=int32(Prof.size());
    if(Num<2){return;}
    for(int32 Pass=0;Pass<(bBoth?2:1);++Pass)
    {
        FNgGrid Grid;
        NgGridInit(Grid,Num,Sides,true);
        for(int32 Row=0;Row<Num;++Row)
        {
            const FNgTurn& P0=Src[Row>0?Row-1:Row];
            const FNgTurn& P1=Src[Row<Num-1?Row+1:Row];
            const double Sg=Pass?-1.:1.;
            // Outward in (rad,dep) for a front-to-back walk.
            const double Or=-(P1.Dep-P0.Dep),Od=P1.Rad-P0.Rad;
            for(int32 Sd=0;Sd<Sides;++Sd)
            {
                const double An=2.*NgPi*(double(Sd)+.5)/double(Sides);
                const double Ca=FMath::Cos(An),Sa=FMath::Sin(An);
                const FNgTurn& Cur=Src[Row];
                NgGridSet(Grid,Row,Sd,FVector(Sg*Cur.Dep,Cur.Rad*Ca,Cur.Rad*Sa),FVector(Sg*Od,Or*Ca,Or*Sa),Cur.Lum);
            }
        }
        NgEmit(Geo,Grid,Ink);
    }
}

// A station of a solid that is symmetric through the medal plane.
// A and B are its two edges; Edge and Core are half thicknesses at the edge and the middle.
struct FNgSlab { double Ax,Ay,Bx,By,Edge,Core; };

// Closed faceted solid joining the stations. Flat>0 gives a flat-topped, chamfered section
// (share of the half width kept flat); otherwise the faces meet in a ridge at Mid.
// Gx,Gy,Gz carry sketch X, sketch Y and depth into the mesh.
inline void NgSolidIn(Reef::FReefMesh& Geo,const FVector& Gx,const FVector& Gy,const FVector& Gz,
    const Reef::FPaint& Ink,const FNgSlab* St,int32 Num,double Flat,double Mid,bool bCapA,bool bCapB)
{
    if(Num<2){return;}
    // Section loop as (share across, depth sign, is core).
    double Fr[8],Zs[8],Zc[8];
    float Lm[8];
    int32 Nc=0;
    auto Put=[&](double InF,double InS,double InC,float InL){Fr[Nc]=InF;Zs[Nc]=InS;Zc[Nc]=InC;Lm[Nc]=InL;++Nc;};
    if(Flat>0.)
    {
        const double F0=.5-.5*Flat,F1=.5+.5*Flat;
        Put(0.,1.,0.,.78f);Put(F0,1.,1.,1.06f);Put(F1,1.,1.,1.06f);Put(1.,1.,0.,.78f);
        Put(1.,-1.,0.,.78f);Put(F1,-1.,1.,1.06f);Put(F0,-1.,1.,1.06f);Put(0.,-1.,0.,.78f);
    }
    else
    {
        Put(0.,1.,0.,.80f);Put(Mid,1.,1.,1.10f);Put(1.,1.,0.,.80f);
        Put(1.,-1.,0.,.80f);Put(Mid,-1.,1.,1.10f);Put(0.,-1.,0.,.80f);
    }
    FNgGrid Grid;
    NgGridInit(Grid,Num,Nc,true);
    for(int32 Col=0;Col<Nc;++Col){Grid.Sharp[Col]=1;}
    for(int32 Row=0;Row<Num;++Row)
    {
        const FNgSlab& S=St[Row];
        const FVector Hub=Gx*NgMix(S.Ax,S.Bx,Mid)+Gy*NgMix(S.Ay,S.By,Mid);
        for(int32 Col=0;Col<Nc;++Col)
        {
            const double Z=Zs[Col]*(Zc[Col]>.5?S.Core:S.Edge);
            const FVector At=Gx*NgMix(S.Ax,S.Bx,Fr[Col])+Gy*NgMix(S.Ay,S.By,Fr[Col])+Gz*Z;
            NgGridSet(Grid,Row,Col,At,At-Hub,Lm[Col]);
        }
    }
    NgEmit(Geo,Grid,Ink);
    for(int32 End=0;End<2;++End)
    {
        if((End==0 && !bCapA) || (End==1 && !bCapB)){continue;}
        const int32 Row=End==0?0:Num-1,Nxt=End==0?1:Num-2;
        FVector Hub(0.,0.,0.),Pre(0.,0.,0.);
        for(int32 Col=0;Col<Nc;++Col){Hub+=Grid.At[Row*Nc+Col];Pre+=Grid.At[Nxt*Nc+Col];}
        Hub=Hub*(1./double(Nc));Pre=Pre*(1./double(Nc));
        for(int32 Col=0;Col<Nc;++Col)
        {
            NgFacet(Geo,Hub,Grid.At[Row*Nc+Col],Grid.At[Row*Nc+(Col+1)%Nc],Hub-Pre,Ink,.95f);
        }
    }
}

// Ridged solid in the medal plane; sketch X is screen right seen from +X, so world -Y.
inline void NgSolid(Reef::FReefMesh& Geo,const Reef::FPaint& Ink,std::initializer_list<FNgSlab> St,double Mid,bool bPair)
{
    const int32 Num=int32(St.size());
    for(int32 Sd=0;Sd<(bPair?2:1);++Sd)
    {
        NgSolidIn(Geo,FVector(0.,Sd?1.:-1.,0.),FVector(0.,0.,1.),FVector(1.,0.,0.),Ink,St.begin(),Num,0.,Mid,false,false);
    }
}

// ---------------------------------------------------------------- medallion frame
constexpr double NgFieldZ=1.5;     // enamel face, cm from the mid plane
constexpr double NgSketch=1.8;     // cm per sketch unit; the enamel ends near 10.1 units

inline FNgSlab NgSlabAt(double Ax,double Ay,double Bx,double By,double Edge,double Core)
{
    FNgSlab S={Ax,Ay,Bx,By,Edge,Core};
    return S;
}

// Station square to a direction of travel, centred on (X,Y).
inline FNgSlab NgSlabMid(double X,double Y,double Dx,double Dy,double HalfW,double Skew,double Edge,double Core)
{
    const double Px=Dy,Py=-Dx;
    return NgSlabAt(X-Px*HalfW+Dx*Skew,Y-Py*HalfW+Dy*Skew,X+Px*HalfW-Dx*Skew,Y+Py*HalfW-Dy*Skew,Edge,Core);
}

// One squared ray of the crest fan. Root sits at RootDeg from vertical, the ray leans LeanDeg.
inline void NgCrestRay(Reef::FReefMesh& Geo,double RootDeg,double LeanDeg,double Len,double W0,double W1,double Core)
{
    const double Ra=NgRad(RootDeg),La=NgRad(LeanDeg);
    const double X0=21.0*FMath::Sin(Ra),Y0=21.0*FMath::Cos(Ra);
    const double Dx=FMath::Sin(La),Dy=FMath::Cos(La);
    const double Edge=Core*.6;
    FNgSlab St[3];
    St[0]=NgSlabMid(X0,Y0,Dx,Dy,W0,0.,Edge,Core);
    St[1]=NgSlabMid(X0+Dx*(Len-.5),Y0+Dy*(Len-.5),Dx,Dy,W1,.55,Edge,Core);
    St[2]=NgSlabMid(X0+Dx*Len,Y0+Dy*Len,Dx,Dy,W1-.45,.55,Edge*.7,Edge*.7+.1);
    for(int32 Sd=0;Sd<2;++Sd)
    {
        NgSolidIn(Geo,FVector(0.,Sd?1.:-1.,0.),FVector(0.,0.,1.),FVector(1.,0.,0.),NgBrass(),St,3,.6,.5,false,true);
    }
}

inline void NgFrame(Reef::FReefMesh& Geo)
{
    const int32 Sides=36;
    const double Fz=NgFieldZ;
    // Enamel, a dark seat, the lit channel, then the rolled brass bezel.
    NgRevolve(Geo,NgEnamel(),Sides,{{0.,Fz,1.5f},{18.25,Fz,.78f}});
    NgRevolve(Geo,NgSocket(),Sides,{{18.25,Fz,.8f},{18.6,2.5,1.f}});
    NgRevolve(Geo,NgGlow(),Sides,{{18.6,2.5,1.f},{20.3,2.55,1.f}});
    NgRevolve(Geo,NgBrass(),Sides,{{20.3,2.55,.50f},{20.6,3.0,.95f},{21.15,3.05,1.05f}});
    NgRevolve(Geo,NgBrass(),Sides,{{21.15,3.05,.80f},{21.6,3.3,1.12f},{22.45,3.05,1.0f},{23.,2.3,.85f}});
    NgRevolve(Geo,NgBrass(),Sides,{{23.,2.3,.82f},{23.,-2.3,.82f}},false);

    // Crest: a ridged spire between two stepped pairs of rays, rooted inside the bezel.
    NgSolid(Geo,NgGold(),{
        {-3.1,21.0,3.1,21.0,1.4,2.6},
        {-2.9,24.0,2.9,24.0,1.4,2.75},
        {-2.6,27.0,2.6,27.0,1.3,2.7},
        {0.,30.95,0.,30.95,0.,.4}},.5,false);
    NgCrestRay(Geo,12.5,17.,7.7,2.35,2.1,2.2);
    NgCrestRay(Geo,23.0,30.,6.9,2.2,1.95,1.75);

    // Keel: a spearhead clasp over the bezel with a shorter barb each side.
    NgSolid(Geo,NgGold(),{
        {-3.4,-18.0,3.4,-18.0,1.2,1.3},
        {-4.4,-19.2,4.4,-19.2,3.85,4.5},
        {-4.0,-23.2,4.0,-23.2,3.85,4.7},
        {-2.3,-27.4,2.3,-27.4,2.6,3.5},
        {0.,-30.95,0.,-30.95,0.,.3}},.5,false);
    NgSolid(Geo,NgBrass(),{
        {3.0,-18.5,9.6,-16.6,1.6,1.7},
        {3.0,-19.7,10.6,-17.9,3.45,3.8},
        {2.8,-23.4,7.6,-22.6,3.45,3.8},
        {1.6,-28.0,1.6,-28.0,.8,1.2}},.42,true);
}

// ---------------------------------------------------------------- plinth
// Hexagon with faces centred on +X and every 60 degrees; corners are chamfered.
struct FNgHex { double Rad,Z; float Lum; };

constexpr double NgHexCut=.075;   // share of each side taken by the corner chamfer

inline FVector NgHexAt(int32 Corner,double Rad,double Z)
{
    // Corner 0..11: pairs around each true vertex, vertices at 30+60k degrees.
    const int32 Vx=(Corner/2)%6;
    const double A0=NgRad(30.+60.*Vx),A1=NgRad(30.+60.*Vx+((Corner&1)?60.:-60.));
    const double X0=FMath::Cos(A0),Y0=FMath::Sin(A0),X1=FMath::Cos(A1),Y1=FMath::Sin(A1);
    return FVector(Rad*NgMix(X0,X1,NgHexCut),Rad*NgMix(Y0,Y1,NgHexCut),Z);
}

// Sweeps a profile (walked from the bottom outside, up and inward) around the hexagon.
// Rows of one call are smoothed together; the twelve upright edges stay crisp.
inline void NgHexBand(Reef::FReefMesh& Geo,const Reef::FPaint& Ink,std::initializer_list<FNgHex> Prof,float SideLum=1.f)
{
    const FNgHex* Src=Prof.begin();
    const int32 Num=int32(Prof.size());
    for(int32 Cn=0;Cn<12;++Cn)
    {
        FNgGrid Grid;
        NgGridInit(Grid,Num,2,false);
        const float Tone=(Cn&1)?1.f:SideLum;
        for(int32 Row=0;Row<Num;++Row)
        {
            const FNgHex& P0=Src[Row>0?Row-1:Row];
            const FNgHex& P1=Src[Row<Num-1?Row+1:Row];
            const double Or=P1.Z-P0.Z,Oz=-(P1.Rad-P0.Rad);
            for(int32 Col=0;Col<2;++Col)
            {
                const FVector At=NgHexAt((Cn+Col)%12,Src[Row].Rad,Src[Row].Z);
                const FVector Mid=NgHexAt(Cn,1.,0.)+NgHexAt((Cn+1)%12,1.,0.);
                NgGridSet(Grid,Row,Col,At,FVector(Mid.X*Or,Mid.Y*Or,Oz*1.7),Src[Row].Lum*Tone);
            }
        }
        NgEmit(Geo,Grid,Ink);
    }
}

// A V inlay on a plinth face: parallel edges, level top cut, mitred point.
inline void NgChevron(FNgPen& Pen,const Reef::FPaint& Ink,double TopZ,double TipZ,double Spread,double Band,double Ht)
{
    // Spread is the half span of the lower edge at TopZ; Band its vertical thickness.
    const double Slope=(TopZ-TipZ)/Spread;
    const double Inner=(TopZ-TipZ-Band)/Slope;
    const FNgRail Rl[3]={{-Inner,TopZ,-Spread,TopZ,1.},{0.,TipZ+Band,0.,TipZ,1.},{Inner,TopZ,Spread,TopZ,1.}};
    NgWebN(Pen,Ink,NgSty(NgCutMount,Ht,1,NgOpen,.55,.3),Rl,3);
}

// One swept cradle fin in the YZ plane, following an ellipse about (Cy,Cz) from its
// foot (straight below the centre) round to an upright tip. Sgn picks the +Y or -Y cluster.
inline void NgFin(Reef::FReefMesh& Geo,const Reef::FPaint& Ink,double Sgn,double Cy,double Cz,double Ry,double Rz,
    double W0,double W1,double Core)
{
    const int32 Steps=6;
    FNgSlab St[8];
    for(int32 Ix=0;Ix<=Steps;++Ix)
    {
        const double Tt=double(Ix)/double(Steps);
        const double An=NgRad(NgMix(-90.,0.,Tt));
        const double Ca=FMath::Cos(An),Sa=FMath::Sin(An);
        // Outward normal of the ellipse.
        double Nx=Ca/Ry,Ny=Sa/Rz;
        const double Ln=FMath::Sqrt(Nx*Nx+Ny*Ny);
        Nx/=Ln;Ny/=Ln;
        const double Px=Cy+Ry*Ca,Pz=Cz+Rz*Sa-(Ix==Steps?.7:0.);
        // A faces the cradle, B is the back of the blade; the foot tapers into the deck.
        const double Wd=NgMix(W0,W1,Tt);
        const double Fore=Ix==0?-.2:Wd*(Ix==1?.8:1.),Back=Ix==0?Wd+1.2:Wd;
        const double Th=Core*NgMix(1.08,.92,Tt);
        St[Ix]=NgSlabAt(Px-Nx*Fore,Pz-Ny*Fore,Px+Nx*Back,Pz+Ny*Back,Th*.7,Th);
        if(Ix==Steps)
        {
            St[Ix+1]=NgSlabAt(Px-Wd+.55,Cz,Px+Wd-.55,Cz,Th*.55,Th*.62);
        }
    }
    NgSolidIn(Geo,FVector(0.,Sgn,0.),FVector(0.,0.,1.),FVector(1.,0.,0.),Ink,St,Steps+2,.55,.5,false,true);
}

inline FNgPen NgFacePen(Reef::FReefMesh& Geo,double Deg,double Dist)
{
    const double An=NgRad(Deg);
    FNgPen Pen;
    Pen.Geo=&Geo;
    Pen.Ez=FVector(FMath::Cos(An),FMath::Sin(An),0.);
    Pen.Ey=FVector(0.,0.,1.);
    Pen.Ex=NgCross(Pen.Ez,Pen.Ey);
    Pen.Org=Pen.Ez*Dist;
    return Pen;
}

inline void NgPlinth(Reef::FReefMesh& Geo)
{
    const Reef::FPaint Brass=NgBrass(),Gold=NgGold(),Indigo=NgIndigo();
    // Brass foot; the skirt runs below ground for slopes. Rad 46.6 puts chamfered corners at 45.
    NgHexBand(Geo,Brass,{{45.6,-10.,.55f},{46.6,-1.5,.78f},{46.6,3.0,.95f}},1.08f);
    NgHexBand(Geo,Brass,{{46.6,3.0,1.05f},{45.2,4.5,1.15f}},1.08f);
    NgHexBand(Geo,Brass,{{45.2,4.5,.95f},{41.4,4.9,.70f}});
    // Waisted indigo body.
    NgHexBand(Geo,Indigo,{{41.4,4.9,.72f},{40.1,6.2,.86f},{39.3,7.9,1.0f},{39.1,9.6,1.08f},{39.5,11.4,1.0f},{40.6,13.0,.70f}},1.35f);
    // Overhanging cap: shadow line, gilt bead, enamel fascia, brass lip.
    NgHexBand(Geo,NgBrassDark(),{{40.6,13.0,.6f},{42.8,13.3,.8f}});
    NgHexBand(Geo,Gold,{{42.8,13.3,.9f},{43.5,13.9,1.1f},{43.5,14.4,1.f}});
    NgHexBand(Geo,Indigo,{{43.5,14.4,.95f},{43.5,15.7,1.15f}},1.3f);
    NgHexBand(Geo,Brass,{{43.5,15.7,1.0f},{42.2,17.1,1.15f}},1.08f);
    NgHexBand(Geo,Brass,{{42.2,17.1,1.08f},{39.0,17.2,1.0f}});
    NgHexBand(Geo,NgBrassDark(),{{39.0,17.2,.9f},{38.4,16.5,.7f}});
    NgHexBand(Geo,NgEnamel(),{{38.4,16.5,.75f},{12.5,16.5,1.15f}});
    // Lit hexagonal seal under the keel.
    NgHexBand(Geo,Brass,{{12.5,16.5,.8f},{11.8,17.5,1.1f},{10.4,17.6,1.05f},{9.7,17.0,.7f}});
    NgHexBand(Geo,NgGlow(),{{9.7,17.0,.9f},{7.6,17.0,1.1f}});
    NgHexBand(Geo,NgGlowSoft(),{{7.6,17.0,.8f},{6.8,17.7,1.f},{0.,18.1,1.3f}});

    // Nested chevrons clasped over the front and back faces, in line with the medal.
    for(int32 Fc=0;Fc<2;++Fc)
    {
        FNgPen Pen=NgFacePen(Geo,180.*Fc,35.3);
        Pen.Sink=2.4;
        NgChevron(Pen,Gold,14.0,4.2,13.0,3.7,1.45);
        NgChevron(Pen,Gold,14.0,9.1,6.5,2.5,1.2);
    }

    // Twin cradles of three swept fins, tallest innermost.
    for(int32 Sd=0;Sd<2;++Sd)
    {
        const double Sgn=Sd?-1.:1.;
        NgFin(Geo,Gold,Sgn,13.0,28.0,10.5,11.6,2.6,2.0,3.6);
        NgFin(Geo,Brass,Sgn,17.4,25.0,10.0,8.8,2.5,1.9,2.95);
        NgFin(Geo,NgGoldDeep(),Sgn,21.8,22.3,9.4,6.3,2.4,1.8,2.3);
    }
}

// ---------------------------------------------------------------- motifs
// Sketch space: enamel radius 10, +X right, +Y up. Heights in cm above the enamel.

// Signal Chief and Watch Officer: hooded cowl over a lit transmitter.
inline void NgStealth(FNgPen& Pen)
{
    const Reef::FPaint Gold=NgGold(),Shade=NgGoldDeep();

    // Mantle: two draped falls, each split by a fold, stepping out below the eaves.
    NgWeb2(Pen,Gold,NgSty(NgCutFold,1.5,2,NgCapA,.35,1.6),{
        {5.2,1.55,7.7,2.05,.8},
        {5.65,.6,8.5,.9,1.},
        {6.05,-.6,8.85,-.7,1.},
        {6.45,-2.6,8.7,-3.1,1.},
        {6.4,-4.5,7.85,-5.3,.95},
        {5.75,-6.3,6.5,-6.95,.9},
        {4.4,-8.4,4.4,-8.4,.8}});

    // Cowl: a pointed arch rising to a ridge on the centre seam.
    NgWeb2(Pen,Gold,NgSty(NgCutGem,2.6,2,NgCapB,.45,1.2),{
        {0.,9.75,0.,5.6,1.},
        {1.1,8.7,.95,5.15,.87},
        {2.25,7.35,1.95,4.4,.80},
        {3.3,5.9,2.8,3.65,.76},
        {4.25,4.6,3.4,3.1,.74},
        {5.3,3.6,4.0,2.7,.73},
        {6.9,2.95,5.3,2.45,.70}});

    // Lattice mast.
    const double TopY=-.6,FootY=-8.7,FootX=2.8;
    auto LegX=[TopY,FootY,FootX](double Y){return FootX*(TopY-Y)/(TopY-FootY);};
    const double Bay[3]={-3.9,-6.2,-8.4};
    for(int32 Ix=0;Ix<3;++Ix)
    {
        const double Lx=LegX(Bay[Ix]);
        NgBar(Pen,Shade,NgCutSlab,.95,-Lx,Bay[Ix],Lx,Bay[Ix],Ix==2?.36:.30,NgOpen);
    }
    for(int32 Ix=0;Ix<2;++Ix)
    {
        const double Ya=Bay[Ix],Yb=Bay[Ix+1],Xa=LegX(Ya),Xb=LegX(Yb);
        NgBar(Pen,Shade,NgCutRidge,.85,-Xa,Ya,Xb,Yb,.36,NgOpen);
        NgBar(Pen,Shade,NgCutRidge,.70,Xa,Ya,-Xb,Yb,.36,NgOpen);
    }
    NgStroke2(Pen,Gold,NgSty(NgCutGem,1.35,1,NgCapB,.25,.5),{{.1,TopY+.3,.40},{FootX,FootY,.58}});

    // Signal: three arcs a side around a hot core.
    const FNgSty Wave=NgSty(NgCutSoft,1.0,1,NgOpen,.22,.5);
    for(int32 Sd=0;Sd<2;++Sd)
    {
        Pen.Mir=Sd?-1.:1.;
        NgArc(Pen,NgGlow(),Wave,0.,-.1,2.6,-42.,34.,.32,6,1.);
        NgArc(Pen,NgGlow(),Wave,0.,-.1,3.75,-46.,34.,.34,8,1.);
        NgArc(Pen,NgGlow(),Wave,0.,-.1,4.9,-50.,25.,.36,8,1.);
    }
    Pen.Mir=1.;
    NgOval(Pen,NgGlowSoft(),NgBossStud,.8,0.,.7,1.7,1.7,0.,16);
    NgOval(Pen,NgGlowHot(),NgBossBead,2.0,0.,.7,1.3,1.3,0.,16);
}

// Ranger: horned owl mask.
inline void NgOwl(FNgPen& Pen)
{
    const Reef::FPaint Gold=NgGold(),Shade=NgGoldDeep();
    const double Ex=3.5,Ey=-.6;

    // Crown of the head behind the brow: an arched band over a sunken plate.
    NgWeb(Pen,Shade,NgSty(NgCutSlab,.8,1,NgOpen,.4,1.),{
        {-3.6,4.6,-3.6,3.6,1.},{0.,4.75,0.,1.5,1.},{3.6,4.6,3.6,3.6,1.}});
    NgStroke(Pen,Gold,NgSty(NgCutSoft,1.2,2,NgOpen,.35,.8),{{-4.0,4.7,.5},{-2.2,5.5,.62},{0.,5.8,.68},{2.2,5.5,.62},{4.0,4.7,.5}});

    // Lower tier of cheek feathers sweeping to the chin.
    NgStroke2(Pen,Shade,NgSty(NgCutFold,1.15,2,NgOpen,.35,1.2),{
        {7.9,-1.6,0.},{7.3,-3.7,.85},{5.7,-5.6,1.05},{3.6,-6.9,.9},{.9,-8.1,0.}});

    // Chin shield.
    NgWeb(Pen,Gold,NgSty(NgCutGem,1.5,1,NgCapA,.45,1.),{
        {-2.3,-4.3,2.3,-4.3,.9},{-2.9,-5.3,2.9,-5.3,1.},{-1.8,-7.3,1.8,-7.3,1.},{0.,-9.5,0.,-9.5,1.}});

    // Facial discs cupping the eyes.
    for(int32 Sd=0;Sd<2;++Sd)
    {
        Pen.Mir=Sd?-1.:1.;
        TArray<FNgKnot> Kn;
        const double Deg[7]={68.,38.,6.,-30.,-66.,-102.,-138.};
        const double Wd[7]={.7,1.0,1.15,1.2,1.12,.85,0.};
        const double Rr[7]={3.5,3.35,3.35,3.35,3.3,3.2,3.0};
        for(int32 Ix=0;Ix<7;++Ix)
        {
            const double An=NgRad(Deg[Ix]);
            FNgKnot Now={Ex+Rr[Ix]*FMath::Cos(An),Ey+Rr[Ix]*FMath::Sin(An),Wd[Ix]};
            Kn.Add(Now);
        }
        NgStrokeN(Pen,Gold,NgSty(NgCutPad,1.6,2,NgOpen,.55,1.4),Kn.GetData(),Kn.Num());
    }
    Pen.Mir=1.;

    // Eyes.
    NgOval2(Pen,NgSocket(),NgBossTable,.75,Ex,Ey,2.5,2.5,0.,18,.3);
    NgOval2(Pen,Gold,NgBossBead,1.75,Ex-.12,Ey-.05,1.62,1.62,0.,14);

    // Horned brow.
    NgWeb2(Pen,Gold,NgSty(NgCutGem,2.15,2,NgOpen,.45,1.2),{
        {0.,2.8,0.,-.8,1.},
        {.8,3.5,1.5,.75,1.},
        {1.9,4.4,2.9,1.72,1.},
        {3.2,5.25,4.5,1.75,1.},
        {4.5,6.0,6.0,2.75,.97},
        {5.6,6.65,6.85,4.6,.93},
        {6.45,7.05,6.45,7.05,.9}});

    // Beak.
    NgWeb(Pen,Gold,NgSty(NgCutRidge,2.75,1,NgOpen,.4,.8),{
        {0.,2.5,0.,2.5,.8},{-1.25,.4,1.25,.4,1.},{-.85,-2.3,.85,-2.3,1.},{0.,-5.8,0.,-5.8,.9}});
}

// Outrider: hare at full stretch, heading right.
inline void NgHare(FNgPen& Pen)
{
    const Reef::FPaint Gold=NgGold(),Shade=NgGoldDeep();
    NgPose(Pen,4.,1.,.3,-.7);

    // Far ear and far foreleg sit low and a shade darker.
    NgStroke(Pen,Shade,NgSty(NgCutSoft,1.0,3,NgOpen,.4,1.),{{4.9,4.0,.4},{3.2,4.95,.75},{.9,5.6,.82},{-1.4,5.8,.55},{-3.3,5.6,0.}});
    NgStroke(Pen,Shade,NgSty(NgCutSoft,.95,2,NgRoundB,.3,.8),{{3.4,.6,.85},{5.0,.05,.58},{6.6,.0,.46},{7.8,-.6,.42},{8.4,-1.3,.36}});

    // Scut.
    NgOval(Pen,Gold,NgBossBead,1.4,-6.8,.9,1.05,.95,20.,10);

    // Body from chest to rump: arched back, tucked belly.
    NgWeb(Pen,Gold,NgSty(NgCutSoft,1.45,2,NgRoundA,.75,1.5),{
        {4.5,3.0,4.9,1.0,.9},
        {3.2,3.4,4.1,-.5,1.},
        {1.3,3.45,2.1,-1.3,1.},
        {-.9,3.3,-.2,-1.15,1.},
        {-3.0,3.0,-2.4,-1.5,1.},
        {-4.9,2.25,-4.4,-1.9,1.},
        {-6.15,1.0,-5.8,-1.3,.95},
        {-6.5,-.3,-6.5,-.3,.9}});

    // Near foreleg, reaching.
    NgStroke(Pen,Gold,NgSty(NgCutSoft,1.72,2,NgRoundAB,.35,.8),{{2.9,.3,.85},{3.8,-1.05,.7},{5.1,-1.8,.54},{6.4,-2.1,.46},{7.2,-2.85,.42},{7.5,-3.4,.36}});

    // Hind leg driving back: gaskin, hock, long foot.
    NgStroke(Pen,Gold,NgSty(NgCutSoft,1.75,2,NgRoundB,.35,.8),{
        {-2.9,-1.2,1.25},{-3.6,-2.6,.95},{-4.8,-3.4,.68},{-5.8,-3.9,.62},{-6.5,-4.6,.54},{-7.0,-5.2,.44}});
    // Haunch, parted from the flank by an incised curve.
    NgSeam(Pen,1.6,-3.8,-.5,2.68,2.23,40.,-36.,56.,.3,8);
    NgOval(Pen,Gold,NgBossPad,2.1,-3.8,-.5,2.6,2.15,40.,18,.6);

    // Neck rising out of the shoulders into the head.
    NgWeb(Pen,Gold,NgSty(NgCutSoft,2.0,3,NgRoundB,.5,1.),{
        {2.3,2.4,3.3,.5,.62},
        {3.7,3.9,5.0,1.6,.92},
        {5.3,4.85,6.0,1.95,1.},
        {6.9,4.4,7.0,2.05,1.},
        {7.9,3.5,7.6,2.2,.95}});
    // Near ear with a chiselled fold.
    NgStroke(Pen,Gold,NgSty(NgCutFold,2.3,2,NgOpen,.35,1.),{{5.6,4.0,.2},{5.0,5.0,.62},{4.2,5.95,.85},{2.5,7.1,.92},{.3,7.85,.62},{-1.6,8.05,0.}});
    NgOval(Pen,NgSocket(),NgBossInlay,2.14,6.45,3.55,.5,.38,-15.,10);
}

// Draws a convex cell in from its edges by about Gap, then raises it as a bevelled scute.
inline void NgScute(FNgPen& Pen,const Reef::FPaint& Ink,const TArray<FNgPt>& Cell,double Gap,double Ht)
{
    const int32 Num=Cell.Num();
    // Area centroid.
    double Cx=0.,Cy=0.,Area=0.,Perim=0.;
    for(int32 Ix=0;Ix<Num;++Ix)
    {
        const FNgPt& P0=Cell[Ix];const FNgPt& P1=Cell[(Ix+1)%Num];
        const double Cr=P0.X*P1.Y-P1.X*P0.Y;
        Area+=Cr;Cx+=(P0.X+P1.X)*Cr;Cy+=(P0.Y+P1.Y)*Cr;
        Perim+=NgDist(P0.X,P0.Y,P1.X,P1.Y);
    }
    if(Area<1.e-6 || Perim<1.e-6){return;}
    Cx/=3.*Area;Cy/=3.*Area;
    // Scaling about the centroid by the mean inscribed radius can never fold an edge.
    const double Keep=1.-NgMin(Gap/(Area/Perim),.4);
    TArray<FNgPt> Rim;
    for(int32 Ix=0;Ix<Num;++Ix)
    {
        FNgPt Pt={Cx+(Cell[Ix].X-Cx)*Keep,Cy+(Cell[Ix].Y-Cy)*Keep};
        Rim.Add(Pt);
    }
    NgBoss(Pen,Ink,NgBossPlate,Ht,.38,Rim,Cx,Cy);
}

// Clips a convex polygon to the inside of a convex counter-clockwise boundary.
inline void NgClipConvex(TArray<FNgPt>& Poly,const TArray<FNgPt>& Bound)
{
    TArray<FNgPt> Next;
    for(int32 Ed=0;Ed<Bound.Num() && Poly.Num()>2;++Ed)
    {
        const FNgPt B0=Bound[Ed],B1=Bound[(Ed+1)%Bound.Num()];
        const double Ex=B1.X-B0.X,Ey=B1.Y-B0.Y;
        Next.Reset();
        for(int32 Ix=0;Ix<Poly.Num();++Ix)
        {
            const FNgPt P=Poly[Ix],Q=Poly[(Ix+1)%Poly.Num()];
            const double Dp=Ex*(P.Y-B0.Y)-Ey*(P.X-B0.X),Dq=Ex*(Q.Y-B0.Y)-Ey*(Q.X-B0.X);
            if(Dp>=0.){Next.Add(P);}
            if((Dp>=0.)!=(Dq>=0.))
            {
                const double Tt=Dp/(Dp-Dq);
                FNgPt X={P.X+(Q.X-P.X)*Tt,P.Y+(Q.Y-P.Y)*Tt};
                Next.Add(X);
            }
        }
        Poly=Next;
    }
}

inline FNgRail NgShellLip(double Cx,double Rx,double By,double Lip,double Tt,double Trim)
{
    const double U=Tt*2.-1.;
    const double X=Cx+U*(Rx+.6-Trim);
    const double Bow=(U*U)*.8-.55;
    FNgRail Rl={X-U*.55,Lip+.12+Bow*.6-Trim,X,By-.6+Bow+Trim,1.};
    return Rl;
}

// Warden: high-domed tortoise walking right.
inline void NgTortoise(FNgPen& Pen)
{
    const Reef::FPaint Gold=NgGold(),Shade=NgGoldDeep();
    const double Cx=-1.1,By=-1.3,Rx=6.5,Ry=7.6,Lip=.1;

    // Far legs.
    NgWeb(Pen,Shade,NgSty(NgCutSoft,.85,1,NgCapB,.4,1.),{{-3.9,-1.5,-2.0,-1.5,1.},{-3.6,-4.3,-2.0,-4.3,1.},{-3.6,-5.2,-1.5,-5.2,1.}});
    NgWeb(Pen,Shade,NgSty(NgCutSoft,.85,1,NgCapB,.4,1.),{{3.6,-1.5,5.3,-1.5,1.},{4.4,-4.3,5.9,-4.3,1.},{4.4,-5.2,6.4,-5.2,1.}});
    // Tail.
    NgStroke(Pen,Shade,NgSty(NgCutSoft,.9,2,NgOpen,.3,.8),{{-6.6,-1.6,.75},{-7.9,-2.2,.45},{-8.9,-3.0,0.}});
    // Neck and head, reaching out from under the shell.
    NgStroke(Pen,Gold,NgSty(NgCutSoft,1.25,3,NgOpen,.45,1.),{{3.2,-1.3,1.05},{5.4,-1.0,.9},{6.6,-.2,.95}});
    NgBlob(Pen,Gold,NgBossPad,1.7,.5,2,{{5.9,-.9},{6.0,.7},{7.0,1.55},{8.2,1.45},{9.0,.6},{8.9,-.35},{7.9,-.95},{6.8,-1.15}});
    NgOval(Pen,NgSocket(),NgBossInlay,1.84,7.75,.6,.38,.36,0.,10);

    // Plastron and near legs.
    NgStroke(Pen,Shade,NgSty(NgCutSoft,1.1,2,NgCapAB,.35,1.),{{-5.4,-2.2,.5},{-1.1,-2.75,.65},{3.4,-2.2,.5}});
    NgWeb(Pen,Gold,NgSty(NgCutPad,1.6,2,NgCapB,.5,1.),{
        {-6.3,-1.6,-3.9,-1.6,1.},{-6.5,-3.4,-4.4,-3.4,1.},{-6.6,-4.9,-4.6,-4.9,1.},{-6.8,-5.8,-4.2,-5.8,1.}});
    NgWeb(Pen,Gold,NgSty(NgCutPad,1.6,2,NgCapB,.5,1.),{
        {1.0,-1.6,3.5,-1.6,1.},{1.5,-3.4,3.6,-3.4,1.},{1.7,-4.9,3.7,-4.9,1.},{1.6,-5.8,4.3,-5.8,1.}});

    // Shell. Everything above the lip rides on one dome.
    Pen.Wx=Cx;Pen.Wy=By;Pen.Wrx=Rx*1.08;Pen.Wry=Ry*1.08;Pen.Wh=1.5;
    TArray<FNgPt> Dome;
    const int32 Segs=14;
    for(int32 Ix=0;Ix<=Segs;++Ix)
    {
        const double An=NgPi*double(Ix)/double(Segs);
        FNgPt Pt={Cx+Rx*FMath::Cos(An),By+Ry*FMath::Sin(An)};
        Dome.Add(Pt);
    }
    NgBoss(Pen,NgRecess(),NgBossBead,.8,.3,Dome,Cx,By+Ry*.3);

    // Honeycomb of scutes clipped to the carapace.
    TArray<FNgPt> Bound;
    const double Sn=(Lip-By)/Ry,A0=FMath::Atan2(Sn,FMath::Sqrt(1.-Sn*Sn));
    for(int32 Ix=0;Ix<=14;++Ix)
    {
        const double An=NgMix(A0,NgPi-A0,double(Ix)/14.);
        FNgPt Pt={Cx+(Rx+.12)*FMath::Cos(An),By+(Ry+.12)*FMath::Sin(An)};
        Bound.Add(Pt);
    }
    const double Hs=2.05,Hw=Hs*1.5,Hh=Hs*1.7320508;
    for(int32 Col=-2;Col<=2;++Col)
    {
        for(int32 Row=-1;Row<=2;++Row)
        {
            const double Hx=Cx+Hw*Col,Hy=Lip+Hh*(.5+Row)+((Col+2)%2==1?Hh*.5:0.);
            TArray<FNgPt> Cell;
            NgOvalRim(Cell,Hx,Hy,Hs,Hs,0.,6);
            NgClipConvex(Cell,Bound);
            // Weld near-coincident corners left by the clip.
            TArray<FNgPt> Clean;
            for(int32 Ix=0;Ix<Cell.Num();++Ix)
            {
                if(Clean.Num() && NgDist(Clean[Clean.Num()-1].X,Clean[Clean.Num()-1].Y,Cell[Ix].X,Cell[Ix].Y)<.45){continue;}
                Clean.Add(Cell[Ix]);
            }
            while(Clean.Num()>2 && NgDist(Clean[0].X,Clean[0].Y,Clean[Clean.Num()-1].X,Clean[Clean.Num()-1].Y)<.45)
            {
                Clean.RemoveAt(Clean.Num()-1);
            }
            if(Clean.Num()<3){continue;}
            double Area=0.;
            for(int32 Ix=0;Ix<Clean.Num();++Ix)
            {
                const FNgPt& P=Clean[Ix];const FNgPt& Q=Clean[(Ix+1)%Clean.Num()];
                Area+=.5*(P.X*Q.Y-Q.X*P.Y);
            }
            if(Area<1.6){continue;}
            NgScute(Pen,Gold,Clean,.17,1.5);
        }
    }
    Pen.Wh=0.;

    // Dark bed under the marginal rim, then the rim itself in five flared plates.
    FNgRail Bed[7];
    for(int32 K=0;K<7;++K){Bed[K]=NgShellLip(Cx,Rx,By,Lip,double(K)/6.,.25);}
    NgWebN(Pen,NgRecess(),NgSty(NgCutSlab,1.2,1,NgCapAB,.3,.8),Bed,7);
    for(int32 Ix=0;Ix<5;++Ix)
    {
        FNgRail Rl[3];
        for(int32 K=0;K<3;++K){Rl[K]=NgShellLip(Cx,Rx,By,Lip,(double(Ix)+.14+.36*K)/5.,0.);}
        NgWebN(Pen,Gold,NgSty(NgCutSlab,1.8,1,NgCapAB,.22,.8),Rl,3);
    }
}

// Captain: stag head facing forward under a wide rack.
inline void NgStag(FNgPen& Pen)
{
    const Reef::FPaint Gold=NgGold(),Shade=NgGoldDeep();

    // Neck, flaring down toward the keel.
    NgWeb(Pen,Shade,NgSty(NgCutGem,1.0,2,NgCapB,.4,1.),{
        {-2.0,-3.0,2.0,-3.0,1.},{-2.3,-5.2,2.3,-5.2,1.},{-3.0,-7.0,3.0,-7.0,1.},{-3.5,-8.2,3.5,-8.2,.95},{-1.6,-9.2,1.6,-9.2,.9}});

    // Antlers: a sweeping beam and three tines a side.
    const FNgSty Beam=NgSty(NgCutSoft,1.6,3,NgOpen,.5,1.1);
    const FNgSty Tine=NgSty(NgCutSoft,1.4,2,NgOpen,.4,1.0);
    NgStroke2(Pen,Gold,Beam,{{1.3,.2,.8},{2.3,1.35,.76},{3.9,2.05,.72},{5.4,3.1,.68},{6.3,4.6,.62},{6.5,6.0,.5},{6.1,7.25,0.}});
    NgStroke2(Pen,Gold,Tine,{{2.6,1.5,.58},{2.3,2.9,.52},{2.45,4.2,.4},{3.0,5.3,0.}});
    NgStroke2(Pen,Gold,Tine,{{4.7,2.6,.58},{4.45,4.3,.52},{4.5,6.0,.42},{4.85,7.9,0.}});
    NgStroke2(Pen,Gold,Tine,{{5.9,3.85,.56},{7.1,4.45,.48},{7.85,5.4,0.}});

    // Ears.
    NgStroke2(Pen,Gold,NgSty(NgCutFold,1.5,3,NgOpen,.35,1.),{{2.2,-1.1,.5},{3.6,-1.25,1.0},{5.0,-1.0,.8},{6.3,-.2,0.}});

    // Long tapering face.
    NgWeb(Pen,Gold,NgSty(NgCutSoft,1.95,2,NgCapAB,.6,1.),{
        {-1.3,1.0,1.3,1.0,.9},
        {-2.6,.1,2.6,.1,1.},
        {-3.0,-1.6,3.0,-1.6,1.},
        {-2.55,-3.2,2.55,-3.2,1.},
        {-1.75,-4.9,1.75,-4.9,1.},
        {-1.45,-6.4,1.45,-6.4,1.},
        {-1.5,-7.4,1.5,-7.4,1.},
        {-1.0,-8.2,1.0,-8.2,.95}});
    // Brow ridge and nose bridge; only the crown of this wide ridge clears the face.
    NgWeb(Pen,Gold,NgSty(NgCutRidge,2.9,2,NgOpen,.3,.8),{
        {0.,1.0,0.,1.0,.8},{-2.2,-.5,2.2,-.5,1.},{-1.3,-2.6,1.3,-2.6,1.},{-1.1,-5.6,1.1,-5.6,.97},{0.,-7.2,0.,-7.2,.9}});
    // Eyes and muzzle.
    for(int32 Sd=0;Sd<2;++Sd)
    {
        Pen.Mir=Sd?-1.:1.;
        NgStroke(Pen,NgSocket(),NgSty(NgCutSlab,2.12,2,NgOpen,.1,.3),{{1.0,-3.1,0.},{1.55,-2.6,.38},{2.1,-2.0,0.}});
    }
    Pen.Mir=1.;
    NgBlob(Pen,NgSocket(),NgBossInlay,2.1,.2,2,{{-1.0,-6.95},{1.0,-6.95},{.75,-7.75},{0.,-8.15},{-.75,-7.75}});
}

// A flight feather from root to tip, bowed sideways by Bow.
inline void NgPlume(FNgPen& Pen,const Reef::FPaint& Ink,double Ht,double Ax,double Ay,double Bx,double By,double W,double Bow)
{
    const double Dx=Bx-Ax,Dy=By-Ay,Len=NgMax(FMath::Sqrt(Dx*Dx+Dy*Dy),1.e-6);
    const double Nx=-Dy/Len*Bow,Ny=Dx/Len*Bow;
    const FNgKnot Kn[4]={
        {Ax,Ay,W*.35},
        {Ax+Dx*.36+Nx,Ay+Dy*.36+Ny,W},
        {Ax+Dx*.72+Nx*.8,Ay+Dy*.72+Ny*.8,W*.78},
        {Bx,By,0.}};
    NgStrokeN(Pen,Ink,NgSty(NgCutFold,Ht,2,NgOpen,.3,1.3),Kn,4);
}

// Ascendant: crane rising on spread wings.
inline void NgCrane(FNgPen& Pen)
{
    const Reef::FPaint Gold=NgGold(),Shade=NgGoldDeep();

    // Far wing, behind the neck.
    const double FarTip[5][2]={{6.9,5.0},{8.5,3.2},{9.2,.7},{8.8,-2.0},{7.2,-4.4}};
    for(int32 Ix=4;Ix>=0;--Ix)
    {
        const double Fi=double(Ix);
        NgPlume(Pen,Shade,.75+.14*(4.-Fi),1.0+.1*Fi,-3.0-.25*Fi,FarTip[Ix][0],FarTip[Ix][1],1.5,-.7);
    }
    NgStroke(Pen,Shade,NgSty(NgCutSoft,1.55,2,NgOpen,.5,1.2),{{.6,-3.0,1.0},{3.3,-.9,1.6},{5.0,1.6,1.15},{6.4,4.2,0.}});

    // Near wing, longest primary on top.
    const double NearTip[6][2]={{-5.3,7.7},{-7.5,5.6},{-8.9,2.9},{-9.3,0.},{-8.6,-2.9},{-6.8,-5.3}};
    for(int32 Ix=5;Ix>=0;--Ix)
    {
        const double Fi=double(Ix);
        NgPlume(Pen,Gold,.8+.13*(5.-Fi),-.8-.1*Fi,-3.0-.2*Fi,NearTip[Ix][0],NearTip[Ix][1],1.6,.9);
    }
    // Coverts along the leading edge, parted from the flight feathers by a shadow line.
    NgStroke(Pen,NgRecess(),NgSty(NgCutSlab,1.6,2,NgOpen,.2,1.),{{-1.6,-4.3,0.},{-3.15,-1.6,1.8},{-4.35,1.7,1.45},{-5.1,5.0,0.}});
    NgStroke(Pen,Gold,NgSty(NgCutPad,1.95,2,NgOpen,.5,1.2),{{.2,-3.9,1.0},{-1.3,-2.8,1.45},{-2.8,-1.2,1.65},{-3.95,1.9,1.3},{-4.9,5.6,0.}});

    // Trailing plume, then tail, breast and neck in one sweep.
    NgStroke(Pen,Shade,NgSty(NgCutFold,1.5,2,NgOpen,.3,1.),{{.6,-4.6,.8},{.7,-6.6,.6},{.2,-8.2,.35},{-.4,-9.3,0.}});
    NgStroke(Pen,NgRecess(),NgSty(NgCutSlab,2.08,2,NgOpen,.15,.4),{{-1.75,-5.0,0.},{-1.6,-3.6,.42},{-.6,-1.6,.42},{.45,-.3,.36},{.6,1.0,0.}});
    NgStroke(Pen,Gold,NgSty(NgCutPad,2.4,3,NgCapB,.45,1.1),{
        {-1.9,-9.0,0.},{-1.0,-6.6,1.0},{.1,-4.2,1.85},{1.15,-2.0,1.75},{1.55,-.2,1.05},{1.25,1.4,.72},
        {.35,2.9,.62},{-.05,4.4,.62},{.45,5.7,.72},{1.5,6.35,.9},{2.5,6.3,.55}});
    // Bill and eye.
    NgStroke(Pen,Gold,NgSty(NgCutRidge,2.25,1,NgOpen,.3,.6),{{2.2,6.33,.56},{3.8,6.2,.38},{5.7,5.85,0.}});
    NgOval(Pen,NgSocket(),NgBossInlay,2.52,1.65,6.45,.3,.27,0.,8);
}

// Ids follow HuntPost: 1 Owl, 2 Hare, 3 Tortoise, 4 Stag, 5 Crane, 6 and 7 Stealth.
inline void NgMotif(FNgPen& Pen,int32 Which)
{
    switch(Which)
    {
    case 1:{NgOwl(Pen);break;}
    case 2:{NgHare(Pen);break;}
    case 3:{NgTortoise(Pen);break;}
    case 4:{NgStag(Pen);break;}
    case 5:{NgCrane(Pen);break;}
    case 6:
    case 7:{NgStealth(Pen);break;}
    default:{break;}
    }
}
}

// Plinth centred on the origin, ground at Z=0. Front faces +X like the medal.
void Base(Reef::FReefMesh& M)
{
    NgrKit::NgPlinth(M);
}

// Medallion centred on the origin. Front normal +X, up +Z, screen right is -Y seen from the front.
void Medal(Reef::FReefMesh& M,int Id)
{
    NgrKit::NgFrame(M);
    for(int32 Side=0;Side<2;++Side)
    {
        // The back is the front turned half round about Z, so neither face is mirrored.
        const double Sg=Side?-1.:1.;
        NgrKit::FNgPen Pen;
        Pen.Geo=&M;
        Pen.Org=FVector(Sg*NgrKit::NgFieldZ,0.,0.);
        Pen.Ex=FVector(0.,-Sg,0.);
        Pen.Ey=FVector(0.,0.,1.);
        Pen.Ez=FVector(Sg,0.,0.);
        Pen.Sc=NgrKit::NgSketch;
        NgrKit::NgMotif(Pen,Id);
    }
}
}
