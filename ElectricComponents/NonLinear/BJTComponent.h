#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "../ElectronicComponent.h"
#include "BJTComponent.generated.h"

/**
 * NPN bipolar junction transistor, modeled with the DC Ebers-Moll transport equations:
 *
 *   I_T  = I_S * (exp(V_BE/V_T) - exp(V_BC/V_T))     // transport current
 *   I_C  = I_T  - (I_S/B_R) * (exp(V_BC/V_T) - 1)
 *   I_B  = (I_S/B_F) * (exp(V_BE/V_T) - 1)
 *        + (I_S/B_R) * (exp(V_BC/V_T) - 1)
 *   I_E  = -(I_C + I_B)                               // KCL
 *
 * All four operating regions are covered automatically:
 *   Cutoff         : V_BE < V_T,   V_BC < V_T
 *   Forward active : V_BE > V_T,   V_BC < V_T   (normal amplifier region)
 *   Saturation     : V_BE > V_T,   V_BC > V_T   (switch fully on)
 *   Reverse active : V_BE < V_T,   V_BC > V_T   (uncommon, low gain)
 *
 * Pin layout (read in order by the solver):
 *   Pin_0 = Emitter   (E)
 *   Pin_1 = Base      (B)
 *   Pin_2 = Collector (C)
 *
 * Current sign convention follows the NPN standard: positive I_C flows INTO
 * the collector, positive I_E flows OUT of the emitter.
 */
UCLASS()
class ABJTComponent : public AElectronicComponent
{
    GENERATED_BODY()

public:
    ABJTComponent();

    // -- Ebers-Moll parameters ----------------------------------------------

    // Transport saturation current in amps. Typical small-signal NPN: ~1e-14 A.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float I_S = 1e-14f;

    // Forward current gain (hFE). Ratio of I_C to I_B in the forward-active
    // region. Typically, 50-300.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties", meta = (ClampMin = "1.0"))
    float BetaF = 100.0f;

    // Reverse current gain. Significant only in reverse-active or deep saturation.
    // Typically, 1-20.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties", meta = (ClampMin = "0.1"))
    float BetaR = 5.0f;

    // Thermal voltage in volts (k*T/q). 25.85 mV at 27 C (300 K).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Electrical Properties")
    float V_T = 0.02585f;

    // -- Simulation readback (solver-written, not user-editable) --------------

    // Most recent base-emitter voltage in volts
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation State")
    float LastV_BE = 0.f;

    // Most recent base-collector voltage in volts
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation State")
    float LastV_BC = 0.f;

    // Most recent collector current in amps (positive = into collector)
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation State")
    float LastI_C = 0.f;

    // Most recent base current in amps (positive = into base)
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation State")
    float LastI_B = 0.f;

    // Most recent emitter current in amps (positive = out of emitter)
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation State")
    float LastI_E = 0.f;

    // -- Simulation interface -----------------------------------------------

    // Full three-terminal notification.
    void ReceiveBJTData(float InV_BE, float InV_BC, float InV_CE, float InI_C, float InI_B, float InI_E);

    virtual void ResetTransientDisplay() override;

    virtual TArray<FElectricalProperty> GetElectricalProperties() const override;
    virtual TMap<FString, FString> GetEditableProperties() const override;
    virtual void SetProperties(const TMap<FString, float>& Props) override;

    // Drives E/B/C label widgets instead of the base +/- pair
    virtual void SetPolarityUIVisible(bool bVisible) override;

    // -- BJT-specific pin label widgets ----------------------------------------

    // Label widget at Pin_0 (Emitter)
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BJT Pins")
    UWidgetComponent* EmitterWidgetComp;

    // Label widget at Pin_1 (Base)
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BJT Pins")
    UWidgetComponent* BaseWidgetComp;

    // Label widget at Pin_2 (Collector)
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "BJT Pins")
    UWidgetComponent* CollectorWidgetComp;

    // Widget class for the emitter label; assigned on the Blueprint CDO
    UPROPERTY(EditDefaultsOnly, Category = "BJT Pins")
    TSubclassOf<UUserWidget> EmitterWidgetClass;

    // Widget class for the base label; assigned on the Blueprint CDO
    UPROPERTY(EditDefaultsOnly, Category = "BJT Pins")
    TSubclassOf<UUserWidget> BaseWidgetClass;

    // Widget class for the collector label; assigned on the Blueprint CDO
    UPROPERTY(EditDefaultsOnly, Category = "BJT Pins")
    TSubclassOf<UUserWidget> CollectorWidgetClass;

private:
    double LastPrintRealTime = -1.0;
    static constexpr double PrintThrottleSeconds = 0.5;

protected:
    virtual void BeginPlay() override;
};
