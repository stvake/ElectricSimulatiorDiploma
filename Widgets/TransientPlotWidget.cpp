#include "TransientPlotWidget.h"

#include "Rendering/DrawElements.h"     // FSlateDrawElement
#include "Brushes/SlateColorBrush.h"    // FSlateColorBrush
#include "Fonts/SlateFontInfo.h"
#include "Styling/CoreStyle.h"          // FCoreStyle::GetDefaultFontStyle


namespace PlotLayout
{
    constexpr float PadLeft = 42.f;     // room for Y-axis tick labels
    constexpr float PadRight = 10.f;
    constexpr float PadTop = 22.f;      // room for the chart title
    constexpr float PadBottom = 28.f;   // room for X-axis tick labels

    constexpr int32 NumYTicks = 4;      // horizontal reference lines
    constexpr int32 NumXTicks = 5;      // vertical time markers

    // Maximum polyline points fed to Slate
    constexpr int32 MaxPolylinePoints = 600;
}

void UTransientPlotWidget::SetData(
    const TArray<FTransientSample>& InSamples,
    bool bIsVoltage,
    const FString& InComponentName)
{
    Samples = InSamples;
    bPlotVoltage = bIsVoltage;
    YUnit = bIsVoltage ? TEXT("V") : TEXT("mA");
    ChartTitle = FString::Printf(
        TEXT("%s  |  %s (%s)"),
        *InComponentName,
        bIsVoltage ? TEXT("Voltage") : TEXT("Current"),
        *YUnit
        );
}

