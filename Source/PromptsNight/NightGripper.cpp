#include "NightGripper.h"
#include "NightLinkTrace.h"
#include "Performer.h"
#include "NightCabin.h"
#include "Wardrobe.h"
#include "ReefGeometry.h"

void FNightGripper::Fit(const FNightRig& Rig)
{
    Pads[0]=Pads[1]=INDEX_NONE;
    if(!Rig.IsRay() && !Rig.SideMount())return;
    using P=FVector3f;
    const bool Snake=Rig.IsSerpent();
    const int Trunk=Snake?Rig.Bone("chest"):0;
    if(Trunk<0)return;
    const float Half=FMath::Clamp(Rig.Dimensions.Y*(Snake?.21f:.145f),8.f,20.f);
    const P Base=Rig.Rest[Trunk];
    // Keep away from the tips of articulated wings and tails. Score
    // vertices once and track the winning points through skinning.
    const float Reach=Snake?8.f:Rig.IsRay()?14.f:Rig.Dimensions.X*.352f;
    const float Lift=Snake?4.f:Rig.IsRay()?-18.f:-9.f;
    const P Goal=Base+P(Reach,0,Lift);
    float Best[2]={MAX_flt,MAX_flt};
    const auto& Points=Rig.Surface.Vertices;
    for(int I=0;I<Points.Num();++I)
    {
        const auto& V=Points[I];
        const P Delta=V.Bind-Goal;
        const int Side=Delta.Y>0.f?0:1;
        // An anchor visible from the outside must stay on its own
        // side of the midline, even with a strongly offset head.
        const float Width=FMath::Abs(Delta.Y);
        if(Width<.22f*Half)continue;
        const float Cost=FMath::Square(Delta.X)+FMath::Square(Delta.Z)+
            1.55f*FMath::Square(Width-Half)+FMath::Square(FMath::Min(0.f,Delta.X))*.45f;
        if(Cost<Best[Side]){Best[Side]=Cost;Pads[Side]=I;}
    }
}

FVector FNightGripper::Pad(const FNightRig& Rig,TConstArrayView<FTransform> Skeleton,int Side) const
{
    const auto& V=Rig.Surface.Vertices[Pads[Side]];
    FVector At(0.);
    for(int K=0;K<4;++K)if(V.Weight[K])
    {
        const int J=V.Joint[K];
        At+=Skeleton[J].TransformPositionNoScale(FVector(V.Bind-Rig.Rest[J]))*(V.Weight[K]/255.);
    }
    return At;
}

double FNightGripper::Weight(const FNightDrive& Driver)
{
    if(Driver.Seated)return 1.;
    const double T=Driver.Climb;
    return FMath::SmoothStep(.0,.157,T)*(1.-FMath::SmoothStep(.423,.652,T));
}

FNightGripper::FArm FNightGripper::Solve(const FNightDrive& D,int Side,FVector Attachment)
{
    using V=FVector;
    using namespace NightCabin;
    const double Sign=Side?-1.:1.;
    const bool Seat=D.Seated;
    const V Towards=V(D.Approach).GetSafeNormal2D(1.e-6,V::ForwardVector);
    const V Lateral=V::UpVector^Towards;
    FArm Arm;
    Arm.Root=Attachment;
    Arm.Amount=Weight(D);
    // The middle sewn grip is a chord, not a point on the ideal
    // circumference. Follow its centre and its tangent through the turn.
    const FQuat Angle=Turn(D.Wheel);
    const V Hand=Seat?Hub-Hip+V(0,0,88)+Angle.RotateVector((Wrap(Side,1)+Wrap(Side,2))*.5):
        V(D.Ledge)+Lateral*(Sign*26.);
    Arm.Forward=Seat?-Column:Towards;
    Arm.Right=Seat?Angle.RotateVector(V::RightVector):Lateral;
    Arm.Up=Arm.Forward^Arm.Right;
    const V Out=Lateral*Sign;
    const double W=Arm.Amount;
    const V Folded=Attachment+Out*6.5+Arm.Forward*2.3;
    Arm.Grip=FMath::Lerp(Folded,Hand,W);
    const V Heel=Seat?-Arm.Forward*6.+Arm.Right*Sign*3.:
        V::UpVector*5.-Towards*10.;
    Arm.Wrist=Arm.Grip+Heel*W;
    // Splitting the extension at an outboard hinge leaves the muzzle
    // line and the centre of the steering column open. Both links slide.
    const double Length=V::Distance(Arm.Root,Arm.Wrist);
    const double Bow=FMath::Clamp(.46*Length,12.,27.);
    Arm.Elbow=FMath::Lerp(Arm.Root,Arm.Wrist,.47)+Out*Bow*W+
        (Seat?V::UpVector*5.:V::UpVector*6.-Towards*12.)*W;
    return Arm;
}

