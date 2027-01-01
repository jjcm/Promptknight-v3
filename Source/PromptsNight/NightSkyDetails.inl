// Ornament for the crown, the open wings, both lobbies, the stair
// landings, the concierge suites and the pool parapet. Everything here
// is paint on a panel that already exists: no new panels, colliders,
// supports or lamps. Each piece belongs to the surface carrying it.

static Ink SkyBlend(const Ink& From,const Ink& To,float Amount)
{
    return Ink(FMath::Lerp(From.Color,To.Color,Amount),FMath::Lerp(From.Rough,To.Rough,Amount),
        FMath::Lerp(From.Metal,To.Metal,Amount));
}

// Shared finishes. Gilt keeps less metal than Brass so it stays gold in shade.
const Ink SkyGilt(0xe9b44c,.36f,.45f,.12f),SkyGiltDeep(0xb9802f,.4f,.45f,.06f),
    SkyJade(0x237a60,.5f,.08f),SkyJadeDeep(0x174c40,.52f,.06f),SkyTeal(0x1c6f70,.46f,.12f),
    SkyAmber(0xffc463,.34f,.05f,.62f),SkyOpal(0xffedbb,.34f,.01f,1.02f);

// World-space faces wound toward the side they are seen from.
static void SkyFacet(Reef::FReefMesh& Mesh,const V& A,const V& B,const V& C,const V& Toward,const Ink& Dye)
{
    V Facing=((B-A)^(C-A)).GetSafeNormal();
    const bool Flip=Facing.Dot(Toward)<0.;
    if(Flip)Facing=-Facing;
    const int First=Mesh.P.Num();
    Mesh.Vertex(A,Facing,Dye);Mesh.Vertex(B,Facing,Dye);Mesh.Vertex(C,Facing,Dye);
    if(Flip)Mesh.Tri(First,First+1,First+2);
    else Mesh.Tri(First,First+2,First+1);
}

static void SkySheet(Reef::FReefMesh& Mesh,const V& A,const V& B,const V& C,const V& D,const V& Toward,const Ink& Dye)
{
    V Facing=((C-A)^(D-B)).GetSafeNormal();
    const bool Flip=Facing.Dot(Toward)<0.;
    if(Flip)Facing=-Facing;
    const int First=Mesh.P.Num();
    Mesh.Vertex(A,Facing,Dye);Mesh.Vertex(B,Facing,Dye);Mesh.Vertex(C,Facing,Dye);Mesh.Vertex(D,Facing,Dye);
    if(Flip){Mesh.Tri(First,First+1,First+2);Mesh.Tri(First,First+2,First+3);}
    else {Mesh.Tri(First,First+2,First+1);Mesh.Tri(First,First+3,First+2);}
}

// A flat drawing surface given in hotel coordinates. Depth lifts a
// mark off the surface along Out. Mirrored frames wind correctly.
struct FSkyFace
{
    using Pt=FVector2D;
    Reef::FReefMesh& Mesh;
    V Origin,Across,Upward,Out;
    bool Mirrored;

    FSkyFace(Kit& K,int Id,V Centre,V AlongX,V AlongY,V Facing)
        :Mesh(K.Art(Id)),Origin(K.At(Centre)),Across(K.Heading.RotateVector(AlongX)),
         Upward(K.Heading.RotateVector(AlongY)),Out(K.Heading.RotateVector(Facing)),
         Mirrored((AlongX^AlongY).Dot(Facing)<0.){}

    // Upright surface. X runs to the viewer's right, Y runs up.
    static FSkyFace Wall(Kit& K,int Id,V Centre,V Facing)
    {
        return FSkyFace(K,Id,Centre,V(Facing.Y,-Facing.X,0.),V::UpVector,Facing);
    }
    static FSkyFace Ground(Kit& K,int Id,V Centre)
    {
        return FSkyFace(K,Id,Centre,V(1,0,0),V(0,1,0),V(0,0,1));
    }
    static FSkyFace Soffit(Kit& K,int Id,V Centre)
    {
        return FSkyFace(K,Id,Centre,V(1,0,0),V(0,1,0),V(0,0,-1));
    }

    V At(double X,double Y,double Depth=0.)const{return Origin+Across*X+Upward*Y+Out*Depth;}
    V At(Pt Q,double Depth)const{return At(Q.X,Q.Y,Depth);}
    static Pt Polar(double X,double Y,double Radius,double Angle){return Pt(X+Radius*cos(Angle),Y+Radius*sin(Angle));}

    void Index(int A,int B,int C,bool Forward)const
    {
        if(Forward!=Mirrored)Mesh.Tri(A,C,B);
        else Mesh.Tri(A,B,C);
    }

    void Tri3(Pt A,Pt B,Pt C,double Depth,const Ink& Ca,const Ink& Cb,const Ink& Cc)const
    {
        const double Turn=(B-A)^(C-A);
        if(FMath::Abs(Turn)<1.e-4)return;
        const int First=Mesh.P.Num();
        Mesh.Vertex(At(A,Depth),Out,Ca);Mesh.Vertex(At(B,Depth),Out,Cb);Mesh.Vertex(At(C,Depth),Out,Cc);
        Index(First,First+1,First+2,Turn>0.);
    }
    void Tri(Pt A,Pt B,Pt C,double Depth,const Ink& Dye)const{Tri3(A,B,C,Depth,Dye,Dye,Dye);}

    void Quad4(Pt A,Pt B,Pt C,Pt D,double Depth,const Ink& Ca,const Ink& Cb,const Ink& Cc,const Ink& Cd)const
    {
        const double Turn=(C-A)^(D-B);
        if(FMath::Abs(Turn)<1.e-4)return;
        const int First=Mesh.P.Num();
        Mesh.Vertex(At(A,Depth),Out,Ca);Mesh.Vertex(At(B,Depth),Out,Cb);
        Mesh.Vertex(At(C,Depth),Out,Cc);Mesh.Vertex(At(D,Depth),Out,Cd);
        Index(First,First+1,First+2,Turn>0.);
        Index(First,First+2,First+3,Turn>0.);
    }
    void Quad(Pt A,Pt B,Pt C,Pt D,double Depth,const Ink& Dye)const{Quad4(A,B,C,D,Depth,Dye,Dye,Dye,Dye);}

