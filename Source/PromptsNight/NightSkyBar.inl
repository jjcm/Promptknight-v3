// South roof. Leave enough space to vault the counter, take cover behind
// the bottles or run between them. The stairs meet the deck at Y=540.
struct FSunset
{
    Kit& K;
    int Left,Right;
    double Z;
    const Ink Amber{0xf99321,.2f,.2f},Lagoon{0x14656a,.47f},GlassGreen{0x248052,.12f,.15f},
        Rose{0xea384f,.53f},InkBlue{0x142648,.37f},Juice{0xffb636,.39f,0.f,.18f},
        Ice{0xcff8f7,.23f,.05f},Bright{0xffc659,.32f,.38f,.24f};

    int Mount(ENightPart Type,int Health)const
    {
        const int Id=K.Panel(Type,Health);
        K.RestOn(Id,Left);
        K.RestOn(Id,Right);
        return Id;
    }

    V P(double X,double Y,double H)const {return V(X,Y,Z+H);}

    void Bottle(int Id,double X,double H,int Choice)const
    {
        // The same bottle profile also makes squat cordials and tall sodas.
        const Ink Tones[]{GlassGreen,Amber,Rose,Glass,GlassGreen,Water};
        const Ink Tone=Tones[Choice%6];
        const double Height=25.+(Choice%4)*3.;
        const double R=Choice%3?5.2:6.6;
        const V Origin=K.At(P(X,1034.,H));
        K.Small(Id,[&](auto& Mesh)
        {
            Mesh.Lathe(Origin,0.,Height*.63,R,R,Tone,9);
            Mesh.Lathe(Origin,Height*.63,Height*.78,R,2.75,Tone,9);
            Mesh.Lathe(Origin,Height*.78,Height,2.75,2.75,Tone,9);
            Mesh.Drum(Origin+V(0,0,Height),3.38,3.,Choice%2?Brass:Rose,9);
            Mesh.Lathe(Origin,4.,Height*.5,R+.23,R+.23,Choice%3?Cream:Amber,9);
        });
    }

    void Crest(int Id)const
    {
        // A rising fan. Its rays stand up above the counter's back wall.
        const V Mid=P(0.,1046.,243.);
        const FQuat Forward=K.Turn(FQuat(V::ForwardVector,UE_DOUBLE_PI*.5));
        auto& M=K.Art(Id);
        for(int N=-6;N<=6;++N)
        {
            const double A=N*.215;
            const V Radial(sin(A),0.,cos(A));
            const V Tip=Mid+Radial*(N%2?77.:92.);
            K.Rod(Id,Mid+Radial*35.,Tip,3.5,Bright,8);
            M.Globe(K.At(Tip),V(4.5),GlassLit,8);
        }
        M.Drum(K.At(Mid),57.,12.,Brass,36,Forward);
        M.Drum(K.At(Mid),51.,15.,InkBlue,36,Forward);
        M.Drum(K.At(Mid),43.,17.,Amber,32,Forward);
        // Both sides get the horizon, even on the glide down to the roof.
        for(double D:{-1.,1.})for(int I=0;I<4;++I)
            K.Box(Id,Mid+V(0,D*9.,6.+I*8.),V(46.-I*3.,1.,I?1.35:2.2),I?Juice:InkBlue);
        K.Block(Id,P(0,1046.,275.),V(40.,7.,19.));
    }

    void BackBar()const
    {
        const int Id=Mount(ENightPart::Timber,180);
        K.Solid(Id,P(0.,1054.,50.),V(243.,34.,50.),Teak);
        K.Solid(Id,P(0.,1076.,167.),V(243.,12.,67.),JadeDark);
        for(double X:{-230.,-126.,126.,230.})
        {
            K.Solid(Id,P(X,1044.,164.),V(5.,15.,66.),Teak);
            K.Box(Id,P(X,1028.,164.),V(3.,1.,66.),Brass);
        }
        for(double H:{102.,147.,192.})
        {
            K.Box(Id,P(0.,1050.,H),V(244.,37.,3.),Teak);
            K.Box(Id,P(0.,1012.,H),V(244.,1.5,2.5),Brass);
            if(H>102.)K.Block(Id,P(0.,1040.,H),V(244.,27.,3.));
        }
        K.Solid(Id,P(0.,1051.,231.),V(252.,40.,5.),Brass);
        K.Box(Id,P(0.,1050.,237.),V(247.,38.,2.),Teak);
        for(int I=0;I<3;++I)
            for(int E:{-1,1})for(int J=0;J<4;++J)
                Bottle(Id,(146.+20.*J)*E,105.+I*45.,3*I+J+(E>0?4:0));
        for(int J=-5;J<=5;++J)Bottle(Id,J*20.,105.,J+8);
        Crest(Id);
        // Two-sided enamel sign. Viewers coming up the stair face +Y.
        K.Box(Id,P(0.,1038.,187.),V(122.,28.,37.),Brass);
        K.Block(Id,P(0.,1035.,187.),V(121.,29.,36.));
        for(double D:{-1.,1.})
        {
            const double Y=D<0?1008.:1090.;
            K.Box(Id,P(0.,Y,187.),V(119.,2.,34.),InkBlue);
            const FSignPaint Pen{K.Art(Id),K.At(P(0.,Y+D*2.48,187.)),K.Turn().RotateVector(V(D,0.,0.)),
                                 K.Turn().RotateVector(V(0.,D,0.))};
            Pen.Label("SUNSET",-92.,-16.5,37.,GlassLit);
            for(double E:{-1.,1.})
            {
                Pen.Disc(105.*E,2.,4.,Bright);
                Pen.Bar(0.,26.*E,204.,2.,Amber);
            }
        }
    }

