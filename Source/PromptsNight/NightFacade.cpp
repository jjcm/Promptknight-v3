#include "NightFacade.h"
#include "NightIsland.h"
#include "NightStructure.h"

#include "DynamicMeshBuilder.h"
#include "Hash/CityHash.h"
#include "LocalVertexFactory.h"
#include "Materials/Material.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveUniformShaderParametersBuilder.h"
#include "RenderUtils.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "StaticMeshResources.h"

namespace NightFront
{
struct FSpan
{
    UMaterialInterface* Surface=nullptr;
    uint32 Slot=0,Begin=0,End=0;
    bool Fine=false;
};

// Collect consecutive, visible spans. No geometry is changed on impact.
// Removing a panel in the middle of a wall costs at most one extra draw.
// Restoring it joins the adjacent ranges again without rebuilding the mesh.
static void Collect(TConstArrayView<FSpan> Spans,uint32 Mask,TArray<FSpan>& Runs,bool SkipFine=false)
{
    Runs.Reset();
    for(const auto& Part:Spans)
    {
        if(!(Mask&Part.Slot) || (SkipFine && Part.Fine))continue;
        if(!Runs.IsEmpty() && Runs.Last().Surface==Part.Surface && Runs.Last().End==Part.Begin)
            Runs.Last().End=Part.End;
        else Runs.Add(Part);
    }
}

class FFacadeProxy final : public FPrimitiveSceneProxy
{
    FMaterialRelevance Relevance;
    FStaticMeshVertexBuffers Points;
    FDynamicMeshIndexBuffer32 Elements;
    FLocalVertexFactory Factory;
    TArray<FSpan> Segments,Visible,Skyline;
    uint32 DetailIndices=0;
    bool SharedPrimitive=false;
public:
    explicit FFacadeProxy(UNightFacade* Owner)
        : FPrimitiveSceneProxy(Owner),
          Relevance(Owner->GetMaterialRelevance(GetScene().GetShaderPlatform())),
          Factory(GetScene().GetFeatureLevel(),"NightFacade")
    {
        // Destruction edits the visible index spans, never the transform.
        // The local vertex factory can reuse the proxy's scene data across
        // passes. Keep a per-frame buffer for incompatible vertex factories.
        SharedPrimitive=Factory.SupportsGPUScene(GetScene().GetFeatureLevel()) &&
            !IsMobilePlatform(GetScene().GetShaderPlatform());
#if !UE_BUILD_SHIPPING
        static const bool PrivateBuffers=FParse::Param(FCommandLine::Get(),TEXT("NightPrivateFacades"));
        if(PrivateBuffers)SharedPrimitive=false;
#endif
        if(SharedPrimitive)
        {
            bStaticElementsAlwaysUseProxyPrimitiveUniformBuffer=true;
            EnableGPUSceneSupportFlags();
        }
        const int Slots=Owner->GetNumSections();
        TArray<UMaterialInterface*,TInlineAllocator<4>> Materials;
        int Vertices=0,Indices=0;
        for(int J=0;J<Slots;++J)
        {
            const auto* Slice=Owner->GetProcMeshSection(J);
            if(!Slice || !Slice->ProcIndexBuffer.Num())continue;
            Materials.AddUnique(Owner->GetMaterial(J));
            Vertices+=Slice->ProcVertexBuffer.Num();
            Indices+=Slice->ProcIndexBuffer.Num();
        }
        TArray<FDynamicMeshVertex> Source;
        Source.Reserve(Vertices);
        Elements.Indices.Reserve(Indices);
        Segments.Reserve(Slots);
        for(UMaterialInterface* Material:Materials)
        {
            TArray<uint32> Trim;
            TArray<FSpan,TInlineAllocator<8>> Strips;
            for(int J=0;J<Slots;++J)
            {
                if(Owner->GetMaterial(J)!=Material)continue;
                const auto* Slice=Owner->GetProcMeshSection(J);
                if(!Slice || Slice->ProcIndexBuffer.IsEmpty())continue;
                const uint32 Offset=Source.Num();
                const uint32 First=Elements.Indices.Num();
                for(const FProcMeshVertex& Vertex:Slice->ProcVertexBuffer)
                {
                    auto& V=Source.Emplace_GetRef(FVector3f(Vertex.Position),FVector3f(Vertex.Tangent.TangentX),
                        FVector3f(Vertex.Normal),FVector2f(Vertex.UV0),Vertex.Color);
                    V.TangentZ.Vector.W=Vertex.Tangent.bFlipTangentY?-127:127;
                    V.TextureCoordinate[1]=FVector2f(Vertex.UV1);
                    V.TextureCoordinate[2]=FVector2f(Vertex.UV2);
                }
                const auto* Fine=Owner->FineDetail.FindByPredicate([J](const auto& Entry){return Entry.Key==J;});
                const uint32 FineFirst=Trim.Num();
                const auto& Faces=Slice->ProcIndexBuffer;
                if(!Fine)
                {
                    for(uint32 I:Faces)Elements.Indices.Add(Offset+I);
                }
                else
                {
                    // Keep each triangle exactly once. Ranges are sorted
                    // by vertex, but custom surfaces can reuse vertices
                    // from an earlier part. A boundary face always stays.
                    const auto& Parts=Fine->Value;
                    int Cursor=0;
                    for(int I=0;I<Faces.Num();I+=3)
                    {
                        const int Lo=FMath::Min3(Faces[I],Faces[I+1],Faces[I+2]);
                        const int Hi=FMath::Max3(Faces[I],Faces[I+1],Faces[I+2]);
                        while(Cursor<Parts.Num() && Parts[Cursor].Y<=Lo)++Cursor;
                        const bool Small=Cursor<Parts.Num() && Parts[Cursor].X<=Lo && Hi<Parts[Cursor].Y;
                        auto& Out=Small?Trim:Elements.Indices;
                        Out.Add(Offset+Faces[I]);
                        Out.Add(Offset+Faces[I+1]);
                        Out.Add(Offset+Faces[I+2]);
                    }
                }
                auto* Finish=Material?Material:UMaterial::GetDefaultMaterial(MD_Surface);
                if(uint32(Elements.Indices.Num())>First)
                    Segments.Add({Finish,1u<<J,First,uint32(Elements.Indices.Num())});
                if(uint32(Trim.Num())>FineFirst)
                    Strips.Add({Finish,1u<<J,FineFirst,uint32(Trim.Num()),true});
            }
            // All the ordinary faces of a material, followed by its fine
            // faces. Intact walls use a single range at either distance.
            if(!Strips.IsEmpty())
            {
                const uint32 Offset=Elements.Indices.Num();
                DetailIndices+=Trim.Num();
                Elements.Indices.Append(Trim);
                for(auto Strip:Strips)
                {
                    Strip.Begin+=Offset;
                    Strip.End+=Offset;
                    Segments.Add(Strip);
                }
            }
        }
        check(Source.Num()==Vertices && Elements.Indices.Num()==Indices && Indices%3==0);
        SetMask(Owner->VisibleSections());
#if !UE_BUILD_SHIPPING
        if(DetailIndices && FParse::Param(FCommandLine::Get(),TEXT("NightTrimSurvey")))
            UE_LOG(LogTemp,Display,TEXT("Night trim. %d faces, %u fine, %d full ranges, %d far ranges"),
                Indices/3,DetailIndices/3,Visible.Num(),Skyline.Num());
#endif
        // UV0 is the finish, or the flutter weight of cloth. UV1 and UV2 say what a polygon
        // is made of. All three keep half precision, the same as in the engine's proxy.
        Points.InitFromDynamicVertex(&Factory,Source,3);
        BeginInitResource(&Points.PositionVertexBuffer);
        BeginInitResource(&Points.StaticMeshVertexBuffer);
        BeginInitResource(&Points.ColorVertexBuffer);
        BeginInitResource(&Elements);
        BeginInitResource(&Factory);
    }
    ~FFacadeProxy() override
    {
        Factory.ReleaseResource();
        Elements.ReleaseResource();
        Points.ColorVertexBuffer.ReleaseResource();
        Points.StaticMeshVertexBuffer.ReleaseResource();
        Points.PositionVertexBuffer.ReleaseResource();
    }
    void SetMask(uint32 Mask)
    {
        Collect(Segments,Mask,Visible);
        if(DetailIndices)Collect(Segments,Mask,Skyline,true);
#if DO_CHECK
        uint32 Kept=0,Submitted=0;
        for(const auto& Part:Segments)if(Part.Slot&Mask)Kept+=Part.End-Part.Begin;
        for(const auto& Run:Visible)Submitted+=Run.End-Run.Begin;
        check(Kept==Submitted);
        if(DetailIndices)
        {
            uint32 Far=0;
            for(const auto& Part:Segments)if(Part.Fine && (Part.Slot&Mask))Kept-=Part.End-Part.Begin;
            for(const auto& Run:Skyline)Far+=Run.End-Run.Begin;
            check(Kept==Far);
        }
#endif
    }
    SIZE_T GetTypeHash() const override
    {
        static uint8 Tag;
        return reinterpret_cast<SIZE_T>(&Tag);
    }
    uint32 GetMemoryFootprint() const override
    {
        return sizeof(*this)+FPrimitiveSceneProxy::GetAllocatedSize()+Segments.GetAllocatedSize()+
            Visible.GetAllocatedSize()+Skyline.GetAllocatedSize()+Elements.Indices.GetAllocatedSize();
    }
    bool CanBeOccluded() const override {return !Relevance.bDisableDepthTest;}
    FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
    {
        FPrimitiveViewRelevance Result;
        Result.bDrawRelevance=!Visible.IsEmpty() && IsShown(View);
        Result.bShadowRelevance=!Visible.IsEmpty() && IsShadowCast(View);
        Result.bDynamicRelevance=true;
        Result.bRenderInMainPass=ShouldRenderInMainPass();
        Result.bRenderCustomDepth=ShouldRenderCustomDepth();
        Result.bUsesLightingChannels=GetLightingChannelMask()!=GetDefaultLightingChannelMask();
        Relevance.SetPrimitiveViewRelevance(Result);
        Result.bVelocityRelevance=DrawsVelocity() && Result.bOpaque && Result.bRenderInMainPass;
        return Result;
    }
    void GetDynamicMeshElements(const TArray<const FSceneView*>& Views,const FSceneViewFamily& Family,
                                uint32 ViewMask,FMeshElementCollector& Collector) const override
    {
        if(Visible.IsEmpty())return;
        FDynamicPrimitiveUniformBuffer* Uniform=nullptr;
        if(!SharedPrimitive)
        {
            FPrimitiveUniformShaderParametersBuilder Params;
            BuildUniformShaderParameters(Params);
            Uniform=&Collector.AllocateOneFrameResource<FDynamicPrimitiveUniformBuffer>();
            Uniform->Set(Collector.GetRHICommandList(),Params);
        }
        for(int J=0;J<Views.Num();++J)
        {
            if(!(ViewMask&(1u<<J)))continue;
            bool Distant=false;
            if(DetailIndices>0 && Views[J]->IsPerspectiveProjection())
            {
                // At most one pixel across a 16 cm fitting at this lens
                // and display resolution. Use the closest point of the
                // bounding sphere, so a scope brings the trim back.
                const FSceneView& Eye=*Views[J];
                const FMatrix& Lens=Eye.ViewMatrices.GetViewToClip();
                const double Pixels=.5*FMath::Max(
                    Eye.UnscaledViewRect.Width()*FMath::Abs(Lens.M[0][0]),
                    Eye.UnscaledViewRect.Height()*FMath::Abs(Lens.M[1][1]));
                const double Distance=GetBounds().SphereRadius+FMath::Max(16500.,16.*Pixels);
                Distant=FVector::DistSquared(Eye.ViewMatrices.GetViewOrigin(),GetBounds().Origin)>FMath::Square(Distance);
#if !UE_BUILD_SHIPPING
                static const bool Full=FParse::Param(FCommandLine::Get(),TEXT("NightFullTrim"));
                if(Full)Distant=false;
                static const bool Survey=FParse::Param(FCommandLine::Get(),TEXT("NightTrimSurvey"));
                if(Survey && Family.FrameNumber%12==0)
                {
                    // Several passes may collect the same primitive for a
                    // single view. Identify each by component and frame.
                    // Count only triangles still present in the damage mask.
                    uint32 Whole=0,Coarse=0;
                    for(const auto& Part:Visible)Whole+=Part.End-Part.Begin;
                    for(const auto& Part:Skyline)Coarse+=Part.End-Part.Begin;
                    const FIntVector Spot(Eye.ViewMatrices.GetViewOrigin());
                    UE_LOG(LogTemp,Display,TEXT("Night trim view %u at %d %d %d lens %.0f, %u / %u omitted, component %u, visible %u"),
                        Family.FrameNumber,Spot.X,Spot.Y,Spot.Z,Pixels,Distant?(Whole-Coarse)/3:0u,
                        (Whole-Coarse)/3,GetPrimitiveComponentId().PrimIDValue,Whole/3);
                }
#endif
            }
            for(const auto& Part:(Distant?Skyline:Visible))
            {
                FMeshBatch& Batch=Collector.AllocateMesh();
                Batch.VertexFactory=&Factory;
                Batch.MaterialRenderProxy=Part.Surface->GetRenderProxy();
                Batch.ReverseCulling=IsLocalToWorldDeterminantNegative();
                Batch.Type=PT_TriangleList;
                Batch.DepthPriorityGroup=SDPG_World;
                Batch.bWireframe=AllowDebugViewmodes() && Family.EngineShowFlags.Wireframe;
                auto& Draw=Batch.Elements[0];
                Draw.IndexBuffer=&Elements;
                Draw.FirstIndex=Part.Begin;
                Draw.NumPrimitives=(Part.End-Part.Begin)/3;
                Draw.MinVertexIndex=0;
                Draw.MaxVertexIndex=Points.PositionVertexBuffer.GetNumVertices()-1;
                if(Uniform)Draw.PrimitiveUniformBufferResource=&Uniform->UniformBuffer;
                Collector.AddMesh(J,Batch);
            }
        }
    }
};
}

