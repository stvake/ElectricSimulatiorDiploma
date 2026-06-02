// Custom UMG widget that draws a single-signal (voltage OR current) time-series
// chart using Slate's low-level paint API (NativePaint / FSlateDrawElement).

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "../MNASolvers/MNATransientSolver.h"   // FTransientSample
#include "TransientPlotWidget.generated.h"

UCLASS()
class UTransientPlotWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    /**
     * Loads a time-series and configures which signal to display.
     *
     * @param InSamples       Full-resolution sample array from SampleLog.
     * @param bIsVoltage      true  -> plot VoltageDrop (labelled in V)
     *                        false -> plot Current     (labelled in mA)
     * @param InComponentName Displayed in the chart title
     */
    void SetData(
        const TArray<FTransientSample>& InSamples,
        bool bIsVoltage,
        const FString& InComponentName
        );

    // -- Appearance ----------------------------------------------------------

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot|Appearance")
    FLinearColor BackgroundColor = FLinearColor(0.06f, 0.06f, 0.09f, 1.f);

    // Line color when displaying voltage
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot|Appearance")
    FLinearColor VoltageLineColor = FLinearColor(0.25f, 0.78f, 1.f, 1.f);

    // Line color when displaying current
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot|Appearance")
    FLinearColor CurrentLineColor = FLinearColor(1.f, 0.62f, 0.1f, 1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot|Appearance")
    FLinearColor AxisColor = FLinearColor(0.45f, 0.45f, 0.45f, 1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot|Appearance")
    FLinearColor TextColor = FLinearColor(0.82f, 0.82f, 0.82f, 1.f);

    // Pixel thickness of the signal polyline
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plot|Appearance")
    float LineThickness = 1.5f;

protected:
    // Core draw function called every frame the widget is visible.
    // Renders background -> axis lines -> tick labels -> signal polyline -> title.
    virtual int32 NativePaint(
        const FPaintArgs& Args,
        const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect,
        FSlateWindowElementList& OutDrawElements,
        int32 LayerId,
        const FWidgetStyle& InWidgetStyle,
        bool bParentEnabled
        ) const override;

private:
    // Internal state populated by SetData()

    TArray<FTransientSample> Samples;   // full-resolution data
    bool bPlotVoltage = true;           // which column to plot
    FString ChartTitle;                 // e.g. "Resistor_1  |  Voltage (V)"
    FString YUnit;                      // "V" or "mA"

    // -- Drawing helpers -----------------------------------------------------

    /**
     * Builds a pixel-space polyline by subsampling Samples down to at most
     * MaxPoints entries (capped to the widget's pixel width so we never draw
     * more segments than there are pixel columns). Also writes the data
     * extents so the caller can label the axes.
     */
    void BuildPolyline(
        const FVector2D& PlotOrigin,
        const FVector2D& PlotSize,
        int32 MaxPoints,
        TArray<FVector2D>& OutPoints,
        float& OutMinVal, float& OutMaxVal,
        float& OutMinTime, float& OutMaxTime
        ) const;

    /**
     * Draws a single-line text label at a local-space pixel position.
     * FontSize is in Slate points (roughly screen pixels at 1x DPI).
     */
    static void DrawText(
        FSlateWindowElementList& OutDrawElements,
        int32 LayerId,
        const FGeometry& Geom,
        const FVector2D& LocalPos,
        const FString& Text,
        const FLinearColor& Color,
        int32 FontSize = 9
        );
};