namespace
{
    // Both arms are rebuilt every tick, so each part spends its triangles on
    // the outline and leaves out any end that a neighbour hides. An arm takes
    // 945 of them at the wheel and 778 on a ledge.
    void DrawLink(Reef::FReefMesh& Mesh,const FNightGripper::FArm& A,int Side,bool Seat)
    {
        using namespace Reef;
        const FPaint Ink(0x172336,.44,.47),Enamel(0x17858b,.31,.6),Light(0x61fbe4,.31,.17,1.2);
        const FPaint Brass(0xffb447,.28,.59),Steel(0xb9ccd7,.26,.71),Ivory(0xffedcf,.33,.32);
        // Rubbed edges and soft shade. They sit on cuts the shape needs anyway.
        const FPaint Worn(0x2b4463,.38,.5),Gilt(0xffd48a,.25,.6),Dusk(0x8ba2b2,.3,.68),Bone(0xe3c79e,.37,.28);
        const double Scale=FMath::Sqrt(A.Amount);
        const V F=A.Forward,R=A.Right,U=A.Up;
        const double Sign=Side?-1.:1.;
        const V Pivot=A.Elbow,Heel=A.Wrist,Hand=A.Grip;
        const V Axle=R*Sign;
        // Room for both arms, so the list of corners never grows in steps.
        if(Mesh.I.IsEmpty())Mesh.I.Reserve(5670);

        // One cut across a turned part: its place along the run, its share of
        // the girth, how far its normal leans towards the head, and its coat.
        // Past goes on from that place in girths. Collars are laid out by it,
        // so they keep their shape and their light while a rod slides.
        struct FCut{double Along,Out,Lean;FPaint Coat;double Past=0.;};
        // Turns a part in one welded skin. The cuts climb. One that does not
        // climb begins the next skin, for a crisp change of metal, and one
        // without girth is a tip. These fixed lists alone decide the faces, so
        // the topology holds from tick to tick however far the arm folds. A run
        // shorter than Full girths draws its collars closer to match, so no
        // cut overtakes the next.
        const auto Spin=[&Mesh](V Foot,V Run,double Girth,int Sides,std::initializer_list<FCut> Cuts,double Full=0.)
        {
            constexpr int Most=12;
            check(Sides<=Most);
            V Spoke[Most];
            const V Axis=Run.GetSafeNormal(1.e-8,V::UpVector);
            const double Rim=Full>0.?FMath::Min(Girth,Run.Size()/Full):Girth;
            const FQuat Lie=FQuat::FindBetweenNormals(V::UpVector,Axis);
            const V Across=Lie.GetAxisX(),Over=Lie.GetAxisY();
            for(int K=0;K<Sides;++K)
            {
                const double Angle=K*UE_DOUBLE_TWO_PI/Sides;
                Spoke[K]=Across*cos(Angle)+Over*sin(Angle);
            }
            const FCut* Under=nullptr;
            int Low=0;
            for(const FCut& Cut:Cuts)
            {
                const int High=Mesh.P.Num();
                const bool Tip=Cut.Out<=0.;
                const V Middle=Foot+Run*Cut.Along+Axis*(Cut.Past*Rim),Tilt=Axis*Cut.Lean;
                const double Flat=FMath::Sqrt(1.-Cut.Lean*Cut.Lean);
                for(int K=0;K<(Tip?1:Sides);++K)
                    Mesh.Vertex(Middle+Spoke[K]*(Girth*Cut.Out),Spoke[K]*Flat+Tilt,Cut.Coat);
                if(Under && (Cut.Along>Under->Along || (Cut.Along==Under->Along && Cut.Past>Under->Past)))
                {
                    const bool Shut=Under->Out<=0.;
                    for(int K=0;K<Sides;++K)
                    {
                        const int Next=(K+1)%Sides;
                        if(!Shut)Mesh.Tri(Low+K,Tip?High:High+Next,Low+Next);
                        if(!Tip)Mesh.Tri(Shut?Low:Low+K,High+K,High+Next);
                    }
                }
                Under=&Cut;
                Low=High;
            }
        };
        // An enamel sleeve with an inked band, a brass collar with a sloping
        // mouth, and the steel rod that slides in it. Only the plain lengths
        // between them stretch.
        const auto Link=[&](V Start,V End,double Gauge)
        {
            Spin(Start,End-Start,Scale*Gauge,8,{
                {0,1,0,Enamel},{.23,1,0,Enamel,-1.},
                {.23,1,-.35,Ink,-1.},{.23,1,.35,Ink,1.},
                {.23,1,0,Enamel,1.},{.65,1,0,Enamel,-1.},
                {.65,.97,-.62,Brass,-1.25},{.65,1.15,-.3,Brass,-1.02},{.65,1.12,.36,Gilt,.55},{.65,.62,.64,Brass,1.15},
                {.65,.66,0,Dusk,.95},{1,.66,0,Steel}},6.);
        };
        // A pivot: an inked drum with rounded shoulders, a brass cap that rolls
        // over from its foot to the eye, and a domed lens in that. The back of
        // the drum is flat, and needs no corner in the middle.
        const auto Joint=[&](V Point,double Radius,int Around)
        {
            const int Face=Mesh.P.Num();
            Spin(Point,Axle*(Radius*Scale),Radius*Scale,Around,{
                {-.66,.84,-.94,Worn},{-.5,1,-.32,Ink},{.34,1,.32,Worn},{.54,.76,.77,Ink},
                {.5,.8,.6,Brass},{.64,.69,.83,Gilt},{.71,.45,.96,Brass},
                {.69,.47,.42,Light},{.79,0,1,Light}});
            for(int K=2;K<Around;++K)Mesh.Tri(Face,Face+K-1,Face+K);
        };
        // The shoulder ball faces along the first link, which plugs its mouth.
        Spin(A.Root,(Pivot-A.Root).GetSafeNormal(1.e-8,Axle)*(4.6*Scale),5.*Scale,11,{
            {-1,0,-1,Brass},{-.643,.766,-.67,Brass},{-.02,1,-.02,Brass},{.574,.819,.6,Gilt},{.94,.342,.95,Brass}});
        Link(A.Root,Pivot,2.02);
        Link(Pivot,Heel,1.71);
        Joint(Pivot,3.57,12);
        Joint(Heel,2.91,11);
        if(Seat)
        {
            // Two retaining bands curl around the leather grip and thin out
            // towards round tips. Their bearing blocks remain clear of the
            // turning spokes. A band is open on the side that bears on the
            // leather. Both edges sink into that, out of sight, so all of the
            // section goes to the outside.
            constexpr int Steps=11,Cross=7;
            // From edge to edge over the crown: how far it stands from the
            // middle of the leather, how far along it, and the same of the way
            // it faces.
            static constexpr double Section[Cross][4]={
                {1.95,-.6,-.33,-.944},{3.23,-1.04,0.,-1.},{4.,-.735,.707,-.707},{4.31,0.,1.,0.},
                {4.,.735,.707,.707},{3.23,1.04,0.,1.},{1.95,.6,-.33,.944}};
            const FQuat Facing=FRotationMatrix::MakeFromXY(F,Axle).ToQuat();
            const V Wide=Facing.GetAxisZ();
            const auto Ray=[&](int Row)
            {
                const double Angle=FMath::Lerp(.27,5.64,double(Row)/Steps);
                return Facing.RotateVector(V(cos(Angle),sin(Angle),0.));
            };
            for(double S:{-1.,1.})
            {
                const V Band=Hand+U*(S*2.41*Scale);
                const int First=Mesh.P.Num();
                for(int Row=0;Row<=Steps;++Row)
                {
                    const V Out=Ray(Row);
                    const double Far=FMath::Abs(2.*Row/Steps-1.);
                    const FPaint Coat(FMath::Lerp(Bone.Color,Ivory.Color,float(Far)),Ivory.Rough,Ivory.Metal);
                    for(int K=0;K<Cross;++K)
                    {
                        const double* Cut=Section[K];
                        const V Normal=Out*Cut[2]+Wide*Cut[3];
                        const double Thin=K%(Cross-1)?.3*Far*Far:0.;
                        Mesh.Vertex(Band+(Out*Cut[0]+Wide*Cut[1]-Normal*Thin)*Scale,Normal,Coat);
                        if(!Row || K==Cross-1)continue;
                        const int Here=First+Row*Cross+K,Last=Here-Cross;
                        Mesh.Tri(Last,Here+1,Here);
                        Mesh.Tri(Last,Last+1,Here+1);
                    }
                }
                for(int End:{0,1})
                {
                    const int Rim=First+End*Steps*Cross,Tip=Mesh.P.Num();
                    const V Out=Ray(End*Steps),Ahead=(Out^Wide)*(End?-1.:1.);
                    Mesh.Vertex(Band+(Out*3.2+Ahead*.6)*Scale,Ahead,Ivory);
                    for(int K=0;K<Cross;++K)
                    {
                        const int Here=Rim+K,Next=Rim+(K+1)%Cross;
                        Mesh.Tri(End?Next:Here,Tip,End?Here:Next);
                    }
                }
                Spin(Heel,Band-F*(3.27*Scale)-Heel,1.53*Scale,6,{{0,1,.14,Ink},{1,.55,.14,Ink}});
                Spin(Band+F*(3.5*Scale),U*(1.12*Scale),.87*Scale,7,{
                    {-1.12,0,-1,Enamel},{-.7,1,-.35,Enamel},{.7,1,.35,Enamel},{1.12,0,1,Enamel}});
            }
        }
        else
        {
            const V Rail=Hand+(-4.*F+3.11*U)*Scale;
            // The palm leaves the wrist slim enough to keep the pivot's cap
            // clear, then swells and dives into a bar with a brass pin at
            // either end.
            Spin(Heel,Rail-Heel,2.3*Scale,8,{{.3,.6,-.3,Ink},{.66,.96,0,Worn},{1,.64,.4,Ink}});
            Spin(Rail,R*(5.8*Scale),1.66*Scale,8,{
                {-1.06,0,-1,Brass},{-.9,1,-.55,Gilt},
                {-.9,1,0,Enamel},{.9,1,0,Enamel},
                {.9,1,.55,Gilt},{1.06,0,1,Brass}});
            for(int I=-1;I<=1;++I)
            {
                const V Knuckle=Rail+R*(I*4.*Scale);
                const V Tip=Hand+(R*(I*4.)+F*(I?.42:1.3))*Scale;
                Spin(Knuckle,Tip+U*(2.05*Scale)-Knuckle,1.51*Scale,7,{
                    {0,.92,-.08,Bone},{.76,1,.14,Ivory},{.98,.69,.74,Ivory},{1.08,0,1,Ivory}});
                // A soft pad under the tip. It bears on the ledge with the whole
                // of its foot, draws in to the top, and its faces share their
                // corners, so the light rolls over the edges.
                const int Pad=Mesh.P.Num();
                for(int K=0;K<8;++K)
                {
                    const bool Top=K>3;
                    const double Ahead=K%4==0 || K%4==3?1.:-1.,Aside=K%4<2?1.:-1.,Share=Top?.76:1.;
                    const V Spot=F*(2.1*Ahead*Share)+R*(1.31*Aside*Share)+U*(Top?1.4:0.);
                    Mesh.Vertex(Tip+Spot*Scale,(F*Ahead+R*Aside+U*(Top?1.5:-.6)).GetSafeNormal(),Ink);
                }
                for(int K=0;K<4;++K)
                {
                    const int Next=(K+1)%4;
                    Mesh.Tri(Pad+K,Pad+4+Next,Pad+Next);
                    Mesh.Tri(Pad+K,Pad+4+K,Pad+4+Next);
                }
                for(int K:{1,2})
                {
                    Mesh.Tri(Pad,Pad+K,Pad+K+1);
                    Mesh.Tri(Pad+4,Pad+5+K,Pad+4+K);
                }
            }
        }
    }
}

