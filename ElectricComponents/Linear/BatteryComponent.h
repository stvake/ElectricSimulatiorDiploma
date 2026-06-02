#pragma once

#include "CoreMinimal.h"
#include "../ElectronicComponent.h"
#include "BatteryComponent.generated.h"

UCLASS()
class ABatteryComponent : public AElectronicComponent
{
    GENERATED_BODY()

public:
    ABatteryComponent();

    // EMF in volts. Battery defaults to 9 V.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float Voltage = 9.0f;

    virtual void ReceiveSimulationData(float InVoltageDrop, float InCurrent) override;

    virtual TArray<FElectricalProperty> GetElectricalProperties() const override;
    virtual TMap<FString, FString> GetEditableProperties() const override;
    virtual void SetProperties(const TMap<FString, float>& Props) override;
};