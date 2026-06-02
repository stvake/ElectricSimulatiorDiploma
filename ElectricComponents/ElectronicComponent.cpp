#include "ElectronicComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/WidgetComponent.h"
#include "../Widgets/DetailsTooltipWidget.h"
#include "../Widgets/SimResultsWidget.h"

AElectronicComponent::AElectronicComponent()
{
    PrimaryActorTick.bCanEverTick = false;

    // Empty root
    RootComp = CreateDefaultSubobject<USceneComponent>(TEXT("RootComp"));
    RootComponent = RootComp;

    // Hitbox - clickable / grabbable zone
    HitboxComp = CreateDefaultSubobject<UBoxComponent>(TEXT("HitboxComp"));
    HitboxComp->SetupAttachment(RootComponent);
    HitboxComp->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    HitboxComp->SetBoxExtent(FVector(10.f, 10.f, 20.f));

    // Main mesh - collision delegated to HitboxComp
    MainMeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MainMeshComp"));
    MainMeshComp->SetupAttachment(RootComponent);
    MainMeshComp->SetCollisionProfileName(TEXT("NoCollision"));

    // Polarity widgets (+ / -)
    PlusWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("PlusWidgetComp"));
    PlusWidgetComp->SetupAttachment(RootComponent);
    PlusWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
    PlusWidgetComp->SetDrawAtDesiredSize(true);
    PlusWidgetComp->SetVisibility(false);

    MinusWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("MinusWidgetComp"));
    MinusWidgetComp->SetupAttachment(RootComponent);
    MinusWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
    MinusWidgetComp->SetDrawAtDesiredSize(true);
    MinusWidgetComp->SetVisibility(false);

    // Details inspection widget (shown while inspection key is held)
    DetailsWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("DetailsWidgetComp"));
    DetailsWidgetComp->SetupAttachment(RootComponent);
    DetailsWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
    DetailsWidgetComp->SetDrawAtDesiredSize(true);
    DetailsWidgetComp->SetVisibility(false);

    // Simulation results widget (globally toggled; can be pinned to HUD)
    SimResultsWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("SimResultsWidgetComp"));
    SimResultsWidgetComp->SetupAttachment(RootComponent);
    SimResultsWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
    SimResultsWidgetComp->SetDrawAtDesiredSize(true);
    SimResultsWidgetComp->SetVisibility(false);
}

////////////////////////////////////////////////////////////////////////
// Pin / socket helpers

FVector AElectronicComponent::GetPrimaryPinLocalOffset() const
{
    if (MainMeshComp && MainMeshComp->DoesSocketExist(PrimaryPinSocketName))
    {
        FTransform SocketTransform = MainMeshComp->GetSocketTransform(PrimaryPinSocketName, RTS_Actor);
        return SocketTransform.GetLocation();
    }
    return FVector::ZeroVector;
}

TArray<FVector> AElectronicComponent::GetAllPinWorldLocations() const
{
    TArray<FVector> PinLocations;
    if (!MainMeshComp) return PinLocations;

    TArray<UStaticMeshComponent*> AllMeshParts;
    TArray<USceneComponent*> Childs;
    RootComponent->GetChildrenComponents(true, Childs);
    for (USceneComponent* Child : Childs)
        if (UStaticMeshComponent* ChildMesh = Cast<UStaticMeshComponent>(Child))
            AllMeshParts.Add(ChildMesh);

    struct FSocketData { FName SocketName; FVector Location; };
    TArray<FSocketData> FoundSockets;

    for (UStaticMeshComponent* MeshPart : AllMeshParts)
        for (const FName& SocketName : MeshPart->GetAllSocketNames())
            if (SocketName.ToString().Contains(TEXT("Pin")))
                FoundSockets.Add({ SocketName, MeshPart->GetSocketLocation(SocketName) });

    FoundSockets.Sort([](const FSocketData& A, const FSocketData& B) {
        return A.SocketName.LexicalLess(B.SocketName);
    });

    for (const FSocketData& Data : FoundSockets)
        PinLocations.Add(Data.Location);

    return PinLocations;
}