    void Rect(double X0,double Y0,double X1,double Y1,double Depth,const Ink& Dye)const
    {
        Quad(Pt(X0,Y0),Pt(X1,Y0),Pt(X1,Y1),Pt(X0,Y1),Depth,Dye);
    }
    // Colour runs from Low at Y0 to High at Y1.
    void Wash(double X0,double Y0,double X1,double Y1,double Depth,const Ink& Low,const Ink& High)const
    {
        Quad4(Pt(X0,Y0),Pt(X1,Y0),Pt(X1,Y1),Pt(X0,Y1),Depth,Low,Low,High,High);
    }
    // Four mitred strips inside the given outline. Nothing overlaps.
    void Border(double X0,double Y0,double X1,double Y1,double Width,double Depth,const Ink& Dye)const
    {
        const Pt O[4]={Pt(X0,Y0),Pt(X1,Y0),Pt(X1,Y1),Pt(X0,Y1)};
        const Pt I[4]={Pt(X0+Width,Y0+Width),Pt(X1-Width,Y0+Width),Pt(X1-Width,Y1-Width),Pt(X0+Width,Y1-Width)};
        for(int J=0;J<4;++J)Quad(O[J],O[(J+1)%4],I[(J+1)%4],I[J],Depth,Dye);
    }
    void Lozenge(double X,double Y,double HalfX,double HalfY,double Depth,const Ink& Dye)const
    {
        Quad(Pt(X,Y-HalfY),Pt(X+HalfX,Y),Pt(X,Y+HalfY),Pt(X-HalfX,Y),Depth,Dye);
    }
    void LozengeRing(double X,double Y,double HalfX,double HalfY,double Inner,double Depth,const Ink& Dye)const
    {
        const Pt O[4]={Pt(0,-HalfY),Pt(HalfX,0),Pt(0,HalfY),Pt(-HalfX,0)};
        const Pt C(X,Y);
        for(int J=0;J<4;++J)
        {
            const Pt A=O[J],B=O[(J+1)%4];
            Quad(C+A,C+B,C+B*Inner,C+A*Inner,Depth,Dye);
        }
    }
    // A bar tapering from one half width to the other.
    void Spoke(Pt A,Pt B,double HalfA,double HalfB,double Depth,const Ink& Dye)const
    {
        const Pt Dir=(B-A).GetSafeNormal(),Side(-Dir.Y,Dir.X);
        if(HalfB<=.01)Tri(A-Side*HalfA,B,A+Side*HalfA,Depth,Dye);
        else Quad(A-Side*HalfA,B-Side*HalfB,B+Side*HalfB,A+Side*HalfA,Depth,Dye);
    }
    void Fan(double X,double Y,double Radius,double From,double To,int Sides,double Depth,const Ink& Heart,const Ink& Rim)const
    {
        const int First=Mesh.P.Num();
        Mesh.Vertex(At(X,Y,Depth),Out,Heart);
        for(int J=0;J<=Sides;++J)
        {
            Mesh.Vertex(At(Polar(X,Y,Radius,From+(To-From)*J/Sides),Depth),Out,Rim);
            if(J)Index(First,First+J,First+J+1,To>From);
        }
    }
    void Disc(double X,double Y,double Radius,int Sides,double Depth,const Ink& Dye)const
    {
        Fan(X,Y,Radius,0.,2.*UE_DOUBLE_PI,Sides,Depth,Dye,Dye);
    }
    void Arc(double X,double Y,double Inner,double Outer,double From,double To,int Sides,double Depth,
             const Ink& Near,const Ink& Far,double Stretch=1.)const
    {
        const int First=Mesh.P.Num();
        for(int J=0;J<=Sides;++J)
        {
            const double A=From+(To-From)*J/Sides,Ca=cos(A),Sa=sin(A)*Stretch;
            Mesh.Vertex(At(X+Inner*Ca,Y+Inner*Sa,Depth),Out,Near);
            Mesh.Vertex(At(X+Outer*Ca,Y+Outer*Sa,Depth),Out,Far);
            if(!J)continue;
            const int L=First+2*J-2;
            Index(L,L+1,L+3,To>From);
            Index(L,L+3,L+2,To>From);
        }
    }
    void Ring(double X,double Y,double Inner,double Outer,int Sides,double Depth,const Ink& Dye)const
    {
        Arc(X,Y,Inner,Outer,0.,2.*UE_DOUBLE_PI,Sides,Depth,Dye,Dye);
    }
    // Painted spill. The outer edge must match the surface beneath.
    void Halo(double X,double Y,double Inner,double Outer,int Sides,double Depth,const Ink& Glow,const Ink& Ground0,
              double Stretch=1.)const
    {
        const Ink Middle=SkyBlend(Glow,Ground0,.62f);
        const double Knee=Inner+(Outer-Inner)*.38;
        Arc(X,Y,Inner,Knee,0.,2.*UE_DOUBLE_PI,Sides,Depth,Glow,Middle,Stretch);
        Arc(X,Y,Knee,Outer,0.,2.*UE_DOUBLE_PI,Sides,Depth,Middle,Ground0,Stretch);
    }
    // A shallow raised block: front face and four returns down to Back.
    void Relief(double X0,double Y0,double X1,double Y1,double Back,double Front,const Ink& Dye,const Ink& Edge)const
    {
        if(X1<X0)Swap(X0,X1);
        if(Y1<Y0)Swap(Y0,Y1);
        Rect(X0,Y0,X1,Y1,Front,Dye);
        SkySheet(Mesh,At(X0,Y0,Back),At(X1,Y0,Back),At(X1,Y0,Front),At(X0,Y0,Front),-Upward,Edge);
        SkySheet(Mesh,At(X0,Y1,Back),At(X1,Y1,Back),At(X1,Y1,Front),At(X0,Y1,Front),Upward,Edge);
        SkySheet(Mesh,At(X0,Y0,Back),At(X0,Y1,Back),At(X0,Y1,Front),At(X0,Y0,Front),-Across,Edge);
        SkySheet(Mesh,At(X1,Y0,Back),At(X1,Y1,Back),At(X1,Y1,Front),At(X1,Y0,Front),Across,Edge);
    }
    void Relief(double X0,double Y0,double X1,double Y1,double Back,double Front,const Ink& Dye)const
    {
        Relief(X0,Y0,X1,Y1,Back,Front,Dye,Dye);
    }
};

// ---------------------------------------------------------------- Wings

const Ink SkySandstone(0xd9b48c,.5f),SkyLimestone(0xead6b4,.5f),SkyClay(0x9c3f31,.72f);

// One broad gilt reed on each street face of a wing column. Drawn
// straight into the mesh so the vertical line survives at a distance.
// On the ground floor all four faces are fluted for arriving guests.
static void SkyColumnReeds(Kit& K,int Id,V Foot,double S,double D,double Top,bool Lobby)
{
    const double Lo=24.,Hi=Top-28.;
    const Ink Reed(0xe6ac45,.4f,.5f,.08f);
    for(int Face=0;Face<4;++Face)
    {
        if(!Lobby && Face>=2)break;
        const V Facing=Face==0?V(S,0,0):Face==1?V(0,D,0):Face==2?V(-S,0,0):V(0,-D,0);
        const FSkyFace Pen=FSkyFace::Wall(K,Id,Foot+Facing*26.,Facing);
        if(!Lobby)
        {
            Pen.Rect(-8.,Lo,8.,Hi,1.2,Reed);
            continue;
        }
        const double Wrap=Face%2?25.5:28.2;
        Pen.Relief(-Wrap,Lo,Wrap,Lo+7.,-.5,2.2,SkyGilt,SkyGiltDeep);
        Pen.Relief(-Wrap,Hi-7.,Wrap,Hi,-.5,2.2,SkyGilt,SkyGiltDeep);
        Pen.Relief(-5.,Lo+7.,5.,Hi-7.,-.5,3.,SkyGilt,SkyGiltDeep);
        for(double E:{-1.,1.})
        {
            Pen.Relief(E*17.-3.,Lo+7.,E*17.+3.,Hi-7.,-.5,2.4,SkyGilt,SkyGiltDeep);
            Pen.Rect(E*10.-2.,Lo+7.,E*10.+2.,Hi-7.,.6,SkyJadeDeep);
        }
    }
}