    void Garnish(int Id,double X,double Y,int D)const
    {
        const V At=K.At(P(X,Y,108.));
        K.Small(Id,[&](auto& M)
        {
            M.Drum(At+V(0,0,.8),12.,1.6,Dark,16);
            M.Drum(At+V(0,0,2.),7.,2.,Brass,14);
            M.Lathe(At,3.,9.,5.,3.,Ice,12);
            M.Lathe(At,9.,24.,3.,9.,D>0?Juice:Rose,12);
            M.Lathe(At,24.,24.,9.,0.,D>0?Amber:Velvet,12);
            M.Hoop(At+V(0,0,24.),9.,.8,Ice,16,4);
            const V Lime=At+K.Turn().RotateVector(V(-7.*D,-2.,24.));
            const FQuat R=K.Turn(FQuat(V::ForwardVector,UE_DOUBLE_PI*.5));
            M.Drum(Lime,5.6,2.,Jade,14,R);
            M.Drum(Lime,4.5,2.4,Ink(0xcbec4c,.42f),14,R);
            for(int I=0;I<6;++I)
            {
                const double A=I*UE_DOUBLE_PI/3.;
                const V Centre=Lime+K.Turn().RotateVector(V(0.,-1.32,0.));
                M.Rod(Centre,Centre+K.Turn().RotateVector(V(sin(A)*4.6,0.,cos(A)*4.6)),.22,Linen,4);
            }
            M.Globe(At+K.Turn().RotateVector(V(2.,-2.,23.5)),V(3.7,2.9,2.8),Ice,8);
            M.Rod(At+V(0,0,22.),At+K.Turn().RotateVector(V(5.*D,0.,37.)),1.,Linen,6);
            M.Rod(At+K.Turn().RotateVector(V(5.*D,0.,37.)),At+K.Turn().RotateVector(V(9.*D,0.,39.)),1.,Rose,6);
        });
    }

    void Counter()const
    {
        const int Id=Mount(ENightPart::Timber,185);
        K.Solid(Id,P(0.,852.,50.),V(238.,30.,50.),Teak);
        K.Box(Id,P(0.,852.,6.),V(241.,31.,6.),JadeDark);
        K.Box(Id,P(0.,852.,96.),V(241.,31.,4.),Brass);
        K.Box(Id,P(0.,852.,102.),V(253.,39.,3.),Brass);
        K.Box(Id,P(0.,852.,106.),V(256.,41.,2.),Marble);
        K.Block(Id,P(0.,852.,104.),V(255.,41.,4.));
        for(double E:{-1.,1.})for(int I=-3;I<=3;++I)
        {
            const double X=I*66.;
            K.Box(Id,P(X,852.+30.*E,52.),V(30.,2.,35.),Brass);
            K.Box(Id,P(X,852.+32.*E,52.),V(27.,2.,32.),I%2?Lagoon:JadeDark);
            for(int J=-2;J<=2;++J)K.Box(Id,P(X+J*10.,852.+34.*E,52.),V(1.,1.,29.),Lagoon);
            K.Box(Id,P(X,852.+36.*E,59.),V(9.,1.25,9.),Brass,FQuat(V::RightVector,UE_DOUBLE_PI*.25));
        }
        for(double D:{-1.,1.})
        {
            K.Box(Id,P(D*239.,852.,52.),V(2.,26.,35.),Brass);
            K.Box(Id,P(D*241.,852.,52.),V(2.,23.,32.),JadeDark);
            K.Box(Id,P(D*244.,852.,59.),V(1.5,9.,9.),Brass,FQuat(V::ForwardVector,UE_DOUBLE_PI*.25));
        }
        K.Rod(Id,P(-238.,796.,21.),P(238.,796.,21.),3.,Brass,10);
        for(int J=-2;J<=2;++J)K.Rod(Id,P(115.*J,796.,21.),P(115.*J,828.,21.),2.6,Brass,8);
        Garnish(Id,-173.,841.,-1);
        Garnish(Id,164.,829.,1);
        Garnish(Id,136.,849.,-1);
        const V Tray=P(-30.,846.,109.);
        auto& M=K.Art(Id);
        M.Drum(K.At(Tray),29.,2.,Brass,18);
        M.Lathe(K.At(Tray),0.,16.,13.,25.,JadeDark,18);
        M.Lathe(K.At(Tray),16.,16.,25.,17.,Brass,18);
        for(int I=0;I<6;++I)
        {
            const double A=I*UE_DOUBLE_PI/3.;
            M.Globe(K.At(Tray+V(cos(A)*14.,sin(A)*14.,16.)),V(8.),I%3?Amber:Leaf,10);
        }
        M.Globe(K.At(Tray+V(0.,0.,24.)),V(9.),Rose,12);
    }

