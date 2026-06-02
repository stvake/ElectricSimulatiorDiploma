#pragma once

#include "CoreMinimal.h"
#include "../ElectronicComponent.h"
#include "LedComponent.generated.h"

UENUM()
enum class ELedState : uint8 { Off, On, Blown };

UCLASS()
class ALedComponent : public AElectronicComponent
{
    GENERATED_BODY()

public:
    ALedComponent();

    // Forward voltage drop in volts (default 2 V)
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float ForwardVoltageDrop = 2.0f;

    // Absolute maximum forward current in amps (default 20 mA)
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float MaxCurrent = 0.02f;

    // Minimum forward current at which the LED visually lights up (default 1 mA)
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float ActivationCurrent = 0.001f;

    // Permanent destruction flag (overcurrent). Once true the LED behaves as an
    // open circuit and is never restored by simulation restart; only re-spawning
    // the component clears this.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation State")
    bool bBlown = false;

    // Updates emissive material and sim widget on state transitions (Off/On/Blown).
    virtual void ReceiveSimulationData(float InVoltageDrop, float InCurrent) override;

    // Resets the LED state machine for a new simulation run. Does not clear bBlown.
    virtual void ResetTransientDisplay() override;

    // Emissive bulb mesh
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
    UStaticMeshComponent* BulbMesh;

    // Per-instance LED tint
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Display")
    FLinearColor LedColor = FLinearColor::Red;

    virtual TArray<FElectricalProperty> GetElectricalProperties() const override;
    virtual TMap<FString, FString> GetEditableProperties() const override;
    virtual void SetProperties(const TMap<FString, float>& Props) override;

private:
    ELedState LastState = ELedState::Off;
    
    double LastOffPrintRealTime = -1.0;

    ELedState ClassifyState(float VDrop, float Current) const;

    // Dynamic material instance driving the bulb color and emissive strength
    UPROPERTY()
    class UMaterialInstanceDynamic* DynamicMat;

protected:
    // Creates the dynamic material instance for the bulb
    virtual void BeginPlay() override;
};