// Each strip folds over the actual front edge of every riser. Kit::Stairs
// uses one continuous ramp for feet and twelve horizontal tops for the eye.
// The strips stop short of both railings and share the flight's damage.
static void StairRunner(Kit& K,int Id,V Foot,V End,Ink Weave)
{
    const V Across=V::RightVector,Up=V::UpVector;
    const double S=Foot.X<End.X?1.:-1.;
    const V Advance=V(S,0.,0.),Tangent=(End-Foot).GetSafeNormal();
    const V Down=Tangent^(-S*Across);
    const V Axis=Across*S;    // Advance x Axis = world up
    const int Count=FMath::CeilToInt((End.Z-Foot.Z)/17.);
    const V StepDelta=(End-Foot)/double(Count);
    auto& Canvas=K.Art(Id);
    auto Fold=[&](V A,V B,double Start,double Finish,Ink P)
    {
        Canvas.Quad(K.At(A+Axis*Start),K.At(B+Axis*Start),K.At(B+Axis*Finish),K.At(A+Axis*Finish),P);
    };
    for(int I=0;I<Count;++I)
    {
        const V Crest=Foot+StepDelta*I-Advance*.66+Up*(StepDelta.Z+.55);
        const V Heel=Crest-Up*StepDelta.Z,Finish=Crest+Advance*FMath::Abs(StepDelta.X);
        Fold(Heel,Crest,-61.,61.,Weave);
        Fold(Crest,Finish,-61.,61.,Weave);
    }
    K.Small(Id,[&](Reef::FReefMesh& Mesh)
    {
        const Ink Riser(0x9a8670,.8f),Thread(0xe8b04a,.9f),Nose(0xe2b04e,.38f,.55f,.06f);
        const double Going=FMath::Abs(StepDelta.X),RiserH=StepDelta.Z;
        auto Span=[&](V A,V B,double Edge,double From,double To,Ink P)
        {
            Fold(A,B,Edge>0.?From:-To,Edge>0.?To:-From,P);
        };
        for(int I=0;I<Count;++I)
        {
            const V Crest=Foot+StepDelta*I-Advance*.89+Up*(StepDelta.Z+.8);
            const V Heel=Crest-Up*StepDelta.Z,Finish=Crest+Advance*Going;
            // Stone faces beside the carpet, just off the step.
            const V Lip=Foot+StepDelta*I-Advance*.6+Up*(RiserH+.36);
            const V Toe=Lip-Up*RiserH;
            for(double Edge:{-1.,1.})
            {
                // Woven border: two gold cords around a chain of lozenges.
                Span(Heel,Crest,Edge,46.,48.4,Thread);
                Span(Crest,Finish,Edge,46.,48.4,Thread);
                Span(Heel,Crest,Edge,55.6,58.,Thread);
                Span(Crest,Finish,Edge,55.6,58.,Thread);
                const FSkyFace Tread(K,Id,Crest+Axis*(52.*Edge),Axis,Advance,Up);
                Tread.Lozenge(0.,Going*.5,3.2,Going*.36,0.,Thread);
                const FSkyFace Fall(K,Id,Crest+Axis*(52.*Edge),Axis,Up,-Advance);
                Fall.Lozenge(0.,-RiserH*.5,3.2,RiserH*.4,0.,Thread);
                // Darker riser and a brass nosing folded over the edge.
                Span(Toe,Lip-Up*2.6,Edge,61.,134.,Riser);
                Span(Lip-Up*2.6,Lip,Edge,61.,134.,Nose);
                Span(Lip,Lip+Advance*5.5,Edge,61.,134.,Nose);
            }
            if(I%3==1)
            {
                // Chevron pointing up the flight.
                const FSkyFace Mark(K,Id,Crest,Axis,Up,-Advance);
                for(double Edge:{-1.,1.})
                    Mark.Quad(FVector2D(0.,-2.6),FVector2D(Edge*17.,-9.6),FVector2D(Edge*17.,-13.4),FVector2D(0.,-6.4),0.,Thread);
            }
        }

        // A coffer follows the underside of each run. A long stepped
        // channel of frosted light, with its spill painted into the
        // coffer, catches the eye on the way back down.
        const V Mid=(Foot+End)*.5+Down*18.7;
        const double L=V::Dist(Foot,End)*.5;
        const Ink Teal(0x175556,.46f,.27f),Pearl(0xffdf99,.46f,.12f,.47f);
        const auto Panel=[&](double U,double Width,double X,double Length,Ink Color,double Depth)
        {
            const V C=Mid+Tangent*X+Axis*U+Down*Depth;
            const V A=K.At(C-Tangent*Length),B=K.At(C+Tangent*Length);
            const V W=K.Turn().RotateVector(Axis*Width);
            Mesh.Quad(A-W,A+W,B+W,B-W,Color);
        };
        Panel(0.,121.,0.,L-18.,Teal,0.);
        for(double E:{-1.,1.})
        {
            Panel(E*115.,2.,0.,L-25.,Brass,.4);
            Panel(E*109.,.9,0.,L-29.,Saffron,.45);
            Panel(0.,117.,E*(L-25.),2.,Brass,.4);
        }
        const FSkyFace Under(K,Id,Mid,Axis,Tangent,Down);
        const Ink Spill(0x8c7a48,.46f,.27f,.3f),Amber(0xffc56a,.46f,.12f,.6f);
        using Pt=FVector2D;
        const double Reach=150.;
        const Pt In[4]={Pt(-30.,-Reach),Pt(30.,-Reach),Pt(30.,Reach),Pt(-30.,Reach)};
        const Pt Ex[4]={Pt(-96.,-Reach-62.),Pt(96.,-Reach-62.),Pt(96.,Reach+62.),Pt(-96.,Reach+62.)};
        for(int J=0;J<4;++J)Under.Quad4(In[J],In[(J+1)%4],Ex[(J+1)%4],Ex[J],.3,Spill,Spill,Teal,Teal);
        Under.Rect(-30.,-Reach,30.,Reach,.3,Spill);
        // Stepped brass housing.
        Under.Rect(-13.,-Reach-8.,13.,Reach+8.,.6,Brass);
        Under.Rect(-29.,-Reach+34.,29.,Reach-34.,.6,Brass);
        Under.Rect(-11.,-Reach-6.,11.,Reach+6.,.9,JadeDark);
        Under.Rect(-27.,-Reach+36.,27.,Reach-36.,.9,JadeDark);
        Under.Rect(-7.,-Reach,7.,Reach,1.2,Pearl);
        for(double E:{-1.,1.})
        {
            Under.Rect(E*13.,-Reach+44.,E*23.,Reach-44.,1.2,Amber);
            Under.Rect(E*40.,-Reach+50.,E*42.5,Reach-50.,.6,Brass);
            Under.Rect(E*48.,-Reach+90.,E*49.6,Reach-90.,.6,Brass);
        }
    });
}