// The builders only say where a polygon is and how it is painted. This works out from
// that what it is made of, gives it a surface of M_Masonry and lays the courses, the
// boards or the grain along it. Nothing is added to the mesh and no polygon is split.
//
// UV1 is the place on the surface, counted in prints. UV2.x is the surface times 128,
// plus 8, plus the height over the ground in steps of 10 cm. UV2.y packs the whole
// prints that were taken off UV1. The tangent runs along +u. Masonry.ush reads these.
namespace NightMason
{
using V=FVector;

// The surfaces of Tools/Art/building_maps.py in the same order, with the size of a print
// in cm along the course and up the wall. Its --check compares the two tables.
enum class ESkin : uint8 {Plain,Plaster,Brick,Ashlar,Stone,Flags,Boards,Timber,EndGrain,Tiles,Thatch,Mosaic,Planks,Fired,Count};
struct FPrint
{
    const TCHAR* Name;
    double Wide,High;
};
constexpr FPrint Prints[]=
{
    {TEXT("Plain"),64.,64.},
    {TEXT("Plaster"),64.,128.},
    {TEXT("Brick"),32.,13.},
    {TEXT("Ashlar"),72.,32.},
    {TEXT("Stone"),64.,96.},
    {TEXT("Flags"),112.,56.},
    {TEXT("Boards"),256.,24.},
    {TEXT("Timber"),64.,48.},
    {TEXT("EndGrain"),40.,40.},
    {TEXT("Tiles"),26.,22.},
    {TEXT("Thatch"),64.,44.},
    {TEXT("Mosaic"),11.,11.},
    {TEXT("Planks"),256.,24.},
    {TEXT("Fired"),64.,96.}
};
static_assert(int(UE_ARRAY_COUNT(Prints))==UNightFacade::Surfaces && int(ESkin::Count)==UNightFacade::Surfaces);

enum class EStuff : uint8 {None,Render,Rock,Clay,Tile,Straw,Glaze,Pearl,Wood,Painted,Wainscot};

// Every town mixes its own colours, but all of them share the same habits. Lime is matt
// and pale, oak is satin and brown, a glazed tile shines. Hue is in degrees from red.
static EStuff Judge(const FLinearColor& Colour,const FVector2D& Finish,const FNightPanel& Panel)
{
    const double Rough=Finish.X,Metal=Finish.Y,Glow=4.*Colour.A;
    if(Panel.Bedrock && Rough>.805 && Rough<.935 && Metal<.12 && Glow<.02)return EStuff::Rock;
    const FLinearColor Code=Colour.ToFColor(true).ReinterpretAsLinear().LinearRGBToHSV();
    const double Hue=Code.R>180.f?Code.R-360.:Code.R,Rich=Code.G,Light=Code.B;
    const bool Masonry=Panel.Type==ENightPart::Masonry,Roof=Panel.Type==ENightPart::Roof;
    const bool Trodden=Panel.Paving || Panel.Type==ENightPart::Floor || Panel.Type==ENightPart::Stair;
    // Finishes are written with two decimals and stored as floats.
    auto Matt=[Rough](double Low,double High){return Rough>Low-.001 && Rough<High+.001;};
    auto In=[](double X,double Low,double High){return X>=Low && X<=High;};

    // Metal, glass and anything lit keep their finish, and so do sails and paper.
    if(Rough<.2 || Metal>.2 || Glow>.17 || (Rough>.855 && In(Glow,.075,.13)))return EStuff::None;

    // Oiled, smoked and bleached timber. Of a window only the frame is carved.
    const bool Oiled=Matt(.58,.86) && In(Hue,-45.,36.) && In(Rich,.3,.69) && Light<=.95 && (Light<=.82 || Hue>=24.);
    const bool Smoked=Matt(.58,.85) && In(Hue,-128.,45.) && Rich>.2 && Light<.4;
    const bool Bleached=!Masonry && Matt(.6,.86) && In(Hue,-10.,45.) && In(Rich,.15,.34) && In(Light,.5,.86);
    const bool Wood=Glow<.05 && (Oiled || Smoked || Bleached);
    if(Panel.Type==ENightPart::Glass)return Wood?EStuff::Wood:EStuff::None;

    // Pearlescent lime is shinier than a painted house. Its trim,
    // pearl lamps and glass highlights stay smooth. Only the large,
    // upright faces qualify for wall relief.
    if(Masonry && Matt(.39,.52) && Light>=.8 && Rich<.26 && Metal<.12 && Glow<.025)
        return EStuff::Pearl;
    if(!Masonry && Matt(.84,1.) && In(Hue,29.,50.) && Rich>=.58 && Light>=.6)return EStuff::Straw;
    // Snow is a cold white. Leaves, soil and yarn are rougher than anything a mason uses.
    if((Light>=.85 && In(Hue,-160.,-132.) && Rich>.015) || Rough>.945)return EStuff::None;
    const EStuff Lime=Panel.Type==ENightPart::Prop?EStuff::None:EStuff::Render;
    const bool Earth=Rich<=.56 && In(Hue,-20.,50.);
    if(Rough>.925)return !Trodden?Lime:Earth?EStuff::Rock:EStuff::None;
    if((Glow<.02 && Matt(.85,.9) && In(Hue,5.,21.5) && In(Rich,.42,.75) && In(Light,.4,.86)) ||
       (Masonry && Matt(.79,.9) && In(Hue,-16.,-3.) && In(Rich,.4,.6) && Light>=.5))return EStuff::Clay;
    if(Panel.Paving && Matt(.87,1.) && Earth)return EStuff::Rock;
    if(Wood)return EStuff::Wood;

    // Sandstone first, since the palest of it is close to lime.
    if((Masonry || Roof || Trodden) && Matt(.84,.89) && In(Hue,28.,50.) && In(Rich,.285,.58))return EStuff::Rock;
    if((Matt(.78,1.) && Light>=.84 && Rich<=.4) ||
       (Matt(.83,1.) && In(Hue,33.,50.) && Rich<=.34 && Light>.66))return Lime;
    const bool Leaf=In(Hue,45.,170.) && Rich>.15,Cool=Hue>170. || Hue<-60.;
    if(Matt(.83,1.) && Rich<=.34 && Light<=.85 && !Leaf)return EStuff::Rock;
    if(Cool && Rich<=.45 && Light<=.68 && (Matt(.83,1.) || (Matt(.69,1.) && In(Hue,-145.,-125.))))return EStuff::Rock;
    // Adobe, with a little warmth of its own or without.
    if(Matt(.86,1.) && Glow>.03 && In(Hue,0.,50.))return Lime;
    if(Matt(.9,1.) && In(Hue,5.,50.) && Rich<=.75 && Light>=.3)return Trodden?EStuff::Rock:Lime;

    if(Roof && Matt(.25,.76) && Metal<=.12 && Glow<.06)return EStuff::Tile;
    if((Masonry || Trodden) && Matt(.2,.37) && Glow<.1)return EStuff::Glaze;
    if(!Matt(.6,.86) || Metal>.1 || Glow>=.05 || Rich<.3 || (In(Hue,60.,165.) && Matt(.78,1.)))return EStuff::None;
    // The dark band along the foot of a shop is boarded, although nobody modelled its back.
    const bool Skirting=(Masonry || Panel.Type==ENightPart::Timber) && Matt(.76,.84) && Light<=.62;
    return Skirting?EStuff::Wainscot:EStuff::Painted;
}

// Turns a distance along one axis into a number of prints.
struct FRule
{
    double Scale=0.,Shift=0.;
    double At(double Place) const {return Place*Scale+Shift;}
    // Anchored to the world, so a wall carries on from one panel to the next.
    static FRule Rest(double Size){return {1./Size,0.};}
    // Stretched a little, to begin and end with a whole print.
    static FRule Fit(double Size,double Low,double High)
    {
        const double Span=FMath::Max(High-Low,1.);
        const double Rate=FMath::Max(1.,FMath::RoundToDouble(Span/Size))/Span;
        return {Rate,FMath::FloorToDouble(Low/Size)-Low*Rate};
    }
    // The middle of the piece on the middle of one print.
    static FRule Centre(double Size,double Low,double High,int Print)
    {
        return {1./Size,Print+.5-.5*(Low+High)/Size};
    }
};

// One polygon or one turned surface, the way a builder laid it down.
struct FPart
{
    // Vertices with the last one included, then a range of indices.
    int First=0,Last=0,Begin=0,End=0;
    int Sheet=INDEX_NONE;
    EStuff Stuff=EStuff::None;
    ESkin Skin=ESkin::Plain;
    bool Flat=false,Ring=false,Level=false;
    V Normal=V::ZeroVector;
    // Direction of the longest outer edge, and the extent along it and across.
    V Grain=V::ZeroVector;
    double Long=0.,Short=0.;
    double Area=0.;
    // Longest edge that is level, and how far the solid goes on behind the face.
    double Shelf=0.,Depth=0.;
    double Bearing=0.;
    // +u and +v on the surface. B is always Normal^A.
    V A=V::ZeroVector,B=V::ZeroVector;
    FRule Along,Up;
    double Sunk=0.;
    int Count() const {return Last-First+1;}
};

// Polygons of one paint in one plane. They often overlap, so they share their decisions
// and their courses, and never fight over a pixel.
struct FSheet
{
    double Left=DBL_MAX,Right=-DBL_MAX,Low=DBL_MAX,High=-DBL_MAX;
    double Broad=0.,Long=0.;
    bool Course=false;
    int Parts=0;
};

// A number from 0 to 63 that belongs to a place, so a beam always gets the same grain.
static int Lot(double One,double Two)
{
    const int64 Key[]={FMath::FloorToInt64(One*2.+.318),FMath::FloorToInt64(Two*2.+.318)};
    return int(CityHash64(reinterpret_cast<const char*>(Key),sizeof(Key))&63);
}

// The two long edges of a beam point opposite ways. Its grain must not depend on that.
static V Settle(const V& Way)
{
    const double Lead=FMath::Abs(Way.Z)>.5?Way.Z:FMath::Abs(Way.X)>.02?Way.X:Way.Y;
    return Lead<0.?-Way:Way;
}

// A hair below zero still counts as zero, or rounding could turn a floor around.
static double Fold(double Angle,double Period)
{
    return Angle-Period*FMath::FloorToDouble((Angle+.018)/Period);
}

class FEngraver
{
    // Where a vertex lies on its surface in prints, and which way +u goes there.
    struct FSpot
    {
        double Along,Up;
        V Way;
    };
    using FSpots=TArray<FSpot,TInlineAllocator<32>>;