// Flat jade margin inside the parapets of an upper deck. It lies
// beneath the rugs and compass roses of the setback lounges.
static void SkyDeckMargin(Kit& K,int Id,double S,double D,double H,double Start,double End)
{
    const FSkyFace Pen(K,Id,V(0,0,H),V(S,0,0),V(0,D,0),V(0,0,1));
    const Ink Margin(0x2c6f5c,.55f),Line(0xd9a441,.45f,.3f);
    const double X0=Start+34.,X1=End-44.,Y1=1234.,W=26.;
    const double Y0=End>1710.?432.:330.;
    const double Z=.45;
    Pen.Rect(X0,Y1-W,X1,Y1,Z,Margin);
    Pen.Rect(X1-W,Y0,X1,Y1-W,Z,Margin);
    Pen.Rect(X0,Y0,X1-W,Y0+W,Z,Margin);
    Pen.Rect(X0,Y0+W,X0+W,Y1-W,Z,Margin);
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        Pen.Border(X0+W,Y0+W,X1-W,Y1-W,4.,Z,Line);
    });
}

// Cream course under the brass cap of each wing parapet. The two
// cabana terraces carry a deeper frieze and a warm line of light.
static void SkyParapetCourse(Kit& K,int Id,double S,double D,double H,double Start,double End,bool Terrace)
{
    const Ink Course(0xf0dcb8,.7f),Glow(0xffb84d,.35f,.05f,.55f);
    auto Dress=[&](const FSkyFace& Pen,double Half)
    {
        if(!Terrace)
        {
            Pen.Rect(-Half,64.,Half,80.,1.2,Course);
            return;
        }
        Pen.Rect(-Half,46.,Half,80.,1.2,Course);
        Pen.Rect(-Half,30.,Half,40.,1.2,Glow);
        Pen.Lozenge(0.,63.,34.,16.,2.,SkyGiltDeep);
        Pen.Lozenge(0.,63.,17.,8.,2.8,SkyJadeDeep);
    };
    // Outward face at End, running from Y 399 to 1259.
    const FSkyFace Front(K,Id,V(S*End,D*829.,H),V(0,D,0),V(0,0,1),V(S,0,0));
    Dress(Front,430.);
    if(Terrace)
    {
        const FSkyFace Flank(K,Id,V(S*(Start+End)*.5,D*1280.,H),V(S,0,0),V(0,0,1),V(0,D,0));
        Dress(Flank,(End-Start)*.5);
    }
}

// Coral facing on the outside of each upper end wall. The partition
// itself stays cream for the suite on its other side.
static void SkyEndFacing(Kit& K,int Id,double X,double U,double S,double H)
{
    const FSkyFace Pen(K,Id,V(X+U*10.,S*814.,H),V(0,S,0),V(0,0,1),V(U,0,0));
    Pen.Rect(-514.,0.,466.,WallH,1.,Coral);
    Pen.Rect(-514.,0.,466.,22.,1.8,SkyClay);
    Pen.Rect(-514.,334.,466.,WallH,1.8,SkyClay);
    for(double E:{-1.,1.})
        for(double Off:{244.,260.,372.})
            Pen.Rect(E*Off-4.,40.,E*Off+4.,322.,1.8,SkyClay);
}

// Warm dusk behind the upper suns. Drawn between the backing board
// and the disc, above the horizon of the sea.
static void SkyDuskField(Kit& K,int Id,V Centre,double U,const Ink& Livery)
{
    const FSkyFace Pen=FSkyFace::Wall(K,Id,Centre,V(U,0,0));
    const Ink Horizon(0xc8603e,.8f,.0f,.08f);
    const Ink Zenith=SkyBlend(Ink(0x4c2236,.8f),Livery,.3f);
    const Ink Middle=SkyBlend(Ink(0x8a3438,.8f,.0f,.03f),Livery,.18f);
    Pen.Wash(-211.,-24.,211.,40.,0.,Horizon,Middle);
    Pen.Wash(-211.,40.,211.,115.,0.,Middle,Zenith);
}

// The sunrise that greets arrivals at the end of the red carpet.
// A stepped gilt surround holds a graded sky, long tapered rays and
// a low range of hills over still water.
static void SkyArrivalMural(Kit& K,int Id,double X,double U,double S,double H)
{
    using Pt=FVector2D;
    const FSkyFace Pen=FSkyFace::Wall(K,Id,V(X+U*10.,S*814.,H),V(U,0,0));
    const Ink Sea(0x7c1c36,.9f),SeaLow(0x4f1428,.9f),Hill(0x6a2a3c,.9f),HillFar(0x9a4040,.9f);
    const Ink Low(0xffc65a,.85f,.0f,.3f),Mid(0xf2a04a,.85f,.0f,.2f),High(0x3f8f8c,.85f,.0f,.12f);
    const Ink RayA(0xffd978,.8f,.0f,.34f),RayB(0xf6b552,.8f,.0f,.24f);
    const Ink SunHeart(0xf0703a,.8f,.0f,.3f),SunRim(0xd8402c,.8f,.0f,.26f);
    const Ink Glint(0xffe2a0,.5f,.0f,.7f);
    const double Horizon=150.;

    // Stepped surround. Tiers abut so no two fronts share a plane.
    struct FTier{double Half,Lo,Hi;};
    const FTier Outer[4]={{214.,62.,92.},{246.,92.,262.},{214.,262.,292.},{150.,292.,312.}};
    for(const FTier& T:Outer)Pen.Relief(-T.Half,T.Lo,T.Half,T.Hi,-.5,8.,SkyGilt,SkyGiltDeep);
    const FTier Inner[4]={{204.,72.,102.},{236.,102.,252.},{204.,252.,282.},{140.,282.,302.}};
    // Dark keyline between gilt and paint.
    for(const FTier& T:Inner)Pen.Rect(-T.Half-3.,T.Lo,T.Half+3.,T.Hi,8.5,Teak);
    Pen.Rect(-207.,69.,207.,72.,8.5,Teak);
    Pen.Rect(-143.,302.,143.,305.,8.5,Teak);
    for(double E:{-1.,1.})
    {
        Pen.Rect(E*207.,99.,E*239.,102.,8.5,Teak);
        Pen.Rect(E*207.,252.,E*239.,255.,8.5,Teak);
        Pen.Rect(E*143.,282.,E*207.,285.,8.5,Teak);
    }

    auto Sky=[&](double Y)
    {
        if(Y<205.)return SkyBlend(Low,Mid,float(FMath::Clamp((Y-Horizon)/55.,0.,1.)));
        return SkyBlend(Mid,High,float(FMath::Clamp((Y-205.)/97.,0.,1.)));
    };
    const double Paint=9.;
    Pen.Wash(-204.,72.,204.,102.,Paint,SeaLow,SkyBlend(SeaLow,Sea,.4f));
    Pen.Wash(-236.,102.,236.,Horizon,Paint,SkyBlend(SeaLow,Sea,.4f),Sea);
    Pen.Wash(-236.,Horizon,236.,205.,Paint,Sky(Horizon),Sky(205.));
    Pen.Wash(-236.,205.,236.,252.,Paint,Sky(205.),Sky(252.));
    Pen.Wash(-204.,252.,204.,282.,Paint,Sky(252.),Sky(282.));
    Pen.Wash(-140.,282.,140.,302.,Paint,Sky(282.),Sky(302.));

    // Clip each ray to the stepped outline.
    auto Reach=[&](double A)
    {
        const double Ca=FMath::Abs(cos(A)),Sa=sin(A);
        double Best=400.;
        for(int J=0;J<=200;++J)
        {
            const double R=60.+J*1.5,Px=Ca*R,Py=Horizon+Sa*R;
            double Limit=0.;
            for(const FTier& T:Inner)if(Py>=T.Lo && Py<=T.Hi)Limit=T.Half;
            if(Px>Limit-4.){Best=R-1.5;break;}
        }
        return Best;
    };
    constexpr int Rays=15;
    for(int J=0;J<Rays;++J)
    {
        const double A=.12+(UE_DOUBLE_PI-.24)*J/(Rays-1);
        const bool Long=J%2==0;
        const double R=Long?Reach(A):FMath::Min(Reach(A),150.);
        const double Spread=Long?.075:.05;
        const Ink& Dye=Long?RayA:RayB;
        Pen.Tri3(FSkyFace::Polar(0.,Horizon,70.,A-Spread),FSkyFace::Polar(0.,Horizon,R,A),
                 FSkyFace::Polar(0.,Horizon,70.,A+Spread),Paint+.4,Dye,Sky(Horizon+sin(A)*R),Dye);
    }
    // A pale corona, a gilt rim and the disc itself.
    Pen.Arc(0.,Horizon,86.,100.,0.,UE_DOUBLE_PI,20,Paint+.8,Ink(0xffe09a,.85f,.0f,.4f),Ink(0xffc766,.85f,.0f,.3f));
    Pen.Arc(0.,Horizon,80.,86.,0.,UE_DOUBLE_PI,20,Paint+.8,SkyGilt,SkyGilt);
    Pen.Fan(0.,Horizon,80.,0.,UE_DOUBLE_PI,20,Paint+.8,SunHeart,SunRim);

    // Hills step down toward the sun from both sides.
    for(double E:{-1.,1.})
    {
        const Pt Far[5]={Pt(236,196),Pt(196,204),Pt(160,184),Pt(122,176),Pt(88,Horizon+1.)};
        const Pt Near[5]={Pt(236,178),Pt(204,170),Pt(170,176),Pt(140,160),Pt(108,Horizon+1.)};
        for(int J=0;J<4;++J)
        {
            Pen.Quad(Pt(E*Far[J].X,Horizon),Pt(E*Far[J+1].X,Horizon),Pt(E*Far[J+1].X,Far[J+1].Y),Pt(E*Far[J].X,Far[J].Y),Paint+1.2,HillFar);
            Pen.Quad(Pt(E*Near[J].X,Horizon),Pt(E*Near[J+1].X,Horizon),Pt(E*Near[J+1].X,Near[J+1].Y),Pt(E*Near[J].X,Near[J].Y),Paint+1.6,Hill);
        }
    }
    Pen.Relief(-236.,Horizon-3.,236.,Horizon+1.,Paint,Paint+2.,SkyGilt,SkyGiltDeep);
    for(int J=0;J<5;++J)
    {
        const double W=128.-J*23.,Y=Horizon-13.-J*13.;
        Pen.Relief(-W,Y-2.6,W,Y+2.6,Paint-.2,Paint+1.6,Glint,SkyGiltDeep);
    }
}

