#include "PaddleFitCheck.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Count.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "PaddleBall.h"
#include "PaddleCar.h"
#include "PhysicsEngine/BodyInstance.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshResources.h"

namespace
{
    FString Cm(double Value) { return FString::Printf(TEXT("%.2f cm"), Value); }
    FString Vec(const FVector& V) { return FString::Printf(TEXT("(%.2f, %.2f, %.2f)"), V.X, V.Y, V.Z); }
    const TCHAR* HubNames[] = {TEXT("left rear"), TEXT("left front"), TEXT("right rear"), TEXT("right front")};

    // Every primitive attached below Parent, at any depth.
    TArray<UPrimitiveComponent*> PartsBelow(const USceneComponent& Parent, TConstArrayView<const UPrimitiveComponent*> Skip = {})
    {
        TArray<USceneComponent*> Children;
        Parent.GetChildrenComponents(true, Children);
        TArray<UPrimitiveComponent*> Parts;
        for (USceneComponent* Child : Children)
        {
            auto* Part = Cast<UPrimitiveComponent>(Child);
            if (Part && !Skip.Contains(Part)) Parts.Add(Part);
        }
        return Parts;
    }

    FTransform RelativeTo(const USceneComponent& Part, const USceneComponent& Frame)
    {
        return Part.GetComponentTransform().GetRelativeTransform(Frame.GetComponentTransform());
    }

    int32 LodCount(const UPrimitiveComponent& Part)
    {
        const auto* Mesh = Cast<UStaticMeshComponent>(&Part);
        const UStaticMesh* Asset = Mesh ? Mesh->GetStaticMesh() : nullptr;
        const FStaticMeshRenderData* Data = Asset ? Asset->GetRenderData() : nullptr;
        return Data ? FMath::Max(1, Data->LODResources.Num()) : 1;
    }

    bool ReadLod(const UPrimitiveComponent& Part, const FTransform& ToFrame, int32 Lod, PaddleFit::FGeometry& Out)
    {
        const int32 Base = Out.Vertices.Num();
        if (const auto* Mesh = Cast<UStaticMeshComponent>(&Part))
        {
            const UStaticMesh* Asset = Mesh->GetStaticMesh();
            const FStaticMeshRenderData* Data = Asset ? Asset->GetRenderData() : nullptr;
            if (!Data || Data->LODResources.IsEmpty()) return false;
            const FStaticMeshLODResources& Resources = Data->LODResources[FMath::Clamp(Lod, 0, Data->LODResources.Num() - 1)];
            const FPositionVertexBuffer& Positions = Resources.VertexBuffers.PositionVertexBuffer;
            // A cooked mesh without Allow CPU Access has no CPU copy.
            if (Positions.GetNumVertices() == 0 || !Positions.GetVertexData()) return false;
            for (uint32 Index = 0; Index < Positions.GetNumVertices(); ++Index)
            {
                Out.Vertices.Add(ToFrame.TransformPosition(FVector(Positions.VertexPosition(Index))));
            }
            TArray<uint32> Indices;
            Resources.IndexBuffer.GetCopy(Indices);
            for (uint32 Index : Indices) Out.Triangles.Add(Base + static_cast<int32>(Index));
            return true;
        }
        if (const auto* Procedural = Cast<UProceduralMeshComponent>(&Part))
        {
            bool bAny = false;
            for (int32 Section = 0; Section < Procedural->GetNumSections(); ++Section)
            {
                const FProcMeshSection* Mesh = const_cast<UProceduralMeshComponent*>(Procedural)->GetProcMeshSection(Section);
                if (!Mesh || !Mesh->bSectionVisible) continue;
                const int32 First = Out.Vertices.Num();
                for (const FProcMeshVertex& Vertex : Mesh->ProcVertexBuffer) Out.Vertices.Add(ToFrame.TransformPosition(Vertex.Position));
                for (uint32 Index : Mesh->ProcIndexBuffer) Out.Triangles.Add(First + static_cast<int32>(Index));
                bAny = true;
            }
            return bAny;
        }
        return false;
    }

    // Points on the triangles, about every 2 cm, so a large face that passes through a tyre is still caught.
    void SampleSurface(const PaddleFit::FGeometry& Geometry, TArray<FVector>& Out)
    {
        Out.Append(Geometry.Vertices);
        for (int32 Index = 0; Index + 2 < Geometry.Triangles.Num(); Index += 3)
        {
            const FVector A = Geometry.Vertices[Geometry.Triangles[Index]];
            const FVector B = Geometry.Vertices[Geometry.Triangles[Index + 1]];
            const FVector C = Geometry.Vertices[Geometry.Triangles[Index + 2]];
            const double Longest = FMath::Max3((B - A).Size(), (C - B).Size(), (A - C).Size());
            const int32 Steps = FMath::Clamp(FMath::CeilToInt(Longest / 2.0), 1, 64);
            for (int32 I = 0; I <= Steps; ++I)
            {
                for (int32 J = 0; I + J <= Steps; ++J)
                {
                    const double U = double(I) / Steps, V = double(J) / Steps;
                    Out.Add(A + (B - A) * U + (C - A) * V);
                }
            }
        }
    }