    const FNightPanel& Panel;
    const Reef::FReefMesh& Mesh;
    TArray<FPart> Parts;
    TArray<FSheet> Sheets;
    // Boxes of this floor lie at half a right angle to each other.
    bool Crossed=false;

public:
    explicit FEngraver(const FNightPanel& In):Panel(In),Mesh(*In.Paint){}

    void Carve(TArray<FProcMeshVertex>& Out,double* Cover)
    {
        Split();
        const bool Leafy=Panel.Cloth && Panel.Cloth->P.Num();
        for(FPart& Part:Parts)
        {
            Part.Stuff=Judge(Mesh.Colors[Part.First],Mesh.UV[Part.First],Panel);
            if(Part.Stuff!=EStuff::None || Leafy || Cover)Measure(Part);
        }
        // Turned pieces and nothing else, under something that sways, are a palm.
        const bool Palm=Leafy && !Parts.ContainsByPredicate([](const FPart& Part){return Part.Flat && Part.Count()<=8;});
        if(!Palm)
        {
            for(FPart& Part:Parts)
                if(Part.Flat && Part.Stuff>=EStuff::Wood)Part.Depth=Backing(Part);
            Align();
            Group();
            // The queue parallelizes independent blocks. Keep the artist's
            // order inside one panel. A later strip can reuse vertices of
            // an earlier strip, including its texture and tangent slots.
            for(FPart& Part:Parts)Finish(Part,Out);
        }
#if !UE_BUILD_SHIPPING
        if(!Mesh.Wraps.IsEmpty() && FParse::Param(FCommandLine::Get(),TEXT("NightGeometry")))
        {
            int Found=0;
            for(const FPart& Part:Parts)
                if(Mesh.Wrapped(Part.First,Part.Count()) && Part.Skin==ESkin::Stone)++Found;
            UE_LOG(LogTemp,Display,TEXT("Surface mapping %d of %d custom unwraps engraved"),Found,Mesh.Wraps.Num());
        }
#endif
        if(Cover)for(const FPart& Part:Parts)Cover[int(Part.Skin)]+=1e-4*Part.Area;
    }

private:
    // The first triangle using only new vertices starts a new part.
    // Later triangles may reach back to a vertex in the previous part.
    void Split()
    {
        const auto& I=Mesh.I;
        int Top=INDEX_NONE;
        Parts.Reserve(I.Num()/6);
        for(int T=0;T+2<I.Num();T+=3)
        {
            const int Low=FMath::Min3(I[T],I[T+1],I[T+2]),High=FMath::Max3(I[T],I[T+1],I[T+2]);
            if(Low>Top)
            {
                FPart& Start=Parts.AddDefaulted_GetRef();
                Start.First=Low;
                Start.Begin=T;
            }
            Top=FMath::Max(Top,High);
            FPart& Part=Parts.Last();
            Part.First=FMath::Min(Part.First,Low);
            Part.Last=Top;
            Part.End=T+3;
        }
    }

