#include "PaddleDemolition.h"
#include "PaddleVisuals.h"
#include "ProceduralMeshComponent.h"

APaddleDemolition::APaddleDemolition()
{
    PrimaryActorTick.bCanEverTick = true;
    Burst = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Burst"));
    SetRootComponent(Burst);
    Burst->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Burst->SetCollisionResponseToAllChannels(ECR_Ignore);
    Burst->SetGenerateOverlapEvents(false);
    Burst->SetCanEverAffectNavigation(false);
    Burst->SetCastShadow(false);
    Burst->SetMaterial(0,PaddleVisuals::FindGlowMaterial());
    Burst->SetMaterial(1,PaddleVisuals::FindGlowMaterial());
    Burst->SetMaterial(2,PaddleVisuals::FindColorMaterial());
}

void APaddleDemolition::BeginPlay()
{
    Super::BeginPlay();
    DrawBurst();
    PaddleVisuals::SetColor(*Burst,Burst->GetMaterial(0),FLinearColor(6.f,2.1f,.32f),0);
    PaddleVisuals::SetColor(*Burst,Burst->GetMaterial(1),FLinearColor(2.4f,.18f,.015f),1);
    PaddleVisuals::SetColor(*Burst,Burst->GetMaterial(2),FLinearColor(.085f,.073f,.09f),2);
}

void APaddleDemolition::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age += DeltaSeconds;
    if (Age >= .65f) Destroy();
    else DrawBurst();
}

void APaddleDemolition::DrawBurst()
{
    using PaddleVisuals::FMesh;
    FMesh Flash, Fire, Smoke;
    const double T = Age;
    const FVector Up = FVector::UpVector;
    const auto Puff = [&](FMesh& Mesh, FVector Center, double Radius)
    {
        // Two staggered rings around a pair of poles give each puff a faceted silhouette.
        const auto Point = [&](int32 I, double Level)
        {
            const double A = (I + .25*Level)*UE_TWO_PI/6.;
            return Center + Radius*FVector(.9*FMath::Cos(A),.9*FMath::Sin(A),.45*Level);
        };
        for (int32 I=0; I<6; ++I)
        {
            const FVector A = Point(I,1.), B = Point(I+1,1.), C = Point(I,-1.), D = Point(I+1,-1.);
            Mesh.AddTriangle(A,B,Center+Up*Radius);
            Mesh.AddTriangle(D,C,Center-Up*Radius);
            Mesh.AddTriangle(C,D,A);
            Mesh.AddTriangle(A,D,B);
        }
    };
    const double Expand = 1.-FMath::Square(1.-FMath::Min(1.,T/.16));
    Puff(Flash,Up*(12.+T*130.),(24.+52.*Expand)*(1.-FMath::SmoothStep(.04,.21,T)));
    FRandomStream Random(4931);
    for (int32 I=0; I<10; ++I)
    {
        const double A = I*UE_TWO_PI/10.;
        const FVector Radial(FMath::Cos(A),FMath::Sin(A),0);
        const FVector Out = Radial + Up*Random.FRandRange(-.1f,1.25f);
        const double Scale = Random.FRandRange(.65f,1.1f);
        const double Burn = 1.-FMath::SmoothStep(.08,.33*Scale,T);
        Puff(Fire,Out*(9.+Expand*50.)*Scale + Up*T*116.,(14.+Expand*32.)*Scale*Burn);
        const double Ash = FMath::SmoothStep(.08,.24,T)*(1.-FMath::SmoothStep(.27,.65*Scale,T));
        Puff(Smoke,Out*(32.+116.*T)*Scale + Up*(20.+196.*T),34.*Scale*Ash);
    }
    // A flat pressure ring and incandescent fragments follow the flash.
    for (int32 I=0; I<32; ++I)
    {
        const double Angle = I*UE_TWO_PI/32.;
        const FVector Radial(FMath::Cos(Angle),FMath::Sin(Angle),0);
        const double Ring = 1.-FMath::SmoothStep(.07,.26,T);
        const double Radius = 36.+650.*FMath::Min(T,.26);
        Fire.AddBox(Radial*Radius,Radial.Rotation().Quaternion(),{3.*Ring,Radius*.099,2.*Ring});
        const FVector Velocity = Radial*Random.FRandRange(330.f,780.f) + Up*Random.FRandRange(120.f,650.f);
        const FVector Position = Velocity*T - Up*(490.*T*T);
        const double Size = 1.-FMath::SmoothStep(.11,double(Random.FRandRange(.26f,.57f)),T);
        // Taper each shard along its ballistic path.
        const FQuat Axis = (Velocity-Up*(980.*T)).Rotation().Quaternion();
        const FVector Tail = Position - Axis.GetAxisX()*(Size*32.);
        const FVector Tip = Position + Axis.GetAxisX()*(Size*6.);
        const FVector Across = Axis.GetAxisY()*(Size*2.), Tall = Axis.GetAxisZ()*(Size*2.);
        const FVector Edge[] = {Across,Tall,-Across,-Tall};
        for (int32 J=0; J<4; ++J)
        {
            const FVector A = Position + Edge[J], B = Position + Edge[(J+1)%4];
            Flash.AddTriangle(A,B,Tip);
            Flash.AddTriangle(B,A,Tail);
        }
    }
    int32 Slot = 0;
    for (const FMesh* Mesh : {&Flash,&Fire,&Smoke})
    {
        if (Burst->GetNumSections() <= Slot) Mesh->WriteTo(*Burst,false,Slot);
        else Burst->UpdateMeshSection_LinearColor(Slot,Mesh->Vertices,Mesh->Normals,{},{},{});
        ++Slot;
    }
}