// --------------------------------------------------------------- Lobby

// Cream frieze and amber light line on the lintel over each entrance.
static void SkyEntranceFrieze(Kit& K,int Id,double S,double H,double End)
{
    const FSkyFace Pen=FSkyFace::Wall(K,Id,V(S*(End-2.),832.,H),V(S,0,0));
    const Ink Course(0xf3e0bc,.7f,.0f,.06f),Glow(0xffb84d,.35f,.05f,.6f);
    Pen.Rect(-400.,343.,400.,357.,1.,Course);
    Pen.Rect(-400.,335.,400.,340.,1.,Glow);
    for(int J=-6;J<=6;++J)Pen.Lozenge(J*60.,350.,12.,6.,1.6,J?SkyGiltDeep:SkyJadeDeep);
}

// Stone joints and a jade and gilt margin that follows the carpet
// from the threshold around the corner to the stair hall.
static void SkyLobbyFloor(Kit& K,int Id,double S)
{
    const FSkyFace Pen(K,Id,V(0,0,0),V(S,0,0),V(0,1,0),V(0,0,1));
    const Ink Joint(0xc4ab88,.6f),Margin(0x1f6658,.42f,.1f),Line(0xdcaa48,.4f,.35f);
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        for(double X=1420.;X<2680.;X+=120.)
            Pen.Rect(X-1.,X<1710.?302.:410.,X+1.,1256.,.3,Joint);
        for(double Y=470.;Y<1250.;Y+=120.)
            Pen.Rect(1302.,Y-1.,2688.,Y+1.,.36,Joint);
    });
    // Each run is given by the carpet edge and the outward direction.
    auto RunX=[&](double X0,double X1,double Edge,double Dir)
    {
        Pen.Rect(X0,Edge,X1,Edge+Dir*4.,.7,Line);
        Pen.Rect(X0,Edge+Dir*4.,X1,Edge+Dir*20.,.7,Margin);
        Pen.Rect(X0,Edge+Dir*20.,X1,Edge+Dir*23.,.7,Line);
    };
    auto RunY=[&](double Y0,double Y1,double Edge,double Dir)
    {
        Pen.Rect(Edge,Y0,Edge+Dir*4.,Y1,.7,Line);
        Pen.Rect(Edge+Dir*4.,Y0,Edge+Dir*20.,Y1,.7,Margin);
        Pen.Rect(Edge+Dir*20.,Y0,Edge+Dir*23.,Y1,.7,Line);
    };
    RunX(1302.,2688.,890.,1.);
    // Inside corner on the stair side.
    RunX(1633.,2688.,670.,-1.);
    RunY(302.,647.,1610.,1.);
    Pen.Rect(1610.,666.,1633.,670.,.7,Line);
    Pen.Rect(1610.,647.,1614.,666.,.7,Line);
    Pen.Rect(1614.,650.,1633.,666.,.7,Margin);
    Pen.Rect(1614.,647.,1633.,650.,.7,Line);
    // The short return against the end wall.
    RunY(302.,647.,1390.,-1.);
    RunX(1302.,1367.,670.,-1.);
    Pen.Rect(1367.,666.,1390.,670.,.7,Line);
    Pen.Rect(1386.,647.,1390.,666.,.7,Line);
    Pen.Rect(1367.,650.,1386.,666.,.7,Margin);
    Pen.Rect(1367.,647.,1386.,650.,.7,Line);

    // A second margin inside both parapets.
    Pen.Rect(1700.,1226.,2688.,1246.,.7,Margin);
    Pen.Rect(1700.,1222.,2688.,1226.,.7,Line);
    Pen.Rect(1712.,420.,2688.,440.,.7,Margin);
    Pen.Rect(1712.,440.,2688.,444.,.7,Line);
}