    FVector2D Range(const FPart& Part,const V& Axis) const
    {
        double Low=DBL_MAX,High=-DBL_MAX;
        for(int J=Part.First;J<=Part.Last;++J)
        {
            const double Place=Mesh.P[J]|Axis;
            Low=FMath::Min(Low,Place);
            High=FMath::Max(High,Place);
        }
        return FVector2D(Low,High);
    }

    void Measure(FPart& Part) const
    {
        const auto& P=Mesh.P;
        const auto& I=Mesh.I;
        double Largest=0.;
        int Face=Part.Begin;
        for(int T=Part.Begin;T<Part.End;T+=3)
        {
            const V Cross=(P[I[T+1]]-P[I[T]])^(P[I[T+2]]-P[I[T]]);
            const double Size=Cross.Size();
            Part.Area+=.5*Size;
            if(Size<=Largest)continue;
            Largest=Size;
            Part.Normal=Cross/Size;
            Face=T;
        }
        if(Largest<.01)return;
        // Triangles wind either way. The painted normal knows which side is out.
        const V Shown=Mesh.N[I[Face]]+Mesh.N[I[Face+1]]+Mesh.N[I[Face+2]];
        if((Shown|Part.Normal)<0.)Part.Normal*=-1.;

        // Paving that follows the ground is a little warped, and scales are lit as if they
        // leaned apart. Both can still be mapped as a plane.
        const double Slack=.4+.06*FMath::Sqrt(Part.Area);
        Part.Flat=true;
        for(int J=Part.First;J<=Part.Last && Part.Flat;++J)
            Part.Flat=(Mesh.N[J]|Part.Normal)>.93 && FMath::Abs((P[J]-P[I[Face]])|Part.Normal)<Slack;
        if(!Part.Flat)
        {
            // Lathes and ribs are pairs of points around an axis. Both of a pair face one way.
            Part.Ring=Part.Count()>=8 && Part.Count()%2==0;
            for(int J=Part.First;J<Part.Last && Part.Ring;J+=2)Part.Ring=(Mesh.N[J]|Mesh.N[J+1])>.999;
            return;
        }

        double Reach=0.;
        V Best=V::ZeroVector;
        const int Stop=FMath::Min(Part.End,Part.Begin+72);
        auto Next=[](int E){return E%3==2?E-2:E+1;};
        for(int E=Part.Begin;E<Stop;++E)
        {
            // An edge that a second triangle walks back is a diagonal and says nothing.
            const int From=I[E],To=I[Next(E)];
            bool Inner=false;
            for(int F=Part.Begin;F<Stop && !Inner;++F)Inner=I[F]==To && I[Next(F)]==From;
            if(Inner)continue;
            const V Edge=P[To]-P[From];
            const double Size=Edge.Size();
            if(FMath::Abs(Edge.Z)<.02*Size)Part.Shelf=FMath::Max(Part.Shelf,Size);
            if(Size>Reach*1.0001)
            {
                Reach=Size;
                Best=Edge;
            }
        }
        Best=(Best-Part.Normal*(Best|Part.Normal)).GetSafeNormal();
        if(Best.IsZero())
        {
            Part.Flat=false;
            return;
        }
        const V Side=Part.Normal^Best;
        const FVector2D Length=Range(Part,Best),Width=Range(Part,Side);
        Part.Grain=Best;
        Part.Long=Length.Y-Length.X;
        Part.Short=Width.Y-Width.X;
        if(Part.Short>Part.Long*1.0001)
        {
            Swap(Part.Long,Part.Short);
            Part.Grain=Side;
        }
        // Paving keeps one direction on a slope, where contour lines would swing about.
        Part.Level=FMath::Abs(Part.Normal.Z)>=(Panel.Paving?.6:Panel.Type==ENightPart::Roof?.995:.94);
        Part.Bearing=FMath::Atan2(Part.Grain.Y,Part.Grain.X);
    }

