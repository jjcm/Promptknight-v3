// The hotel clock rises through a marble compass. Its outer band crosses
// five independent roof panels. Cut the stone on those exact seams so a
// shot through the roof always leaves the same hole in the inlay.
struct FMeridian
{
    using Pt=FVector2D;
    Kit& K;
    int Deck;
    double H;
    const Ink Blue{0x163147,.4f},Lagoon{0x147676,.45f},Surf{0x58b9ad,.35f},
              Coin{0xe9ad41,.48f,.35f},Sand{0xffda85,.51f},Red{0xb33041,.45f};

    void Chip(int Id,Pt A,Pt B,Pt C,double Layer,Ink Dye)const
    {
        auto& M=K.Art(Id);
        const int At=M.P.Num();
        for(Pt P:{A,B,C})M.Vertex(K.At(V(P.X,P.Y,H+Layer)),V::UpVector,Dye);
        if(((B-A)^(C-A))>0.)M.Tri(At,At+2,At+1);
        else M.Tri(At,At+1,At+2);
    }
    void Tile(int Id,Pt A,Pt B,Pt C,Pt D,double Layer,Ink Dye)const
    {
        Chip(Id,A,B,C,Layer,Dye);
        Chip(Id,A,C,D,Layer,Dye);
    }

    // One quadrant at a time. A third of the way around each quadrant
    // the pavement reaches Y = +/-300. Insert a vertex on that joint
    // for every radius, including the borders around the hour marks.
    void Quarter(int Roof,double X,double Y)const
    {
        auto Rim=[&](int I,double R)->Pt
        {
            if(I==11)return {X*sqrt(R*R-90000.),Y*300.};
            if(I==30)return {0.,Y*R};
            const double A=I*(UE_DOUBLE_PI/60.);
            return {X*R*cos(A),Y*R*sin(A)};
        };
        for(int I=0;I<30;++I)
        {
            const int Id=I<11?Deck:Roof;
            auto Arc=[&](double A,double B,Ink Color)
            {
                Tile(Id,Rim(I,A),Rim(I,B),Rim(I+1,B),Rim(I+1,A),.48,Color);
            };
            Arc(532.,539.,Coin);
            Arc(539.,545.,Blue);
            Arc(545.,572.,((I+5)/10)%2?Lagoon:Blue);
            Arc(572.,579.,Blue);
            Arc(579.,586.,Coin);
        }
        for(int I=2;I<30;I+=2)
        {
            const int Id=I<11?Deck:Roof;
            const double A=I*(UE_DOUBLE_PI/60.);
            const Pt N(X*cos(A),Y*sin(A)),T(-X*sin(A),Y*cos(A));
            const Pt P=N*558.;
            if(I%10==0)
            {
                Tile(Id,P+N*14.,P+T*21.,P-N*14.,P-T*21.,.84,Sand);
                Tile(Id,P+N*7.,P+T*11.,P-N*7.,P-T*11.,1.15,Red);
            }
            else Tile(Id,P-N*6.-T*2.6,P-N*6.+T*2.6,P+N*6.+T*2.6,P+N*6.-T*2.6,.84,Sand);
        }
        // Wide four-point rose, split at the wall of each upper room.
        // North is +X, the red point. +Y is east on the minimap.
        auto Ray=[&](int Id,Pt D,Pt T,Ink Enamel)
        {
            // The tip crosses a full hour. Its two halves belong to
            // different slabs at the east and west edges of the clock.
            Chip(Id,D*539.,D*579.,D*558.+T*28.,.85,Sand);
            Chip(Id,D*548.,D*569.,D*558.+T*15.,1.15,D.X>0.?Red:Lagoon);
            const Pt Tip=D*532.,Heel=D*380.+T*147.,Root=D*412.;
            Chip(Id,Tip,D*380.,Heel,.5,Blue);
            Chip(Id,D*522.,Root,D*393.+T*111.,.87,Enamel);
            Chip(Id,D*524.,D*420.,D*479.+T*18.,1.2,Sand);
            Chip(Id,D*511.+T*131.,D*415.+T*290.,D*399.+T*160.,.5,Lagoon);
            Chip(Id,D*499.+T*144.,D*418.+T*254.,D*410.+T*167.,.87,Cream);
            const Pt Eye=D*438.+T*186.;
            Tile(Id,Eye+D*22.,Eye+T*20.,Eye-D*22.,Eye-T*20.,1.15,Coin);
            Chip(Id,Eye+D*15.,Eye-T*12.,Eye+T*12.,1.45,Blue);
            Chip(Id,Eye-D*15.,Eye-T*12.,Eye+T*12.,1.45,Lagoon);
        };
        Ray(Deck,Pt(X,0),Pt(0,Y),X>0.?(Y>0.?Red:CoralLight):(Y>0.?Surf:Lagoon));
        Ray(Roof,Pt(0,Y),Pt(X,0),X>0.?Surf:Lagoon);
        const Pt A(X*300.,Y*422.),B(X*422.,Y*300.);
        Chip(Roof,A,B,Pt(X*333.,Y*333.),.45,Blue);
        Chip(Roof,A,B,Pt(X*370.,Y*370.),.45,Coin);
    }

    void Approach(double S)const
    {
        auto Mat=[&](double X,double Span,double Depth,double Z,Ink Color)
        {
            Tile(Deck,Pt(S*(X-Depth),-Span),Pt(S*(X+Depth),-Span),
                Pt(S*(X+Depth),Span),Pt(S*(X-Depth),Span),Z,Color);
        };
        for(double E:{-1.,1.})
        {
            for(double Line:{-1.,1.})
            {
                const Pt C(S*1095.,E*(234.+Line*7.)),A(S*550.,0.),W(0.,Line<0.?2.:5.);
                Tile(Deck,C-A-W,C-A+W,C+A+W,C+A-W,.5,Line<0.?Coin:Lagoon);
            }
            for(int I=0;I<7;++I)
            {
                const Pt C(S*(621.+I*162.),E*208.),A(21.,0.),B(0.,10.);
                Tile(Deck,C-A,C-B,C+A,C+B,.55,I%2?Blue:Lagoon);
            }
        }
        // A compass letter on the red and blue approaches, upright as
        // you walk in from the stairs toward the clock.
        Mat(690.,103.,73.,.38,Coin);
        Mat(690.,97.,67.,.73,Blue);
        Mat(690.,90.,61.,1.08,S>0.?Red:Lagoon);
        const Pt D(-S,0.),T(0.,-S),O(S*690.,0.);
        auto Stroke=[&](double X0,double Y0,double X1,double Y1)
        {
            const Pt A=O+T*X0+D*Y0,B=O+T*X1+D*Y1;
            const Pt Width=Pt(A.Y-B.Y,B.X-A.X).GetSafeNormal()*6.;
            Tile(Deck,A-Width,A+Width,B+Width,B-Width,1.42,Cream);
        };
        for(double E:{-1.,1.})
        {
            const Pt P=O+T*(64.*E);
            Tile(Deck,P-D*18.,P-T*9.,P+D*18.,P+T*9.,1.42,Sand);
        }
        if(S>0.)
        {
            Stroke(-25.,-40.,-25.,40.);
            Stroke(-25.,36.,25.,-36.);
            Stroke(25.,-40.,25.,40.);
        }
        else
        {
            Stroke(-27.,34.,31.,34.);
            Stroke(-25.,36.,-25.,-3.);
            Stroke(-27.,0.,27.,0.);
            Stroke(25.,3.,25.,-36.);
            Stroke(-31.,-34.,27.,-34.);
        }
    }
};