    bool IsEngineShape(const UPrimitiveComponent& Part)
    {
        const auto* Mesh = Cast<UStaticMeshComponent>(&Part);
        return Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Engine/"));
    }
}

void FPaddleFitReport::Add(const FString& Name, bool bPass, const FString& Expected, const FString& Actual)
{
    Checks.Add({Name, Expected, Actual, bPass ? EPaddleFitStatus::Pass : EPaddleFitStatus::Fail});
}

void FPaddleFitReport::AddUnavailable(const FString& Name, const FString& Expected, const FString& Why, bool bRequired)
{
    Checks.Add({Name, Expected, Why, EPaddleFitStatus::Unavailable, bRequired});
}

TArray<const FPaddleFitCheck*> FPaddleFitReport::MissingRequired() const
{
    TArray<const FPaddleFitCheck*> Missing;
    for (const FPaddleFitCheck& Check : Checks)
    {
        if (Check.Status == EPaddleFitStatus::Unavailable && Check.bRequired) Missing.Add(&Check);
    }
    return Missing;
}

TArray<const FPaddleFitCheck*> FPaddleFitReport::Find(const FString& Prefix) const
{
    TArray<const FPaddleFitCheck*> Found;
    for (const FPaddleFitCheck& Check : Checks)
    {
        if (Check.Name.StartsWith(Prefix)) Found.Add(&Check);
    }
    return Found;
}

int32 FPaddleFitReport::Count(EPaddleFitStatus Status) const
{
    return Algo::CountIf(Checks, [Status](const FPaddleFitCheck& Check) { return Check.Status == Status; });
}

FString FPaddleFitReport::ToText() const
{
    FString Text = FString::Printf(TEXT("%d passed, %d failed, %d unavailable\n"),
        Count(EPaddleFitStatus::Pass), Count(EPaddleFitStatus::Fail), Count(EPaddleFitStatus::Unavailable));
    for (const FPaddleFitCheck& Check : Checks)
    {
        const TCHAR* Status = Check.Status == EPaddleFitStatus::Pass ? TEXT("PASS")
            : Check.Status == EPaddleFitStatus::Fail ? TEXT("FAIL") : Check.bRequired ? TEXT("N/A (required)") : TEXT("N/A (optional)");
        Text += FString::Printf(TEXT("  %s  %s | expected %s | actual %s\n"), Status, *Check.Name, *Check.Expected, *Check.Actual);
    }
    return Text;
}

bool PaddleFit::ReadGeometry(const UPrimitiveComponent& Part, const FTransform& PartToFrame, FGeometry& Out)
{
    return ReadLod(Part, PartToFrame, 0, Out);
}