    // The other faces of a box follow or precede this one. A face without any is a sheet.
    double Backing(const FPart& Part) const
    {
        const int K=int(&Part-Parts.GetData());
        const int Stop=FMath::Min(Parts.Num()-1,K+3);
        for(int J=FMath::Max(0,K-3);J<=Stop;++J)
        {
            const FPart& Other=Parts[J];
            if(J==K || !Other.Flat || Other.Stuff!=Part.Stuff || FMath::Abs(Other.Normal|Part.Normal)>.25)continue;
            int Shared=0;
            for(int M=Other.First;M<=FMath::Min(Other.Last,Other.First+15);++M)
            for(int L=Part.First;L<=FMath::Min(Part.Last,Part.First+15);++L)
                if(Mesh.P[M].Equals(Mesh.P[L],.05))
                {
                    ++Shared;
                    break;
                }
            if(Shared<2)continue;
            const FVector2D Behind=Range(Other,Part.Normal);
            return Behind.Y-Behind.X;
        }
        return 0.;
    }

    // Decks are often laid from boxes at half right angles that overlap. All that agree
    // with the largest one take its direction, and so does the panel next door.
    void Align()
    {
        constexpr double Eighth=UE_DOUBLE_PI*.25,Quarter=UE_DOUBLE_PI*.5;
        auto Counts=[](const FPart& Part){return Part.Flat && Part.Level && Part.Stuff!=EStuff::None;};
        const FPart* Largest=nullptr;
        for(const FPart& Part:Parts)
            if(Counts(Part) && (!Largest || Part.Area>Largest->Area))Largest=&Part;
        if(!Largest)return;
        const double Base=Fold(Largest->Bearing,Eighth);
        // 0 and 1 for the two families of right angles, or neither.
        auto Family=[Base](const FPart& Part)
        {
            const double Off=Fold(Part.Bearing-Base,Quarter);
            return FMath::Abs(Off)<.03?0:FMath::Abs(Off-Eighth)<.03?1:INDEX_NONE;
        };
        double Weight[2]={};
        for(const FPart& Part:Parts)
        {
            const int Kin=Counts(Part)?Family(Part):INDEX_NONE;
            if(Kin>=0)Weight[Kin]+=Part.Area;
        }
        Crossed=FMath::Min(Weight[0],Weight[1])>.12*(Weight[0]+Weight[1]);
        const double Heading=Crossed?Base:Fold(Base+(Weight[1]>Weight[0]?Eighth:0.),Quarter);
        for(FPart& Part:Parts)
            if(Counts(Part))Part.Bearing=Family(Part)>=0?Heading:Fold(Part.Bearing,Quarter);
    }

    void Group()
    {
        TMap<uint64,int> Known;
        Known.Reserve(Parts.Num());
        // The offset keeps round numbers away from the edge of a step.
        auto Step=[](double Value,double Fine){return int32(FMath::FloorToInt64(Value*Fine+.318));};
        for(FPart& Part:Parts)
        {
            if(!Part.Flat || Part.Stuff==EStuff::None)continue;
            if(Part.Level)
            {
                const double X=FMath::Cos(Part.Bearing),Y=FMath::Sin(Part.Bearing);
                Part.A=V(X,Y,0.);
                Part.B=Part.Normal.Z>0.?V(-Y,X,0.):V(Y,-X,0.);
            }
            else
            {
                Part.A=(V::UpVector^Part.Normal).GetSafeNormal();
                Part.B=Part.Normal^Part.A;
            }
            const bool Draped=Panel.Paving && Part.Level;
            const V Facing=Draped?V::ZeroVector:Part.Normal;
            const int32 Key[]=
            {
                Step(Facing.X,64.),Step(Facing.Y,64.),Step(Facing.Z,64.),
                Step((Mesh.P[Part.First]-Mesh.P[0])|Facing,4.),
                Part.Level?Step(Part.Bearing,200.):0,
                int32(Mesh.Colors[Part.First].ToFColor(false).ToPackedARGB()),
                Step(Mesh.UV[Part.First].X,255.),int32(Part.Stuff)
            };
            const uint64 Hash=CityHash64(reinterpret_cast<const char*>(Key),sizeof(Key));
            if(const int* Found=Known.Find(Hash))Part.Sheet=*Found;
            else
            {
                Part.Sheet=Sheets.AddDefaulted();
                Known.Add(Hash,Part.Sheet);
            }
            FSheet& Sheet=Sheets[Part.Sheet];
            const FVector2D Flank=Range(Part,Part.A),Rise=Range(Part,Part.B);
            Sheet.Left=FMath::Min(Sheet.Left,Flank.X);
            Sheet.Right=FMath::Max(Sheet.Right,Flank.Y);
            Sheet.Low=FMath::Min(Sheet.Low,Rise.X);
            Sheet.High=FMath::Max(Sheet.High,Rise.Y);
            Sheet.Broad=FMath::Max(Sheet.Broad,Part.Short);
            Sheet.Long=FMath::Max(Sheet.Long,Part.Long);
            // Courses need something level to start from. A brace or a disc has nothing.
            Sheet.Course=Sheet.Course || Part.Level || Part.Shelf>=.35*(Flank.Y-Flank.X);
            ++Sheet.Parts;
        }
    }

