#include "NLLedComponent.h"

ANLLedComponent::ANLLedComponent()
{
    GetRootComponent()->SetWorldScale3D(FVector(3.0f, 3.0f, 3.0f));

    BulbMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BulbMesh"));
    BulbMesh->SetupAttachment(RootComponent);
}

ENLLedState ANLLedComponent::ClassifyState(float Current) const
{
    if (Current > MaxCurrent * 2.0f)
        return ENLLedState::Blown;
    if (Current >= ActivationCurrent)
        return ENLLedState::On;
    return ENLLedState::Off;
}

void ANLLedComponent::BeginPlay()
{
    Super::BeginPlay();

    if (I_S <= 0.0f)
        I_S = 1e-22f;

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

void ANLLedComponent::ResetTransientDisplay()
{
    if (bBlown) return;

    LastState = ENLLedState::Off;

    if (DynamicMat)
    {
        DynamicMat->SetScalarParameterValue(FName("EmissiveStrength"), 0.0f);
        DynamicMat->SetVectorParameterValue(FName("LedColor"), LedColor);
    }
}

void ANLLedComponent::ReceiveSimulationData(float InVoltageDrop, float InCurrent)
{
    if (bBlown) return;

    const ENLLedState NewState = ClassifyState(InCurrent);
    const float mA = InCurrent * 1000.f;

    switch (NewState)
    {
    case ENLLedState::Blown:
        bBlown = true;
        {
            const FString Msg = FString::Printf(
                TEXT("LED BLOWN!  I = %.2f mA  (max: %.1f mA)"),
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

    case ENLLedState::On:
        {
            const FString Msg = FString::Printf(
                TEXT("LED ON.   Vf = %.3f V  |  I = %.2f mA"),
                InVoltageDrop, mA);
            PushSimResultsText(Msg);
            UE_LOG(LogTemp, Warning, TEXT("%s"), *Msg);
        }
        if (DynamicMat)
        {
            const float IntensityRatio = FMath::Clamp(InCurrent / MaxCurrent, 0.0f, 1.0f);
            DynamicMat->SetScalarParameterValue(FName("EmissiveStrength"), IntensityRatio * 50.0f);
            DynamicMat->SetVectorParameterValue(FName("LedColor"), LedColor);
        }
        break;

    case ENLLedState::Off:
        {
            const FString Msg = FString::Printf(
                TEXT("LED OFF.  Vf = %.4f V  |  I = %.4f mA"),
                InVoltageDrop, mA);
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

    LastState = NewState;
}

TArray<FElectricalProperty> ANLLedComponent::GetElectricalProperties() const
{
    TArray<FElectricalProperty> Props;
    Props.Add({"MaxCurrent",        FString::Printf(TEXT("%.2f mA"), MaxCurrent * 1000.f)});
    Props.Add({"ActivationCurrent", FString::Printf(TEXT("%.2f mA"), ActivationCurrent * 1000.f)});
    Props.Add({"Sat. Current (Is)", FString::Printf(TEXT("%e A"), I_S)});
    Props.Add({"IdealityFactor",    FString::Printf(TEXT("%.2f"), IdealityFactor)});
    return Props;
}

TMap<FString, FString> ANLLedComponent::GetEditableProperties() const
{
    TMap<FString, FString> Props;
    // Electrical properties in raw SI units
    Props.Add("I_S", FString::Printf(TEXT("%g"), I_S));
    Props.Add("IdealityFactor", FString::Printf(TEXT("%g"), IdealityFactor));
    Props.Add("MaxCurrent", FString::Printf(TEXT("%g"), MaxCurrent));
    Props.Add("ActivationCurrent", FString::Printf(TEXT("%g"), ActivationCurrent));
    // Color channels in linear 0..1
    Props.Add("LedColor.R", FString::Printf(TEXT("%g"), LedColor.R));
    Props.Add("LedColor.G", FString::Printf(TEXT("%g"), LedColor.G));
    Props.Add("LedColor.B", FString::Printf(TEXT("%g"), LedColor.B));
    return Props;
}

void ANLLedComponent::SetProperties(const TMap<FString, float>& Props)
{
    if (const float* Val = Props.Find("I_S"))
        I_S = FMath::Max(*Val, 1e-30f); // must stay positive; zero breaks the Shockley equation
    if (const float* Val = Props.Find("IdealityFactor"))
        IdealityFactor = FMath::Clamp(*Val, 0.5f, 3.0f);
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
