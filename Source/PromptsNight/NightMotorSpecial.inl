// Three more cars on the buggy's chassis: a dirt track sprint car for one, a wide
// roadster for two and an expedition pickup for four. They keep its wheels, seats,
// handwheel, pedals and grips where NightCabin puts them, and every cabin is at
// least as roomy as the buggy's tub. Included at the end of NightMotorArt.cpp.
namespace NightMotorArt
{
namespace Showroom
{
using namespace Coachwork;

// Plating, powder coat, shadow, warning red and mirror glass are the same on every car.
const FPaint Chrome(0xe8eff3,.1f,.92f),Satin(0x8f9aa8,.36f,.7f),Coal(0x1c1a2a,.72f),Signal(0xe03c30,.38f,.06f),Pane(0xd6ecff,.1f,.55f);

// The same colour under another finish.
static FPaint Glaze(FPaint Dye,float Rough,float Metal=.04f)
{
    Dye.Rough=Rough;
    Dye.Metal=Metal;
    return Dye;
}

// One section of coachwork: two quarter ovals that meet on the belt, where the body is
// widest. Hip and Dome tell how square the lower and the upper one are, and Ridge lifts
// a crest along the wing line.
struct FMould{double X,Beam,Low,Belt,High,Hip,Dome,Ridge;};
using FMoulds=TArrayView<const FMould>;

static double Blend(FMoulds Moulds,double FMould::*Of,double T)
{
    const int Last=Moulds.Num()-1,J=FMath::Clamp(int(T),0,Last-1);
    const auto At=[&](int Stop){return Moulds[FMath::Clamp(Stop,0,Last)].*Of;};
    const double From=At(J),To=At(J+1);
    return FMath::CubicInterp(From,(To-At(J-1))*.5,To,(At(J+2)-From)*.5,T-J);
}

static double Oval(double Share,double Power)
{
    return FMath::Pow(FMath::Max(0.,1.-FMath::Pow(Share,Power)),1./Power);
}

// A point of the right flank. U runs from the keel at 0 over the belt at 1 to the crown
// at 2. Each quarter is stepped evenly along its two legs, so a line of the body keeps
// its share of the beam or of the height from nose to tail.
static V Mould(FMoulds Moulds,double T,double U)
{
    const auto Of=[&](double FMould::*Which){return Blend(Moulds,Which,T);};
    const bool Upper=U>1.;
    const double Beam=Of(&FMould::Beam),Belt=Of(&FMould::Belt),Power=Of(Upper?&FMould::Dome:&FMould::Hip);
    const double Tall=Of(Upper?&FMould::High:&FMould::Low)-Belt,Corner=FMath::Pow(.5,1./Power),Leg=Upper?2.-U:U;
    double Wide=0.,Rise=0.;
    if(Leg<=.5)
    {
        Wide=2.*Leg*Corner;
        Rise=Oval(Wide,Power);
    }
    else
    {
        Rise=(2.-2.*Leg)*Corner;
        Wide=Oval(Rise,Power);
    }
    V At(Of(&FMould::X),Beam*Wide,Belt+Tall*Rise);
    if(Upper)At.Z+=Of(&FMould::Ridge)*FMath::Square(sin(UE_DOUBLE_PI*FMath::Min((1.-Wide)/.28,1.)));
    return At;
}

// A wheel opening: its axle, how far out the cut lies, and how far from the middle of
// the car the housing begins.
struct FWell{double X,Radius,Inboard;};

// A sheet like FShell::Sheet with holes in it. A coat without roughness leaves its cell
// out. Points inside a wheel opening move out to its edge, and a cell that lies wholly
// inside is dropped, so the cut is round however the lines of the body cross it.
template<class FShape,class FCoat>
static void Drape(FShell& Shell,int Rows,int Cols,V Core,TArrayView<const FWell> Wells,const FShape& Shape,const FCoat& Coat)
{
    TArray<V> Grid;
    TArray<bool> Cut;
    Grid.Reserve((Rows+1)*(Cols+1));
    Cut.Reserve((Rows+1)*(Cols+1));
    for(int Row=0;Row<=Rows;++Row)
        for(int K=0;K<=Cols;++K)
        {
            V At=Shape(Row,K);
            bool Inside=false;
            for(const FWell& Well:Wells)
            {
                const V2 Off(At.X-Well.X,At.Z-40.);
                if(FMath::Abs(At.Y)<Well.Inboard || Off.SizeSquared()>=FMath::Square(Well.Radius))continue;
                // Above the axle a point moves straight out, and below it along the road.
                V2 Out(Off.X<0.?-1.:1.,0.);
                if(Off.Y>0.)Out=Off.Size()>.01?Off.GetSafeNormal()*Well.Radius:V2(0.,Well.Radius);
                else Out=V2(Out.X*FMath::Sqrt(FMath::Square(Well.Radius)-Off.Y*Off.Y),Off.Y);
                At.X=Well.X+Out.X;
                At.Z=40.+Out.Y;
                Inside=true;
            }
            Grid.Add(At);
            Cut.Add(Inside);
        }
    double Vote=0.;
    for(int Pass=0;Pass<2;++Pass)
        for(int Row=0;Row<Rows;++Row)
            for(int K=0;K<Cols;++K)
            {
                const int Id=Row*(Cols+1)+K;
                if(Cut[Id] && Cut[Id+1] && Cut[Id+Cols+2] && Cut[Id+Cols+1])continue;
                const FPaint Dye=Coat(Row,K);
                if(Dye.Rough<0.f)continue;
                const V A=Grid[Id],B=Grid[Id+1],D=Grid[Id+Cols+2],E=Grid[Id+Cols+1];
                if(Pass==0)Vote+=((D-A)^(E-B))|((A+B+D+E)*.25-Core);
                else if(Vote<0.)Shell.Quad(A,E,D,B,Dye);
                else Shell.Quad(A,B,D,E,Dye);
            }
}

// Adds the left half of a shell that was built on the right. Corners on the middle line
// weld to their own image when the shell is poured.
static void Mirror(FShell& Shell,int From=0)
{
    const int Count=Shell.Corners.Num();
    for(int J=From;J+2<Count;J+=3)
        for(int Each:{0,2,1})
        {
            FShell::FCorner Copy=Shell.Corners[J+Each];
            Copy.At.Y=-Copy.At.Y;
            Shell.Corners.Add(Copy);
        }
}

// How a body is cut from its moulds: the lines that run along it, the two stations the
// cabin lies open between, and its wheel openings.
struct FPattern{FMoulds Moulds;TArrayView<const double> Girth;double Open,Shut;TArrayView<const FWell> Wells;};

// The right half of a body, one row to each station, with a flat face on either end.
// An end that lies in the open is a tailgate, and is shut only up to the belt.
static void Coach(FShell& Shell,const FPattern& Cut,TFunctionRef<FPaint(double,double)> Coat,const FPaint& Stern,const FPaint& Prow)
{
    const int Rows=Cut.Moulds.Num()-1,Cols=Cut.Girth.Num()-1;
    Drape(Shell,Rows,Cols,V(0,0,66),Cut.Wells,[&](int Row,int K){return Mould(Cut.Moulds,Row,Cut.Girth[K]);},[&](int Row,int K)->FPaint
    {
        const double Rib=Row+.5,Line=.5*(Cut.Girth[K]+Cut.Girth[K+1]);
        return Line>1. && Rib>Cut.Open && Rib<Cut.Shut?Bare:Coat(Rib,Line);
    });
    for(int End=0;End<2;++End)
    {
        const int Rib=End?Rows:0;
        const double Top=Rib>=Cut.Open && Rib<=Cut.Shut?1.:2.;
        const V Rim=Mould(Cut.Moulds,Rib,1.),Mid(Rim.X,0,Rim.Z);
        for(int J=0;J<Cols && Cut.Girth[J+1]<=Top;++J)
        {
            const V Next=Mould(Cut.Moulds,Rib,Cut.Girth[J+1]);
            Shell.Skin(Mid+V(End?-9.:9.,0,0),Mid,Mould(Cut.Moulds,Rib,Cut.Girth[J]),Next,Next,End?Prow:Stern);
        }
    }
}

// The whole outline of one station, right flank first, for a strap or a bright surround.
// It steps through the same lines as the body, and so it lies on the facets.
static FRun Girdle(const FPattern& Cut,int Rib,V Push)
{
    FRun Loop;
    const int Count=Cut.Girth.Num();
    for(int J=0;J<2*Count-2;++J)
    {
        const V At=Mould(Cut.Moulds,Rib,Cut.Girth[J<Count?J:2*Count-2-J]);
        Loop.Add(V(At.X,J<Count?At.Y:-At.Y,At.Z)+Push);
    }
    return Loop;
}

// A padded roll round the cabin: over the cowl, back along one side, across behind the
// seats and forward along the other.
static void Coaming(FReefMesh& M,const FPattern& Cut,double Radius,const FPaint& Dye)
{
    FRun Loop;
    const auto Lay=[&](int Rib,double Line,double Side)
    {
        const V At=Mould(Cut.Moulds,Rib,Line);
        Loop.Add(V(At.X,At.Y*Side,At.Z+.7));
    };
    const int Open=int(Cut.Open),Shut=int(Cut.Shut),Count=Cut.Girth.Num();
    int Waist=0;
    while(Cut.Girth[Waist]<1.)++Waist;
    for(int J=Waist+1;J<Count;++J)Lay(Shut,Cut.Girth[J],-1.);
    for(int J=Count-2;J>Waist;--J)Lay(Shut,Cut.Girth[J],1.);
    for(int J=Shut;J>=Open;--J)Lay(J,1.,1.);
    for(int J=Waist+1;J<Count;++J)Lay(Open,Cut.Girth[J],1.);
    for(int J=Count-2;J>Waist;--J)Lay(Open,Cut.Girth[J],-1.);
    for(int J=Open;J<=Shut;++J)Lay(J,1.,-1.);
    Bar(M,Loop,Radius,Dye,6,true);
}

// The cabin, from station From to the cowl. It is the buggy's tub at any width: a flat
// floor at Z 40 between walls that lean out to the rim, a footwell that runs on 20 under
// the cowl, and a dash on the plane the stock instruments are fitted to. With a Crest the
// body behind is shut down to the floor. The shell has to be empty: both halves are made
// here.
static void Cabin(FShell& Tub,const FPattern& Cut,int From,double Half,bool Crest,const FPaint& Card,const FPaint& Board)
{
    const int Shut=int(Cut.Shut);
    TArray<double,TInlineAllocator<16>> Over;
    for(double Line:Cut.Girth)if(Line>=1.)Over.Add(Line);
    const auto Brink=[&](int Rib){return Mould(Cut.Moulds,Rib,1.)-V(0,3.,.4);};
    const double Back=Brink(From).X,Cowl=Brink(Shut).X;
    Tub.Sheet(Shut-From,2,{V(0,-1,0),true},[&](int Row,int K)
    {
        const V Top=Brink(From+Row);
        const double High=K==0?Top.Z:K==1?60.:40.;
        return V(Top.X,FMath::Lerp(Half,Top.Y,(High-40.)/(Top.Z-40.)),High);
    },[&](int,int K)->FPaint{return K?Under:Card;});
    const V Beyond(Cowl+10.,Half+200.,70),Sole(Cowl,Half,40),Heel(Cowl+10.,Half,40),Toe(Cowl+20.,Half,60),Shelf(Cowl+20.,Half,96),Knee(Cowl,Half,96.5);
    const auto Mid=[](V At){return V(At.X,0,At.Z);};
    Tub.Skin(Beyond,Sole,Heel,Toe,Shelf,Under);
    Tub.Skin(Beyond,Sole,Shelf,Knee,Knee,Under);
    Tub.Skin(V(0,0,0),V(Back,0,40),V(Back,Half,40),Heel,Mid(Heel),Under);
    Tub.Skin(V(Cowl+200.,0,50),Mid(Heel),Heel,Toe,Mid(Toe),Under);
    Tub.Skin(V(Cowl+200.,0,78),Mid(Toe),Toe,Shelf,Mid(Shelf),Under);
    Tub.Skin(V(Cowl,0,200),V(Cowl-6.,0,96.5),V(Cowl-6.,Half,96.5),Shelf,Mid(Shelf),Under);
    if(Crest)Tub.Sheet(1,Over.Num()-1,{V(1,0,0),true},[&](int Row,int K)
    {
        const V Top=Mould(Cut.Moulds,From,Over[K]);
        return Row?V(Top.X,FMath::Min(Top.Y,Half),40):Top-V(0,0,.4);
    },[&](int,int)->FPaint{return Card;});
    Tub.Sheet(1,Over.Num()-1,{V(-1,0,.27),true},[&](int Row,int K)
    {
        const V Top=Mould(Cut.Moulds,Shut,Over[K]);
        const double High=Row?Top.Z-.8:FMath::Min(96.5,Top.Z-.8);
        return V(Cowl-6.+.267*(High-96.5),Top.Y,High);
    },[&](int,int)->FPaint{return Board;});
    Mirror(Tub);
}

// What shows through a wheel opening on the right: a drum that faces the tyre, a wall
// on the inside, and a lip that rolls the cut edge over. The drum keeps 51 from the
// axle, which clears the tyre at full bump and at full lock.
static void Housing(FShell& Shell,double Axle,double Inner,double Outer,double Brim,const FPaint& Lip)
{
    constexpr int Steps=16;
    constexpr double Radius=51.;
    const auto Arc=[&](int Step,double Far,double Y)
    {
        const V2 Turn=Polar(-8.+196.*Step/Steps,Far);
        return V(Axle+Turn.X,Y,40.+Turn.Y);
    };
    Shell.Sheet(Steps,1,{V(0,0,-1),true},[&](int Row,int K){return Arc(Row,Radius,K?Outer:Inner);},[](int,int)->FPaint{return Under;});
    Shell.Sheet(Steps,1,{V(0,1,0),true},[&](int Row,int K){return K?Arc(Row,Radius,Inner):V(Axle,Inner,40.);},[](int,int)->FPaint{return Under;});
    Shell.Sheet(Steps,3,{V(0,1,0),true},[&](int Row,int K)
    {
        constexpr double Roll[][2]={{0,-1.4},{.5,0},{1,0},{1.45,-9}};
        return Arc(Row,Radius+Roll[K][0]*Brim,Outer+Roll[K][1]);
    },[&](int,int)->FPaint{return Lip;});
}

// What a right wheel hangs on: the buggy's own stub and, in front, its knuckle, so the
// same rim clears them at full lock.
static void Spindle(FReefMesh& M,FShell& Part,V Axle,bool Steers)
{
    Part.Turn(Axle-V(0,19,0),V(0,1,0),8,{{0.,0.,Iron},{0.,7.,Iron},{7.,7.,Steel},{7.,4.,Steel},{11.,4.,Iron},{11.,0.,Iron}});
    if(Steers)M.Box(Axle+V(0,-16.5,3),V(3.4,2.6,11.5),Iron);
}

// A passenger holds a yoke where the driver holds the wheel: the same two leather grips
// on a crossbar, which a stalk carries out from Root.
static void Yoke(FReefMesh& M,const FLivery& Car,V Place,V Root,const FPaint& Metal)
{
    const V Grip=Place+NightCabin::Hub;
    V Ends[2];
    for(int Hand=0;Hand<2;++Hand)
    {
        FRun Sleeve;
        for(int J=0;J<4;++J)Sleeve.Add(Grip+NightCabin::Wrap(Hand,J));
        Bar(M,Sleeve,NightCabin::Leather,Car.Cloth,8);
        const bool Rising=Sleeve[0].Z<Sleeve.Last().Z;
        Ends[Hand]=Rising?Sleeve[0]:Sleeve.Last();
        M.Globe(Rising?Sleeve.Last():Sleeve[0],V(2.9),Metal,8);
        M.Globe(Ends[Hand],V(2.6),Metal,8);
    }
    const V Mid=(Ends[0]+Ends[1])*.5;
    Bar(M,{Ends[0],Ends[1]},1.9,Metal,7);
    Strut(M,Bent({Mid,Mid+V(6,0,-3),Root},5.,2),2.2,Metal,7,1.,1);
}

// A round headlamp: a painted bucket, a rolled bright bezel, a dark seat and a dome of
// glass that is hottest in the middle. Eye is the middle of the bezel.
static void Headlamp(FReefMesh& M,V Eye,V Gaze,double Wide,const FPaint& Pod,const FPaint& Ring)
{
    constexpr int Sides=24;
    Spin(M,Eye,Gaze,{{-1.1*Wide,0.,1,Pod},{-.95*Wide,.5*Wide,Sides/2,Pod},{-.3*Wide,.94*Wide,Sides,Pod},{0.,Wide,Sides,Ring},
        {.12*Wide,1.06*Wide,Sides,Ring},{.26*Wide,1.03*Wide,Sides,Ring},{.31*Wide,.93*Wide,Sides,Ring},{.2*Wide,.88*Wide,Sides,Coal}},FFinish{.3});
    Spin(M,Eye,Gaze,{{.08*Wide,.88*Wide,Sides,Tone(Lens,.74)},{.24*Wide,.6*Wide,Sides/2,Lens},{.33*Wide,.32*Wide,Sides/2,Mix(Lens,Glare,.8)},
        {.37*Wide,0.,1,Glare}},FFinish{.2,true});
}

// The biome's badge on a round plate that looks along X, forward or back.
static void Plaque(FReefMesh& M,int Livery,const FLivery& Car,V At,double Way,double Radius,const FPaint& Ring)
{
    const V Out(Way,0,0);
    Spin(M,At,Out,{{0.,0.,1,Iron},{0.,Radius,20,Ring},{1.5,Radius,20,Car.Ink},{1.5,.81*Radius,20,Car.Field},{1.5,0.,1,Car.Field}});
    const FEasel Face{At+Out*1.5,V(0,-Way,0),V(0,0,1)};
    const auto Badge=[&](const FPoly& Shape,const FPaint& Dye,double Lift){Stamp(M,Face,Shape,Dye,Lift);};
    Emblem(Livery,Car,FSign{Badge,V2(0,0),.735*Radius,.15});
}

// An exhaust that ends where the buggy's does and points the same way, so the boost
// flame leaves its mouth. The run starts out of sight, and the bright tip is bored out.
static void Tailpipe(FReefMesh& M,FRun Run,V Tip,double Wide)
{
    const V Mouth=V(-7,3,17).GetSafeNormal();
    Run.Add(Tip-Mouth*6.);
    Run.Add(Tip-Mouth*1.5);
    Tube(M,Run,[&](int){return Wide;},V(0,1,0),8,Steel);
    Spin(M,Tip,Mouth,{{-2.2,Wide+.5,12,Brass},{-.5,Wide+1.5,12,Gilt},{0.,Wide+1.1,12,Gilt},{-.3,Wide+.3,12,Tone(Brass,.4)},
        {-5.,Wide-.6,12,Coal},{-5.,0.,1,Coal}},FFinish{.3,true});
}

// A short wing between two end plates, nose toward +X.
static void Aerofoil(FShell& Shell,V At,double Span,double Chord,const FPaint& Upper,const FPaint& Lower,const FPaint& Plate)
{
    constexpr double Section[][2]={{.5,0},{.3,2.6},{-.1,3.6},{-.5,5.2},{-.5,3.8},{-.1,1.2},{.3,-.4}};
    Shell.Sheet(1,7,{At+V(0,0,2)},[&](int Row,int K)
    {
        const double* Spot=Section[K%7];
        return At+V(Spot[0]*Chord,Row?Span:-Span,Spot[1]);
    },[&](int,int K)->FPaint{return K<3?Upper:K==3?Plate:Lower;});
    for(double Side:{-1.,1.})Shell.Block(At+V(-.04*Chord,Side*Span,2.),V(.58*Chord,1.,7.5),.9,Plate,Tone(Plate,1.2));
}

// The stripes of the livery, from the crown of a bonnet out. Plain is the coat they lie
// on and Other the car's second colour.
static FPaint Stripe(const FLivery& Car,double Line,const FPaint& Plain,const FPaint& Other)
{
    switch(Car.Hood[Line>1.975?0:Line>1.95?1:Line>1.92?2:3])
    {
    case 1:return Glaze(Car.Deep,Plain.Rough);
    case 2:return Other;
    case 3:return Glaze(Car.Accent,Plain.Rough);
    case 4:return Glaze(Car.Ink,Plain.Rough);
    default:return Plain;
    }
}

// Evening light and road dust, as on the buggy, with the shade of a cabin of any size.
static void Patina(FReefMesh& M,int From,const FLivery& Car,int Seats,double Half)
{
    const double Back=NightCabin::Station(Seats,Seats-1).X-62.5,Ahead=NightCabin::Station(Seats,0).X+96.;
    for(int J=From;J<M.P.Num();++J)
    {
        C& Coat=M.Colors[J];
        const float Glow=Coat.A;
        if(Glow>.12f)continue;
        const V At=M.P[J];
        const double Sky=M.N[J].Z;
        double Light=.95+(Sky<0.?.3:.07)*Sky;
        if(FMath::Abs(At.Y)<Half && At.X>Back && At.X<Ahead)Light*=FMath::Lerp(.62,1.,FMath::SmoothStep(38.,84.,At.Z));
        const double Road=(1.-FMath::SmoothStep(26.,62.,At.Z))*(.3+.14*sin(At.X*.11+At.Y*.07));
        Coat=FMath::Lerp(Coat*float(Light),Car.Dust.Color,float(Road));
        Coat.A=Glow;
    }
}

// The lines every body is cut along: keel, chine, flank and belt, then the shoulder and
// four narrow stripes beside the crown.
constexpr double Girths[]={0,.2,.36,.5,.62,.76,.89,1,1.1,1.25,1.4,1.5,1.62,1.75,1.885,1.92,1.95,1.975,2};

// ---------------------------------------------------------------------------------------
// The sprint car. A tapered bonnet, an open cockpit and a tail tank between four open
// wheels, with a nose wing, a low tail wing and side pipes that run the length of the
// car. The tank is as broad as the buggy's back guards, so the stays of the roll hoop
// come to rest on its shoulders, and its top keeps under the padded crossbar.
constexpr FMould Midget[]={
    {-177,6,86,93,99,2,2,0},{-171,22,74,93,107,2.2,2.2,0},{-158,37,64,93.5,112,2.4,2.3,0},{-140,48,57,94,113.5,2.6,2.4,0},
    {-122,51.2,54,94,113,2.8,2.5,0},{-98,51.5,44,93,111,3,2.6,0},{-76,51,33,91,107,3.2,2.8,0},{-60,50,30,89,103,3.4,3,0},
    {-42,50,29,80,80,3.6,3,0},{-18,50,29,76.5,76.5,3.6,3,0},{8,49.5,29,75,75,3.6,3,0},{34,48.5,29,77,77,3.6,3,0},
    {56,47,29.5,82,82,5,3,0},{74,45.5,30,89,111,5,2.6,0},{94,43,31,88.5,108,5,2.6,0},{114,37,45,87,102,4,2.6,0},
    {136,31,50,84,95,3,2.6,0},{154,25,53,80,88,2.6,2.5,0},{166,20,56,76,82,2.4,2.4,0}};

static void Sprinter(FReefMesh& M,int Livery,const FLivery& Car)
{
    const FPaint Base=Glaze(Car.Second,.24f),Flame=Glaze(Car.Body,.24f),Trim=Glaze(Car.Accent,.26f),Cast=Tone(Steel,.55);
    const FPattern Cut{MakeArrayView(Midget),MakeArrayView(Girths),7.,13.,TArrayView<const FWell>()};
    FShell Shell;
    Coach(Shell,Cut,[&](double Rib,double Line)->FPaint
    {
        if(Line<.5)return Under;
        if(Line>1.885 && (Rib<7. || Rib>13.))return Stripe(Car,Line,Flame,Base);
        return Rib>16. || Rib<2.?Flame:Base;
    },Flame,Coal);
    Mirror(Shell);
    // A leather strap holds the bonnet down.
    Shell.Strap(Girdle(Cut,15,V(0,0,0)),V(1,0,0),1.7,.9,Car.Cloth,true);
    Shell.Pour(M);

    // A spear along each flank, pinstriped, and the badge on the tank.
    const FMark Paint=Here(M);
    const FEasel Flank{V(0,0,0),V(1,0,0),V(0,0,1)};
    const auto Sign=[&](const FPoly& Shape,const FPaint& Dye,double Lift){Shell.Print(M,Flank,Shape,Dye,Lift);};
    Sign({V2(-52,58),V2(60,52),V2(150,62),V2(160,68),V2(150,74),V2(60,71),V2(-52,64)},Flame,.2);
    Stroke(Sign,{V2(-50,67.5),V2(10,71.8),V2(70,75.5),V2(150,77.5)},.8,Trim,.25);
    Roundel(Livery,Car,Sign,V2(-108,79),13.,.45);
    Reflect(M,Paint);

    FShell Tub;
    Cabin(Tub,Cut,7,37.5,true,Tone(Base,.8),Satin);
    Tub.Pour(M);
    Coaming(M,Cut,2.5,Car.Cloth);
    Cockpit(M,Car);

    // The radiator breathes through a dark mouth behind three bright bars.
    Bar(M,Girdle(Cut,18,V(.6,0,0)),1.5,Chrome,6,true);
    constexpr double Slats[][2]={{62,17},{69,19},{76,19.5}};
    for(const double* Slat:Slats)Strut(M,{V(166.8,-Slat[1],Slat[0]),V(166.8,Slat[1],Slat[0])},.9,Chrome,5);
    // The buggy's own filler stands on the tank.
    Spin(M,V(-96,0,110.4),V(0,0,1),{{0.,5.4,12,Brass},{2.3,5.4,12,Gilt},{2.95,3.65,12,Gilt},{4.1,3.2,12,Brass},{4.35,0.,1,Brass}},FFinish{.2});

    FShell Part;
    const FMark Right=Here(M);
    Spindle(M,Part,NightCabin::Axle(1,1),true);
    Spindle(M,Part,NightCabin::Axle(1,3),false);
    // Hairpin radius rods and a damper locate the front axle. All of them keep inside the
    // sweep of a steered tyre.
    for(double High:{36.,44.})Strut(M,{V(122,58,High),V(46,43,42)},1.3,Chrome,5);
    Strut(M,{V(122,52,42),V(128,29,72)},1.7,Trim,6);
    // Behind, a rod, a coil-over, and a brake disc inboard on the axle with its caliper.
    Strut(M,{V(-122,50,42),V(-56,44,40)},1.6,Chrome,5);
    Bar(M,{V(-124,60,43),V(-112,50,90)},2.2,Steel,8);
    Coil(M,V(-123,59.2,47),V(-114,51.6,82),5.,4.,.95,Trim,36);
    Spin(M,V(-122,24,40),V(0,1,0),{{0.,0.,1,Cast},{0.,11.5,16,Glaze(Steel,.16f,.8f)},{1.6,11.5,16,Glaze(Steel,.16f,.8f)},{1.6,0.,1,Cast}});
    Part.Block(V(-131,24.8,46),V(4.2,3.4,4.6),1.,Signal,Tone(Signal,1.25));
    // Three headers a side gather into one long pipe. It dips under the back axle and
    // comes up beside the tail.
    for(double X:{96.,106.,116.})Strut(M,Flow({V(X,27,72),V(X-5.,42,63),V(84,47,54)},2),2.,Steel,6);
    M.Globe(V(84,47,54),V(4.2),Steel,8);
    Tailpipe(M,Flow({V(84,47,54),V(66,55,47),V(40,57,44),V(-56,57,44),V(-96,55,37),V(-122,54,31),V(-150,48,34),V(-172,41,50)},2),V(-183.4,38,67.7),3.);
    // Lamps for the road home: two on stalks beside the nose, two sunk in the tail.
    Strut(M,{V(146,24,80),V(151,33,79.5)},1.6,Chrome,6);
    Headlamp(M,V(158,36,79),V(1,.04,-.03).GetSafeNormal(),8.5,Flame,Chrome);
    Beacon(M,V(-168,14,93),V(-1,.18,0),5.,7.,16,Flame,Ruby,Tone(Ruby,1.5),true);
    for(double X:{138.,-156.})Strut(M,{V(X,X>0.?13.:20.,X>0.?88.:106.),V(X+1.,X>0.?13.:20.,X>0.?110.5:126.)},1.5,Chrome,6);
    Part.Pour(M);
    Reflect(M,Right);

    // Both axles are plain tubes. The back one carries a quick-change housing with a
    // painted cover toward the car behind.
    Strut(M,{V(122,-70,40),V(122,70,40)},2.6,Chrome,8);
    Strut(M,{V(113,-61,40),V(113,61,40)},1.1,Steel,5);
    Strut(M,{V(-122,-70,40),V(-122,70,40)},3.,Steel,8);
    Spin(M,V(-108,0,40),V(-1,0,0),{{0.,0.,1,Cast},{0.,8.,12,Cast},{6.,12.5,12,Cast},{20.,12.5,12,Cast},{23.,10.5,12,Trim},{26.5,6.,12,Trim},
        {27.,0.,1,Tone(Trim,1.2)}},FFinish{.5});
    // The drag link runs down the left flank to a steering arm.
    Strut(M,{V(66,-45,80),V(114,-62,52)},1.2,Chrome,5,1.,3);
    Strut(M,{V(114,-62,52),V(121,-69,47)},1.5,Iron,5,1.,1);
    // Nerf bars: one off the nose, and one off the back axle that guards the tank.
    Strut(M,Bent({V(150,-14,56),V(181,-17,58),V(181,17,58),V(150,14,56)},7.,3,true),1.9,Chrome,7);
    Strut(M,Bent({V(-122,-30,40),V(-160,-30,47),V(-187,-26,63),V(-187,26,63),V(-160,30,47),V(-122,30,40)},8.,3,true),2.2,Chrome,7);
    FShell Wing;
    Aerofoil(Wing,V(140,0,108),48.,30.,Flame,Tone(Flame,.6),Base);
    Aerofoil(Wing,V(-158,0,124),42.,26.,Flame,Tone(Flame,.6),Base);
    Wing.Pour(M);
}

// ---------------------------------------------------------------------------------------
// The roadster. One low envelope body, waisted at the doors and swelling over all four
// wheels, with crested wings that stand above the bonnet, an oval mouth, a bright
// screen frame and twin fairings behind the seats. Deep lacquer and plating.
constexpr FMould Cabrio[]={
    {-184,90,68,80,89,3,3,0},{-179,126,60,81,93,3.4,3.2,1},{-167,158,47,85,97,4.5,3.4,4},{-148,174,36,90,98,5.5,3.6,7},
    {-122,177,31,92,98,6,3.6,8},{-98,174,30,91,98,5.5,3.6,7},{-78,160,29,88,98.5,5,3.8,4},{-60,145,28,85,99,4.5,4,1},
    {-42,139,28,80,80,4.5,4,0},{-18,137.5,28,77,77,4.5,4,0},{8,137,28,76,76,4.5,4,0},{34,137.5,28,77.5,77.5,4.5,4,0},
    {56,139,28,82,82,4.5,4,0},{74,142,28,88,113,4.5,4.2,0},{90,152,29,90,107,5,4,3},{106,170,30,91.5,101,5.5,3.8,6},
    {122,177,31,92,98,6,3.6,8},{140,175,33,90,96.5,5.5,3.6,7},{158,166,37,86,93,4.5,3.4,5},{171,150,43,80,88,4,3.2,3},
    {179,124,50,74,82,3.4,3,1},{184,88,56,68,76,3,3,0}};
constexpr FWell Arches[]={{122,52.5,126},{-122,52.5,126}};

static void Roadster(FReefMesh& M,int Livery,const FLivery& Car)
{
    const FPaint Lacquer=Glaze(Car.Body,.16f,.1f),Cove=Glaze(Car.Second,.2f),Hide=Tone(Car.Cloth,.8),Dial(0xfff1d6,.4f,0.f,.45f);
    const FPattern Cut{MakeArrayView(Cabrio),MakeArrayView(Girths),7.,13.,MakeArrayView(Arches)};
    const V Guest=NightCabin::Station(2,1);
    FShell Shell;
    Coach(Shell,Cut,[&](double Rib,double Line)->FPaint
    {
        if(Line<.36)return Under;
        if(Line<.5)return Tone(Lacquer,.55);
        if(Line>1.885 && (Rib<7. || Rib>13.))return Stripe(Car,Line,Lacquer,Cove);
        return Lacquer;
    },Lacquer,Coal);
    for(double Axle:{122.,-122.})Housing(Shell,Axle,126.,178.5,3.4,Chrome);
    // A fairing runs back from each seat and sinks into the tail. It keeps below the
    // shoulders, with a padded face toward the seat.
    const auto Hump=[](int Row,int K)
    {
        const V2 Turn=Polar(30.*K,1.);
        return V(-63.-17.5*Row,78.+Turn.X*22.*FMath::Sqrt(1.-FMath::Square(Row/5.2)),97.+Turn.Y*(11.-1.8*Row));
    };
    Shell.Sheet(5,6,{V(-100,78,90)},Hump,[&](int,int)->FPaint{return Lacquer;});
    for(int J=0;J<6;++J)Shell.Skin(V(-80,78,100),V(-63,78,97),Hump(0,J),Hump(0,J+1),Hump(0,J+1),Car.Cloth);
    Mirror(Shell);
    Shell.Pour(M);

    // The cove in the second colour, three gills, the door shuts and the badge.
    const FMark Paint=Here(M);
    const FEasel Flank{V(0,0,0),V(1,0,0),V(0,0,1)};
    const auto Sign=[&](const FPoly& Shape,const FPaint& Dye,double Lift){Shell.Print(M,Flank,Shape,Dye,Lift);};
    Sign({V2(-48,44),V2(40,42),V2(66,50),V2(66,66),V2(40,71),V2(-48,58)},Cove,.2);
    Stroke(Sign,{V2(-50,59),V2(-4,65.5),V2(40,72),V2(68,67)},.7,Chrome,.3);
    for(double X:{50.,55.,60.})Sign({V2(X,52),V2(X+2.,52),V2(X+5.,64),V2(X+3.,64)},Coal,.35);
    for(double X:{-41.,57.})Sign({V2(X,36),V2(X+.8,36),V2(X+.8,79),V2(X,79)},Car.Ink,.4);
    Roundel(Livery,Car,Sign,V2(6,56.5),11.,.5);
    Reflect(M,Paint);

    FShell Tub,Trim;
    Cabin(Tub,Cut,7,110.5,true,Hide,Lacquer);
    Tub.Pour(M);
    Coaming(M,Cut,2.5,Car.Cloth);
    FReefMesh Wheelhouse;
    Cockpit(Wheelhouse,Car);
    Fit(M,Wheelhouse,FQuat::Identity,NightCabin::Station(2,0),V::OneVector);
    // A broad tunnel parts the seats. It carries a padded rest, a wireless set between
    // two bright rails, and three small dials on the dash above it.
    Trim.Block(V(14,0,51),V(76,29,11.5),3.,Hide,Tone(Hide,1.15));
    Trim.Block(V(-30,0,66),V(22,13,4.2),2.,Car.Cloth,Car.Welt);
    Keycap(Trim,V(50,0,62.5),V(0,0,1),V(1,0,0),V2(9,6),-.3,1.2,.5,Coal);
    const V Face(-.966,0,.258);
    for(double Y:{-11.,0.,11.})
    {
        Spin(M,V(70,Y,104),Face,{{-.1,4.,14,Chrome},{1.3,3.36,14,Dial},{1.3,0.,1,Dial}},FFinish{.3});
        if(Y!=0.)Spin(M,V(50.+.4*Y,.55*Y,63.4),V(0,0,1),{{0.,1.6,8,Chrome},{1.6,1.3,8,Chrome},{1.8,0.,1,Chrome}});
        if(Y!=0.)Bar(M,{V(-6,2.2*Y,63.2),V(64,2.2*Y,63.2)},.9,Chrome,5);
    }
    // The passenger has a yoke off the dash, a glove box and boards underfoot.
    Yoke(M,Car,Guest,Guest+V(70,0,106),Chrome);
    Keycap(Trim,Guest+V(70,0,104),Face,V(.258,0,.966),V2(13,4.5),-.2,.9,.4,Tone(Lacquer,1.12));
    for(int J=-2;J<=2;++J)M.Box(Guest+V(32.,J*10.,40.7),V(25.,4.65,.9),J%2?Teak:Plank);
    Trim.Pour(M);

    FShell Part;
    const FMark Right=Here(M);
    for(int Corner:{1,3})
    {
        const V Axle=NightCabin::Axle(2,Corner);
        Spindle(M,Part,Axle,Corner==1);
        Strut(M,{Axle-V(0,50,0),Axle-V(0,18,0)},2.2,Iron,6);
    }
    // Headlamps lie back in the noses of the wings, with a small amber lamp under each.
    // Behind, two round lamps a side are sunk in the tail panel.
    Headlamp(M,V(171.5,140,82),V(.94,.33,-.05).GetSafeNormal(),11.,Lacquer,Chrome);
    Beacon(M,V(174.5,118,67),V(1,.28,0),4.2,5.,16,Chrome,Amber,Tone(Amber,1.4));
    Beacon(M,V(-178,50,80),V(-1,0,0),6.,7.,18,Chrome,Ruby,Tone(Ruby,1.5),true);
    Beacon(M,V(-178,70,80),V(-1,.06,0),6.,7.,18,Chrome,Amber,Tone(Amber,1.4),true);
    Tailpipe(M,Flow({V(-150,100,44),V(-168,108,50)},2),V(-183.4,111,67.7),2.8);
    // A mirror on the door, a pull inside it, and the irons that carry both bumpers.
    Tube(M,{V(62,136,84),V(63,140,92),V(64,146,100)},[](int J){return J?1.05:2.3;},V(1,0,0),6,Chrome);
    Spin(M,V(67.4,147.5,102.5),V(-1,-.16,.05),{{0.,0.,1,Lacquer},{1.,4.4,8,Lacquer},{4.1,6.4,16,Chrome},{4.9,5.5,16,Pane},{4.9,0.,1,Pane}},FFinish{.1});
    Strut(M,Bent({V(-12,129,66),V(-10,125,66),V(20,125,66),V(22,129,66)},1.5,1),1.1,Chrome,5);
    Strut(M,{V(188,40,53.4),V(174,40,57)},1.6,Chrome,5);
    Strut(M,{V(-188.2,44,62.6),V(-174,44,62)},1.6,Chrome,5);
    Part.Pour(M);
    Reflect(M,Right);

    // The mouth is edged in bright metal and barred like an egg crate, with the badge in
    // the middle of it. The tail panel has the same edge and badge.
    Bar(M,Girdle(Cut,21,V(.5,0,0)),1.6,Chrome,6,true);
    Bar(M,Girdle(Cut,0,V(-.4,0,0)),1.3,Chrome,6,true);
    for(double High:{62.,68.,73.})Bar(M,{V(184.9,-83,High),V(184.9,83,High)},.8,Chrome,5);
    for(int J=-3;J<=3;++J)Bar(M,{V(184.9,22.*J,58.8),V(184.9,22.*J,74.)},.8,Chrome,5);
    Plaque(M,Livery,Car,V(185.2,0,66),1.,7.6,Chrome);
    Plaque(M,Livery,Car,V(-184.2,0,79.5),-1.,7.6,Chrome);
    // Both bumpers are one bright blade that tapers to a point at either end.
    for(double End:{1.,-1.})
    {
        const double Reach=End>0.?189.:-189.5,Span=End>0.?118.:92.,High=End>0.?53.:62.5;
        const FRun Blade2=Flow({V(Reach-End*13.,-Span,High+3.5),V(Reach-End*5.,-.75*Span,High+1.5),V(Reach-End,-.4*Span,High+.2),V(Reach,0,High),
            V(Reach-End,.4*Span,High+.2),V(Reach-End*5.,.75*Span,High+1.5),V(Reach-End*13.,Span,High+3.5)},3);
        Tube(M,Blade2,[&](int J){const int Near=FMath::Min(J,Blade2.Num()-1-J);return Near==0?0.:Near==1?2.2:3.1;},V(0,0,1),10,Chrome);
    }
    // The screen is a bright frame with a middle post. It stands clear ahead of the wheel
    // rim, and nothing spans the cabin above it.
    Bar(M,Bent({V(76,-136,96),V(64,-128,138),V(64,128,138),V(76,136,96)},16.,4,true),1.7,Chrome,7);
    Bar(M,{V(76.5,0,111),V(64,0,138)},1.3,Chrome,6);
    // A luggage rack rides on the tail between the fairings.
    for(double Y:{-30.,-10.,10.,30.})Strut(M,Bent({V(-82,Y,95),V(-84,Y,104),V(-152,Y,104),V(-154,Y,94)},3.,2),1.,Chrome,5);
    for(double X:{-92.,-146.})Bar(M,{V(X,-30,104),V(X,30,104)},1.,Chrome,5);
}

// ---------------------------------------------------------------------------------------
// The expedition pickup. A slab-sided double cabin with scooped door tops and a short
// bed over the back axle, a stub bonnet between flat separate wings, running boards,
// a bull bar with a winch, a snorkel, and the spare standing in the bed. Satin paint
// over dark cladding. Nothing spans the cabin above the grab bar behind the front row.
constexpr FMould Hauler[]={
    {-284,129,70,112,112,10,4,0},{-262,130,58,112,112,10,4,0},{-225,131,38,112,112,10,4,0},{-190,132,33,113,113,10,4,0},
    {-170,133,32,111,111,10,4,0},{-124,133,31,104,104,10,4,0},{-84,133,31,108,108,10,4,0},{-58,133,31,111,111,10,4,0},
    {-20,133,31,106,106,10,4,0},{40,133,31,102,102,10,4,0},{99,133,31,96,96,10,4,0},{140,133,31,101,101,10,4,0},
    {173,133,31,112,124,10,7,0},{193,127,35,111,122,9,7,0},{222,113,46,110,120,8,7,0},{250,108,52,108,117,8,7,0},
    {268,104,56,106,114,8,6,0}};
constexpr double Slab[]={0,.3,.5,.6,.74,.84,.88,.93,1,1.1,1.25,1.4,1.5,1.62,1.75,1.885,1.92,1.95,1.975,2};
// A wing about its own axle, and the lines its outer half is cut along.
constexpr FMould Fender[]={
    {-61,160,34,88,95,8,5,0},{-56,172,34,90,98.5,8,5,0},{-40,177,34,92,100,8,5,0},{0,177,34,92,100,8,5,0},
    {40,177,34,92,100,8,5,0},{56,172,34,90,98.5,8,5,0},{61,160,34,88,95,8,5,0}};
constexpr double Wings[]={.55,.66,.78,.9,1,1.1,1.25,1.4,1.5,1.6,1.68};

static void Fenders(FShell& Shell,double Axle,const FPaint& Dye,const FPaint& Cap)
{
    constexpr int Rows=12,Cols=UE_ARRAY_COUNT(Wings)-1;
    const FWell Well{Axle,52.5,0.};
    const auto Spot=[&](int Row,int K)
    {
        V At=Mould(MakeArrayView(Fender),.5*Row,Wings[K]);
        At.X+=Axle;
        return At;
    };
    Drape(Shell,Rows,Cols,V(Axle,120,60),MakeArrayView(&Well,1),Spot,[&](int,int)->FPaint{return Dye;});
    for(int End:{0,Rows})
        for(int J=0;J<Cols;++J)
            Shell.Skin(V(Axle,138,70),V(Spot(End,0).X,138,60),Spot(End,J),Spot(End,J+1),Spot(End,J+1),Cap);
    Housing(Shell,Axle,126.,178.5,7.,Coal);
}

static void Pickup(FReefMesh& M,int Livery,const FLivery& Car)
{
    const FPaint Coat=Glaze(Car.Deep,.5f,.06f),Band=Glaze(Car.Accent,.45f),Pale=Glaze(Car.Second,.5f),Hide=Tone(Car.Cloth,.8);
    const FPaint Cast=Tone(Steel,.55),Rope=Tone(Car.Welt,.92),Liner=Tone(Coat,.7);
    const FPattern Cut{MakeArrayView(Hauler),MakeArrayView(Slab),0.,12.,TArrayView<const FWell>()};
    FShell Shell;
    Coach(Shell,Cut,[&](double Rib,double Line)->FPaint
    {
        if(Line<.3)return Under;
        if(Line<.6)return Coal;
        if(Line>.84 && Line<.88)return Band;
        if(Line>.88 && Line<.93)return Pale;
        if(Line>1.885 && Rib>12.)return Stripe(Car,Line,Coat,Pale);
        return Coat;
    },Coat,Coal);
    for(double Axle:{221.,-225.})Fenders(Shell,Axle,Coat,Liner);
    Mirror(Shell);
    Shell.Pour(M);

    // Door shuts and the badge on the front door.
    const FMark Paint=Here(M);
    const FEasel Flank{V(0,0,0),V(1,0,0),V(0,0,1)};
    const auto Sign=[&](const FPoly& Shape,const FPaint& Dye,double Lift){Shell.Print(M,Flank,Shape,Dye,Lift);};
    for(double X:{148.,44.,-60.,-156.})Sign({V2(X,36),V2(X+.9,36),V2(X+.9,108),V2(X,108)},Car.Ink,.4);
    Roundel(Livery,Car,Sign,V2(96,58),13.,.5);
    Reflect(M,Paint);

    FShell Tub,Trim,Bed;
    Cabin(Tub,Cut,3,110.5,false,Hide,Tone(Coat,.8));
    Tub.Pour(M);
    Coaming(M,Cut,2.2,Coal);
    FReefMesh Wheelhouse,Cargo;
    Cockpit(Wheelhouse,Car);
    Fit(M,Wheelhouse,FQuat::Identity,NightCabin::Station(4,0),V::OneVector);
    // A bulkhead shuts the cabin off from the bed. The back row sits on a step, and a
    // spine runs down the middle with a padded locker, a chest in straps and the set.
    Trim.Block(V(-188,0,85),V(2.4,129,33),1.2,Coat,Tone(Coat,1.15));
    Trim.Block(V(-127,0,47),V(63,110.5,7),.8,Under,Under);
    Trim.Block(V(52,0,50),V(121,26,10.5),3.,Coal,Tone(Coal,1.6));
    Trim.Block(V(88,0,66),V(26,20,6),2.,Car.Cloth,Car.Welt);
    Trim.Block(V(-10,0,70),V(30,24,10),2.4,Plank,Tone(Teak,1.16));
    for(double Y:{-12.,12.})Trim.Block(V(-10,Y,70.3),V(30.6,2.,10.6),.4,Car.Cloth,Car.Welt);
    Keycap(Trim,V(169.1,0,104),V(-.966,0,.258),V(.258,0,.966),V2(13,5),-.2,1.6,.5,Coal);
    for(double Side:{-1.,1.})
    {
        Spin(M,V(168.7,8.*Side,104),V(-.966,0,.258),{{0.,1.7,8,Chrome},{3.2,1.4,8,Chrome},{3.4,0.,1,Chrome}});
        Tube(M,{V(120,6.*Side,60),V(116,6.5*Side,78),V(112,7.*Side,92)},[](int J){return 1.1-.12*J;},V(0,1,0),6,Steel);
        M.Globe(V(112,7.*Side,93.5),V(2.6),Side>0.?Signal:Coal,8);
    }
    // The tailgate is pressed in two panels round the badge, with a brake strip on its top.
    for(double Y:{-62.,62.})Keycap(Trim,V(-284,Y,93),V(-1,0,0),V(0,0,1),V2(36,7),-.3,1.,.6,Tone(Coat,1.12));
    Keycap(Trim,V(-284,0,108),V(-1,0,0),V(0,0,1),V2(24,1.5),-.3,1.,.4,Ruby);
    Plaque(M,Livery,Car,V(-284.2,0,93),-1.,11.,Satin);
    Trim.Block(V(285,0,52),V(5.5,146,6.5),1.8,Coal,Tone(Coal,1.5));
    Trim.Block(V(-288,0,52),V(4.5,132,6.),1.6,Coal,Tone(Coal,1.5));
    Trim.Pour(M);
    // The inside of the bed.
    Bed.Skin(V(-236,0,0),V(-282,0,72),V(-282,126,72),V(-190,126,72),V(-190,0,72),Under);
    Bed.Skin(V(-236,300,90),V(-282,126,72),V(-190,126,72),V(-190,126,111.6),V(-282,126,111.6),Liner);
    Bed.Skin(V(-400,0,90),V(-282,0,72),V(-282,126,72),V(-282,126,111.6),V(-282,0,111.6),Liner);
    Mirror(Bed);
    Bed.Pour(M);

    FShell Part;
    const FMark Right=Here(M);
    for(int Corner:{1,3})
    {
        const V Axle=NightCabin::Axle(4,Corner);
        Spindle(M,Part,Axle,Corner==1);
        Bar(M,{Axle+V(-2,-32,0),Axle+V(-7,-41,52)},2.2,Steel,8);
        Coil(M,Axle+V(-2.4,-33,4),Axle+V(-6.4,-40,46),5.,4.,.95,Band,28);
    }
    // Headlamps in the grille, a spot lamp on the bar, an amber lamp on the wing, and a
    // stack of three beside the tailgate: brake, turn and reverse.
    Headlamp(M,V(266.5,80,88),V(1,0,0),11.,Coal,Chrome);
    Headlamp(M,V(289,30,128.5),V(1,0,0),8.,Coal,Chrome);
    Keycap(Part,V(282,150,80),V(1,0,0),V(0,0,1),V2(6,3.2),-.4,1.2,.5,Amber);
    Keycap(Part,V(-284,116,101),V(-1,0,0),V(0,0,1),V2(7,4.6),-.4,1.5,.6,Ruby);
    Keycap(Part,V(-284,116,90.4),V(-1,0,0),V(0,0,1),V2(7,4.6),-.4,1.5,.6,Amber);
    Keycap(Part,V(-284,116,79.8),V(-1,0,0),V(0,0,1),V2(7,4.6),-.4,1.5,.6,Lens);
    for(const V& Latch:{V(56,132.6,74),V(-146,132.6,80)})Keycap(Part,Latch,V(0,1,0),V(1,0,0),V2(1.4,5),-.6,1.6,.4,Chrome);
    Tailpipe(M,Flow({V(-246,104,56),V(-268,108,57)},2),V(-286.4,111,67.7),3.);
    // A running board with tread strips and a slider tube joins the wings.
    Part.Block(V(-2,150,44),V(161,22,2.4),1.,Coal,Tone(Coal,1.4));
    Bar(M,{V(-160,173,44),V(156,173,44)},3.,Satin,8);
    const FEasel Tread{V(-2,0,46.4),V(0,1,0),V(1,0,0)};
    for(double Y:{138.,154.})Stamp(M,Tread,{V2(Y,-156),V2(Y+8.,-156),V2(Y+8.,156),V2(Y,156)},Satin,.12);
    // A mud flap behind the back wheel, and a recovery ring on either bumper.
    Part.Strap({V(-285,160,56),V(-286.5,160,44),V(-289.5,160,30)},V(0,1,0),15.,1.,Rubber);
    for(double X:{291.,-293.})
    {
        FRun Ring;
        for(int J=0;J<8;++J)
        {
            const V2 Turn=Polar(45.*J,3.4);
            Ring.Add(V(X+Turn.X,100,49.+Turn.Y));
        }
        Bar(M,Ring,1.,Signal,4,true);
    }
    // A sand ladder hangs on the bed side over the wing, and a fuel can stands in the bed.
    const FPaint Ladder=Glaze(Car.Accent,.6f);
    Part.Block(V(-226,134.2,106.5),V(40,1.4,6.),.8,Ladder,Tone(Ladder,1.2));
    const FEasel Rung{V(-226,135.6,106.5),V(1,0,0),V(0,0,1)};
    for(int J=-3;J<=3;++J)Stamp(M,Rung,{V2(10.*J-3.2,0),V2(10.*J,2.6),V2(10.*J+3.2,0),V2(10.*J,-2.6)},Coal,.1);
    Part.Block(V(-203,70,88.5),V(7.5,13,16),2.2,Band,Tone(Band,1.18));
    const FEasel Can{V(-210.5,70,88.5),V(0,1,0),V(0,0,1)};
    for(double Side:{-1.,1.})
    {
        const V2 Way(.594*Side,.804),Wide(-.9*Way.Y,.9*Way.X);
        Stamp(M,Can,{Way*-13.5-Wide,Way*-13.5+Wide,Way*13.5+Wide,Way*13.5-Wide},Tone(Band,.66),Side>0.?.15:.05);
    }
    // A door mirror on an arm off the screen post.
    Strut(M,{V(173,125,140),V(177,150,142)},1.3,Coal,5);
    Part.Block(V(177.5,152,142),V(1.6,7.5,10.5),1.2,Coal,Tone(Coal,1.5));
    Stamp(M,FEasel{V(175.9,152,142),V(0,1,0),V(0,0,1)},{V2(-6,-9),V2(6,-9),V2(6,9),V2(-6,9)},Pane,.1);
    Part.Pour(M);
    Reflect(M,Right);

    // The grille: a satin surround, five bars and the badge between the headlamps.
    Bar(M,Girdle(Cut,16,V(.6,0,0)),2.,Satin,6,true);
    for(double High:{66.,74.,82.,90.,98.})Bar(M,{V(268.9,-62,High),V(268.9,62,High)},1.1,Satin,6);
    Plaque(M,Livery,Car,V(269.2,0,84),1.,9.,Satin);
    // A bull bar stands on the bumper and guards the winch. A skid plate slopes away
    // under the nose.
    Strut(M,Bent({V(287,-58,56),V(290,-54,118),V(290,54,118),V(287,58,56)},14.,4,true),3.,Satin,8);
    Strut(M,{V(288.6,-56,90),V(288.6,56,90)},2.2,Satin,6);
    Spin(M,V(284,-20,66),V(0,1,0),{{0.,0.,1,Iron},{0.,6.5,10,Iron},{6.,7.5,10,Steel},{7.,9.,10,Steel},{8.5,9.,10,Rope},{8.6,6.,10,Rope},
        {14.,7.,10,Rope},{20.,6.,10,Rope},{26.,7.,10,Rope},{31.4,6.,10,Steel},{31.5,9.,10,Steel},{33.,9.,10,Iron},{34.,7.5,10,Iron},
        {40.,6.5,10,Iron},{40.,0.,1,Iron}});
    M.Box(V(258,0,47),V(24,56,1.),Satin,FRotator(12,0,0).Quaternion());
    // Live axles under both ends, each with its housing off to one side.
    for(double X:{221.,-225.})
    {
        Strut(M,{V(X,-141,40),V(X,141,40)},3.,Iron,8);
        M.Globe(V(X,X>0.?-22.:18.,40),V(14,12.5,12.5),Cast,10);
    }
    Strut(M,{V(210,-134,40),V(210,134,40)},1.2,Steel,5);
    // The screen frame, and a snorkel up its right post.
    Bar(M,Bent({V(177,-127,108),V(168,-123,172),V(168,123,172),V(177,127,108)},12.,4,true),2.6,Coat,8);
    Strut(M,{V(177.3,0,121),V(168,0,172)},1.6,Coat,6);
    Bar(M,Bent({V(206,112,104),V(206,135,112),V(184,137,150),V(181,137,176)},8.,3),4.2,Coal,8);
    Spin(M,V(181,137,174),V(.25,0,1),{{0.,4.6,10,Coal},{3.,7.5,10,Coal},{9.,7.5,10,Satin},{11.5,5.,10,Coal},{12.,0.,1,Coal}});
    Strut(M,{V(172,124,150),V(183,137,151)},1.4,Satin,5);
    // The padded grab bar behind the front row carries the yokes of the back row.
    Bar(M,Bent({V(-58,-130,100),V(-58,-126,126),V(-58,126,126),V(-58,130,100)},10.,3,true),2.8,Satin,8);
    Spin(M,V(-58,-40,126),V(0,1,0),{{0.,2.4,10,Car.Welt},{2.,4.4,10,Car.Cloth},{78.,4.4,10,Car.Cloth},{80.,2.4,10,Car.Welt}},FFinish{.5});
    for(int Each=1;Each<4;++Each)
    {
        const V Place=NightCabin::Station(4,Each);
        Yoke(M,Car,Place,Each<2?Place+V(70,0,106):V(-58,Place.Y,126),Satin);
        for(int J=-2;J<=2;++J)M.Box(Place+V(32.,J*10.,40.7),V(25.,4.65,.9),J%2?Teak:Plank);
    }
    // The buggy's spare stands in the bed against the bulkhead, cover to the car behind,
    // with a bedroll in two belts along the tailgate.
    Spare(Cargo,Livery,Car);
    Fit(M,Cargo,FQuat::Identity,V(-80,0,4),V::OneVector);
    Spin(M,V(-264,-40,81),V(0,1,0),{{0.,0.,1,Rope},{0.,7.6,12,Rope},{1.2,8.5,12,Rope},{78.8,8.5,12,Rope},{80.,7.6,12,Rope},{80.,0.,1,Rope}});
    for(double Y:{-14.,22.})Spin(M,V(-264,Y,81),V(0,1,0),{{0.,8.,12,Car.Cloth},{.5,8.9,12,Car.Cloth},{4.5,8.9,12,Car.Cloth},{5.,8.,12,Car.Cloth}});
}
}

void SpecialBody(Reef::FReefMesh& Out,int Livery,int Seats)
{
    using namespace Showroom;
    const int Index=FMath::Clamp(Livery,0,7),From=Out.P.Num();
    const FLivery Car=Dress(Index);
    const auto Grow=[](auto& Data,int More){Data.Reserve(Data.Num()+More);};
    Grow(Out.P,26600);Grow(Out.N,26600);Grow(Out.Colors,26600);Grow(Out.UV,26600);Grow(Out.I,62400);
    // Any other count gets the single seat, as it does from Body.
    const int Crew=Seats==4 || Seats==2?Seats:1;
    if(Crew==4)Pickup(Out,Index,Car);
    else if(Crew==2)Roadster(Out,Index,Car);
    else Sprinter(Out,Index,Car);
    Patina(Out,From,Car,Crew,Crew==1?40.:128.);
}
}