    static void Lay(FPart& Part,ESkin Skin)
    {
        Part.Skin=Skin;
        Part.Along=FRule::Rest(Prints[int(Skin)].Wide);
        Part.Up=FRule::Rest(Prints[int(Skin)].High);
    }

    void Choose(FPart& Part) const
    {
        const FSheet& Sheet=Sheets[Part.Sheet];
        const double Face=Part.Normal.Z,Wide=Sheet.Right-Sheet.Left,Tall=Sheet.High-Sheet.Low;
        const bool Masonry=Panel.Type==ENightPart::Masonry,Roof=Panel.Type==ENightPart::Roof;
        const bool Trodden=Panel.Paving || Panel.Type==ENightPart::Floor || Panel.Type==ENightPart::Stair;
        const bool Paved=Face>(Panel.Paving?.6:.9) && Sheet.Broad>=45. && Sheet.Long>=130.;
        auto Fit=[&](ESkin Skin)
        {
            Lay(Part,Skin);
            Part.Up=FRule::Fit(Prints[int(Skin)].High,Sheet.Low,Sheet.High);
        };
        switch(Part.Stuff)
        {
        case EStuff::Pearl:
            if(FMath::Abs(Face)<.42 && Sheet.Broad>=21. && Sheet.Long>=70.)
                Lay(Part,ESkin::Plaster);
            break;
        case EStuff::Render:
            Lay(Part,(Trodden && Paved)?ESkin::Flags:ESkin::Plaster);
            break;
        case EStuff::Rock:
            if(Paved && (Trodden || Masonry))Lay(Part,ESkin::Flags);
            else if(Roof && Sheet.Course && Face>.2 && Face<.985 && Wide>=90. && Tall>=40.)Fit(ESkin::Tiles);
            else if(FMath::Abs(Face)<.6 && Sheet.Course && Sheet.Broad>=24. && Sheet.Long>=110. && Tall>=24.)
            {
                // A plinth or a parapet gets whole stones. A wall counts them from the sea.
                if(Tall<84.)Fit(ESkin::Ashlar);
                else Lay(Part,ESkin::Ashlar);
            }
            else Lay(Part,ESkin::Stone);
            break;
        case EStuff::Clay:
            if(!Sheet.Course || Sheet.Broad<18. || Sheet.Long<45.)Lay(Part,ESkin::Stone);
            else if(Tall<46.)Fit(ESkin::Brick);
            else Lay(Part,ESkin::Brick);
            break;
        case EStuff::Tile:
        {
            const bool Single=Sheet.Parts==1 && Part.Count()==4;
            // Canvas and seamed metal share this finish, in lengths no tiler could lay.
            if(Single && Wide<200. && Tall>=110. && Tall<200.)break;
            const bool Scale=Part.Count()>4 && Part.Long<130.;
            if(!Scale && Sheet.Course && Face>.03 && Face<.985 && Wide>=36. && Tall>=12.)
            {
                Fit(ESkin::Tiles);
                if(Single && Wide<=130.)Part.Along=FRule::Fit(Prints[int(ESkin::Tiles)].Wide,Sheet.Left,Sheet.Right);
            }
            else if(Part.Short>=12. && Part.Long<130.)
            {
                // Already modelled one by one. Each only gets the marks of its own firing.
                Lay(Part,ESkin::Fired);
                Part.Along.Shift+=Lot(Sheet.Left+Sheet.Right,Sheet.Low+Sheet.High);
            }
            break;
        }
        case EStuff::Straw:
            if(Sheet.Broad>=18.)Fit(ESkin::Thatch);
            break;
        case EStuff::Glaze:
            if(Sheet.Course && Sheet.Broad>=40.)
            {
                Fit(ESkin::Mosaic);
                Part.Along=FRule::Fit(Prints[int(ESkin::Mosaic)].Wide,Sheet.Left,Sheet.Right);
            }
            break;
        case EStuff::Wood:
        case EStuff::Painted:
        case EStuff::Wainscot:
            Join(Part,Sheet);
            break;
        default:break;
        }
    }

    void Join(FPart& Part,const FSheet& Sheet) const
    {
        // Bright paint on a face without a back is canvas or a banner.
        if(Part.Depth<=0. && (Part.Stuff==EStuff::Painted ||
           (Part.Stuff==EStuff::Wainscot && FMath::Abs(Part.Normal.Z)>.1)))return;
        const FVector2D Flank=Range(Part,Part.A),Rise=Range(Part,Part.B);
        const double Wide=Flank.Y-Flank.X,Tall=Rise.Y-Rise.X,Slant=FMath::Abs(Part.Grain|Part.A);
        const bool Leaning=!Part.Level && Slant>.2 && Slant<.98 && Part.Long>=2.5*Part.Short;
        if(Sheet.Broad<52. || Leaning)
        {
            const bool Sawn=Part.Long<46. && Part.Long<1.7*Part.Short && Part.Short>5. &&
                (Part.Depth>1.5*Part.Long || Part.Count()>8);
            if(Sawn)
            {
                // The rings of one tree fit one print. A cut lies behind all that is flush with it.
                const double Size=FMath::Max(Prints[int(ESkin::EndGrain)].Wide,FMath::Max(Wide,Tall)/.92);
                const int Tree=Lot(Flank.X+Flank.Y,Rise.X+Rise.Y);
                Lay(Part,ESkin::EndGrain);
                Part.Along=FRule::Centre(Size,Flank.X,Flank.Y,Tree);
                Part.Up=FRule::Centre(Size,Rise.X,Rise.Y,Tree);
                Part.Sunk=.105;
            }
            else Beam(Part);
            return;
        }
        if(Panel.Type==ENightPart::Roof && Part.Normal.Z>.25 && Part.Normal.Z<.985 &&
           Sheet.Right-Sheet.Left>=90. && Sheet.High-Sheet.Low>=60.)
        {
            // Shingles
            Lay(Part,ESkin::Tiles);
            Part.Up=FRule::Fit(Prints[int(ESkin::Tiles)].High,Sheet.Low,Sheet.High);
            return;
        }

        // Boards lie across a wall, but they run up a door and along a gangway.
        const bool Turned=Part.Level?(!Crossed && Part.Short<=130. && Part.Long>=2.*Part.Short && Slant<.7):
            (Tall>1.5*Wide && Wide<=135.);
        double Left=Sheet.Left,Right=Sheet.Right,Low=Sheet.Low,High=Sheet.High;
        if(Turned)
        {
            Left=Rise.X;
            Right=Rise.Y;
            Low=-Flank.Y;
            High=-Flank.X;
            const V Side=Part.A;
            Part.A=Part.B;
            Part.B=-Side;
            Part.Sunk=.03;
        }
        const bool Whole=Right-Left<=245.;
        Lay(Part,Whole?ESkin::Planks:ESkin::Boards);
        const FPrint& Print=Prints[int(Part.Skin)];
        if(Whole)Part.Along=FRule::Centre(Print.Wide,Left,Right,Lot(Left+Right,Mesh.P[Part.First]|Part.Normal));
        if(High-Low<=150.)Part.Up=FRule::Fit(Print.High,Low,High);
    }