// NativePaint: called every frame the widget is visible
int32 UTransientPlotWidget::NativePaint(
    const FPaintArgs& Args,
    const FGeometry& AllottedGeometry,
    const FSlateRect& MyCullingRect,
    FSlateWindowElementList& OutDrawElements,
    int32 LayerId,
    const FWidgetStyle& InWidgetStyle,
    bool bParentEnabled) const
{
    const FVector2D WidgetSize = AllottedGeometry.GetLocalSize();
    const float W = WidgetSize.X;
    const float H = WidgetSize.Y;

    // Plotting area in local-space pixels (inside the padding)
    const FVector2D PlotOrigin(PlotLayout::PadLeft, PlotLayout::PadTop);
    const FVector2D PlotSize(
        FMath::Max(1.f, W - PlotLayout::PadLeft - PlotLayout::PadRight),
        FMath::Max(1.f, H - PlotLayout::PadTop - PlotLayout::PadBottom)
        );

    // 1. Background fill
    {
        const FSlateColorBrush BgBrush(BackgroundColor);
        FSlateDrawElement::MakeBox(
            OutDrawElements, LayerId,
            AllottedGeometry.ToPaintGeometry(),
            &BgBrush,
            ESlateDrawEffect::None,
            BackgroundColor);
    }
    ++LayerId;

    // 2. Build polyline + get data extents
    TArray<FVector2D> Polyline;
    float MinVal = 0.f, MaxVal = 1.f;
    float MinTime = 0.f, MaxTime = 1.f;

    if (Samples.Num() > 1)
    {
        BuildPolyline(
            PlotOrigin, PlotSize,
            PlotLayout::MaxPolylinePoints,
            Polyline,
            MinVal, MaxVal, MinTime, MaxTime
            );
    }

    // 3. Axis lines (two-element line for L-shape: left + bottom)
    {
        const FLinearColor AC = AxisColor;

        // Vertical left axis
        TArray<FVector2D> VAxis = {
            FVector2D(PlotOrigin.X, PlotOrigin.Y),
            FVector2D(PlotOrigin.X, PlotOrigin.Y + PlotSize.Y)
        };
        FSlateDrawElement::MakeLines(
            OutDrawElements, LayerId,
            AllottedGeometry.ToPaintGeometry(), VAxis,
            ESlateDrawEffect::None, AC, true, 1.f
            );

        // Horizontal bottom axis
        TArray<FVector2D> HAxis = {
            FVector2D(PlotOrigin.X, PlotOrigin.Y + PlotSize.Y),
            FVector2D(PlotOrigin.X + PlotSize.X, PlotOrigin.Y + PlotSize.Y)
        };
        FSlateDrawElement::MakeLines(
            OutDrawElements, LayerId,
            AllottedGeometry.ToPaintGeometry(), HAxis,
            ESlateDrawEffect::None, AC, true, 1.f
            );
    }
    ++LayerId;

    // 4. Y-axis tick lines + labels, evenly spaced between MinVal and MaxVal
    {
        const float ValRange = (MaxVal > MinVal) ? (MaxVal - MinVal) : 1.f;
        const float TickStep = PlotSize.Y / FMath::Max(1, PlotLayout::NumYTicks);
        const FLinearColor GridColor(AxisColor.R, AxisColor.G, AxisColor.B, 0.25f);

        for (int32 i = 0; i <= PlotLayout::NumYTicks; ++i)
        {
            const float PY = PlotOrigin.Y + PlotSize.Y - i * TickStep;

            // Faint horizontal grid line
            TArray<FVector2D> GridLine = {
                FVector2D(PlotOrigin.X, PY),
                FVector2D(PlotOrigin.X + PlotSize.X, PY)
            };
            FSlateDrawElement::MakeLines(
                OutDrawElements, LayerId,
                AllottedGeometry.ToPaintGeometry(), GridLine,
                ESlateDrawEffect::None, GridColor, false, 1.f
                );

            // Numeric label to the left of the axis
            const float DataVal = MinVal + (ValRange * i) / PlotLayout::NumYTicks;

            // Use mA for current (cleaner numbers), V for voltage
            FString Label;
            if (bPlotVoltage)
                Label = FString::Printf(TEXT("%.2f"), DataVal);
            else
                Label = FString::Printf(TEXT("%.1f"), DataVal * 1000.f); // A -> mA

            DrawText(
                OutDrawElements, LayerId, AllottedGeometry,
                FVector2D(2.f, PY - 7.f), Label, TextColor, 8
                );
        }
    }
    ++LayerId;

    // 5. X-axis tick labels (time in ms)
    {
        const float TimeRange = (MaxTime > MinTime) ? (MaxTime - MinTime) : 1.f;
        const float TickStep = PlotSize.X / FMath::Max(1, PlotLayout::NumXTicks - 1);

        for (int32 i = 0; i < PlotLayout::NumXTicks; ++i)
        {
            const float PX = PlotOrigin.X + i * TickStep;
            const float TimeS = MinTime + (TimeRange * i) / (PlotLayout::NumXTicks - 1);

            // Small tick mark on the axis
            TArray<FVector2D> Tick = {
                FVector2D(PX, PlotOrigin.Y + PlotSize.Y),
                FVector2D(PX, PlotOrigin.Y + PlotSize.Y + 4.f)
            };
            FSlateDrawElement::MakeLines(
                OutDrawElements, LayerId,
                AllottedGeometry.ToPaintGeometry(), Tick,
                ESlateDrawEffect::None, AxisColor, false, 1.f
                );

            // Time label: show in ms for readability
            const FString Label = FString::Printf(TEXT("%.1fms"), TimeS * 1000.f);
            DrawText(
                OutDrawElements, LayerId, AllottedGeometry,
                FVector2D(PX - 14.f, PlotOrigin.Y + PlotSize.Y + 6.f),
                Label, TextColor, 8
                );
        }
    }
    ++LayerId;

    // 6. Signal polyline (the actual waveform)
    if (Polyline.Num() >= 2)
    {
        const FLinearColor LineCol = bPlotVoltage ? VoltageLineColor : CurrentLineColor;
        FSlateDrawElement::MakeLines(
            OutDrawElements, LayerId,
            AllottedGeometry.ToPaintGeometry(),
            Polyline,
            ESlateDrawEffect::None,
            LineCol,
            true,           // anti-alias
            LineThickness);
    }
    ++LayerId;

    // 7. Chart title (top-left)
    DrawText(
        OutDrawElements, LayerId, AllottedGeometry,
        FVector2D(PlotOrigin.X, 4.f), ChartTitle, TextColor, 9
        );
    ++LayerId;

    // Let the Blueprint widget tree (if any) paint on top
    return Super::NativePaint(
        Args, AllottedGeometry, MyCullingRect,
        OutDrawElements, LayerId, InWidgetStyle, bParentEnabled
        );
}

