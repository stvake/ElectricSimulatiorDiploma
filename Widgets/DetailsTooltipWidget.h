// Tooltip widget shown when the player inspects a component on the breadboard.
// The visual layout and PopulateTooltip implementation live in the WBP_DetailsTooltip Blueprint.
#pragma once
#include "Blueprint/UserWidget.h"
#include "../ElectricComponents/ElectronicComponent.h" // for FElectricalProperty
#include "DetailsTooltipWidget.generated.h"

UCLASS()
class UDetailsTooltipWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Implemented in Blueprint; fills the tooltip with the component name
	// and the list of read-only electrical properties.
	UFUNCTION(BlueprintImplementableEvent, Category = "Inspection")
	void PopulateTooltip(const FString& CompName, const TArray<FElectricalProperty>& Properties);
};