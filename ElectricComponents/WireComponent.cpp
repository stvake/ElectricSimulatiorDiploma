#include "WireComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"

AWireComponent::AWireComponent()
{
    // Second leg
    Leg2Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leg2Mesh"));
    Leg2Mesh->SetupAttachment(RootComponent);
    Leg2Mesh->SetCollisionProfileName(TEXT("NoCollision")); // collision handled by HitboxComp

    // Wire body
    WireBodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WireBodyMesh"));
    WireBodyMesh->SetupAttachment(RootComponent);
    WireBodyMesh->SetCollisionProfileName(TEXT("NoCollision"));

    // Insulation cover
    IsolatingCoverMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("IsolatingCoverMesh"));
    IsolatingCoverMesh->SetupAttachment(RootComponent);
    IsolatingCoverMesh->SetCollisionProfileName(TEXT("NoCollision"));

    // Smoothing spheres - sphere 1 (anchored over the first leg)
    SmoothingSphere1 = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SmoothingSphere1"));
    SmoothingSphere1->SetupAttachment(RootComponent);
    SmoothingSphere1->SetCollisionProfileName(TEXT("NoCollision"));
    SmoothingSphere1->SetRelativeScale3D(FVector(0.05f, 0.05f, 0.05f));
    float sphere1_z = MainMeshComp->Bounds.BoxExtent.Z * 2.0f - SmoothingSphere1->Bounds.BoxExtent.Z;
    FVector sphere1_loc = FVector(MainMeshComp->GetRelativeLocation().X, MainMeshComp->GetRelativeLocation().Y, sphere1_z);
    SmoothingSphere1->SetRelativeLocation(sphere1_loc);

    // Smoothing sphere 2 (anchored over the second leg; positioned in OnConstruction)
    SmoothingSphere2 = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SmoothingSphere2"));
    SmoothingSphere2->SetupAttachment(RootComponent);
    SmoothingSphere2->SetCollisionProfileName(TEXT("NoCollision"));
    SmoothingSphere2->SetRelativeScale3D(FVector(0.05f, 0.05f, 0.05f));
}

void AWireComponent::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);

    // Total physical distance between the two legs
    float TotalDistance = (WireLengthHoles - 1) * GridSpacing;
    float BaseMeshLength = 100.0f; // base mesh length shared by body and cover

    // Position Leg2 along the X axis and align its smoothing sphere
    if (Leg2Mesh && SmoothingSphere2)
    {
        Leg2Mesh->SetRelativeLocation(FVector(TotalDistance, 0.0f, 0.0f));
        float sphere2_z = Leg2Mesh->Bounds.BoxExtent.Z * 2.0f - SmoothingSphere2->Bounds.BoxExtent.Z;
        FVector sphere2_loc = FVector(TotalDistance, 0.0f, sphere2_z);
        SmoothingSphere2->SetRelativeLocation(sphere2_loc);
    }

    // Place and scale the wire body so it spans the leg-to-leg distance
    if (WireBodyMesh)
    {
        WireBodyMesh->SetRelativeLocation(FVector(0, 0.0, BodyHeightOffset));
        WireBodyMesh->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));

        // After the -90 deg pitch, Z scale drives length; X / Y drive thickness
        WireBodyMesh->SetRelativeScale3D(FVector(0.05f, 0.05f, TotalDistance / BaseMeshLength));
    }

    // Insulation cover sits slightly inset from each end, exposing bare metal at the legs
    if (IsolatingCoverMesh)
    {
        float ExposedLength = 3.0f; // bare wire exposed at each end

        // Floor the cover length so very short wires still get a visible sliver
        float CoverLength = FMath::Max(0.1f, TotalDistance - (ExposedLength * 2.0f));

        IsolatingCoverMesh->SetRelativeLocation(FVector(ExposedLength, 0.0f, BodyHeightOffset));
        IsolatingCoverMesh->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));

        // Slightly thicker than the bare wire (0.065 vs 0.05); Z scales to cover length
        IsolatingCoverMesh->SetRelativeScale3D(FVector(0.065f, 0.065f, CoverLength / BaseMeshLength));
    }

    // Resize the hitbox so the player can click anywhere along the wire
    if (HitboxComp)
    {
        HitboxComp->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));

        const float LegHalfThickness = 2.0f;
        const float ExtraClickPadding = 1.0f;

        // X: span both legs plus padding
        float CenterX = TotalDistance / 2.0f;
        float ExtentX = (TotalDistance / 2.0f) + LegHalfThickness + ExtraClickPadding;

        // Y: just the wire thickness plus padding
        float ExtentY = LegHalfThickness + ExtraClickPadding;

        // Z: floor up to slightly above the raised wire body
        float CenterZ = BodyHeightOffset / 2.0f;
        float ExtentZ = (BodyHeightOffset / 2.0f) + LegHalfThickness + 2.0f;

        HitboxComp->SetRelativeLocation(FVector(CenterX, 0.0f, CenterZ));
        HitboxComp->SetBoxExtent(FVector(ExtentX, ExtentY, ExtentZ));
    }
}

void AWireComponent::BeginPlay()
{
    Super::BeginPlay();

    if (IsolatingCoverMesh)
    {
        DynamicMat = IsolatingCoverMesh->CreateAndSetMaterialInstanceDynamic(0);
        if (DynamicMat)
            DynamicMat->SetVectorParameterValue(FName("CoverColor"), CoverColor);
    }
}

TMap<FString, FString> AWireComponent::GetEditableProperties() const
{
    TMap<FString, FString> Props;
    Props.Add("WireLengthHoles", FString::Printf(TEXT("%g"), static_cast<float>(WireLengthHoles)));
    // Color channels in linear 0..1
    Props.Add("CoverColor.R", FString::Printf(TEXT("%g"), CoverColor.R));
    Props.Add("CoverColor.G", FString::Printf(TEXT("%g"), CoverColor.G));
    Props.Add("CoverColor.B", FString::Printf(TEXT("%g"), CoverColor.B));
    return Props;
}

void AWireComponent::SetProperties(const TMap<FString, float>& Props)
{
    if (const float* Val = Props.Find("WireLengthHoles"))
    {
        WireLengthHoles = FMath::Max(FMath::RoundToInt(*Val), 2);
        if (*Val < 3)
            IsolatingCoverMesh->SetVisibility(false);

        FTransform DummyTransform = GetActorTransform();
        OnConstruction(DummyTransform);

        // Clamp each color channel to the valid linear range before assembling
        const float R = Props.Contains("CoverColor.R") ? FMath::Clamp(*Props.Find("CoverColor.R"), 0.f, 1.f) : CoverColor.R;
        const float G = Props.Contains("CoverColor.G") ? FMath::Clamp(*Props.Find("CoverColor.G"), 0.f, 1.f) : CoverColor.G;
        const float B = Props.Contains("CoverColor.B") ? FMath::Clamp(*Props.Find("CoverColor.B"), 0.f, 1.f) : CoverColor.B;
        CoverColor = FLinearColor(R, G, B, 1.f);
        if (DynamicMat)
            DynamicMat->SetVectorParameterValue(FName("CoverColor"), CoverColor);
    }
}
