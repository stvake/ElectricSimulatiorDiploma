#include "ResistorComponent.h"

AResistorComponent::AResistorComponent()
{
    FVector BlueprintScale = FVector(2.75f, 2.75f, 2.75f);
    GetRootComponent()->SetWorldScale3D(BlueprintScale);
}

void AResistorComponent::ReceiveSimulationData(float InVoltageDrop, float InCurrent)
{
    const FString Msg = FString::Printf(
        TEXT("Vr = %.2f V  |  I = %.4f mA"),
        InVoltageDrop, InCurrent * 1000.f
    );
    PushSimResultsText(Msg);
    UE_LOG(LogTemp, Warning, TEXT("%s"), *Msg);
}

TArray<FElectricalProperty> AResistorComponent::GetElectricalProperties() const
{
    TArray<FElectricalProperty> Props;
    Props.Add({"Resistance", FString::Printf(TEXT("%.2f Ohm"), Resistance)});
    return Props;
}

TMap<FString, FString> AResistorComponent::GetEditableProperties() const
{
    TMap<FString, FString> Props;
    Props.Add("Resistance", FString::Printf(TEXT("%g"), Resistance));
    return Props;
}

void AResistorComponent::SetProperties(const TMap<FString, float>& Props)
{
    if (const float* Val = Props.Find("Resistance"))
        Resistance = FMath::Max(*Val, 1e-3f);
}
