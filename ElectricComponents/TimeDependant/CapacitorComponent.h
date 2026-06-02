#pragma once

#include "CoreMinimal.h"
#include "../ElectronicComponent.h"
#include "CapacitorComponent.generated.h"

UCLASS()
class ACapacitorComponent : public AElectronicComponent
{
	GENERATED_BODY()

public:
	ACapacitorComponent();

	// Capacitance in farads (default 100 uF)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
	float Capacitance = 100e-6f;

	// Maximum allowed voltage in volts; exceeding it sets bBlown
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
	float VoltageRating = 25.0f;

	// Capacitor state from the previous solver step; written each step by the transient solver.
	UPROPERTY(VisibleAnywhere, Category = "Simulation State")
	float V_prev = 0.f;
	UPROPERTY(VisibleAnywhere, Category = "Simulation State")
	float I_prev = 0.f;

	// Permanent destruction flag (overvoltage / dielectric breakdown). Once true
	// the capacitor behaves as a short circuit; only removing and re-spawning
	// the component clears this.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation State")
	bool bBlown = false;

	virtual void ReceiveSimulationData(float InVoltageDrop, float InCurrent) override;

	// Resets per-run display state. Does not clear bBlown (permanent physical state).
	virtual void ResetTransientDisplay() override;

	virtual TArray<FElectricalProperty> GetElectricalProperties() const override;
	virtual TMap<FString, FString> GetEditableProperties() const override;
	virtual void SetProperties(const TMap<FString, float>& Props) override;

private:
	// Wall-clock time of the last debug print
	double LastPrintRealTime = -1.0;
};