    void Beam(FPart& Part) const
    {
        const V Grain=Settle(Part.Grain);
        const double Angle=Part.Level?FMath::Atan2(Grain.Y,Grain.X):FMath::Atan2(Grain|Part.B,Grain|Part.A);
        Part.A=Grain;
        Part.B=Part.Normal^Grain;
        Lay(Part,ESkin::Timber);
        const FVector2D Across=Range(Part,Part.B);
        Part.Up=FRule::Centre(Prints[int(ESkin::Timber)].High,Across.X,Across.Y,
            Lot(Across.X+Across.Y,Mesh.P[Part.First]|Part.Normal));
        // Lattices and braces cross with their faces flush. Flat paint hid that, grain would
        // flicker. The angle decides who is in front, by less than a millimetre.
        Part.Sunk=.02+.025*FMath::Max(0.,Fold(Angle,UE_DOUBLE_PI));
    }

    // Wraps a surface around a lathe, a drum or a rib. True if it stands on the ground.
    bool Wrap(FPart& Part,FSpots& Spots) const
    {
        const auto& P=Mesh.P;
        const int Pairs=Part.Count()/2;
        double Rim[2]={};
        for(int K=1;K<Pairs;++K)for(int Side:{0,1})
            Rim[Side]+=V::Dist(P[Part.First+2*K+Side],P[Part.First+2*K-2+Side]);
        const int Wider=Rim[1]>Rim[0]?1:0;
        const double Girth=Rim[Wider],Length=V::Dist(P[Part.First],P[Part.First+1]);
        if(Girth<4. || Length<2.)return false;
        const V Column=(P[Part.First+1]-P[Part.First])/Length;
        const bool Standing=FMath::Abs(Column.Z)>.85;
        // Grain and staves follow the axis. Everything else is laid in courses around it.
        const bool Lengthwise=Part.Stuff==EStuff::Wood;
        ESkin Skin=ESkin::Plain;
        switch(Part.Stuff)
        {
        case EStuff::Wood:
            if(Girth>=190.)Skin=ESkin::Planks;
            else if(Length>.35*Girth)Skin=ESkin::Timber;
            break;
        case EStuff::Render:
            if(Girth>=120.)Skin=ESkin::Plaster;
            break;
        case EStuff::Rock:
            if(Panel.Type==ENightPart::Masonry && Girth>=40.)
                Skin=(Standing && Girth>=230. && Length>=42.)?ESkin::Ashlar:ESkin::Stone;
            break;
        case EStuff::Clay:
            if(Standing && Girth>=280. && Length>=24.)Skin=ESkin::Brick;
            break;
        case EStuff::Tile:
            if(Girth>=12.)Skin=(Girth>=90. && Length>=36.)?ESkin::Tiles:ESkin::Fired;
            break;
        case EStuff::Straw:
            if(Girth>=60.)Skin=ESkin::Thatch;
            break;
        default:break;
        }
        if(Skin==ESkin::Plain)return false;
        Part.Skin=Skin;

        const FPrint& Print=Prints[int(Skin)];
        const int Seed=Lot(P[Part.First].X,P[Part.First].Y);
        const V Rise=(Lengthwise || FMath::Abs(Column.Z)<.1)?Settle(Column):Column*(Column.Z<0.?-1.:1.);
        const double Way=(Rise|Column)<0.?-1.:1.;
        // Drums that stand on each other go on counting their courses from the sea.
        const double Foot=(Standing && !Lengthwise)?P[Part.First].Z/FMath::Abs(Column.Z):(P[Part.First]|Rise);
        const double Low=FMath::Min(Foot,Foot+Way*Length),High=Low+Length;
        FRule Run=FRule::Rest(Lengthwise?Print.Wide:Print.High);
        if(Skin==ESkin::Planks && Length<=245.)Run=FRule::Centre(Print.Wide,Low,High,Seed);
        else if(Skin==ESkin::Tiles || Skin==ESkin::Thatch || ((Skin==ESkin::Ashlar || Skin==ESkin::Brick) && Length<84.))
            Run=FRule::Fit(Print.High,Low,High);

        // A closed ring takes a whole number of prints, or its seam would cut one.
        const double Size=Lengthwise?Print.High:Print.Wide;
        const bool Closed=P[Part.First+Wider].Equals(P[Part.Last-1+Wider],.1);
        double Rate=1./Size;
        if((Closed && Girth>30.) || Skin==ESkin::Tiles)Rate=FMath::Max(1.,FMath::RoundToDouble(Girth/Size))/Girth;
        const V Out=Mesh.N[Part.First];
        const V Round=Lengthwise?(Out^Rise):(Rise^Out);
        if(((P[Part.First+2+Wider]-P[Part.First+Wider])|Round)<0.)Rate=-Rate;
        double Arc=0.;
        for(int K=0;K<Pairs;++K)
        {
            if(K)Arc+=V::Dist(P[Part.First+2*K+Wider],P[Part.First+2*K-2+Wider]);
            for(int Side:{0,1})
            {
                const double About=Seed+Arc*Rate,Place=Run.At(Foot+(Side?Way*Length:0.));
                if(Lengthwise)Spots.Add({Place,About,Rise});
                else Spots.Add({About,Place,Rise^Mesh.N[Part.First+2*K+Side]});
            }
        }
        return Standing;
    }