#if !UE_BUILD_SHIPPING
FBox NightLinkTrace::Geometry(const FNightGripper::FArm& Arm,int Side)
{
    Reef::FReefMesh Link;
    DrawLink(Link,Arm,Side,true);
    FBox Span(ForceInit);
    for(const auto& Point:Link.P)Span+=Point;
    return Span;
}
#endif

void UPerformer::Grippers(const FNightDrive* Action)
{
    using namespace Reef;
    const auto& Fit=Rig->Harness.Gripper;
    const bool Active=Action && Fit.Fitted() && !Zones && FNightGripper::Weight(*Action)>.005;
    if(!Active)
    {
        if(Assist && Assist->IsVisible())Assist->SetVisibility(false);
        return;
    }
    FReefMesh Mesh;
    Mesh.P.Reserve(2440);Mesh.N.Reserve(2440);Mesh.UV.Reserve(2440);Mesh.Colors.Reserve(2440);
    for(int Side=0;Side<2;++Side)
        DrawLink(Mesh,FNightGripper::Solve(*Action,Side,Fit.Pad(*Rig,Space,Side)),Side,Action->Seated);
    const bool NewShape=Action->Seated!=WasDriving || !Assist || AssistCount!=Mesh.P.Num();
    if(!Assist)
    {
        Assist=Mesh.Render(this);
        if(FramingScope)FramePart(Assist);
    }
    else if(NewShape)Mesh.Section(Assist,0,TEXT("Enamel"));
    else Assist->UpdateMeshSection_LinearColor(0,Mesh.P,Mesh.N,Mesh.UV,Mesh.Colors,{},false);
    AssistCount=Mesh.P.Num();
    WasDriving=Action->Seated;
    if(!Assist->IsVisible())Assist->SetVisibility(true);
}
