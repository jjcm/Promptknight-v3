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
        for(int I=0;I<Count;++I)
        {
            const V Crest=Foot+StepDelta*I-Advance*.89+Up*(StepDelta.Z+.8);
            const V Heel=Crest-Up*StepDelta.Z,Finish=Crest+Advance*FMath::Abs(StepDelta.X);
            for(double Edge:{-1.,1.})
            {
                Fold(Heel,Crest,52.*Edge-1.9,52.*Edge+1.9,Saffron);
                Fold(Crest,Finish,52.*Edge-1.9,52.*Edge+1.9,Saffron);
                Fold(Crest,Finish,57.*Edge-.82,57.*Edge+.82,Cream);
                // On either side of the textile is a short brass grip.
                const V Tip=Crest+Advance*3.1-Up*.44;
                Fold(Tip,Tip+Advance*4.7,98.*Edge-35.,98.*Edge+35.,Brass);
            }
        }

        // A coffer follows the underside of each run. A frosted strip
        // and two fine brass lines catch the eye on the way back down.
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
            Panel(E*49.,1.6,0.,76.,Brass,.4);
            Panel(E*43.,1.,0.,62.,Brass,.4);
        }
        Panel(0.,31.,0.,80.,Brass,.55);
        Panel(0.,28.,0.,77.,JadeDark,.85);
        for(double E:{-1.,0.,1.})Panel(E*17.,6.,0.,E?47.:69.,Pearl,1.1);
    });
}
