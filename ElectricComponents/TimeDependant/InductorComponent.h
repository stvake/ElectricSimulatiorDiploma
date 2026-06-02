#pragma once
#include "CoreMinimal.h"
#include "../ElectronicComponent.h"
#include "InductorComponent.generated.h"

UCLASS()
class AInductorComponent : public AElectronicComponent
{
	GENERATED_BODY()

public:
	AInductorComponent();

	// Inductance in henries (default 10 mH)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
	float Inductance = 10e-3f;

	// Inductor state from the previous solver step (I flows Pin_0 -> Pin_1);
	// written each step by the transient solver.
	UPROPERTY(VisibleAnywhere, Category = "Simulation State")
	float I_prev = 0.f;
	UPROPERTY(VisibleAnywhere, Category = "Simulation State")
	float V_prev = 0.f;

	virtual void ReceiveSimulationData(float InVoltageDrop, float InCurrent) override;
	virtual void ResetTransientDisplay() override;

	virtual TArray<FElectricalProperty> GetElectricalProperties() const override;
	virtual TMap<FString, FString> GetEditableProperties() const override;
	virtual void SetProperties(const TMap<FString, float>& Props) override;

private:
	double LastPrintRealTime = -1.0;
};