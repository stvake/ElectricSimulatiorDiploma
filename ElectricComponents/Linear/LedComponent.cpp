#include "LedComponent.h"

ALedComponent::ALedComponent()
{
    GetRootComponent()->SetWorldScale3D(FVector(3.0f, 3.0f, 3.0f));

    BulbMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BulbMesh"));
    BulbMesh->SetupAttachment(RootComponent);
}

ELedState ALedComponent::ClassifyState(float VDrop, float Current) const
{
    if (Current > MaxCurrent * 2.0f)
        return ELedState::Blown;
    if (Current >= ActivationCurrent)
        return ELedState::On;
    return ELedState::Off;
}

void ALedComponent::BeginPlay()
{
    Super::BeginPlay();

    if (BulbMesh)
    {
        DynamicMat = BulbMesh->CreateAndSetMaterialInstanceDynamic(0);
        if (DynamicMat)
        {
            DynamicMat->SetVectorParameterValue(FName("LedColor"), LedColor);
            DynamicMat->SetScalarParameterValue(FName("EmissiveStrength"), 0.0f);
        }
    }
}

void ALedComponent::ResetTransientDisplay()
{
    // bBlown is a permanent physical state; only removing the component clears it.
    if (bBlown) return;

    LastState = ELedState::Off;

    if (DynamicMat)
    {
        DynamicMat->SetScalarParameterValue(FName("EmissiveStrength"), 0.0f);
        DynamicMat->SetVectorParameterValue(FName("LedColor"), LedColor);
    }
}

void ALedComponent::ReceiveSimulationData(float InVoltageDrop, float InCurrent)
{
    if (bBlown) return;

    const ELedState NewState = ClassifyState(InVoltageDrop, InCurrent);
    const float mA = InCurrent * 1000.f;

    switch (NewState)
    {
    case ELedState::Blown:
        bBlown = true;
        {
            const FString Msg = FString::Printf(
                TEXT("LED BLOWN!\nI = %.2f mA  (max: %.1f mA)"),
                mA, MaxCurrent * 1000.f);
            PushSimResultsText(Msg);
            UE_LOG(LogTemp, Error, TEXT("%s"), *Msg);
        }
        if (DynamicMat)
        {
            DynamicMat->SetScalarParameterValue(FName("EmissiveStrength"), 0.0f);
            DynamicMat->SetVectorParameterValue(FName("LedColor"), FLinearColor(0.05f, 0.05f, 0.05f));
        }
        break;

    case ELedState::On:
        {
            const FString Msg = FString::Printf(
                TEXT("LED ON.\nVf = %.3f V  |  I = %.2f mA"),
                InVoltageDrop, mA);
            PushSimResultsText(Msg);
            UE_LOG(LogTemp, Warning, TEXT("%s"), *Msg);
        }
        if (DynamicMat)
        {
            float IntensityRatio = FMath::Clamp(InCurrent / MaxCurrent, 0.0f, 1.0f);
            DynamicMat->SetScalarParameterValue(FName("EmissiveStrength"), IntensityRatio * 50.0f);
            DynamicMat->SetVectorParameterValue(FName("LedColor"), LedColor);
        }
        break;

    case ELedState::Off:
        {
            const FString Msg = FString::Printf(
                TEXT("LED OFF.\nVf = %.3f V  |  I = %.4f mA  (threshold: %.2f mA)"),
                InVoltageDrop, mA, ActivationCurrent * 1000.f);
            PushSimResultsText(Msg);
            UE_LOG(LogTemp, Warning, TEXT("%s"), *Msg);
        }
        if (DynamicMat)
        {
            DynamicMat->SetScalarParameterValue(FName("EmissiveStrength"), 0.0f);
            DynamicMat->SetVectorParameterValue(FName("LedColor"), LedColor);
        }
        break;
    }
}

TArray<FElectricalProperty> ALedComponent::GetElectricalProperties() const
{
    TArray<FElectricalProperty> Props;
    Props.Add({"MaxCurrent",        FString::Printf(TEXT("%.2f mA"), MaxCurrent * 1000.f)});
    Props.Add({"ActivationCurrent", FString::Printf(TEXT("%.2f mA"), ActivationCurrent * 1000.f)});
    Props.Add({"ForwardVoltageDrop", FString::Printf(TEXT("%.2f V"), ForwardVoltageDrop)});
    return Props;
}

TMap<FString, FString> ALedComponent::GetEditableProperties() const
{
    TMap<FString, FString> Props;
    // Electrical properties in raw SI units (amps, volts)
    Props.Add("ForwardVoltageDrop", FString::Printf(TEXT("%g"), ForwardVoltageDrop));
    Props.Add("MaxCurrent",         FString::Printf(TEXT("%g"), MaxCurrent));
    Props.Add("ActivationCurrent",  FString::Printf(TEXT("%g"), ActivationCurrent));
    // Color channels in linear 0..1
    Props.Add("LedColor.R", FString::Printf(TEXT("%g"), LedColor.R));
    Props.Add("LedColor.G", FString::Printf(TEXT("%g"), LedColor.G));
    Props.Add("LedColor.B", FString::Printf(TEXT("%g"), LedColor.B));
    return Props;
}

void ALedComponent::SetProperties(const TMap<FString, float>& Props)
{
    if (const float* Val = Props.Find("ForwardVoltageDrop"))
        ForwardVoltageDrop = FMath::Max(*Val, 0.f);
    if (const float* Val = Props.Find("MaxCurrent"))
        MaxCurrent = FMath::Max(*Val, 1e-6f);
    if (const float* Val = Props.Find("ActivationCurrent"))
        ActivationCurrent = FMath::Max(*Val, 1e-6f);
    // Clamp each color channel to the valid linear range before assembling
    const float R = Props.Contains("LedColor.R") ? FMath::Clamp(*Props.Find("LedColor.R"), 0.f, 1.f) : LedColor.R;
    const float G = Props.Contains("LedColor.G") ? FMath::Clamp(*Props.Find("LedColor.G"), 0.f, 1.f) : LedColor.G;
    const float B = Props.Contains("LedColor.B") ? FMath::Clamp(*Props.Find("LedColor.B"), 0.f, 1.f) : LedColor.B;
    LedColor = FLinearColor(R, G, B, 1.f);
    // BeginPlay already created DynamicMat, so push the new color immediately;
    // otherwise it stays at the default until the next simulation tick fires.
    if (DynamicMat)
        DynamicMat->SetVectorParameterValue(FName("LedColor"), LedColor);
}
