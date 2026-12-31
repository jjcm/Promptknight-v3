// A small set of strokes painted in the same mesh as the signboard.
// The origin is on the board's face. Right is the viewer's right.
// Height is cap height in cm, independent of the mural's proportions.
struct FSignPaint
{
    using Point=FVector2D;
    Reef::FReefMesh& Canvas;
    V Origin,Right,Normal;

    V At(double X,double Z,double Layer=0.)const
    {
        return Origin+Right*X+V::UpVector*Z+Normal*Layer;
    }

    void Bar(double U,double Z,double Width,double Height,Ink Dye,double Layer=0.)const
    {
        const double W=Width*.5,H=Height*.5;
        Canvas.Quad(At(U-W,Z-H,Layer),At(U-W,Z+H,Layer),At(U+W,Z+H,Layer),At(U+W,Z-H,Layer),Dye);
    }

    void Disc(double U,double Z,double Radius,Ink Dye,double Layer=0.,int Steps=20)const
    {
        Canvas.Lathe(At(U,Z,Layer),0.,0.,Radius,0.,Dye,Steps,0.,2.*UE_DOUBLE_PI,
                     FQuat::FindBetweenNormals(V::UpVector,Normal));
    }

    void Stroke(Point A,Point B,double Width,Ink Dye)const
    {
        const Point Axis=(B-A).GetSafeNormal()*Width*.5;
        const Point Edge(-Axis.Y,Axis.X);
        auto End=[&](Point P){return At(P.X,P.Y);};
        Canvas.Quad(End(A-Axis-Edge),End(A-Axis+Edge),End(B+Axis+Edge),End(B+Axis-Edge),Dye);
    }

    void Label(const char* Line,double U,double Z,double Height,Ink Dye)const
    {
        // Six by eight grid, one unit bearing between letters.
        const double G=Height*.125;
        double Pen=U;
        for(const char* Text=Line;*Text;++Text,Pen+=G*7.)
        {
            auto Path=[&](std::initializer_list<Point> Points)
            {
                auto Scale=[&](Point P){return Point(Pen+P.X*G,Z+P.Y*G);};
                for(const Point* P=Points.begin()+1;P!=Points.end();++P)
                    Stroke(Scale(P[-1]),Scale(*P),1.06*G,Dye);
            };
            switch(*Text)
            {
            case 'A':Path({{0,0},{0,5},{2,8},{3,8},{5,5},{5,0}});Path({{0,3},{5,3}});break;
            case 'C':Path({{5,7},{4,8},{1,8},{0,7},{0,1},{1,0},{4,0},{5,1}});break;
            case 'E':Path({{5,8},{0,8},{0,0},{5,0}});Path({{0,4},{4,4}});break;
            case 'F':Path({{5,8},{0,8},{0,0}});Path({{0,4},{4,4}});break;
            case 'H':Path({{0,8},{0,0}});Path({{5,8},{5,0}});Path({{0,4},{5,4}});break;
            case 'I':Path({{0,8},{5,8}});Path({{0,0},{5,0}});Path({{2.5,0},{2.5,8}});break;
            case 'K':Path({{0,8},{0,0}});Path({{5,8},{0,3}});Path({{2,5},{5,0}});break;
            case 'N':Path({{0,0},{0,8},{5,0},{5,8}});break;
            case 'O':Path({{1,0},{4,0},{5,1},{5,7},{4,8},{1,8},{0,7},{0,1},{1,0}});break;
            case 'P':Path({{0,0},{0,8},{4,8},{5,7},{5,5},{4,4},{0,4}});break;
            case 'R':Path({{0,0},{0,8},{4,8},{5,7},{5,5},{4,4},{0,4}});Path({{2,4},{5,0}});break;
            case 'S':Path({{5,7},{4,8},{1,8},{0,7},{0,5},{1,4},{4,4},{5,3},{5,1},{4,0},{1,0},{0,1}});break;
            case 'T':Path({{0,8},{5,8}});Path({{2.5,8},{2.5,0}});break;
            case 'U':Path({{0,8},{0,1},{1,0},{4,0},{5,1},{5,8}});break;
            case 'X':Path({{0,0},{5,8}});Path({{0,8},{5,0}});break;
            case ' ':break;
            default:checkNoEntry();
            }
        }
    }
};

