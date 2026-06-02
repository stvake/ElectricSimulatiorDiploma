#include "InductorComponent.h"
#include "HAL/PlatformTime.h"

AInductorComponent::AInductorComponent()
{
	GetRootComponent()->SetWorldScale3D(FVector(2.5f, 2.5f, 2.5f));
}

void AInductorComponent::ResetTransientDisplay()
{
	LastPrintRealTime = -1.0;
}

void AInductorComponent::ReceiveSimulationData(float InVoltageDrop, float InCurrent)
{
	const FString Msg = FString::Printf(
		TEXT("VL = %.5f V  |  IL = %.4f mA"),
		InVoltageDrop, InCurrent * 1000.f);
	PushSimResultsText(Msg);
	UE_LOG(LogTemp, Warning, TEXT("%s"), *Msg);
}

TArray<FElectricalProperty> AInductorComponent::GetElectricalProperties() const
{
	TArray<FElectricalProperty> Props;
	Props.Add({"Inductance", FString::Printf(TEXT("%e H"), Inductance)});
	return Props;
}

TMap<FString, FString> AInductorComponent::GetEditableProperties() const
{
	TMap<FString, FString> Props;
	Props.Add("Inductance", FString::Printf(TEXT("%g"), Inductance));
	return Props;
}

void AInductorComponent::SetProperties(const TMap<FString, float>& Props)
{
	if (const float* Val = Props.Find("Inductance"))
		Inductance = FMath::Max(*Val, 1e-9f);
}