// Diamond threshold in the dark margin of the forecourt, either side
// of the brass sill and short of the sunburst inlay.
static void SkyThreshold(Kit& K,int Id,double S)
{
    const FSkyFace Pen(K,Id,V(0,0,0),V(S,0,0),V(0,1,0),V(0,0,1));
    const Ink Margin(0x1f6658,.42f,.1f),Line(0xdcaa48,.4f,.35f),Shell(0xf3e3c3,.5f);
    for(int Half=0;Half<2;++Half)
    {
        const double Y0=Half?894.:410.,Y1=Half?1262.:666.;
        Pen.Rect(2694.,Y0,2738.,Y1,.6,Margin);
        Pen.Rect(2694.,Y0,2698.,Y1,.9,Line);
        Pen.Rect(2734.,Y0,2738.,Y1,.9,Line);
        K.Small(Id,[&](Reef::FReefMesh&)
        {
            const int Count=int((Y1-Y0)/46.+.5);
            const double Pitch=(Y1-Y0)/Count;
            for(int J=0;J<Count;++J)
            {
                const double Y=Y0+Pitch*(J+.5);
                if(J%2)Pen.Lozenge(2716.,Y,9.,13.,.9,Line);
                else Pen.LozengeRing(2716.,Y,14.,19.,.55,.9,Shell);
            }
        });
    }
}

// Framed lozenges along the lobby face of a parapet.
static void SkyLobbyParapet(Kit& K,int Id,V Centre,V Facing,double Half,double Height)
{
    const FSkyFace Pen=FSkyFace::Wall(K,Id,Centre,Facing);
    const Ink Field(0x1d6c6c,.45f,.12f),Shell(0xf1e2c4,.6f),Core(0x2f9a8c,.4f,.12f);
    const double Lo=14.,Hi=Height-12.,Mid=(Lo+Hi)*.5;
    Pen.Relief(-Half,Lo-5.,Half,Lo,-.5,1.6,SkyGilt,SkyGiltDeep);
    Pen.Relief(-Half,Hi,Half,Hi+5.,-.5,1.6,SkyGilt,SkyGiltDeep);
    const int Count=FMath::Max(1,int(Half*2./92.+.5));
    const double Pitch=Half*2./Count,R=(Hi-Lo)*.5-7.;
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        for(int J=0;J<=Count;++J)
        {
            const double X=-Half+Pitch*J;
            Pen.Rect(X-1.5,Lo,X+1.5,Hi,.8,SkyGilt);
        }
        for(int J=0;J<Count;++J)
        {
            const double X=-Half+Pitch*(J+.5);
            Pen.Rect(X-Pitch*.5+5.,Lo+4.,X+Pitch*.5-5.,Hi-4.,.6,Field);
            if(J%2)
            {
                Pen.LozengeRing(X,Mid,R*.72,R,.62,1.,SkyGilt);
                Pen.Lozenge(X,Mid,R*.72*.62,R*.62,1.,Core);
            }
            else Pen.LozengeRing(X,Mid,R*.72,R,.66,1.,Shell);
        }
    });
}

// Warm coffers on the slab over each lobby. They hang from the floor
// above, clear of the canopy and the beams on the corner column.
static void SkyLobbySoffit(Kit& K,int Id,double S,double H)
{
    const FSkyFace Pen(K,Id,V(0,0,H),V(S,0,0),V(0,1,0),V(0,0,-1));
    const Ink Beam(0xd9a868,.85f,.0f,.16f),Edge(0xb98450,.85f,.0f,.1f);
    const Ink Warm(0xffd894,.85f,.0f,.42f),Soft(0xe8b47a,.85f,.0f,.2f);
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        auto Bay=[&](double X0,double Y0,double X1,double Y1)
        {
            const double Cx=(X0+X1)*.5,Cy=(Y0+Y1)*.5,Inset=12.;
            Pen.Border(X0,Y0,X1,Y1,Inset,.8,Beam);
            Pen.Border(X0+Inset,Y0+Inset,X1-Inset,Y1-Inset,3.,.8,SkyGilt);
            const double A=X0+Inset+3.,B=Y0+Inset+3.,C=X1-Inset-3.,D=Y1-Inset-3.;
            const double Pull=FMath::Min(C-A,D-B)*.3;
            using Pt=FVector2D;
            const Pt O[4]={Pt(A,B),Pt(C,B),Pt(C,D),Pt(A,D)};
            const Pt I[4]={Pt(A+Pull,B+Pull),Pt(C-Pull,B+Pull),Pt(C-Pull,D-Pull),Pt(A+Pull,D-Pull)};
            for(int J=0;J<4;++J)Pen.Quad4(O[J],O[(J+1)%4],I[(J+1)%4],I[J],.8,Soft,Soft,Warm,Warm);
            Pen.Rect(A+Pull,B+Pull,C-Pull,D-Pull,.8,Warm);
            Pen.Disc(Cx,Cy,17.,12,1.3,SkyGilt);
            Pen.Disc(Cx,Cy,12.,12,1.7,SkyOpal);
        };
        auto Grid=[&](double X0,double X1,double Y0,double Y1,int Cols,int Rows)
        {
            const double Px=(X1-X0)/Cols,Py=(Y1-Y0)/Rows;
            for(int I=0;I<Cols;++I)for(int J=0;J<Rows;++J)
                Bay(X0+Px*I,Y0+Py*J,X0+Px*(I+1),Y0+Py*(J+1));
            Pen.Border(X0-5.,Y0-5.,X1+5.,Y1+5.,5.,.8,Edge);
        };
        Grid(2010.,2580.,1022.,1204.,3,1);
        Grid(2010.,2580.,420.,540.,4,1);
        // Over the reception floor behind the arch.
        Grid(1360.,1900.,440.,1190.,2,3);
    });
}

// -------------------------------------------------------------- Stairs

const Ink SkyTread(0xf2e2c2,.75f),SkySoffit(0x1d5a50,.6f,.05f,.05f);

// A spoked opal disc in a gilt coffer under each landing. Kept within
// six centimetres of the soffit. H is the underside of that panel.
static void SkyLandingLamp(Kit& K,int Id,double S,double H)
{
    const V Hub(S*2345.,0.,H);
    const FSkyFace Pen(K,Id,Hub,V(S,0,0),V(0,1,0),V(0,0,-1));
    const Ink Spill(0x8a8a55,.6f,.05f,.3f);
    // The broad shapes stay in distant views.
    Pen.Border(-135.,-318.,135.,318.,6.,.6,SkyGilt);
    auto& Mesh=K.Art(Id);
    const V C=K.At(Hub);
    Mesh.Lathe(C,-3.,.5,92.,96.,SkyGiltDeep,20);
    Mesh.Lathe(C,-3.,-3.,80.,92.,SkyGilt,20);
    Mesh.Lathe(C,-5.,-3.,76.,80.,SkyJadeDeep,20);
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        Pen.Halo(0.,0.,94.,120.,20,.5,Spill,SkySoffit);
        Pen.Ring(0.,0.,104.,107.,20,.9,SkyGilt);
        Pen.Border(-123.,-306.,123.,306.,2.,.6,SkyGilt);
        for(double E:{-1.,1.})
        {
            Pen.Border(-80.,E>0.?170.:-280.,80.,E>0.?280.:-170.,3.,.6,SkyGilt);
            Pen.Lozenge(0.,E*225.,34.,34.,.6,SkyGilt);
            Pen.Lozenge(0.,E*225.,20.,20.,1.,SkyTeal);
        }
        for(int J=0;J<10;++J)
        {
            const double A=J*UE_DOUBLE_PI/5.;
            Pen.Spoke(FSkyFace::Polar(0.,0.,18.,A),FSkyFace::Polar(0.,0.,77.,A),1.8,1.3,5.5,SkyGiltDeep);
        }
        Pen.Disc(0.,0.,22.,12,5.9,SkyGilt);
    });
    Pen.Fan(0.,0.,77.,0.,2.*UE_DOUBLE_PI,20,5.1,Ink(0xfff4d2,.34f,.01f,1.1f),Ink(0xffdc98,.34f,.01f,.85f));
}

