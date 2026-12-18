#include "PaddleVenue.h"
#include "PaddleGoalShow.h"

#include "PaddleArena.h"
#include "PaddleCourtStyle.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"

namespace PaddleVenue
{
    void FShapes::Lathe(V A, V B, double R0, double R1, C Color, int Sides, bool Caps)
    {
        auto& Mesh = Parts.FindOrAdd(Color);
        const V Axis = (B-A).GetSafeNormal();
        const V U = (FMath::Abs(Axis.Z)>.9 ? X : Z).Cross(Axis).GetSafeNormal();
        const V W = Axis.Cross(U);
        V Prev = U;
        for (int I=1; I<=Sides; ++I)
        {
            const double T = UE_TWO_PI*I/Sides;
            const V Next = U*FMath::Cos(T) + W*FMath::Sin(T);
            const V P = A+Prev*R0, Q = A+Next*R0, R = B+Next*R1, S = B+Prev*R1;
            if (R1 == 0) Mesh.AddTriangle(P,Q,B);
            else Mesh.AddFace(P,Q,R,S);
            if (Caps)
            {
                Mesh.AddTriangle(A,Q,P);
                if (R1 > 0) Mesh.AddTriangle(B,S,R);
            }
            Prev = Next;
        }
    }

    void FShapes::Round(V Center, V Radius, C Color, int Sides)
    {
        // Four bands with single-vertex poles give the painted, faceted silhouettes.
        auto& Mesh = Parts.FindOrAdd(Color);
        const V Pole = Radius.Z*Z;
        for (int I=0; I<Sides; ++I)
        {
            const V A = Radial(UE_TWO_PI*I/Sides)*Radius, B = Radial(UE_TWO_PI*(I+1)/Sides)*Radius;
            const V P = Center+.72*(A-Pole), Q = Center+.72*(B-Pole);
            const V R = Center+.72*(B+Pole), S = Center+.72*(A+Pole);
            Mesh.AddTriangle(Center-Pole,Q,P);
            Mesh.AddFace(P,Q,Center+B,Center+A);
            Mesh.AddFace(Center+A,Center+B,R,S);
            Mesh.AddTriangle(S,R,Center+Pole);
        }
    }

    void FScene::Rail(V A, V B, double Height, C Color, int Posts)
    {
        for (int I=0; I<=Posts; ++I)
        {
            const V P = FMath::Lerp(A,B,double(I)/Posts);
            Beam(P,P+Height*Z, I%4==0 ? 9 : 5,Color);
        }
        for (double H : {14.,Height}) Beam(A+H*Z,B+H*Z,10,Color);
    }

    void FScene::Watch(V Seat, V Facing, double Scale, bool Standing)
    {
        const C Coats[] = {Linen,Sea,Navy,Clay,Red,Pine,{237,172,49},{104,141,174}};
        const C Skin[] = {{236,179,128},{180,115,78},{119,72,48}};
        const C Jacket = Coats[Random.RandRange(0,7)], Face = Skin[Random.RandRange(0,2)];
        const C Hair = Random.RandRange(0,2)==0 ? Oak : Iron;
        const double S = Scale*(1.+Jitter(.07));
        const V F = Facing.RotateAngleAxis(Jitter(14),Z)*S, Side = Z.Cross(F), Up = S*Z;
        const V Hip = Seat+(Standing ? 88 : 10)*Up;
        const V Neck = Hip + 58*Up + (Standing ? 0. : 7.)*F;
        People.Lathe(Hip,Neck,20,24,Jacket,8);
        People.Ball(Neck+19*Up,18*S,Face);
        People.Round(Neck+28*Up-3*F,{19*S,19*S,13*S},Hair);
        if (Random.RandRange(0,4)==0) People.Round(Neck+27*Up+10*F,{21*S,20*S,5*S},Jacket);
        for (double D : {-1.,1.})
        {
            const V Thigh = Hip+10*D*Side, Knee = Thigh+(Standing ? -40*Up : 40*F);
            const V Foot = Knee-40*Up+Jitter(6)*F;
            People.Beam(Thigh,Knee,17*S,Navy);
            People.Beam(Knee,Foot,15*S,Navy);
            People.Beam(Foot-3*F,Foot+14*F,14*S,Iron,10*S);
            const V Shoulder = Neck+22*D*Side-7*Up;
            const V Elbow = Shoulder-27*Up+8*F;
            const V Hand = Elbow+(Standing ? 25*F : 19*F-15*Up)-7*D*Side;
            People.Beam(Shoulder,Elbow,14*S,Jacket);
            People.Beam(Elbow,Hand,11*S,Jacket);
            People.Ball(Hand,7*S,Face);
        }
    }

