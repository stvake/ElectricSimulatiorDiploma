#include "BJTComponent.h"
#include "HAL/PlatformTime.h"

ABJTComponent::ABJTComponent()
{
    GetRootComponent()->SetWorldScale3D(FVector(3.75f, 3.75f, 3.75f));

    // The base class polarity system only handles two widgets (Plus/Minus);
    // the BJT manages its own three-widget set (E/B/C) entirely in this class.

    EmitterWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("EmitterWidgetComp"));
    EmitterWidgetComp->SetupAttachment(RootComponent);
    EmitterWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
    EmitterWidgetComp->SetDrawAtDesiredSize(true);
    EmitterWidgetComp->SetVisibility(false);

    BaseWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("BaseWidgetComp"));
    BaseWidgetComp->SetupAttachment(RootComponent);
    BaseWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
    BaseWidgetComp->SetDrawAtDesiredSize(true);
    BaseWidgetComp->SetVisibility(false);

    CollectorWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("CollectorWidgetComp"));
    CollectorWidgetComp->SetupAttachment(RootComponent);
    CollectorWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
    CollectorWidgetComp->SetDrawAtDesiredSize(true);
    CollectorWidgetComp->SetVisibility(false);
}

void ABJTComponent::BeginPlay()
{
    Super::BeginPlay();

    // Guard against UE4 Blueprint truncation of tiny floats to zero
    if (I_S <= 0.0f)
        I_S = 1e-22f;

    // Assign widget classes from the CDO and snap each widget to its pin socket.
    // Scans all child static meshes (same approach as the base class polarity system).
    struct FPinBinding { UWidgetComponent* Comp; TSubclassOf<UUserWidget> WidgetClass; FName SocketName; };
    const TArray<FPinBinding> Bindings = {
        { EmitterWidgetComp, EmitterWidgetClass, TEXT("Pin_0") },
        { BaseWidgetComp, BaseWidgetClass, TEXT("Pin_1") },
        { CollectorWidgetComp, CollectorWidgetClass, TEXT("Pin_2") },
    };

    TArray<USceneComponent*> Childs;
    RootComponent->GetChildrenComponents(true, Childs);

    for (const FPinBinding& Binding : Bindings)
    {
        if (!Binding.Comp) continue;

        if (Binding.WidgetClass)
            Binding.Comp->SetWidgetClass(Binding.WidgetClass);

        for (USceneComponent* Child : Childs)
        {
            if (UStaticMeshComponent* MeshPart = Cast<UStaticMeshComponent>(Child))
            {
                if (MeshPart->DoesSocketExist(Binding.SocketName))
                {
                    Binding.Comp->AttachToComponent(
                        MeshPart,
                        FAttachmentTransformRules::SnapToTargetNotIncludingScale,
                        Binding.SocketName);
                    Binding.Comp->AddLocalOffset(FVector(0.f, 0.f, 15.f));
                    break;
                }
            }
        }
    }
}

void ABJTComponent::SetPolarityUIVisible(bool bVisible)
{
    if (EmitterWidgetComp)
        EmitterWidgetComp->SetVisibility(bVisible);
    if (BaseWidgetComp)
        BaseWidgetComp->SetVisibility(bVisible);
    if (CollectorWidgetComp)
        CollectorWidgetComp->SetVisibility(bVisible);
    NotifyOverrideWidgetChanged(bVisible);
}

void ABJTComponent::ResetTransientDisplay()
{
    // Clear readback so the Details panel shows zeros between simulation runs
    LastV_BE = 0.f;
    LastV_BC = 0.f;
    LastI_C = 0.f;
    LastI_B = 0.f;
    LastI_E = 0.f;

    LastPrintRealTime = -1.0;
}

void ABJTComponent::ReceiveBJTData(float InV_BE, float InV_BC, float InV_CE, float InI_C, float InI_B, float InI_E)
{
    // Cache for Blueprint access and the Details panel
    LastV_BE = InV_BE;
    LastV_BC = InV_BC;
    LastI_C = InI_C;
    LastI_B = InI_B;
    LastI_E = InI_E;

    // Classify operating region
    const bool bBEon = (InV_BE > V_T * 10.f);
    const bool bBCon = (InV_BC > V_T * 10.f);

    FString Region;
    if (!bBEon && !bBCon)
        Region = TEXT("CUTOFF");
    else if (bBEon && !bBCon)
        Region = TEXT("FWD ACTIVE");
    else if (bBEon && bBCon)
        Region = TEXT("SATURATION");
    else
        Region = TEXT("REV ACTIVE");

    // Build and push the full three-terminal result string
    const FString BJTMsg = FString::Printf(
        TEXT("%s\nV_BE=%.3fV  V_BC=%.3fV  V_CE=%.3fV\nI_C=%.4fmA  I_B=%.4fmA  I_E=%.4fmA"),
        *Region,
        InV_BE, InV_BC, InV_CE,
        InI_C * 1000.f, InI_B * 1000.f, InI_E * 1000.f);
    PushSimResultsText(BJTMsg);
    UE_LOG(LogTemp, Warning,
        TEXT("[%s] BJT %s V_BE=%.3fV V_BC=%.3fV I_C=%.4fmA I_B=%.4fmA"),
        *ComponentName, *Region,
        InV_BE, InV_BC, InI_C * 1000.f, InI_B * 1000.f);
}

TArray<FElectricalProperty> ABJTComponent::GetElectricalProperties() const
{
    TArray<FElectricalProperty> Props;
    Props.Add({"Sat. Current (Is)", FString::Printf(TEXT("%e A"), I_S)});
    Props.Add({"Forward Gain (B_F)", FString::Printf(TEXT("%.1f"), BetaF)});
    Props.Add({"Reverse Gain (B_R)", FString::Printf(TEXT("%.1f"), BetaR)});
    return Props;
}

TMap<FString, FString> ABJTComponent::GetEditableProperties() const
{
    TMap<FString, FString> Props;
    Props.Add("I_S", FString::Printf(TEXT("%g"), I_S));
    Props.Add("BetaF", FString::Printf(TEXT("%g"), BetaF));
    Props.Add("BetaR", FString::Printf(TEXT("%g"), BetaR));
    return Props;
}

void ABJTComponent::SetProperties(const TMap<FString, float>& Props)
{
    if (const float* Val = Props.Find("I_S"))
        I_S = FMath::Max(*Val, 1e-30f); // must stay positive; zero breaks Ebers-Moll
    if (const float* Val = Props.Find("BetaF"))
        BetaF = FMath::Max(*Val, 1.0f);
    if (const float* Val = Props.Find("BetaR"))
        BetaR = FMath::Max(*Val, 0.1f);
}
