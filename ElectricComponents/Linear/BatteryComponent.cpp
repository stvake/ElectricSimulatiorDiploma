#include "BatteryComponent.h"

ABatteryComponent::ABatteryComponent()
{
	FVector BlueprintScale = FVector(3.5f, 3.5f, 3.5f);
	GetRootComponent()->SetWorldScale3D(BlueprintScale);
}

void ABatteryComponent::ReceiveSimulationData(float InVoltageDrop, float InCurrent)
{
	// InVoltageDrop = enforced battery voltage (same as Voltage property).
	// InCurrent = MNA branch current flowing INTO the positive terminal (Pin_1).
	// Negated below so the displayed value represents "current supplied to the circuit".

	const float SuppliedCurrent_mA = -InCurrent * 1000.f;
	const float Power_mW = InVoltageDrop * FMath::Abs(InCurrent) * 1000.f;

	const FString Msg = FString::Printf(
		TEXT("%.2f V \nI = %.2f mA  |  P = %.2f mW"),
		InVoltageDrop, SuppliedCurrent_mA, Power_mW
	);
	PushSimResultsText(Msg);
	UE_LOG(LogTemp, Warning, TEXT("%s"), *Msg);
}

TArray<FElectricalProperty> ABatteryComponent::GetElectricalProperties() const
{
	TArray<FElectricalProperty> Props;
	Props.Add({"Voltage", FString::Printf(TEXT("%.2f V"), Voltage)});
	return Props;
}

TMap<FString, FString> ABatteryComponent::GetEditableProperties() const
{
	TMap<FString, FString> Props;
	Props.Add("Voltage", FString::Printf(TEXT("%g"), Voltage));
	return Props;
}

void ABatteryComponent::SetProperties(const TMap<FString, float>& Props)
{
	if (const float* Val = Props.Find("Voltage"))
		Voltage = *Val;
}