PaddleFit::FWheelShape PaddleFit::MeasureWheel(TConstArrayView<FVector> HubVertices)
{
    FWheelShape Shape;
    if (HubVertices.IsEmpty()) return Shape;
    FBox Box(ForceInit);
    TArray<FVector2D> Points;
    for (const FVector& Vertex : HubVertices)
    {
        Box += Vertex;
        Points.Add(FVector2D(Vertex.X, Vertex.Z));
    }
    // The outline seen along the axle: the convex hull in X and Z. Spokes and caps never reach it, so an oval,
    // dented or off-centre tyre shows as a spread of the hull's radii around the axle.
    Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
    TArray<FVector2D> Hull;
    const auto Cross = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); };
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        const int32 Start = Hull.Num();
        for (int32 Step = 0; Step < Points.Num(); ++Step)
        {
            const FVector2D& Point = Points[Pass == 0 ? Step : Points.Num() - 1 - Step];
            while (Hull.Num() >= Start + 2 && Cross(Hull[Hull.Num() - 2], Hull.Last(), Point) <= 1e-9) Hull.Pop();
            Hull.Add(Point);
        }
        Hull.Pop();
    }
    double Low = TNumericLimits<double>::Max(), High = 0;
    for (const FVector2D& Point : Hull)
    {
        Low = FMath::Min(Low, Point.Size());
        High = FMath::Max(High, Point.Size());
    }
    Shape.Sectors = Hull.Num();
    Shape.bValid = Hull.Num() >= 8;
    Shape.Radius = High;
    Shape.Roundness = Shape.bValid ? High - Low : 0;
    Shape.Centre = FVector2D((Box.Min.X + Box.Max.X) * 0.5, (Box.Min.Z + Box.Max.Z) * 0.5);
    Shape.AxleMin = Box.Min.Y;
    Shape.AxleMax = Box.Max.Y;
    // Width profile along the axle, in 0.5 cm slices: the largest radius around the centre in each. A slice between
    // two rings (a tyre wall) takes the smaller of its neighbours.
    const int32 Slices = FMath::Max(1, FMath::CeilToInt((Shape.AxleMax - Shape.AxleMin) / 0.5));
    Shape.Profile.Init(-1, Slices);
    for (const FVector& Vertex : HubVertices)
    {
        const int32 Slice = FMath::Clamp(FMath::FloorToInt((Vertex.Y - Shape.AxleMin) / 0.5), 0, Slices - 1);
        const double Radius = FVector2D(Vertex.X - Shape.Centre.X, Vertex.Z - Shape.Centre.Y).Size();
        Shape.Profile[Slice] = FMath::Max(Shape.Profile[Slice], Radius);
        Shape.CentreRadius = FMath::Max(Shape.CentreRadius, Radius);
    }
    TArray<double> Filled = Shape.Profile;
    for (int32 Slice = 0; Slice < Slices; ++Slice)
    {
        if (Filled[Slice] >= 0) continue;
        double Left = 0, Right = 0;
        for (int32 I = Slice - 1; I >= 0; --I) if (Filled[I] >= 0) { Left = Filled[I]; break; }
        for (int32 I = Slice + 1; I < Slices; ++I) if (Filled[I] >= 0) { Right = Filled[I]; break; }
        Shape.Profile[Slice] = FMath::Min(Left, Right);
    }
    return Shape;
}
PaddleFit::FBallShape PaddleFit::MeasureBall(TConstArrayView<FVector> Vertices)
{
    // Equal-area bands (by height) times 24 directions around.
    constexpr int32 Bands = 8, Around = 16;
    TArray<double> Outer;
    Outer.Init(-1, Bands * Around);
    FBallShape Shape;
    FBox Box(ForceInit);
    for (const FVector& Vertex : Vertices)
    {
        Box += Vertex;
        const double Radius = Vertex.Size();
        if (Radius < UE_KINDA_SMALL_NUMBER) continue;
        Shape.Highest = FMath::Max(Shape.Highest, Radius);
        const int32 Band = FMath::Clamp(FMath::FloorToInt((Vertex.Z / Radius + 1) * 0.5 * Bands), 0, Bands - 1);
        const int32 Turn = FMath::Clamp(FMath::FloorToInt((FMath::Atan2(Vertex.Y, Vertex.X) + UE_DOUBLE_PI) / (2 * UE_DOUBLE_PI) * Around), 0, Around - 1);
        double& Bin = Outer[Band * Around + Turn];
        Bin = FMath::Max(Bin, Radius);
    }
    TArray<double> Filled;
    for (double Value : Outer)
    {
        if (Value >= 0) Filled.Add(Value);
    }
    Shape.Bins = Outer.Num();
    Shape.FilledBins = Filled.Num();
    Shape.bValid = Filled.Num() >= Outer.Num() * 0.6;
    if (Filled.IsEmpty()) return Shape;
    Filled.Sort();
    Shape.Surface = Filled[Filled.Num() / 2];
    Shape.Lowest = Filled[0];
    Shape.Centre = Box.GetCenter();
    return Shape;
}

double PaddleFit::DistanceToTyre(const FVector& HubPoint, const FWheelShape& Tyre)
{
    // Distance to the stack of discs the profile describes, in (axle, radius) coordinates. Negative inside: how
    // far the point sits inside the disc at its position along the axle.
    const double Radial = FVector2D(HubPoint.X - Tyre.Centre.X, HubPoint.Z - Tyre.Centre.Y).Size();
    const int32 Slices = Tyre.Profile.Num();
    const double Width = Slices ? (Tyre.AxleMax - Tyre.AxleMin) / Slices : 0;
    double Best = TNumericLimits<double>::Max();
    for (int32 Slice = 0; Slice < Slices; ++Slice)
    {
        const double From = Tyre.AxleMin + Slice * Width, To = From + Width;
        const double Along = HubPoint.Y < From ? From - HubPoint.Y : HubPoint.Y > To ? HubPoint.Y - To : 0;
        const double Out = Radial - Tyre.Profile[Slice];
        if (Along == 0 && Out < 0) return Out;
        Best = FMath::Min(Best, FVector2D(Along, FMath::Max(Out, 0.0)).Size());
    }
    return Best;
}
void PaddleFit::CheckVisualOnly(const FString& Prefix, TConstArrayView<UPrimitiveComponent*> Parts, FPaddleFitReport& Report)
{
    TArray<FString> Colliding, Responding, Overlapping, Simulating, Navigation, Welded;
    for (const UPrimitiveComponent* Part : Parts)
    {
        const FString Name = Part->GetName();
        if (Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision) Colliding.Add(Name);
        int32 Channels = 0;
        // ECC_MAX also counts ECC_OverlapAll_Deprecated, which has no response slot.
        for (int32 Channel = 0; Channel < ECC_OverlapAll_Deprecated; ++Channel)
        {
            Channels += Part->GetCollisionResponseToChannel(static_cast<ECollisionChannel>(Channel)) != ECR_Ignore;
        }
        if (Channels) Responding.Add(FString::Printf(TEXT("%s (%d)"), *Name, Channels));
        if (Part->GetGenerateOverlapEvents() && Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision) Overlapping.Add(Name);
        if (Part->IsSimulatingPhysics()) Simulating.Add(Name);
        if (Part->CanEverAffectNavigation()) Navigation.Add(Name);
        const FBodyInstance* Body = Part->GetBodyInstance();
        if (Body && Body->WeldParent) Welded.Add(Name);
    }
    const auto Add = [&](const TCHAR* What, const TArray<FString>& Bad, const TCHAR* Expected)
    {
        Report.Add(FString::Printf(TEXT("%s visual-only: %s"), *Prefix, What), Bad.IsEmpty(),
            FString::Printf(TEXT("%s on all %d parts"), Expected, Parts.Num()),
            Bad.IsEmpty() ? FString(TEXT("all clear")) : FString::Join(Bad, TEXT(", ")));
    };
    Add(TEXT("collision"), Colliding, TEXT("NoCollision"));
    Add(TEXT("channel responses"), Responding, TEXT("ignore every channel"));
    Add(TEXT("overlap events"), Overlapping, TEXT("no overlap events"));
    Add(TEXT("physics"), Simulating, TEXT("not simulating"));
    Add(TEXT("navigation"), Navigation, TEXT("never affects navigation"));
    Add(TEXT("welding"), Welded, TEXT("not welded to the body"));
}

