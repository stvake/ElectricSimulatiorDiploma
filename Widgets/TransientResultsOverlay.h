// Full-screen overlay shown after a transient simulation stops.
// Contains a scrollable list with one row per logged component; each row holds
// a voltage chart and a current chart side by side.
//
// Blueprint subclass (WBP_TransientResults) bindings:
//   - UScrollBox named "ResultsScrollBox"  (BindWidget)
//   - UButton    named "CloseButton"       (BindWidget)
//   - PlotWidgetClass set to WBP_TransientPlot on the CDO
//
// Instantiated by AElectricSimulatorCharacter::ShowTransientResultsOverlay().

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "../MNASolvers/MNATransientSolver.h"   // FTransientSample, FTransientSimContext
#include "TransientResultsOverlay.generated.h"

class AElectronicComponent;
class UScrollBox;
class UButton;
class UTransientPlotWidget;

UCLASS()
class UTransientResultsOverlay : public UUserWidget
{
    GENERATED_BODY()

public:
    /**
     * Populates the scroll box with one row per component. Each row contains
     * a voltage plot and a current plot side by side.
     *
     * @param Log   SampleLog from FTransientSimContext. Keys are component
     *              pointers; values are
     *              the full time-series arrays captured during the simulation.
     */
    void PopulateResults(
        const TMap<AElectronicComponent*, TArray<FTransientSample>>& Log);

    // Widget class used for each individual plot
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Plot")
    TSubclassOf<UTransientPlotWidget> PlotWidgetClass;

    // Fixed pixel footprint applied to every plot
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Plot")
    FVector2D PlotWidgetSize = FVector2D(340.f, 190.f);

protected:
    virtual void NativeConstruct() override;

    // Scrollable container that PopulateResults fills
    UPROPERTY(meta = (BindWidget))
    UScrollBox* ResultsScrollBox;

    // Clicking this button removes the overlay from the viewport
    UPROPERTY(meta = (BindWidget))
    UButton* CloseButton;

private:
    UFUNCTION()
    void OnCloseClicked();
};
