#include "CapacitorComponent.h"
#include "HAL/PlatformTime.h"

ACapacitorComponent::ACapacitorComponent()
{
	GetRootComponent()->SetWorldScale3D(FVector(1.0f, 1.0f, 1.0f));
}

void ACapacitorComponent::ResetTransientDisplay()
{
	// bBlown is a permanent physical state; only removing the component clears it.
	if (bBlown) return;

	LastPrintRealTime = -1.0;
}

void ACapacitorComponent::ReceiveSimulationData(float InVoltageDrop, float InCurrent)
{
	if (bBlown) return;

	// Overvoltage: instant destruction
	if (InVoltageDrop > VoltageRating)
	{
		bBlown = true;
		const FString Msg = FString::Printf(
			TEXT("CAPACITOR BLOWN!  Vc = %.2f V  (rated: %.0f V)"),
			InVoltageDrop, VoltageRating);
		PushSimResultsText(Msg);
		UE_LOG(LogTemp, Error, TEXT("%s"), *Msg);
		return;
	}

	// Reverse bias warning
	if (InVoltageDrop < -0.5f)
	{
		const FString Msg = FString::Printf(
			TEXT("WARNING - Reverse bias!  Vc = %.3f V"),
			InVoltageDrop);
		PushSimResultsText(Msg);
		return;
	}

	// Normal readout
	const FString Msg = FString::Printf(
		TEXT("Vc = %.4f V  |  Ic = %.4f mA"),
		InVoltageDrop, InCurrent * 1000.f);
	PushSimResultsText(Msg);
	UE_LOG(LogTemp, Warning, TEXT("%s"), *Msg);
}

TArray<FElectricalProperty> ACapacitorComponent::GetElectricalProperties() const
{
	TArray<FElectricalProperty> Props;
	Props.Add({"Capacitance", FString::Printf(TEXT("%e F"), Capacitance)});
	Props.Add({"Voltage Rating", FString::Printf(TEXT("%.2f V"), VoltageRating)});
	return Props;
}

TMap<FString, FString> ACapacitorComponent::GetEditableProperties() const
{
	TMap<FString, FString> Props;
	Props.Add("Capacitance", FString::Printf(TEXT("%g"), Capacitance));
	Props.Add("VoltageRating", FString::Printf(TEXT("%g"), VoltageRating));
	return Props;
}

void ACapacitorComponent::SetProperties(const TMap<FString, float>& Props)
{
	if (const float* Val = Props.Find("Capacitance"))
		Capacitance = FMath::Max(*Val, 1e-12f);
	if (const float* Val = Props.Find("VoltageRating"))
		VoltageRating = FMath::Max(*Val, 0.f);
}