void PaddleFit::CheckCar(const APaddleCar& Car, FPaddleFitReport& Report, const FPaddleFitTolerances& Tol)
{
    const auto* Chassis = Cast<UBoxComponent>(Car.GetRootComponent());
    if (!Chassis) Chassis = Car.FindComponentByClass<UBoxComponent>();
    const USceneComponent* Root = Car.GetSkinRoot();
    if (!Chassis || !Root)
    {
        Report.Add(TEXT("Car components"), false, TEXT("chassis box and skin root"), TEXT("missing"));
        return;
    }

    // 1. The physics the art must fit. These guard the source of truth itself.
    const FVector Half(APaddleCar::HalfLength, APaddleCar::HalfWidth, APaddleCar::RoofHeight);
    const FVector Box = Chassis->GetUnscaledBoxExtent() * Chassis->GetComponentScale();
    Report.Add(TEXT("Chassis collision box half extents"), Box.Equals(Half, 0.01), Vec(Half), Vec(Box));

    // 2. Pivots: the skin root sits at the chassis origin, unrotated. Skins keep their design coordinates, and the
    // root and the hubs carry one uniform scale (APaddleCar::VisualScale) down to the hitbox.
    const double S = APaddleCar::VisualScale;
    const FPaddleCarLayout& Layout = Car.GetVisualLayout();
    const FVector Scaled(S);
    const FTransform RootToChassis = RelativeTo(*Root, *Chassis);
    Report.Add(TEXT("Skin root at chassis origin"), RootToChassis.GetLocation().Size() <= Tol.Pivot,
        Vec(FVector::ZeroVector), Vec(RootToChassis.GetLocation()));
    Report.Add(TEXT("Skin root unrotated at the visual scale"),
        RootToChassis.GetRotation().Equals(FQuat::Identity, 1e-4) && RootToChassis.GetScale3D().Equals(Scaled, 1e-4),
        FString::Printf(TEXT("rotation 0, scale %.4f"), S), FString::Printf(TEXT("rotation %s, scale %s"),
            *RootToChassis.Rotator().ToCompactString(), *Vec(RootToChassis.GetScale3D())));

    // 3. Hubs: left rear, left front, right rear, right front.
    const TArray<TObjectPtr<USceneComponent>>& Hubs = Car.GetWheelHubs();
    Report.Add(TEXT("Wheel hub count"), Hubs.Num() == 4, TEXT("4"), FString::FromInt(Hubs.Num()));
    const double Ground = -APaddleCar::RideHeight;
    TArray<FVector> HubRest;
    TArray<FWheelShape> Tyres;
    for (int32 Index = 0; Index < FMath::Min(Hubs.Num(), 4); ++Index)
    {
        const USceneComponent* Hub = Hubs[Index];
        const FString Name = FString::Printf(TEXT("Wheel %s"), HubNames[Index]);
        const double Side = Index < 2 ? -1.0 : 1.0, Axle = Index % 2 == 0 ? -1.0 : 1.0;
        const FVector Expected = FVector(Layout.AxleX(Axle), Side * Layout.TrackHalf,
            Layout.TyreRadius - APaddleCar::DesignRideHeight) * S;
        const FVector Location = Hub->GetRelativeLocation();
        HubRest.Add(Location);
        Report.Add(Name + TEXT(" hub position"), Location.Equals(Expected, Tol.Pivot), Vec(Expected), Vec(Location));
        Report.Add(Name + TEXT(" hub scale"), Hub->GetRelativeScale3D().Equals(Scaled, 1e-4), Vec(Scaled), Vec(Hub->GetRelativeScale3D()));

        const TArray<UPrimitiveComponent*> Parts = PartsBelow(*Hub);
        if (Parts.IsEmpty())
        {
            Report.Add(Name + TEXT(" parts"), false, TEXT("a tyre attached to the hub"), TEXT("nothing attached"));
            Tyres.Add({});
            continue;
        }
        // Imported wheels keep uniform scale; engine primitives (Classic's discs) are shaped by scaling.
        TArray<FString> Stretched;
        int32 Primitives = 0;
        for (const UPrimitiveComponent* Part : Parts)
        {
            if (IsEngineShape(*Part)) { ++Primitives; continue; }
            const FVector Scale = RelativeTo(*Part, *Hub).GetScale3D();
            if (!FMath::IsNearlyEqual(Scale.X, Scale.Y, 1e-3) || !FMath::IsNearlyEqual(Scale.Y, Scale.Z, 1e-3))
                Stretched.Add(FString::Printf(TEXT("%s %s"), *Part->GetName(), *Vec(Scale)));
        }
        if (Primitives == Parts.Num())
        {
            Report.AddUnavailable(Name + TEXT(" uniform scale"), TEXT("uniform scale on imported meshes"),
                FString::Printf(TEXT("%d engine primitives, shaped by scale; roundness checks the result"), Primitives), false);
        }
        else
        {
            Report.Add(Name + TEXT(" uniform scale"), Stretched.IsEmpty(), TEXT("uniform scale on imported meshes"),
                Stretched.IsEmpty() ? FString(TEXT("uniform")) : FString::Join(Stretched, TEXT(", ")));
        }

        int32 Lods = 1;
        for (const UPrimitiveComponent* Part : Parts) Lods = FMath::Max(Lods, LodCount(*Part));
        FWheelShape Tyre;
        for (int32 Lod = 0; Lod < Lods; ++Lod)
        {
            FGeometry Geometry;
            bool bRead = true;
            for (const UPrimitiveComponent* Part : Parts) bRead &= ReadLod(*Part, RelativeTo(*Part, *Hub), Lod, Geometry);
            const FString Label = Lods > 1 ? FString::Printf(TEXT("%s LOD%d"), *Name, Lod) : Name;
            const FWheelShape Shape = MeasureWheel(Geometry.Vertices);
            if (!bRead || !Shape.bValid)
            {
                Report.AddUnavailable(Label + TEXT(" geometry"), TEXT("readable tyre vertices"),
                    bRead ? TEXT("too few vertices around the axle") : TEXT("no CPU copy of the mesh (enable Allow CPU Access, or run in the editor)"));
                continue;
            }
            if (Lod == 0) Tyre = Shape;
            Report.Add(Label + TEXT(" radius"), FMath::Abs(Shape.Radius - Layout.TyreRadius) <= Tol.WheelRadius,
                Cm(Layout.TyreRadius), Cm(Shape.Radius));
            Report.Add(Label + TEXT(" roundness"), Shape.Roundness <= Tol.WheelRoundness,
                FString::Printf(TEXT("outer radius spread <= %s"), *Cm(Tol.WheelRoundness)),
                FString::Printf(TEXT("%s (outline radius %.2f..%.2f cm, %d outline points)"), *Cm(Shape.Roundness), Shape.Radius - Shape.Roundness, Shape.Radius, Shape.Sectors));
            Report.Add(Label + TEXT(" centred on hub"), Shape.Centre.Size() <= Tol.WheelCentre, TEXT("(0, 0) in X and Z"),
                FString::Printf(TEXT("(%.2f, %.2f)"), Shape.Centre.X, Shape.Centre.Y));
            if (Lod > 0) continue;
            // Lowest point at every spin angle: an oval or off-centre wheel bobs.
            double Worst = 0, WorstAngle = 0;
            for (double Spin = 0; Spin < 360; Spin += 15)
            {
                const FQuat Turn = FRotator(Spin, 0, 0).Quaternion();
                double Lowest = TNumericLimits<double>::Max();
                for (const FVector& Vertex : Geometry.Vertices) Lowest = FMath::Min(Lowest, Location.Z + S * Turn.RotateVector(Vertex).Z);
                if (FMath::Abs(Lowest - Ground) > FMath::Abs(Worst)) { Worst = Lowest - Ground; WorstAngle = Spin; }
            }
            Report.Add(Name + TEXT(" ground contact through a full turn"), FMath::Abs(Worst) <= Tol.GroundContact,
                FString::Printf(TEXT("lowest point at %s (ground at ride height) +/- %s"), *Cm(Ground), *Cm(Tol.GroundContact)),
                FString::Printf(TEXT("worst %+.2f cm at %.0f deg"), Worst, WorstAngle));
        }
        Tyres.Add(Tyre);
    }

    // 4. Body: everything under the skin root except the boost plumes.
    TArray<const UPrimitiveComponent*> Plumes;
    for (const UStaticMeshComponent* Plume : Car.GetBoostPlumes()) Plumes.Add(Plume);
    const TArray<UPrimitiveComponent*> BodyParts = PartsBelow(*Root, Plumes);
    FGeometry Body;
    TArray<FString> Unreadable;
    // Surface samples per part, so a clash can name the part.
    TArray<FVector> Samples;
    TArray<int32> SampleOwner;
    for (int32 PartIndex = 0; PartIndex < BodyParts.Num(); ++PartIndex)
    {
        FGeometry Part;
        if (!ReadGeometry(*BodyParts[PartIndex], RelativeTo(*BodyParts[PartIndex], *Chassis), Part))
        {
            Unreadable.Add(BodyParts[PartIndex]->GetName());
            continue;
        }
        const int32 Before = Samples.Num();
        SampleSurface(Part, Samples);
        for (int32 Index = Before; Index < Samples.Num(); ++Index) SampleOwner.Add(PartIndex);
        const int32 Base = Body.Vertices.Num();
        Body.Vertices.Append(Part.Vertices);
        for (int32 Index : Part.Triangles) Body.Triangles.Add(Base + Index);
    }
    if (BodyParts.IsEmpty() || Body.Vertices.IsEmpty())
    {
        Report.AddUnavailable(TEXT("Body geometry"), TEXT("readable body vertices"), BodyParts.IsEmpty()
            ? TEXT("nothing attached to the skin root besides the wheels; contact faces and steering clearance not measured")
            : TEXT("no CPU copy of any body mesh (run in the editor, or enable Allow CPU Access); contact faces and steering clearance not measured"));
    }
    else
    {
        if (!Unreadable.IsEmpty())
        {
            Report.AddUnavailable(TEXT("Body geometry (some parts)"), TEXT("every body part readable"),
                FString::Printf(TEXT("no CPU copy of %s (run in the editor, or enable Allow CPU Access); contact and clearance ignore them"), *FString::Join(Unreadable, TEXT(", "))));
        }
        const FBox Extent(Body.Vertices);
        const auto& Bounds = Layout.BodyBounds;
        const bool bDesign = Bounds.HalfWidth > 0;
        const auto Contact = [&](const TCHAR* Name, double Actual, double Target, bool bRoof = false)
        {
            const double Out = Actual - Target;
            const double Outward = Target >= 0 ? Out : -Out;
            Report.Add(FString::Printf(TEXT("Body %s against the %s"), Name,
                bDesign && (!bRoof || Bounds.RoofZ > 0) ? TEXT("body design") : TEXT("collision box")),
                Outward <= Tol.BodyOutside && Outward >= -Tol.BodyInside,
                FString::Printf(TEXT("%s, %s outside to %s inside"), *Cm(Target), *Cm(Tol.BodyOutside), *Cm(Tol.BodyInside)),
                FString::Printf(TEXT("%s (%+.2f cm %s)"), *Cm(Actual), FMath::Abs(Outward), Outward >= 0 ? TEXT("outside") : TEXT("inside")));
        };
        // Compare the visible body with its design. The chassis check above stays exact.
        const double Width = bDesign ? Bounds.HalfWidth * S : Half.Y;
        Contact(TEXT("front bumper"), Extent.Max.X, bDesign ? Bounds.FrontX * S : Half.X);
        Contact(TEXT("rear bumper"), Extent.Min.X, bDesign ? Bounds.RearX * S : -Half.X);
        Contact(TEXT("right side"), Extent.Max.Y, Width);
        Contact(TEXT("left side"), Extent.Min.Y, -Width);
        Contact(TEXT("roof"), Extent.Max.Z, Bounds.RoofZ > 0 ? Bounds.RoofZ * S : Half.Z, true);
        if (bDesign)
        {
            const double TargetRatio = 2. * Bounds.HalfWidth / (Bounds.FrontX - Bounds.RearX);
            const double ActualRatio = Extent.GetSize().Y / FMath::Max(Extent.GetSize().X, UE_SMALL_NUMBER);
            Report.Add(TEXT("Visible body width / length"), FMath::Abs(ActualRatio - TargetRatio) <= .01,
                FString::Printf(TEXT("%.3f +/- 0.01"), TargetRatio), FString::Printf(TEXT("%.3f"), ActualRatio));
        }
        const double Middle = (Extent.Max.Y + Extent.Min.Y) * 0.5;
        Report.Add(TEXT("Body centred left to right"), FMath::Abs(Middle) <= Tol.WheelCentre, Cm(0), Cm(Middle));

        // 5. Steering clearance: the body never cuts into a tyre at any steering angle or spin.
        for (int32 Index = 0; Index < Tyres.Num(); ++Index)
        {
            const bool bFront = HubRest[Index].X > 0;
            if (!Tyres[Index].bValid)
            {
                Report.AddUnavailable(FString::Printf(TEXT("Wheel %s clearance to the body%s"), HubNames[Index], bFront ? TEXT(" through steering") : TEXT("")),
                    FString::Printf(TEXT(">= %s"), *Cm(Tol.SteeringClearance)), FString::Printf(TEXT("tyre not measured: see Wheel %s geometry or parts"), HubNames[Index]));
                continue;
            }
            // Only body points that a tyre could reach at any steering angle.
            // Tyres are measured in hub space (design cm); the body samples are in chassis cm.
            const double Reach = S * FVector2D(Tyres[Index].Radius, FMath::Max(FMath::Abs(Tyres[Index].AxleMin), FMath::Abs(Tyres[Index].AxleMax))).Size() + 10.0;
            TArray<FVector> Near;
            TArray<int32> NearOwner;
            for (int32 Sample = 0; Sample < Samples.Num(); ++Sample)
            {
                if (FVector::DistSquared(Samples[Sample], HubRest[Index]) > Reach * Reach) continue;
                Near.Add(Samples[Sample]);
                NearOwner.Add(SampleOwner[Sample]);
            }
            double Closest = TNumericLimits<double>::Max(), ClosestSteer = 0;
            int32 ClosestSample = INDEX_NONE;
            for (double Steer = bFront ? -Tol.MaxSteer : 0; Steer <= (bFront ? Tol.MaxSteer : 0) + 1e-6; Steer += Tol.SteerStep)
            {
                const FQuat Unsteer = FRotator(0, Steer, 0).Quaternion().Inverse();
                for (int32 Sample = 0; Sample < Near.Num(); ++Sample)
                {
                    const double Distance = S * DistanceToTyre(Unsteer.RotateVector((Near[Sample] - HubRest[Index]) / S), Tyres[Index]);
                    if (Distance < Closest) { Closest = Distance; ClosestSteer = Steer; ClosestSample = Sample; }
                }
            }
            Report.Add(FString::Printf(TEXT("Wheel %s clearance to the body%s"), HubNames[Index], bFront ? TEXT(" through steering") : TEXT("")),
                Closest >= Tol.SteeringClearance,
                FString::Printf(TEXT(">= %s%s"), *Cm(Tol.SteeringClearance), bFront ? *FString::Printf(TEXT(" at -%.0f..%.0f deg"), Tol.MaxSteer, Tol.MaxSteer) : TEXT("")),
                Near.IsEmpty() ? FString(TEXT("no body within reach")) : FString::Printf(TEXT("%s at %.0f deg, nearest body point %s on %s (%d points within reach)"),
                    *Cm(Closest), ClosestSteer, *Vec(Near[ClosestSample]), *BodyParts[NearOwner[ClosestSample]]->GetName(), Near.Num()));
        }
    }

    // 6. Exhausts. The plumes are code-placed; visible outlets need the future body's sockets or tagged parts.
    const TArray<TObjectPtr<UStaticMeshComponent>>& Plume = Car.GetBoostPlumes();
    TArray<FString> Misplaced;
    for (int32 Index = 0; Index < Plume.Num(); ++Index)
    {
        const FVector At = RelativeTo(*Plume[Index], *Chassis).GetLocation();
        const double Side = Index < 2 ? -1.0 : 1.0;
        if (!FMath::IsNearlyEqual(At.Y, Side * Layout.ExhaustOffset * S, Tol.Exhaust) || !FMath::IsNearlyEqual(At.Z, Layout.ExhaustZ * S, Tol.Exhaust)
            || At.X > Layout.ExhaustX * S + Tol.Exhaust)
            Misplaced.Add(FString::Printf(TEXT("%s %s"), *Plume[Index]->GetName(), *Vec(At)));
    }
    Report.Add(TEXT("Boost plumes start at the exhausts"), Plume.Num() == 4 && Misplaced.IsEmpty(),
        FString::Printf(TEXT("4 plumes behind X %.2f at Y +/-%.2f, Z %.2f"), Layout.ExhaustX * S, Layout.ExhaustOffset * S, Layout.ExhaustZ * S),
        Plume.Num() != 4 ? FString::Printf(TEXT("%d plumes"), Plume.Num()) : Misplaced.IsEmpty() ? FString(TEXT("all aligned")) : FString::Join(Misplaced, TEXT(", ")));

    TArray<FVector> Outlets;
    for (const UPrimitiveComponent* Part : BodyParts)
    {
        const FTransform ToChassis = RelativeTo(*Part, *Chassis);
        if (Part->ComponentHasTag(TEXT("PaddleExhaust"))) Outlets.Add(ToChassis.GetLocation());
        if (const auto* Mesh = Cast<UStaticMeshComponent>(Part))
        {
            if (const UStaticMesh* Asset = Mesh->GetStaticMesh())
            {
                for (const UStaticMeshSocket* Socket : Asset->Sockets)
                {
                    if (Socket && Socket->SocketName.ToString().StartsWith(TEXT("Exhaust")))
                        Outlets.Add(ToChassis.TransformPosition(Socket->RelativeLocation));
                }
            }
        }
    }
    if (Outlets.IsEmpty())
    {
        Report.AddUnavailable(TEXT("Exhaust outlets on the boost origins"), TEXT("2 outlets marked on the body"),
            TEXT("none marked: add sockets named Exhaust_L/Exhaust_R to the body mesh, or tag the outlet parts PaddleExhaust"));
    }
    else
    {
        TArray<FString> Found;
        bool bAll = Outlets.Num() == 2;
        for (const double Side : {-1.0, 1.0})
        {
            const FVector Target = FVector(Layout.ExhaustX, Side * Layout.ExhaustOffset, Layout.ExhaustZ) * S;
            double Best = TNumericLimits<double>::Max();
            for (const FVector& Outlet : Outlets) Best = FMath::Min(Best, (Outlet - Target).Size());
            bAll &= Best <= Tol.Exhaust;
            Found.Add(FString::Printf(TEXT("%s off by %s"), Side < 0 ? TEXT("left") : TEXT("right"), *Cm(Best)));
        }
        Report.Add(TEXT("Exhaust outlets on the boost origins"), bAll,
            FString::Printf(TEXT("2 outlets within %s of (%.2f, +/-%.2f, %.2f)"), *Cm(Tol.Exhaust), Layout.ExhaustX * S, Layout.ExhaustOffset * S, Layout.ExhaustZ * S),
            FString::Printf(TEXT("%d marked; %s"), Outlets.Num(), *FString::Join(Found, TEXT(", "))));
    }

    // 7. Every skin part is visual only, plumes included.
    TArray<UPrimitiveComponent*> All = PartsBelow(*Root);
    for (const USceneComponent* Hub : Hubs) All.Append(PartsBelow(*Hub));
    CheckVisualOnly(TEXT("Car"), All, Report);
}