    void FScene::Pot(V Base, double R, bool Flowers)
    {
        const V Rim = Base+1.6*R*Z;
        Lathe(Base,Rim,.63*R,R,Clay,10);
        Lathe(Rim-.2*R*Z,Rim,1.08*R,1.08*R,Oak,10);
        if (!Flowers) { Plant(Rim,2.4*R); return; }
        Ball(Rim+.3*R*Z,R,Pine);
        for (int I=0; I<10; ++I)
            Ball(Rim+R*(.93*Radial(I*2.4)+(.61+Jitter(.47))*Z),R*.35,I%3 ? C(207,53,102) : Linen);
    }

    void FScene::Plant(V Base, double H, bool Palm)
    {
        // Bent fronds with a central crease. Separate leaflets give palms a
        // broken edge against the windows without alpha sorting or textures.
        V Crown = Base;
        if (Palm)
        {
            const V Bend = Jitter(.12)*X + Jitter(.12)*Y;
            V Last = Base;
            for (int J=1; J<=9; ++J)
            {
                const double T = J/9.;
                Crown = Base+H*(T*Z+T*T*Bend);
                Lathe(Last,Crown,H*(.032-.012*T),H*(.029-.012*T),J%2 ? Walnut : C(136,102,56),9);
                const V Ring = Crown-.006*H*Z;
                Lathe(Ring,Crown,H*(.034-.012*T),H*(.032-.012*T),C(148,119,74),10,false);
                Last = Crown;
            }
        }
        // Reserve the midrib finish before holding a reference to a leaf mesh.
        if (Palm) Parts.FindOrAdd(Leaf);
        const int Count = Palm ? 12 : 11;
        for (int I=0; I<Count; ++I)
        {
            const V F = Radial(2.4*I+Jitter(.13)), Side = Z.Cross(F);
            const double Reach = H*(Palm ? .49+Jitter(.12) : .59+Jitter(.32));
            const double Lift = H*(Palm ? .41+Jitter(.19) : 1.18+Jitter(.38));
            const double Drop = H*(Palm ? .47 : .74);
            const C Color = I%3==0 ? Pine : I%3==1 ? Leaf : Lime;
            auto& Mesh = Parts.FindOrAdd(Color);
            const auto Stem = [&](double T) { return Crown + Reach*T*F + (Lift*T-Drop*T*T)*Z; };
            const int Steps = Palm ? 11 : 4;
            for (int J=0; J<Steps; ++J)
            {
                const double T = double(J)/Steps;
                const V A = Stem(T), B = Stem(T+1./Steps);
                const double W = (.18+.82*FMath::Sin(UE_PI*(T+.5/Steps)))*H*(Palm ? .079 : .12);
                if (Palm) Beam(A,B,.005*H,Leaf);
                for (double D : {-1.,1.})
                {
                    if (Palm)
                    {
                        // A pair of narrow, folded leaflets shares each span of rachis.
                        const V Edge = A+W*(Side*D+.88*F-.42*Z);
                        const V Ridge = Edge+.05*H*F+.006*H*Z;
                        const V Tip = Edge+.077*H*F-.025*H*Z;
                        const V Root = FMath::Lerp(A,B,.93);
                        auto& Blade = Parts.FindChecked(J>=8 && I%2 ? Leaf : Color);
                        for (double Face : {-1.,1.})
                        {
                            const V L = Face>0 ? Root : A, R = Face>0 ? A : Root;
                            Blade.AddTriangle(L,R,Ridge);
                            Blade.AddTriangle(R,Tip,Ridge);
                            Blade.AddTriangle(L,Ridge,Tip);
                        }
                        continue;
                    }
                    const V Tip = W*(Side*D+.13*F-.46*Z);
                    const V P = A+Tip, Q = B+Tip*.91;
                    Mesh.AddFace(A,B,Q,P);
                    Mesh.AddFace(P,Q,B,A);
                }
            }
        }
    }
}

bool APaddleScenicCourt::LoadScenery()
{
    static TMap<EPaddleVisualStyle,TWeakObjectPtr<UTexture2D>> Maps;
    auto& Cached = Maps.FindOrAdd(GetStyle());
    if (!Cached.IsValid())
    {
        const FString Name = FString(PaddleStyle::GetName(GetStyle())).Replace(TEXT(" "),TEXT(""));
        Cached = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectContentDir()/TEXT("PaddleLeague/Venues")/(Name+TEXT(".png")));
    }
    CoastMap = Cached.Get();
    return CoastMap != nullptr;
}