// Gilt lining on the walls around a landing. The numbered signs and
// their arrows are left untouched.
static void SkyLandingTrim(Kit& K,int Id,double S,double H)
{
    using Pt=FVector2D;
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        const FSkyFace Back=FSkyFace::Wall(K,Id,V(S*2524.,0.,H),V(-S,0,0));
        Back.Rect(-316.,271.5,316.,274.,.6,SkyGilt);
        Back.Rect(-316.,191.5,316.,194.,.6,SkyGilt);
        Back.LozengeRing(0.,233.,24.,30.,.78,.6,SkyGilt);
        Back.Lozenge(0.,233.,11.,15.,.6,SkyGilt);
        for(double E:{-1.,1.})
        {
            Back.Rect(E*298.-2.,200.,E*298.+2.,266.,.6,SkyGilt);
            Back.Rect(E*40.-1.5,214.,E*40.+1.5,252.,.6,SkyGilt);
            const FSkyFace Flank(K,Id,V(S*2335.,E*347.,H),V(S,0,0),V(0,0,1),V(0,-E,0));
            Flank.Border(-132.,200.,132.,264.,3.,.6,SkyGilt);
            Flank.Lozenge(0.,232.,26.,20.,.6,SkyGilt);
            Flank.Lozenge(0.,232.,14.,11.,1.,SkyTeal);
            for(double F:{-1.,1.})for(int J=0;J<2;++J)
                Flank.Spoke(Pt(F*36.,226.+J*12.),Pt(F*(112.-J*34.),226.+J*12.),1.6,1.6,.6,SkyGilt);
        }
    });
}

// ----------------------------------------------------- Concierge suite

const Ink SkyPlaster(0xf2dcb8,.92f,.0f,.1f),SkyPlasterLow(0xe6cba4,.92f,.0f,.08f);

// Sunburst triptych: a gilt medallion on jade between fluted wings.
static void SkyPorterTriptych(const FSkyFace& Pen,double X,double Y)
{
    const Ink Field(0x1b5f55,.8f,.05f,.08f),FieldLow(0x134740,.8f,.05f,.06f);
    const Ink Wing(0xefe0c2,.9f,.0f,.08f),Flute(0xcdb48c,.9f,.0f,.06f);
    const Ink Foil(0xf0bd55,.4f,.4f,.2f),FoilDeep(0xc98f3a,.4f,.4f,.12f);
    Pen.Relief(X-92.,Y-82.,X+92.,Y+82.,0.,5.,Foil,FoilDeep);
    Pen.Wash(X-85.,Y-75.,X+85.,Y+75.,5.4,FieldLow,Field);
    Pen.Border(X-79.,Y-69.,X+79.,Y+69.,1.5,5.7,FoilDeep);
    for(int J=0;J<24;++J)
    {
        const double A=J*UE_DOUBLE_PI/12.;
        const bool Long=J%2==0;
        const double R=J%6==0?64.:Long?55.:43.;
        Pen.Spoke(FSkyFace::Polar(X,Y,24.,A),FSkyFace::Polar(X,Y,R,A),Long?3.4:2.2,Long?1.:.6,5.8,Long?Foil:FoilDeep);
    }
    Pen.Disc(X,Y,27.,20,6.2,FoilDeep);
    Pen.Fan(X,Y,23.,0.,2.*UE_DOUBLE_PI,20,6.5,Ink(0xffe09a,.4f,.3f,.3f),Foil);
    Pen.Ring(X,Y,13.,15.,16,6.8,FoilDeep);
    for(double E:{-1.,1.})
    {
        const double W=X+E*128.;
        Pen.Relief(W-26.,Y-72.,W+26.,Y+72.,0.,4.,Foil,FoilDeep);
        Pen.Rect(W-21.,Y-67.,W+21.,Y+67.,4.4,Wing);
        for(int J=-2;J<=2;++J)
        {
            const double Tall=58.-FMath::Abs(J)*9.;
            Pen.Rect(W+J*8.-1.6,Y-Tall,W+J*8.+1.6,Y+Tall,4.7,J?Flute:FoilDeep);
        }
        Pen.Lozenge(W,Y+18.,9.,14.,5.,Foil);
        Pen.Lozenge(W,Y+18.,4.,7.,5.3,Field);
    }
}

// Plaster, gilt stiles and a fan frieze on one partition of a
// concierge suite. X along the canvas is the distance from the corridor.
static void SkyPorterWall(Kit& K,int Id,double X,double S,double Base,double Facing,bool Gallery)
{
    const FSkyFace Pen(K,Id,V(X+Facing*10.,0.,Base),V(0,S,0),V(0,0,1),V(Facing,0,0));
    const Ink Frieze(0x1c5448,.8f,.05f,.06f),Glow(0xffd08a,.92f,.0f,.5f);
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        Pen.Wash(310.,76.,1260.,308.,.6,Gallery?SkyPlasterLow:SkyPlaster,SkyPlaster);
        Pen.Relief(310.,308.,1260.,344.,0.,3.,Frieze,SkyGiltDeep);
        Pen.Rect(310.,308.,1260.,311.5,3.4,SkyGilt);
        Pen.Rect(310.,340.,1260.,343.,3.4,SkyGilt);
        for(int J=0;J<12;++J)
        {
            const double C=310.+950.*(J+.5)/12.;
            for(int R=-2;R<=2;++R)
            {
                const double A=UE_DOUBLE_PI*.5+R*.52;
                Pen.Spoke(FSkyFace::Polar(C,315.,5.,A),FSkyFace::Polar(C,315.,R%2?17.:21.,A),1.8,.7,3.4,SkyGilt);
            }
            Pen.Fan(C,315.,5.,0.,UE_DOUBLE_PI,6,3.4,SkyGilt,SkyGilt);
        }
        auto Stile=[&](double At){Pen.Relief(At-2.5,76.,At+2.5,308.,0.,2.,SkyGilt,SkyGiltDeep);};
        if(Gallery)
        {
            for(double At:{470.,625.,975.,1130.})Stile(At);
            SkyPorterTriptych(Pen,800.,196.);
            return;
        }
        for(double At:{440.,666.,775.,884.,1110.})Stile(At);
        // The spill fades into the same plaster that surrounds it.
        for(double At:{553.,997.})Pen.Halo(At,227.,14.,76.,16,.9,Glow,SkyPlaster,1.02);
    });
}

// The room side of the window wall in a concierge suite. Stops short
// of the brass window frame and stays behind the curtains.
static void SkyPorterWindow(Kit& K,int Id,double X,double S,double Base,bool Balcony)
{
    const FSkyFace Pen(K,Id,V(X,S*1260.,Base),V(1,0,0),V(0,0,1),V(0,-S,0));
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        auto Dado=[&](double X0,double X1)
        {
            Pen.Rect(X0,0.,X1,72.,1.2,JadeDark);
            Pen.Relief(X0,71.5,X1,76.5,0.,3.,Brass);
        };
        for(double E:{-1.,1.})
        {
            Dado(E>0.?181.:-420.,E>0.?420.:-181.);
            Pen.Wash(E*181.,76.,E*420.,WallH,1.,SkyPlasterLow,SkyPlaster);
        }
        Pen.Rect(-181.,324.,181.,WallH,1.,SkyPlaster);
        if(!Balcony)
        {
            Dado(-181.,181.);
            Pen.Rect(-181.,76.,181.,86.,1.,SkyPlasterLow);
        }
    });
}