static void CoffeeHouse(Kit& K,int Id,double X,double Y,double Z,int Facing)
{
    const Ink Paper(0xffedcc,.98f),Chalk(0xffbf54,.98f),Window(0x152c30,.98f),Rose(0xf89579,.98f);
    K.Box(Id,V(X+Facing*12.,Y,Z),V(2.5,138.,90.),Teak);
    K.Box(Id,V(X+Facing*14.,Y,Z),V(1.5,134.,86.),Brass);
    K.Box(Id,V(X+Facing*16.,Y,Z),V(1.,132.,84.),Window);
    K.Small(Id,[&](auto& Mesh)
    {
        const FSignPaint Pen{Mesh,K.At(V(X+Facing*17.46,Y,Z)),K.Turn().RotateVector(V(0.,-Facing,0.)),
                            K.Turn().RotateVector(V(Facing,0.,0.))};
        Pen.Label("SUN CAFE",-82.,45.,24.,Chalk);
        for(double E:{-1.,1.})
        {
            Pen.Disc(108.*E,56.,7.,Rose);
            Pen.Disc(108.*E,56.,4.,Chalk,.3);
            Pen.Bar(E*121.,-21.,1.2,87.,Chalk);
        }
        Pen.Bar(0.,33.,234.,1.6,Paper);
        Pen.Bar(0.,-72.,234.,1.6,Paper);
        Pen.Bar(0.,-20.,1.3,87.,Chalk);
        auto Line=[&](double U,double H,const char* Name,double HalfLine)
        {
            Pen.Label(Name,U,H,14.,Paper);
            for(int J=0;J<3;++J)Pen.Disc(U+82.+J*6.,H+7.,1.1,Rose);
            Pen.Bar(U+42.,H-9.,86.,1.,Chalk);
            Pen.Bar(U+HalfLine,H-15.,HalfLine*2.,1.,Rose);
        };
        Line(-110.,5.,"COFFEE",29.);
        Line(14.,5.,"TEA",15.);
        Line(-110.,-42.,"TARTS",21.);
        Line(14.,-42.,"CAKE",28.);
    });
}

// The glazed wall cabinets and under-shelf lights belong to the
// partition. Keep a gap around the extractor above the range.
static void Galley(Kit& K,int Id,double X,double Y,double Z,int Facing,int Side)
{
    auto P=[&](double Depth,double W,double H)
    {
        return V(X+Depth*Facing,Y+W*Side,Z+H);
    };
    auto B=[&](double D,double W,double H,V Size,Ink Dye) { K.Box(Id,P(D,W,H),Size,Dye); };
    const Ink Stone(0x3b9a8f,.48f),Honey(0xae6546,.66f),Berry(0xd74133,.38f);
    B(33.,0.,252.,V(22.,235.,56.),Teak);
    K.Block(Id,P(33.,0.,252.),V(23.,235.,56.));
    for(double H:{196.,307.})B(34.,0.,H,V(25.,238.,3.),Brass);
    for(double E:{-1.,1.})
    {
        B(40.,134.*E,194.,V(14.,93.,1.5),GlassLit);
        for(int J=0;J<2;++J)
        {
            const double W=(105.+J*84.)*E;
            B(57.,W,251.,V(2.,40.,49.),JadeDark);
            B(59.,W,251.,V(1.,35.,44.),Stone);
            B(60.,W,251.,V(1.,31.,39.),Glass);
            B(61.,W,251.,V(1.,30.,1.),Brass);
            for(double U:{-10.,10.})B(61.,W+U,251.,V(1.,1.,39.),Brass);
            const V A=P(65.,W+(J?-30.:30.)*E,215.);
            K.Rod(Id,A,A+V(0.,0.,22.),2.3,Brass);
            for(double H:{0.,22.})K.Rod(Id,A+V(0.,0.,H),A+V(-6.*Facing,0.,H),1.8,Brass);
        }
    }
    B(56.,0.,251.,V(1.5,62.,51.),Honey);
    for(double H:{202.,249.})
    {
        B(71.,0.,H,V(14.,64.,2.5),Teak);
        K.Block(Id,P(71.,0.,H),V(14.,64.,2.5));
        for(int J=-2;J<=2;++J)
        {
            const double W=23.*J,Top=H+(J%2?29.:35.);
            K.Rod(Id,P(70.,W,H+2.),P(70.,W,Top),9.,H>220.?Cream:J<0?Berry:Jade,8);
            K.Rod(Id,P(70.,W,Top),P(70.,W,Top+4.),9.75,Brass,8);
            B(79.,W,H+16.,V(1.,4.,5.),H>220.?Jade:Cream);
        }
    }
}