    void Finish(FPart& Part,TArray<FProcMeshVertex>& Out) const
    {
        const bool Crag=Panel.Bedrock && (Part.Stuff==EStuff::Rock || Part.Stuff==EStuff::Clay ||
                                         Part.Stuff==EStuff::Render || Part.Stuff==EStuff::Tile);
        if(Part.Stuff==EStuff::None || !(Part.Flat || Part.Ring || Crag))return;
        FSpots Spots;
        bool Wall=false;
        if(Crag)
        {
            // Continuous stone grain across whole ribs. Turn the projection
            // on inclined faces instead of using courses of precisely fitted
            // blocks. The atlas still supplies its normal and height channels.
            Part.Skin=ESkin::Stone;
            const V Normal=Part.Normal.GetSafeNormal(UE_SMALL_NUMBER,V::UpVector);
            const V First=(V::UpVector^Normal).GetSafeNormal(.12,V::ForwardVector);
            const V Across=(First-Normal*(First|Normal)).GetSafeNormal(UE_SMALL_NUMBER,V::RightVector);
            const V Rise=(Normal^Across).GetSafeNormal();
            const V Grain=Across*.990268+Rise*.139173;
            const V High=Normal^Grain;
            const auto& Print=Prints[int(ESkin::Stone)];
            Spots.Reserve(Part.Count());
            // A builder that unwrapped this piece itself has said where every corner lies, at
            // the same scale, so the stone goes round a bend with the rock. Only the Wrung
            // Arch does, and a piece that was not told whole is laid as it always was.
            if(const Reef::FWrap* Wrap=Mesh.Wrapped(Part.First,Part.Count()))
                for(int J=0;J<Part.Count();++J)
                    Spots.Add({Wrap->At[J].X/(Print.Wide*1.49),Wrap->At[J].Y/(Print.High*1.49),Wrap->Way[J]});
            else for(int J=Part.First;J<=Part.Last;++J)
                Spots.Add({(Mesh.P[J]|Grain)/(Print.Wide*1.49),(Mesh.P[J]|High)/(Print.High*1.49),Grain});
        }
        else if(Part.Flat)
        {
            Choose(Part);
            Wall=FMath::Abs(Part.Normal.Z)<.6;
            for(int J=Part.First;J<=Part.Last;++J)
                Spots.Add({Part.Along.At(Mesh.P[J]|Part.A),Part.Up.At(Mesh.P[J]|Part.B),Part.A});
        }
        else Wall=Wrap(Part,Spots);
        if(Part.Skin==ESkin::Plain)return;

        // Whole prints come off and travel in the second pair. What is left is small enough
        // for half precision, on a wall that is hundreds of thousands of units from zero.
        FBox2D Extent(ForceInit);
        for(const FSpot& Spot:Spots)Extent+=FVector2D(Spot.Along,Spot.Up);
        const FVector2D Middle=Extent.GetCenter();
        const FVector2D Whole(FMath::FloorToDouble(Middle.X),FMath::FloorToDouble(Middle.Y));
        const double Code=double((int64(Whole.X)&63)+64*(int64(Whole.Y)&63)-2048);
        const double Row=128.*int(Part.Skin)+8.;
        // Upright edges share their spot of ground, so two heights serve a whole quad.
        V Seen[2]={V(1e30),V(1e30)};
        int Last=0;
        for(int J=Part.First;J<=Part.Last;++J)
        {
            const V& At=Mesh.P[J];
            const V& Up=Mesh.N[J];
            double Height=112.;
            if(Wall)
            {
                int Slot=0;
                while(Slot<2 && FMath::Abs(Seen[Slot].X-At.X)+FMath::Abs(Seen[Slot].Y-At.Y)>1.)++Slot;
                if(Slot==2)
                {
                    Slot=Last^=1;
                    Seen[Slot]=V(At.X,At.Y,ANightIsland::Height(At.X,At.Y));
                }
                Height=FMath::Clamp((At.Z-Seen[Slot].Z)*.1,0.,112.);
            }
            const FSpot& Spot=Spots[J-Part.First];
            FProcMeshVertex& Vertex=Out[J];
            Vertex.UV1=FVector2D(Spot.Along,Spot.Up)-Whole;
            Vertex.UV2=FVector2D(Row+Height,Code);
            Vertex.Tangent=FProcMeshTangent((Spot.Way-Up*(Spot.Way|Up)).GetSafeNormal(UE_SMALL_NUMBER,V::ForwardVector),false);
            Vertex.Position-=Part.Normal*Part.Sunk;
        }
    }
};
}

bool UNightFacade::Carved()
{
    static const bool Found=[]
    {
#if !UE_BUILD_SHIPPING
        // For comparing the two, in one build and from one camera.
        if(FParse::Param(FCommandLine::Get(),TEXT("NightPlainWalls")))return false;
#endif
        if(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Reef/M_Masonry.M_Masonry"),nullptr,LOAD_NoWarn|LOAD_Quiet))return true;
        UE_LOG(LogTemp,Warning,TEXT("M_Masonry is missing, so buildings stay flat. Run Tools/Art/masonry.py"));
        return false;
    }();
    return Found;
}

void UNightFacade::Engrave(const FNightPanel& Panel,double* Cover)
{
    auto* Slice=GetProcMeshSection(Panel.Section);
    if(!Slice || !Panel.Paint || Slice->ProcVertexBuffer.Num()!=Panel.Paint->P.Num())return;
    EngraveSection(Panel,*Slice,Cover);
}

void UNightFacade::EngraveSection(const FNightPanel& Panel,FProcMeshSection& Slice,double* Cover)
{
    NightMason::FEngraver(Panel).Carve(Slice.ProcVertexBuffer,Cover);
}

FString UNightFacade::Census(const double* Cover)
{
    FString Line;
    for(int K=0;K<Surfaces;++K)
        if(Cover[K]>=.5)Line+=FString::Printf(TEXT("  %s %.0f"),NightMason::Prints[K].Name,Cover[K]);
    return Line;
}

uint32 UNightFacade::VisibleSections() const
{
    uint32 Mask=0;
    for(int I=0;I<GetNumSections();++I)
        if(IsMeshSectionVisible(I))Mask|=1u<<I;
    return Mask;
}
FPrimitiveSceneProxy* UNightFacade::CreateSceneProxy()
{
    Joined=GetNumSections()>1 && GetNumSections()<=32;
#if RHI_RAYTRACING
    // The engine proxy also supplies ray tracing geometry. Preserve it
    // on hosts using that render path until we can test both backends.
    if(IsRayTracingEnabled())Joined=false;
#endif
#if !UE_BUILD_SHIPPING
    static const bool Split=FParse::Param(FCommandLine::Get(),TEXT("NightSplitWalls"));
    Joined&=!Split;
#endif
    if(!Joined)return Super::CreateSceneProxy();
    return new NightFront::FFacadeProxy(this);
}
void UNightFacade::RevealSection(int Slot,bool Visible)
{
    if(!Joined)
    {
        SetMeshSectionVisible(Slot,Visible);
        return;
    }
    auto* Section=GetProcMeshSection(Slot);
    if(!Section || Section->bSectionVisible==Visible)return;
    Section->bSectionVisible=Visible;
    MarkRenderDynamicDataDirty();
}
void UNightFacade::SendRenderDynamicData_Concurrent()
{
    Super::SendRenderDynamicData_Concurrent();
    if(!Joined || !GetSceneProxy())return;
    const uint32 Mask=VisibleSections();
    auto* Render=static_cast<NightFront::FFacadeProxy*>(GetSceneProxy());
    ENQUEUE_RENDER_COMMAND(NightBrokenWalls)([Render,Mask](FRHICommandListImmediate&)
    {
        Render->SetMask(Mask);
    });
}
