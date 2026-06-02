#include "TransientResultsOverlay.h"
#include "TransientPlotWidget.h"

#include "Components/ScrollBox.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/Spacer.h"

#include "../ElectricComponents/ElectronicComponent.h"

void UTransientResultsOverlay::NativeConstruct()
{
    Super::NativeConstruct();

    // Wire up the close button declared in the Blueprint widget tree
    if (CloseButton)
        CloseButton->OnClicked.AddDynamic(this, &UTransientResultsOverlay::OnCloseClicked);
}

void UTransientResultsOverlay::OnCloseClicked()
{
    RemoveFromParent();
}

void UTransientResultsOverlay::PopulateResults(
    const TMap<AElectronicComponent*, TArray<FTransientSample>>& Log)
{
    if (!ResultsScrollBox)
    {
        UE_LOG(LogTemp, Error,
            TEXT("UTransientResultsOverlay: ResultsScrollBox binding is null. "
                 "Make sure WBP_TransientResults has a UScrollBox named 'ResultsScrollBox'."));
        return;
    }

    if (!PlotWidgetClass)
    {
        UE_LOG(LogTemp, Error,
            TEXT("UTransientResultsOverlay: PlotWidgetClass is not set. "
                 "Assign WBP_TransientPlot in the Blueprint CDO Details panel."));
        return;
    }

    ResultsScrollBox->ClearChildren();

    if (Log.Num() == 0)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("UTransientResultsOverlay::PopulateResults - log is empty, nothing to display."));
        return;
    }

    // Sort components by name so the display order is deterministic
    TArray<AElectronicComponent*> SortedComps;
    Log.GetKeys(SortedComps);
    SortedComps.Sort(
        [](const AElectronicComponent& A, const AElectronicComponent& B)
        {
            return A.ComponentName < B.ComponentName;
        }
        );

    // Build one row per component
    for (AElectronicComponent* Comp : SortedComps)
    {
        if (!Comp) continue;
        const TArray<FTransientSample>* Samples = Log.Find(Comp);
        if (!Samples || Samples->Num() < 2) continue;

        // Outer vertical container (label + plots)
        UVerticalBox* CompRow = NewObject<UVerticalBox>(this);

        // Component name label
        UTextBlock* NameLabel = NewObject<UTextBlock>(this);
        NameLabel->SetText(FText::FromString(Comp->ComponentName));
        NameLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.9f, 0.9f, 0.9f, 1.f)));
        {
            FSlateFontInfo Font = NameLabel->Font;
            Font.Size = 11;
            NameLabel->SetFont(Font);
        }

        UVerticalBoxSlot* NameSlot = CompRow->AddChildToVerticalBox(NameLabel);
        NameSlot->SetPadding(FMargin(8.f, 10.f, 8.f, 4.f));
        NameSlot->SetHorizontalAlignment(HAlign_Left);

        // Horizontal row holding the two plots
        UHorizontalBox* PlotRow = NewObject<UHorizontalBox>(this);

        // Helper: instantiate one plot widget wrapped in a fixed-size SizeBox
        auto AddPlot = [&](bool bIsVoltage)
        {
            UTransientPlotWidget* Plot = CreateWidget<UTransientPlotWidget>(
                GetOwningPlayer(), PlotWidgetClass);

            if (!Plot)
            {
                UE_LOG(LogTemp, Warning,
                    TEXT("UTransientResultsOverlay: CreateWidget failed for PlotWidgetClass."));
                return;
            }

            Plot->SetData(*Samples, bIsVoltage, Comp->ComponentName);

            USizeBox* SizeBox = NewObject<USizeBox>(this);
            SizeBox->SetWidthOverride(PlotWidgetSize.X);
            SizeBox->SetHeightOverride(PlotWidgetSize.Y);
            SizeBox->AddChild(Plot);

            UHorizontalBoxSlot* HSlot = PlotRow->AddChildToHorizontalBox(SizeBox);
            HSlot->SetPadding(FMargin(8.f, 0.f, 8.f, 0.f));
            HSlot->SetHorizontalAlignment(HAlign_Fill);
            HSlot->SetVerticalAlignment(VAlign_Fill);
        };

        AddPlot(true);   // voltage chart (left)
        AddPlot(false);  // current chart (right)

        UVerticalBoxSlot* PlotSlot = CompRow->AddChildToVerticalBox(PlotRow);
        PlotSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));

        // Thin horizontal separator (height driven by the trailing padding)
        USpacer* Sep = NewObject<USpacer>(this);
        Sep->SetSize(FVector2D(1.f, 1.f));
        UVerticalBoxSlot* SepSlot = CompRow->AddChildToVerticalBox(Sep);
        SepSlot->SetPadding(FMargin(8.f, 0.f, 8.f, 2.f));

        ResultsScrollBox->AddChild(CompRow);
    }
}