// ---------------------------------------------------------- Pool court

// One half of the framed parapet behind the roof pool. E is the side
// of the seam at X=0. The half sun is cut on that seam so each roof
// panel carries only its own share.
static void SkyPoolParapet(Kit& K,int Id,double E,double Base)
{
    using Pt=FVector2D;
    const FSkyFace Pen(K,Id,V(0.,-1256.,Base),V(E,0,0),V(0,0,1),V(0,1,0));
    const Ink Field(0x17605a,.5f,.08f),Lagoon(0x2bb3b5,.35f,.08f,.08f),Sun(0xf0b443,.4f,.35f,.18f);
    const double Lo=16.,Hi=70.,Mid=(Lo+Hi)*.5;
    K.Small(Id,[&](Reef::FReefMesh&)
    {
        // Central panel, open at the seam.
        const double W=150.,T=3.;
        Pen.Rect(0.,Lo,W,Lo+T,.8,SkyGilt);
        Pen.Rect(0.,Hi-T,W,Hi,.8,SkyGilt);
        Pen.Rect(W-T,Lo+T,W,Hi-T,.8,SkyGilt);
        Pen.Rect(0.,Lo+T,W-T,Hi-T,.5,Field);
        const double Y=Lo+T+3.;
        Pen.Rect(0.,Y-3.,W-T,Y,.8,SkyGiltDeep);
        Pen.Fan(0.,Y,27.,0.,UE_DOUBLE_PI*.5,8,.8,Sun,Sun);
        Pen.Fan(0.,Y,17.,0.,UE_DOUBLE_PI*.5,8,1.1,Lagoon,Lagoon);
        for(int J=0;J<6;++J)
        {
            const double A=(J+.5)/6.*UE_DOUBLE_PI*.5;
            Pen.Spoke(FSkyFace::Polar(0.,Y,31.,A),FSkyFace::Polar(0.,Y,J%2?39.:44.,A),2.2,.8,.8,SkyGilt);
        }
        for(int J=0;J<3;++J)
            Pen.Rect(54.+J*4.,Y+8.+J*11.,132.-J*22.,Y+10.5+J*11.,.8,J==1?Lagoon:SkyGilt);
        for(int J=0;J<3;++J)
        {
            const double X0=W+22.+J*222.,X1=X0+200.,C=(X0+X1)*.5;
            Pen.Border(X0,Lo,X1,Hi,T,.8,SkyGilt);
            Pen.Rect(X0+T,Lo+T,X1-T,Hi-T,.5,Field);
            Pen.Lozenge(C,Mid,15.,17.,.8,SkyGilt);
            Pen.Lozenge(C,Mid,9.,11.,1.1,Lagoon);
            for(double F:{-1.,1.})Pen.Spoke(Pt(C+F*24.,Mid),Pt(C+F*70.,Mid),1.4,1.4,.8,SkyGiltDeep);
        }
    });
}

// --------------------------------------------------------------- Crown

const Ink SkyCrownJade(0x1f6652,.46f,.1f),SkyCrownGold(0xf0b84a,.34f,.5f,.22f),
    SkyCrownFire(0xffb648,.3f,.05f,.95f);

// Closed four-sided blade between two stations. World space.
static void SkyBlade(Reef::FReefMesh& Mesh,const V& A,const V& B,const V& Wide,const V& Thick,
                     double Wa,double Wb,double Ta,double Tb,const Ink& Lit,const Ink& Shade)
{
    const V P[4]={A+Wide*Wa,A+Thick*Ta,A-Wide*Wa,A-Thick*Ta};
    const V Q[4]={B+Wide*Wb,B+Thick*Tb,B-Wide*Wb,B-Thick*Tb};
    const V Axis=(A+B)*.5;
    for(int J=0;J<4;++J)
    {
        const int N=(J+1)%4;
        const V Toward=(P[J]+P[N]+Q[J]+Q[N])*.25-Axis;
        const Ink& Dye=J%2?Shade:Lit;
        if(Wb<=.01)SkyFacet(Mesh,P[J],P[N],B,Toward,Dye);
        else SkySheet(Mesh,P[J],P[N],Q[N],Q[J],Toward,Dye);
    }
}

