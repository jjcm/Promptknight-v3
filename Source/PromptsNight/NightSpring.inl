// Included inside NightFixtures. Cylindrical dimensions in cm. The visible
// deck meets the walkable top of the original pad at z=16.
static void Spring(ANightEvent& Site,FReefMesh& M)
{
    const FPaint Ink(0x111e3c,.58,.19),Grip(0x172234,.85,.05),Slate(0x384762,.55,.3),
        Royal(0x2753a1,.3,.32),Edge(0x487add,.27,.29),Steel(0xb8ccda,.28,.71),
        Brass(0xf79c26,.3,.51),Butter(0xffcb50,.26,.32,.15),Teal(0x007ba6,.29,.25,.55),
        Pool(0x10caeb,.24,.15,1.8),Ice(0x83ffff,.23,.12,2.6),Cream(0xffeeaf,.39,.17,.75);
    const V Up=V::UpVector,O=V::ZeroVector;
    constexpr int N=64;
    M.Drum(Up*-22,126,52,Grip,N);
    M.Lathe(O,-3,2,130,129,Ink,N);
    M.Lathe(O,2,11,129,123,Royal,N);
    M.Lathe(O,11,12,123,82,Ink,N);
    // Rubber steps alternating with four rounded light housings and eight
    // captive latches. The lower lip stays submerged on uneven ground.
    for(int I=0;I<8;++I)
    {
        const double A=I*PI/4.;
        const bool Lamp=(I%2)==0;
        const FQuat Q(Up,A);
        const V Out=Q.GetAxisX();
        const auto Enamel=Lamp?Royal:Grip;
        const double Width=Lamp?.325:.311;
        auto Band=[&](double Z0,double Z1,double R0,double R1,FPaint Shade)
        {
            M.Lathe(O,Z0,Z1,R0,R1,Shade,8,A-Width,A+Width);
        };
        Band(-1,4,131,131,Enamel);
        Band(4,10,131,128,Enamel);
        Band(10,14,128,124,Enamel);
        Band(14,16,124,118,Lamp?Edge:Slate);
        Band(16,16,118,98,Enamel);
        Band(16,13,98,96,Enamel);
        // Radial end caps are set into the latch recess.
        for(double S:{-1.,1.})
        {
            const V Arm=FQuat(Up,A+S*Width).GetAxisX();
            const V V0=Arm*131-Up,V1=Arm*128+Up*10,V2=Arm*118+Up*16,V3=Arm*98+Up*16;
            auto End=[&](V B,V D,V E,V F){if(S>0)M.Quad(B,D,E,F,Enamel);else M.Quad(F,E,D,B,Enamel);};
            End(V0,V1,V2,V3);End(V0,V3,Arm*96+Up*13,Arm*96);
        }
        if(Lamp)
        {
            M.Drum(Out*109+Up*16.2,11,1.8,Ink,20);
            M.Drum(Out*109+Up*17,9.2,1.8,Brass,20);
            M.Drum(Out*109+Up*17.9,7.6,.9,Pool,20);
            M.Drum(Out*109+Up*18.5,5,.6,Ice,16);
            const FQuat Tilt=Q*FQuat(V::RightVector,1.04);
            const V Lens=Out*130+Up*6;
            M.Drum(Lens,10.5,4,Ink,20,Tilt);
            M.Drum(Lens+Tilt.GetAxisZ()*2,8.6,1.5,Brass,20,Tilt);
            M.Drum(Lens+Tilt.GetAxisZ()*3.1,6.9,1.4,Pool,20,Tilt);
            M.Drum(Lens+Tilt.GetAxisZ()*4,5.1,1.1,Ice,16,Tilt);
            for(double S:{-1.,1.})
            {
                const V Pin=FQuat(Up,A+S*.236).GetAxisX()*110+Up*16;
                M.Drum(Pin,3.1,1.6,Ink,8);
                M.Drum(Pin+Up,2.25,1.6,Steel,6);
                M.Drum(Pin+Up*1.85,1.1,.4,Slate,6);
            }
        }
        else for(int K=-4;K<=4;++K)
        {
            const FQuat Turn(Up,A+K*.062);
            M.Box(Turn.GetAxisX()*108+Up*16,V(7.,.95,.54),Slate,Turn);
        }
        const FQuat Clip(Up,A+PI/8.);
        auto Lock=[&](V At,V Size,FPaint Coat,double Tilt=0.)
        {
            M.Box(Clip.RotateVector(At),Size,Coat,Clip*FQuat(V::RightVector,Tilt));
        };
        Lock(V(115,0,12),V(14,8,4.6),Grip);
        Lock(V(114,0,14),V(11.5,6.9,4),Butter);
        Lock(V(127,0,10),V(6.6,6.9,3.8),Brass,.78);
        Lock(V(130,0,4),V(3.5,6.9,5.1),Brass);
        Lock(V(133.5,0,4),V(.55,4.9,3.1),Ink);
        Lock(V(134,0,3),V(.55,3.1,.95),Butter);
    }
    // Three concentric lenses with a staggered radial scale.
    auto Ring=[&](double Z,double Outside,double Inside,FPaint Coat)
    {
        M.Lathe(O,Z,Z,Outside,Inside,Coat,N);
    };
    Ring(13.1,97,65,Teal);
    Ring(13.4,92,70,Pool);
    M.Hoop(Up*14,95,1.75,Butter,N,6);
    M.Hoop(Up*14,91,1.24,Ice,N,5);
    M.Hoop(Up*14,72,1.4,Ice,N,5);
    for(int J=0;J<48;++J)
    {
        const FQuat R(Up,J*PI/24.);
        M.Box(R.GetAxisX()*81+Up*13.9,V(J%4?5.2:7.8,J%4?1.3:2.1,.44),Ice,R);
    }
    M.Drum(Up*13,69,5,Ink,N);
    M.Hoop(Up*15.5,67,1.2,Brass,N,6);
    M.Lathe(O,15.55,16.,66,0,Blue,N);
    const auto Chevron=[](FReefMesh& Target,V Center,V Across,V High,double Width,double Thick,FPaint Color)
    {
        const V Side=Across*Width,Drop=High*(Width*.48),D=High*Thick;
        Target.Quad(Center-D-Side-Drop,Center-D,Center,Center-Side-Drop,Color);
        Target.Quad(Center-D,Center-D+Side-Drop,Center+Side-Drop,Center,Color);
    };
    for(double X:{-2.,34.})
    {
        const V Tip(X,0,16.2);
        Chevron(M,Tip,-V::RightVector,V::ForwardVector,43,17,Brass);
        Chevron(M,Tip+Up*.6,-V::RightVector,V::ForwardVector,41,14,Cream);
    }
    // One lightweight, non-shadowing projection. No extra collision, light
    // actors, billboard textures or translucent surface over the whole pad.
    FReefMesh Air;
    for(double Z:{0.,24.})
    {
        const V Tip(0,0,Z);
        Chevron(Air,Tip+Up*3,V::RightVector,Up,36,17,FPaint(Dye(0x09cbff,.19f)));
        Chevron(Air,Tip,V::RightVector,Up,33,11,FPaint(Dye(0x6cffff,.90f)));
        Chevron(Air,Tip,V::RightVector,Up,33,1.6,FPaint(Dye(0xf5ffff,.96f)));
    }
    for(int J=0;J<18;++J)
    {
        const double Y=(J%2?1.:-1.)*(22.+(J*17)%28),Z=(J*13)%69-44.;
        const V A(0,Y,Z),W(0,.55+.3*(J%3),0),H=Up*(1+J%4);
        Air.Quad(A-H,A+W,A+H,A-W,FPaint(Dye(0x96ffff,.73f)));
    }
    Site.Flag=Air.Render(Site.GetRootComponent(),TEXT("Add"),false);
    Site.Flag->SetRelativeLocation(Up*76);
    Site.Flag->SetCullDistance(6000.f);
}