    void Deck(int Id,double D)const
    {
        // Split the bond at the seam so even half a roof has the right
        // piece of floor. The border marks the edge of the running lane.
        const Ink Planks[]{Ink(0x98503b,.76f),Ink(0x894132,.75f),Ink(0x995138,.78f),Ink(0x813d30,.77f)};
        K.Box(Id,P(D*399.,942.,.15),V(399.,299.,.15),Dark);
        for(int J=0;J<22;++J)
        {
            const double Cut=230.+((J*7)%9)*40.;
            const double Y=669.+J*26.;
            K.Box(Id,P(D*Cut*.5,Y,.57),V(Cut*.5-.45,12.61,.39),Planks[(J+int(D)+1)%4]);
            K.Box(Id,P(D*(Cut+780.)*.5,Y,.57),V((780.-Cut)*.5-.45,12.61,.39),Planks[(J+2)%4]);
        }
        for(double Y:{650.,1234.})K.Box(Id,P(D*399.,Y,.45),V(399.,7.,.52),Brass);
        K.Box(Id,P(D*789.,942.,.4),V(9.,286.,.55),Brass);
        for(int J=0;J<30;++J)
        {
            const double X=D*(13.+26.*J);
            K.Box(Id,P(X,621.,.52),V(12.9,21.8,.42),J%2?Lagoon:InkBlue);
            K.Box(Id,P(X,621.,1.21),V(6.,6.,.34),J%2?Linen:Amber,FQuat(V::UpVector,UE_DOUBLE_PI*.25));
        }
    }

    void Assemble()const
    {
        BackBar();
        Counter();
        for(int E:{-1,1})
        {
            const int Base=E<0?Left:Right;
            Deck(Base,E);
            const int Shade=K.Panel(ENightPart::Prop,75);
            K.RestOn(Shade,Base);
            K.Rod(Shade,P(E*410.,950.,0.),P(E*410.,950.,10.),30.,Brass,18);
            K.Block(Shade,P(E*410.,950.,5.),V(24.,24.,5.));
            CanvasParasol(K,Shade,P(E*410.,950.,0.),9.,Ink(0xe23a42,.06f),Brass);
            for(double X:{55.,166.})
            {
                const int Id=K.Panel(ENightPart::Prop,64);
                K.RestOn(Id,Base);
                const V Foot=P(X*E,742.,0.);
                auto& M=K.Art(Id);
                M.Lathe(K.At(Foot),0.,6.,24.,20.,Brass,16);
                M.Lathe(K.At(Foot),6.,13.,20.,5.,JadeDark,16);
                K.Rod(Id,Foot+V(0,0,13.),Foot+V(0,0,68.),5.,Brass,12);
                M.Hoop(K.At(Foot+V(0,0,25.)),19.,2.,Brass,16,5);
                for(int J=0;J<3;++J)
                {
                    const double A=J*2.*UE_DOUBLE_PI/3.;
                    K.Rod(Id,Foot+V(0,0,25.),Foot+V(cos(A)*19.,sin(A)*19.,25.),1.5,Brass,6);
                }
                M.Drum(K.At(Foot+V(0,0,65.)),26.,5.,Brass,20);
                M.Lathe(K.At(Foot),67.,77.,26.,24.,Velvet,20);
                M.Lathe(K.At(Foot),77.,77.,24.,0.,Rose,20);
                K.Block(Id,Foot+V(0,0,35.),V(6.,6.,33.));
                K.Block(Id,Foot+V(0,0,71.),V(23.,23.,6.));
            }
        }
    }
};