// Dressing for one face of the clock cap. S0 is the foot of the shaft.
// All of it hugs the existing courses; only the thin cresting above
// the lantern core rises past them, as the pinnacles already do.
static void SkyCrownFace(Kit& K,int Id,V Facing,double S0)
{
    const V Across(Facing.Y,-Facing.X,0.);
    auto Slab3=[&](double A,double D,double Z,double Ha,double Hd,double Hz,const Ink& Dye)
    {
        K.Box(Id,Facing*D+Across*A+V(0,0,S0+Z),
            V(FMath::Abs(Facing.X*Hd)+FMath::Abs(Across.X*Ha),FMath::Abs(Facing.Y*Hd)+FMath::Abs(Across.Y*Ha),Hz),Dye);
    };
    auto Face=[&](double D){return FSkyFace::Wall(K,Id,Facing*D+V(0,0,S0),Facing);};
    const Ink Limestone(0xf1e2c4,.7f,.0f,.06f);

    // Ivory frieze set into the cornice between gilt lips.
    {
        const FSkyFace Pen=Face(250.);
        for(double E:{-1.,1.})
        {
            Pen.Rect(E*44.,549.,E*214.,571.,1.,Limestone);
            for(int J=0;J<4;++J)Pen.Lozenge(E*(70.+J*40.),560.,9.,8.,1.8,SkyCrownJade);
        }
        Pen.Fan(0.,549.,15.,0.,UE_DOUBLE_PI,10,1.2,SkyCrownFire,SkyCrownGold);
        for(int J=0;J<9;++J)
        {
            const double A=.1+(UE_DOUBLE_PI-.2)*J/8.;
            const FVector2D Dir(cos(A)*(J%2?30.:38.),sin(A)*(J%2?22.:25.));
            Pen.Spoke(FSkyFace::Polar(0.,549.,18.,A),FVector2D(0.,549.)+Dir,2.2,.8,1.2,SkyCrownGold);
        }
    }

    // Amber frieze around the middle stage.
    Slab3(0.,192.,597.,190.,3.,3.,Brass);
    Slab3(0.,192.,645.,190.,3.,3.,Brass);
    {
        const FSkyFace Pen=Face(190.);
        for(int J=-3;J<=3;++J)
        {
            const double A=J*50.;
            Pen.Relief(A-19.,606.,A+19.,636.,-.5,2.,SkyGiltDeep);
            Pen.Wash(A-15.,610.,A+15.,632.,2.6,SkyCrownFire,SkyAmber);
            Pen.Rect(A-1.5,610.,A+1.5,632.,3.1,SkyGiltDeep);
        }
    }

    // Gilt half sun on a stepped jade gable against the lantern core.
    // Every tier shares the front plane at 126.
    Slab3(0.,118.,693.,80.,8.,35.,SkyJadeDeep);
    Slab3(0.,119.,739.,56.,7.,11.,SkyJadeDeep);
    Slab3(0.,120.,759.,30.,6.,9.,SkyJadeDeep);
    Slab3(0.,120.,770.,32.,7.,2.,Brass);
    for(double E:{-1.,1.})
    {
        Slab3(E*69.,118.5,730.,13.,8.5,2.,Brass);
        Slab3(E*44.,119.5,752.,14.,7.5,2.,Brass);
        Slab3(E*101.,122.,694.,11.,3.,20.,GlassLit);
        Slab3(E*101.,124.,671.,14.,5.,3.,Saffron);
        Slab3(E*101.,124.,717.,14.,5.,3.,Saffron);
    }
    const FSkyFace Pen=Face(126.);
    const double Y=672.;
    Pen.Relief(-74.,662.,74.,Y,-.5,5.,SkyCrownGold,SkyGiltDeep);
    for(int J=1;J<12;++J)
    {
        const double A=J*UE_DOUBLE_PI/12.;
        const bool Long=J%2==0;
        // Rays shorten toward the shoulders to stay on the gable.
        const double Up=sin(A);
        const double R=(Long?92.:78.)*(.78+.22*Up*Up);
        const FVector2D Root=FSkyFace::Polar(0.,Y,30.,A),Tip=FSkyFace::Polar(0.,Y,R,A);
        const FVector2D Dir=(Tip-Root).GetSafeNormal(),Side(-Dir.Y,Dir.X);
        const double W=Long?6.5:4.5;
        const V L=Pen.At(Root+Side*W,0.),Rr=Pen.At(Root-Side*W,0.),M=Pen.At(Root,3.5),T=Pen.At(Tip,.3);
        SkyFacet(Pen.Mesh,L,T,M,Pen.Out,SkyCrownGold);
        SkyFacet(Pen.Mesh,M,T,Rr,Pen.Out,SkyGiltDeep);
    }
    for(int J=0;J<14;++J)
    {
        const double A0=J*UE_DOUBLE_PI/14.,A1=(J+1)*UE_DOUBLE_PI/14.,Am=(A0+A1)*.5;
        const FVector2D P0=FSkyFace::Polar(0.,Y,40.,A0),P1=FSkyFace::Polar(0.,Y,40.,A1);
        SkySheet(Pen.Mesh,Pen.At(P0,0.),Pen.At(P1,0.),Pen.At(P1,4.5),Pen.At(P0,4.5),
            Pen.Across*cos(Am)+Pen.Upward*sin(Am),SkyGiltDeep);
    }
    Pen.Arc(0.,Y,33.,40.,0.,UE_DOUBLE_PI,14,4.5,SkyCrownGold,SkyCrownGold);
    Pen.Fan(0.,Y,33.,0.,UE_DOUBLE_PI,14,4.5,Ink(0xffe6a0,.3f,.05f,1.2f),SkyCrownFire);
}

// Sturdy stepped finial on each corner of the cap.
static void SkyCrownFinial(Kit& K,int Id,double X,double Y,double S0)
{
    auto Tier=[&](double Z0,double Z1,double Half,const Ink& Dye)
    {
        K.Box(Id,V(X,Y,S0+(Z0+Z1)*.5),V(Half,Half,(Z1-Z0)*.5),Dye);
    };
    Tier(590.,604.,17.,Brass);
    Tier(604.,664.,15.,SkyCrownJade);
    Tier(664.,670.,17.,Brass);
    Tier(670.,708.,11.5,SkyJadeDeep);
    Tier(708.,713.,13.5,Brass);
    Tier(713.,738.,8.5,SkyCrownJade);
    Tier(738.,742.,10.,Brass);
    auto& Mesh=K.Art(Id);
    const V Foot=K.At(V(X,Y,S0));
    Mesh.Lathe(Foot,741.,784.,9.,2.,SkyCrownGold,8);
    Mesh.Lathe(Foot,784.,796.,2.,0.,Saffron,8);
    // A lit slit on each outward face.
    for(int F=0;F<2;++F)
    {
        const V Facing=F?V(0,Y>0.?1.:-1.,0):V(X>0.?1.:-1.,0,0);
        const FSkyFace Pen=FSkyFace::Wall(K,Id,V(X,Y,S0)+Facing*11.5,Facing);
        Pen.Rect(-4.,678.,4.,700.,.8,SkyCrownFire);
    }
}

// Broad jade ecliptic with gilt rims, in the plane of the four planets.
static void SkyEcliptic(Kit& K,int Id,V Centre,double Radius)
{
    auto& Mesh=K.Art(Id);
    const V C=K.At(Centre);
    const V E1=K.Heading.RotateVector(V(1,0,0)),E2=K.Heading.RotateVector(V(0,.70710678,.70710678));
    const V N=(E1^E2).GetSafeNormal();
    constexpr int Sides=40;
    // Cross-section: radial offset and offset along the ring axis.
    const double Prof[8][2]={{-4.,-9.},{4.,-9.},{6.,-6.},{6.,6.},{4.,9.},{-4.,9.},{-6.,6.},{-6.,-6.}};
    for(int I=0;I<Sides;++I)
    {
        const double A0=I*2.*UE_DOUBLE_PI/Sides,A1=(I+1)*2.*UE_DOUBLE_PI/Sides;
        const V R0=E1*cos(A0)+E2*sin(A0),R1=E1*cos(A1)+E2*sin(A1),Rm=(R0+R1)*.5;
        for(int J=0;J<8;++J)
        {
            const double* P=Prof[J];const double* Q=Prof[(J+1)%8];
            auto Pt3=[&](const V& R,const double* S){return C+R*(Radius+S[0])+N*S[1];};
            const V Toward=Rm*((P[0]+Q[0])*.5)+N*((P[1]+Q[1])*.5);
            SkySheet(Mesh,Pt3(R0,P),Pt3(R1,P),Pt3(R1,Q),Pt3(R0,Q),Toward,(J==2 || J==6)?SkyCrownJade:SkyCrownGold);
        }
    }
}

// Short rays around the sun in two upright planes set between the
// meridians and the struts, well inside the open space of the rings.
static void SkySunRays(Kit& K,int Id,V Centre)
{
    auto& Mesh=K.Art(Id);
    const V C=K.At(Centre);
    const Ink Fire(0xffc04a,.3f,.3f,.9f),Ember(0xf09a30,.32f,.35f,.6f);
    for(int Plane=0;Plane<2;++Plane)
    {
        const double Yaw=UE_DOUBLE_PI*(.125+.5*Plane);
        const V H=K.Heading.RotateVector(V(cos(Yaw),sin(Yaw),0.)),N(-H.Y,H.X,0.);
        for(int J=0;J<12;++J)
        {
            if(J%6==3)continue; // the mast passes here
            const double A=J*UE_DOUBLE_PI/6.;
            const V Dir=H*cos(A)+V::UpVector*sin(A),Wide=(N^Dir).GetSafeNormal();
            const double Reach=J%2?60.:74.;
            SkyBlade(Mesh,C+Dir*34.,C+Dir*Reach,Wide,N,J%2?5.:7.,0.,3.5,0.,Fire,Ember);
        }
    }
}