void UTransientPlotWidget::BuildPolyline(
    const FVector2D& PlotOrigin,
    const FVector2D& PlotSize,
    int32 MaxPoints,
    TArray<FVector2D>& OutPoints,
    float& OutMinVal, float& OutMaxVal,
    float& OutMinTime, float& OutMaxTime) const
{
    if (Samples.Num() < 2) return;

    // Compute data extents
    OutMinTime = Samples[0].Time;
    OutMaxTime = Samples.Last().Time;

    OutMinVal = FLT_MAX;
    OutMaxVal = -FLT_MAX;

    for (const FTransientSample& S : Samples)
    {
        const float Val = bPlotVoltage ? S.VoltageDrop : S.Current;
        if (Val < OutMinVal) OutMinVal = Val;
        if (Val > OutMaxVal) OutMaxVal = Val;
    }

    // Guarantee a non-zero range so the divisor below is safe and the line
    // does not collapse to a horizontal stripe in the middle of the plot.
    const float Range = OutMaxVal - OutMinVal;
    if (Range < 1e-9f)
    {
        const float Mid = OutMinVal;
        OutMinVal = Mid - 0.5f;
        OutMaxVal = Mid + 0.5f;
    }
    else
    {
        // 5 % margin so the waveform doesn't touch the axis edges
        const float Margin = Range * 0.05f;
        OutMinVal -= Margin;
        OutMaxVal += Margin;
    }

    // Subsample: never produce more than MaxPoints entries
    const int32 N = Samples.Num();
    const int32 Step = FMath::Max(1, N / MaxPoints);

    OutPoints.Reserve(N / Step + 2);

    const float TimeRange = OutMaxTime - OutMinTime;
    const float ValRange = OutMaxVal - OutMinVal;

    for (int32 i = 0; i < N; i += Step)
    {
        const FTransientSample& S = Samples[i];
        const float Val = bPlotVoltage ? S.VoltageDrop : S.Current;

        // Map to local pixel coordinates
        const float PX = PlotOrigin.X +
            ((S.Time - OutMinTime) / TimeRange) * PlotSize.X;

        // Y is flipped: higher values sit higher on screen (lower Y coordinate)
        const float PY = PlotOrigin.Y + PlotSize.Y -
            ((Val - OutMinVal) / ValRange) * PlotSize.Y;

        OutPoints.Add(FVector2D(PX, PY));
    }

    // Always include the very last sample so the line reaches the right edge
    if (N > 0 && (N - 1) % Step != 0)
    {
        const FTransientSample& S = Samples.Last();
        const float Val = bPlotVoltage ? S.VoltageDrop : S.Current;

        const float PX = PlotOrigin.X + PlotSize.X;
        const float PY = PlotOrigin.Y + PlotSize.Y -
            ((Val - OutMinVal) / ValRange) * PlotSize.Y;

        OutPoints.Add(FVector2D(PX, PY));
    }
}

void UTransientPlotWidget::DrawText(
    FSlateWindowElementList& OutDrawElements,
    int32 LayerId,
    const FGeometry& Geom,
    const FVector2D& LocalPos,
    const FString& Text,
    const FLinearColor& Color,
    int32 FontSize)
{
    const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", FontSize);

    FSlateDrawElement::MakeText(
        OutDrawElements,
        LayerId,
        Geom.ToPaintGeometry(LocalPos, FVector2D(300.f, 20.f)),
        Text,
        Font,
        ESlateDrawEffect::None,
        Color);
}
