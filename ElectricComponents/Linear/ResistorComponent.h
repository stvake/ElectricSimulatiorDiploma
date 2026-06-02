#pragma once

#include "CoreMinimal.h"
#include "../ElectronicComponent.h"
#include "ResistorComponent.generated.h"

UCLASS()
class AResistorComponent : public AElectronicComponent
{
    GENERATED_BODY()

public:
    AResistorComponent();

    // Resistance in ohms. Defaults to 1 kOhm.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float Resistance = 1000.0f;

    virtual void ReceiveSimulationData(float InVoltageDrop, float InCurrent) override;

    virtual TArray<FElectricalProperty> GetElectricalProperties() const override;
    virtual TMap<FString, FString> GetEditableProperties() const override;
    virtual void SetProperties(const TMap<FString, float>& Props) override;
};