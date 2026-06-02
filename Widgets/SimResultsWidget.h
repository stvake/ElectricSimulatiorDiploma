// Per-component simulation readout widget.
// Used both as a floating 3D widget above a component and as a HUD-pinned widget.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SimResultsWidget.generated.h"

UCLASS()
class USimResultsWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // Pushes the latest simulation result string into the widget
    UFUNCTION(BlueprintCallable, Category = "Simulation")
    void SetSimulationText(const FString& InText);

    // Updates the component name shown in the widget header
    UFUNCTION(BlueprintCallable, Category = "Simulation")
    void SetComponentLabel(const FString& InName);

    // Bound to text blocks in the Blueprint widget tree
    UPROPERTY(BlueprintReadOnly, Category = "Simulation")
    FText SimulationText;

    UPROPERTY(BlueprintReadOnly, Category = "Simulation")
    FText ComponentLabel;
};