////////////////////////////////////////////////////////////////////////
// Simulation virtuals (base stubs)

void AElectronicComponent::ReceiveSimulationData(float InVoltageDrop, float InCurrent) {}
void AElectronicComponent::ResetTransientDisplay() {}

TMap<FString, FString> AElectronicComponent::GetEditableProperties() const
{
    return TMap<FString, FString>();
}

TMap<FString, FString> AElectronicComponent::GetDefaultEditablePropertiesForClass(
    TSubclassOf<AElectronicComponent> ComponentClass)
{
    if (!ComponentClass) return TMap<FString, FString>();
    AElectronicComponent* CDO = ComponentClass->GetDefaultObject<AElectronicComponent>();
    if (!CDO) return TMap<FString, FString>();
    return CDO->GetEditableProperties();
}

void AElectronicComponent::SetProperties(const TMap<FString, float>& Props)
{
    // Base class has no configurable electrical properties.
    // Subclasses override and read their specific keys.
}

////////////////////////////////////////////////////////////////////////
// BeginPlay

void AElectronicComponent::BeginPlay()
{
    Super::BeginPlay();

    OnBeginCursorOver.AddDynamic(this, &AElectronicComponent::MyHandleBeginCursorOver);
    OnEndCursorOver.AddDynamic(this, &AElectronicComponent::MyHandleEndCursorOver);

    // Snap polarity widgets to Pin_0 (-) and Pin_1 (+)
    if (bIsPolarized)
    {
        TArray<USceneComponent*> Childs;
        RootComponent->GetChildrenComponents(true, Childs);
        for (USceneComponent* Child : Childs)
        {
            if (UStaticMeshComponent* MeshPart = Cast<UStaticMeshComponent>(Child))
            {
                if (MeshPart->DoesSocketExist(TEXT("Pin_0")))
                {
                    MinusWidgetComp->AttachToComponent(MeshPart, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Pin_0"));
                    MinusWidgetComp->AddLocalOffset(FVector(0.f, 0.f, 15.f));
                }
                if (MeshPart->DoesSocketExist(TEXT("Pin_1")))
                {
                    PlusWidgetComp->AttachToComponent(MeshPart, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Pin_1"));
                    PlusWidgetComp->AddLocalOffset(FVector(0.f, 0.f, 15.f));
                }
            }
        }
    }

    // Local-space center of the actor's bounding box
    FVector Origin, BoxExtent;
    GetActorBounds(false, Origin, BoxExtent);
    const FVector LocalCenter = ActorToWorld().InverseTransformPosition(Origin);

    // Details tooltip sits at the component center
    DetailsWidgetComp->SetRelativeLocation(LocalCenter);

    // Sim results widget floats SimWidgetZOffset UE units above the center
    SimResultsWidgetComp->SetRelativeLocation(LocalCenter + FVector(0.f, 0.f, SimWidgetZOffset));

    // Cache design-time positions so ClampWidgetToScreen always resets from a clean baseline
    DetailsWidgetOriginalRelLoc = DetailsWidgetComp->GetRelativeLocation();
    SimResultsWidgetOriginalRelLoc = SimResultsWidgetComp->GetRelativeLocation();

    // Populate the details tooltip with static properties
    if (UDetailsTooltipWidget* Tooltip = Cast<UDetailsTooltipWidget>(DetailsWidgetComp->GetUserWidgetObject()))
        Tooltip->PopulateTooltip(ComponentName, GetElectricalProperties());

    // Stamp the component name onto the sim results widget
    if (USimResultsWidget* SimWidget = Cast<USimResultsWidget>(SimResultsWidgetComp->GetUserWidgetObject()))
        SimWidget->SetComponentLabel(ComponentName);
}

void AElectronicComponent::ClampWidgetToScreen(UWidgetComponent* WidgetComp, const FVector& OriginalRelLoc)
{
    // Always start from the canonical position so repeated calls don't drift
    WidgetComp->SetRelativeLocation(OriginalRelLoc);

    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;

    int32 VW, VH;
    PC->GetViewportSize(VW, VH);
    if (VW == 0 || VH == 0) return;

    FVector2D ScreenPos;
    if (!PC->ProjectWorldLocationToScreen(WidgetComp->GetComponentLocation(), ScreenPos))
        return; // behind the camera; leave at original

    // Pixel inset accounting for the widget's own rendered size
    const float MX = 160.f; // horizontal half-width
    const float MY = 80.f;  // vertical half-height

    const bool bInBounds =
        ScreenPos.X >= MX && ScreenPos.X <= VW - MX &&
        ScreenPos.Y >= MY && ScreenPos.Y <= VH - MY;

    if (bInBounds) return;

    const FVector2D Clamped(
        FMath::Clamp(ScreenPos.X, MX, static_cast<float>(VW) - MX),
        FMath::Clamp(ScreenPos.Y, MY, static_cast<float>(VH) - MY)
        );

    // Deproject the clamped screen point back to world at the same camera distance
    const float Depth = FVector::Dist(
        PC->PlayerCameraManager->GetCameraLocation(),
        WidgetComp->GetComponentLocation());

    FVector RayOrigin, RayDir;
    PC->DeprojectScreenPositionToWorld(Clamped.X, Clamped.Y, RayOrigin, RayDir);

    const FVector NewWorldLoc = RayOrigin + RayDir * Depth;
    WidgetComp->SetRelativeLocation(
        GetActorTransform().InverseTransformPosition(NewWorldLoc));
}

////////////////////////////////////////////////////////////////////////
// Cursor callbacks

void AElectronicComponent::MyHandleBeginCursorOver(AActor* TouchedActor)
{
    if (APlayerController* PC = Cast<APlayerController>(GetWorld()->GetFirstPlayerController()))
        PC->CurrentMouseCursor = EMouseCursor::Hand;
}

void AElectronicComponent::MyHandleEndCursorOver(AActor* TouchedActor)
{
    if (APlayerController* PC = Cast<APlayerController>(GetWorld()->GetFirstPlayerController()))
        PC->CurrentMouseCursor = EMouseCursor::Default;
}

////////////////////////////////////////////////////////////////////////
// Polarity UI

void AElectronicComponent::SetPolarityUIVisible(bool bVisible)
{
    if (!bIsPolarized) return;
    if (PlusWidgetComp)  PlusWidgetComp->SetVisibility(bVisible);
    if (MinusWidgetComp) MinusWidgetComp->SetVisibility(bVisible);
    NotifyOverrideWidgetChanged(bVisible);
}

////////////////////////////////////////////////////////////////////////
// Details UI

TArray<FElectricalProperty> AElectronicComponent::GetElectricalProperties() const
{
    return TArray<FElectricalProperty>();
}

void AElectronicComponent::UpdateDetailsWidget() const
{
    if (UDetailsTooltipWidget* Tooltip = Cast<UDetailsTooltipWidget>(DetailsWidgetComp->GetUserWidgetObject()))
        Tooltip->PopulateTooltip(ComponentName, GetElectricalProperties());
}

void AElectronicComponent::SetDetailsUIVisible(bool bVisible)
{
    if (DetailsWidgetComp)
    {
        if (bVisible)
            ClampWidgetToScreen(DetailsWidgetComp, DetailsWidgetOriginalRelLoc);
        DetailsWidgetComp->SetVisibility(bVisible);
    }
    NotifyOverrideWidgetChanged(bVisible);
}

////////////////////////////////////////////////////////////////////////
// Sim widget visibility logic

void AElectronicComponent::ApplySimWidgetVisibility()
{
    if (!SimResultsWidgetComp) return;
    // Visible iff user-toggled on AND not pinned AND no override widget is showing
    const bool bShouldShow = bSimWidgetVisible && !bSimWidgetPinned && (ActiveOverrideCount == 0);
    if (bShouldShow)
        ClampWidgetToScreen(SimResultsWidgetComp, SimResultsWidgetOriginalRelLoc);
    SimResultsWidgetComp->SetVisibility(bShouldShow);
}

void AElectronicComponent::NotifyOverrideWidgetChanged(bool bShown)
{
    ActiveOverrideCount = FMath::Max(0, ActiveOverrideCount + (bShown ? 1 : -1));
    ApplySimWidgetVisibility();
}

void AElectronicComponent::PushSimResultsText(const FString& Msg)
{
    LastSimResult = Msg;

    // Pinned HUD widget always gets the update regardless of overrides
    if (bSimWidgetPinned && PinnedHUDWidget)
    {
        PinnedHUDWidget->SetSimulationText(Msg);
        return;
    }

    // Skip the floating widget unless it is actually rendering
    if (bSimWidgetVisible && ActiveOverrideCount == 0)
    {
        if (USimResultsWidget* W = Cast<USimResultsWidget>(SimResultsWidgetComp->GetUserWidgetObject()))
            W->SetSimulationText(Msg);
    }
}

void AElectronicComponent::SetSimResultsWidgetVisible(bool bVisible)
{
    if (bSimWidgetPinned) return; // pinned widgets are on the HUD, not controlled here

    bSimWidgetVisible = bVisible;
    ApplySimWidgetVisibility();

    // Push cached result immediately on show so the widget isn't blank on first display
    if (bVisible && ActiveOverrideCount == 0 && !LastSimResult.IsEmpty())
    {
        if (USimResultsWidget* W = Cast<USimResultsWidget>(SimResultsWidgetComp->GetUserWidgetObject()))
            W->SetSimulationText(LastSimResult);
    }
}

bool AElectronicComponent::TogglePinSimResultsToHUD()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC) return false;

    // Unpin: HUD widget -> back to floating
    if (bSimWidgetPinned)
    {
        if (PinnedHUDWidget)
        {
            PinnedHUDWidget->RemoveFromParent();
            PinnedHUDWidget = nullptr;
        }
        bSimWidgetPinned  = false;
        bSimWidgetVisible = false; // caller restores the correct global visibility state
        ApplySimWidgetVisibility();
        return true;
    }

    // Pin: floating -> HUD viewport
    if (!SimResultsWidgetClass)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[%s] Cannot pin: SimResultsWidgetClass is null (component has no sim widget)."),
            *ComponentName);
        return false;
    }

    PinnedHUDWidget = CreateWidget<USimResultsWidget>(PC, SimResultsWidgetClass);
    if (!PinnedHUDWidget) return false;

    PinnedHUDWidget->SetComponentLabel(ComponentName);
    PinnedHUDWidget->SetSimulationText(
        LastSimResult.IsEmpty() ? TEXT("No data yet - run a simulation first.") : LastSimResult);
    PinnedHUDWidget->AddToViewport();
    // Screen position is assigned by AElectricSimulatorCharacter::ReflowPinnedWidgets().

    bSimWidgetVisible = false;
    bSimWidgetPinned  = true;
    ApplySimWidgetVisibility(); // hides the 3D widget
    return true;
}

void AElectronicComponent::UpdateSimResultsWidget() const
{
    if (USimResultsWidget* W = Cast<USimResultsWidget>(SimResultsWidgetComp->GetUserWidgetObject()))
    {
        W->SetComponentLabel(ComponentName);
        W->SetSimulationText(LastSimResult.IsEmpty() ? TEXT("No data yet - run a simulation first.") : LastSimResult);
    }
}
