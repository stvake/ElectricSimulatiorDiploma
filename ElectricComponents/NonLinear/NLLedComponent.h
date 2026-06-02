#pragma once

#include "CoreMinimal.h"
#include "../ElectronicComponent.h"
#include "NLLedComponent.generated.h"

UENUM()
enum class ENLLedState : uint8 { Off, On, Blown };

/**
 * Nonlinear LED modeled as a Shockley diode.
 *
 * Unlike the linear ALedComponent (which uses a fixed-resistor approximation),
 * this one uses the real diode I-V equation:
 *
 *   I_D = I_S * (exp(V_D / (n * V_T)) - 1)
 *
 * V_f is not a fixed parameter; it emerges from the intersection of this
 * curve with the rest of the circuit. Typical V_f:
 * 1.8 V (red), 2.1 V (orange/yellow), 3.2 V (blue/white).
 *
 * Pin layout (same as ALedComponent):
 *   Pin_0 = Cathode (K, -)
 *   Pin_1 = Anode   (A, +)
 *
 * Blown behavior: open circuit (~1 GOhm), permanent latch.
 */
UCLASS()
class ANLLedComponent : public AElectronicComponent
{
    GENERATED_BODY()

public:
    ANLLedComponent();

    // -- Shockley diode parameters ------------------------------------------

    // Reverse saturation (dark) current in amps. Controls the knee steepness.
    // Very small for LEDs: red ~1e-24 A, blue ~1e-30 A.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float I_S = 1e-22f;

    // Ideality factor (emission coefficient) n. Typical LED range 1.5-2.0;
    // higher n yields a softer knee and higher V_f.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties", meta = (ClampMin = "0.5", ClampMax = "3.0"))
    float IdealityFactor = 1.8f;

    // Thermal voltage in volts (k*T/q). 25.85 mV at 27 C.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float V_T = 0.02585f;

    // Absolute maximum continuous forward current in amps.
    // Exceeding it permanently destroys the LED (open-circuit failure).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float MaxCurrent = 0.02f;

    // Minimum forward current at which the LED visually lights up, in amps
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float ActivationCurrent = 0.001f;

    // -- Physical / display state -------------------------------------------

    // Permanent destruction flag (open-circuit failure mode). Set true on first
    // overcurrent detection; never cleared by simulation restart. Only removing
    // and re-spawning the component resets this.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation State")
    bool bBlown = false;

    // Per-instance LED tint
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Display")
    FLinearColor LedColor = FLinearColor::Red;

    // Glass dome mesh of the LED
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
    UStaticMeshComponent* BulbMesh;

    virtual TArray<FElectricalProperty> GetElectricalProperties() const override;
    virtual TMap<FString, FString> GetEditableProperties() const override;
    virtual void SetProperties(const TMap<FString, float>& Props) override;

    // -- Simulation interface -----------------------------------------------

    // Called by UMNANonLinearSolver after the NR loop converges.
    //   InVoltageDrop = V_Anode - V_Cathode (forward voltage, V_f)
    //   InCurrent     = I_D (forward current, positive when conducting)
    virtual void ReceiveSimulationData(float InVoltageDrop, float InCurrent) override;

    // Resets visual display for a new simulation run. Does not clear bBlown (permanent physical state).
    virtual void ResetTransientDisplay() override;

private:
    ENLLedState LastState = ENLLedState::Off;

    UPROPERTY()
    UMaterialInstanceDynamic* DynamicMat;

    ENLLedState ClassifyState(float Current) const;

protected:
    virtual void BeginPlay() override;
};
