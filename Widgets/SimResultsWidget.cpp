#include "SimResultsWidget.h"

void USimResultsWidget::SetSimulationText(const FString& InText)
{
    SimulationText = FText::FromString(InText);
}

void USimResultsWidget::SetComponentLabel(const FString& InName)
{
    ComponentLabel = FText::FromString(InName);
}