PaddleFit::FVerdict PaddleFit::Judge(const FPaddleFitReport& Report, const FString& Subject, bool bStrict)
{
    FVerdict Verdict;
    if (bStrict && Report.Checks.IsEmpty()) Verdict.Errors.Add(FString::Printf(TEXT("%s: no fit checks ran"), *Subject));
    for (const FPaddleFitCheck& Check : Report.Checks)
    {
        if (Check.Status == EPaddleFitStatus::Fail)
        {
            const FString Message = FString::Printf(TEXT("%s %s: expected %s, actual %s"), *Subject, *Check.Name, *Check.Expected, *Check.Actual);
            (bStrict ? Verdict.Errors : Verdict.Warnings).Add(Message);
        }
        else if (Check.Status == EPaddleFitStatus::Unavailable && Check.bRequired && bStrict)
        {
            Verdict.Errors.Add(FString::Printf(TEXT("%s %s could not be measured (needs %s): %s"), *Subject, *Check.Name, *Check.Expected, *Check.Actual));
        }
    }
    return Verdict;
}

void PaddleFit::CheckBall(const APaddleBall& Ball, FPaddleFitReport& Report, const FPaddleFitTolerances& Tol)
{
    const auto* Sphere = Cast<USphereComponent>(Ball.GetRootComponent());
    if (!Sphere) Sphere = Ball.FindComponentByClass<USphereComponent>();
    const USceneComponent* Root = Ball.GetSkinRoot();
    if (!Sphere || !Root)
    {
        Report.Add(TEXT("Ball components"), false, TEXT("collision sphere and skin root"), TEXT("missing"));
        return;
    }
    constexpr double Radius = APaddleBall::Radius;
    Report.Add(TEXT("Ball collision radius"), FMath::IsNearlyEqual(Sphere->GetScaledSphereRadius(), Radius, 0.01), Cm(Radius), Cm(Sphere->GetScaledSphereRadius()));
    const FTransform RootToBall = RelativeTo(*Root, *Sphere);
    Report.Add(TEXT("Ball skin root at the centre"), RootToBall.GetLocation().Size() <= Tol.Pivot, Vec(FVector::ZeroVector), Vec(RootToBall.GetLocation()));
    Report.Add(TEXT("Ball skin root unscaled"), RootToBall.GetScale3D().Equals(FVector::OneVector, 1e-4), TEXT("(1, 1, 1)"), Vec(RootToBall.GetScale3D()));

    const TArray<UPrimitiveComponent*> Parts = PartsBelow(*Root);
    FGeometry Shell;
    // Measure in the sphere's own axes: the ball spins, the skin turns with it.
    const FTransform Unspun(Sphere->GetComponentQuat(), Sphere->GetComponentLocation());
    TArray<FString> Unreadable;
    for (const UPrimitiveComponent* Part : Parts)
    {
        if (!ReadGeometry(*Part, Part->GetComponentTransform().GetRelativeTransform(Unspun), Shell)) Unreadable.Add(Part->GetName());
    }
    const FBallShape Shape = MeasureBall(Shell.Vertices);
    if (!Shape.bValid)
    {
        Report.AddUnavailable(TEXT("Ball shell geometry"), TEXT("readable shell vertices in most directions"),
            FString::Printf(TEXT("%d of %d directions%s"), Shape.FilledBins, Shape.Bins, Unreadable.IsEmpty() ? TEXT("; the shell mesh has too few vertices")
                : *FString::Printf(TEXT("; no CPU copy of %s (run in the editor, or enable Allow CPU Access)"), *FString::Join(Unreadable, TEXT(", ")))));
    }
    else
    {
        Report.Add(TEXT("Ball shell radius"), FMath::Abs(Shape.Surface - Radius) <= Tol.BallSurface,
            FString::Printf(TEXT("%s +/- %s"), *Cm(Radius), *Cm(Tol.BallSurface)), FString::Printf(TEXT("%s (median over %d directions)"), *Cm(Shape.Surface), Shape.FilledBins));
        Report.Add(TEXT("Ball shell has no flat spots"), Shape.Lowest >= Radius - Tol.BallSurface,
            FString::Printf(TEXT(">= %s in every direction"), *Cm(Radius - Tol.BallSurface)), Cm(Shape.Lowest));
        Report.Add(TEXT("Ball details stand proud by at most"), Shape.Highest <= Radius + Tol.BallProtrusion,
            FString::Printf(TEXT("<= %s"), *Cm(Radius + Tol.BallProtrusion)), Cm(Shape.Highest));
        Report.Add(TEXT("Ball shell centred"), Shape.Centre.Size() <= Tol.BallCentre, Vec(FVector::ZeroVector), Vec(Shape.Centre));
    }
    CheckVisualOnly(TEXT("Ball"), Parts, Report);
}

#endif