double APaddleScenicCourt::ViewMargin(const FVector& Eye) const
{
    return FMath::Min(APaddleArena::RecessHalfLength+200.-FMath::Abs(Eye.X),
        APaddleArena::RecessHalfWidth+200.-FMath::Abs(Eye.Y));
}

void APaddleOutdoorSample::BuildScenery()
{
    PaddleVenue::FScene Site;
    using Finish = PaddleScenery::EFinish;
    using namespace PaddleVenue;
    if (GetStyle()!=EPaddleVisualStyle::PocketLeague && GetStyle()!=EPaddleVisualStyle::Kiln)
    {
        Site.Coat(Finish::Wood,{Oak,Walnut});
        Site.Coat(Finish::Alloy,{Iron,Brass});
        Site.Coat(Finish::Foliage,{Leaf,Lime,Pine});
        Site.Coat(Finish::Plaster,{Clay});
    }
    switch (GetStyle())
    {
    case EPaddleVisualStyle::Cove: Site.Cove(); break;
    case EPaddleVisualStyle::Glasshouse: Site.Glasshouse(); break;
    case EPaddleVisualStyle::PocketLeague: Site.PocketLeague(); break;
    case EPaddleVisualStyle::Soundcheck: Site.Soundcheck(); break;
    case EPaddleVisualStyle::BlueHour: Site.BlueHour(); break;
    case EPaddleVisualStyle::Kiln: Site.Kiln(); break;
    case EPaddleVisualStyle::PaperValley: Site.PaperValley(); break;
    case EPaddleVisualStyle::NightMail: Site.NightMail(); break;
    case EPaddleVisualStyle::Totality: Site.Totality(); break;
    default: checkNoEntry(); return;
    }
    for (auto* Group : {static_cast<FShapes*>(&Site), &Site.Unshadowed})
    {
        for (auto& Pair : Group->Parts)
        {
            // A batch may mix box faces and revolved parts. In that case
            // use the projected timber coordinates across the entire batch.
            if (Pair.Value.UV0.Num()!=Pair.Value.Vertices.Num()) Pair.Value.UV0.Reset();
            PaddleScenery::Add(*this,Pair.Value,ColorMaterial,FLinearColor::FromSRGBColor(Pair.Key),
                Group->Finishes.FindRef(Pair.Key),Group==&Site ?
                PaddleVisuals::EMeshRole::Shaded : PaddleVisuals::EMeshRole::Visual);
        }
    }
    for (const auto& Head : Site.Dishes)
    {
        auto* Pivot = NewObject<USceneComponent>(this);
        AddInstanceComponent(Pivot);
        Pivot->SetupAttachment(GetRootComponent());
        Pivot->SetRelativeLocation(Head.Hub);
        Pivot->RegisterComponent();
        for (const auto& Part : Head.Parts)
        {
            auto* Mesh = PaddleScenery::Add(*this,Part.Value,ColorMaterial,FLinearColor::FromSRGBColor(Part.Key),
                Site.Finishes.FindRef(Part.Key));
            Mesh->SetCastShadow(true);
            Mesh->AttachToComponent(Pivot,FAttachmentTransformRules::KeepWorldTransform);
        }
        auto* Beacon = PaddleVisuals::AddMesh(*this,Head.Beacon.Parts.FindChecked(Red),GlowMaterial,FLinearColor::FromSRGBColor(Red)*4.f);
        Beacon->AttachToComponent(Pivot,FAttachmentTransformRules::KeepWorldTransform);
        GoalShow->AddDish(*Pivot,Head.Axis,*CastChecked<UMaterialInstanceDynamic>(Beacon->GetMaterial(0)));
    }
    for (const auto& Pair : Site.People.Parts)
        Crowd.Add(PaddleVisuals::AddMesh(*this,Pair.Value,ColorMaterial,FLinearColor::FromSRGBColor(Pair.Key)));
    for (const auto& Pair : Site.Flames.Parts)
    {
        Flames.Add(PaddleVisuals::AddMesh(*this,Pair.Value,GlowMaterial,FLinearColor::FromSRGBColor(Pair.Key)*2.65f));
        FlameRest.Add(Pair.Value.Vertices);
    }
    for (const auto& Pair : Site.Lights.Parts)
        PaddleVisuals::AddMesh(*this,Pair.Value,GlowMaterial,FLinearColor::FromSRGBColor(Pair.Key)*4.f);
}
