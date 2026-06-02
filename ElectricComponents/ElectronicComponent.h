#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "../Widgets/SimResultsWidget.h"
#include "ElectronicComponent.generated.h"

USTRUCT(BlueprintType)
struct FElectricalProperty
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "UI")
    FString PropertyName;

    UPROPERTY(BlueprintReadOnly, Category = "UI")
    FString PropertyValue;
};

UCLASS()
class AElectronicComponent : public AActor
{
    GENERATED_BODY()

public:
    AElectronicComponent();

    // Invisible root that anchors all subobjects
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
    class USceneComponent* RootComp;

    // Primary mesh; pin sockets and leg meshes are children of this
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
    class UStaticMeshComponent* MainMeshComp;

    // Invisible clickable / grabbable volume
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
    class UBoxComponent* HitboxComp;

    // Socket name used to snap Pin_0 to the breadboard grid
    UPROPERTY(EditDefaultsOnly, Category = "Pins")
    FName PrimaryPinSocketName = TEXT("Pin_0");

    // Per-component vertical offset applied while dragging
    UPROPERTY(EditAnywhere, Category = "CustomSettings")
    float DragHeightOffset = -2.0f;

    FVector GetPrimaryPinLocalOffset() const;

    UFUNCTION(BlueprintCallable, Category = "Pins")
    TArray<FVector> GetAllPinWorldLocations() const;

    // -- MNA Simulation -------------------------------------------------------

    // User-facing name displayed in widgets and logs
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Identification")
    FString ComponentName = TEXT("Unnamed");

    // Receives solver results. Overridden by subclasses to format a display string
    // via PushSimResultsText() and react visually.
    UFUNCTION(BlueprintCallable, Category = "Simulation")
    virtual void ReceiveSimulationData(float InVoltageDrop, float InCurrent);

    // Property name -> %g-formatted raw float value.
    // Consumed by the depot widget to build one editable field per parameter.
    UFUNCTION(BlueprintCallable, Category = "Configuration")
    virtual TMap<FString, FString> GetEditableProperties() const;

    // Applies a name->value map produced by the depot widget.
    // Called once at spawn time, before the player begins dragging.
    UFUNCTION(BlueprintCallable, Category = "Configuration")
    virtual void SetProperties(const TMap<FString, float>& Props);

    // Resets per-run display state at the start of a new simulation
    UFUNCTION(BlueprintCallable, Category = "Simulation")
    virtual void ResetTransientDisplay();

    // CDO lookup helper. Returns the default editable properties for a given class
    // without spawning an actor instance.
    UFUNCTION(BlueprintCallable, Category = "Configuration")
    static TMap<FString, FString> GetDefaultEditablePropertiesForClass(
        TSubclassOf<AElectronicComponent> ComponentClass);

protected:
    virtual void BeginPlay() override;

    UFUNCTION()
    void MyHandleBeginCursorOver(AActor* TouchedActor);

    UFUNCTION()
    void MyHandleEndCursorOver(AActor* TouchedActor);

    // Routes the latest result string to whichever surface is active
    // (floating 3D widget or pinned HUD widget).
    void PushSimResultsText(const FString& Msg);

    // Increments / decrements the override-widget refcount and re-applies
    // sim widget visibility. bShown = true when an override is being shown.
    void NotifyOverrideWidgetChanged(bool bShown);

public:
    // -- Polarity UI ----------------------------------------------------------

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Polarity")
    bool bIsPolarized = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Polarity")
    class UWidgetComponent* PlusWidgetComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Polarity")
    class UWidgetComponent* MinusWidgetComp;

    UFUNCTION(BlueprintCallable, Category = "Polarity")
    virtual void SetPolarityUIVisible(bool bVisible);

    // -- Detailed Inspection UI (static properties shown on hover) ------------

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inspection")
    class UWidgetComponent* DetailsWidgetComp;

    // Refreshes the details tooltip after a property change
    void UpdateDetailsWidget() const;

    UFUNCTION(BlueprintCallable, Category = "Inspection")
    virtual TArray<FElectricalProperty> GetElectricalProperties() const;

    UFUNCTION(BlueprintCallable, Category = "Inspection")
    void SetDetailsUIVisible(bool bVisible);

    // -- Simulation Results Widget ---------------------------------------------

    // Floating 3D widget showing live solver output above the component.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Simulation")
    class UWidgetComponent* SimResultsWidgetComp;

    // Widget class instantiated for SimResultsWidgetComp; set on the Blueprint CDO.
    UPROPERTY(EditDefaultsOnly, Category = "Simulation")
    TSubclassOf<USimResultsWidget> SimResultsWidgetClass;

    // Vertical offset of the floating widget above the component center, in UE units.
    UPROPERTY(EditAnywhere, Category = "Simulation")
    float SimWidgetZOffset = 10.f;

    // Whether the floating 3D widget is currently meant to be visible
    bool bSimWidgetVisible = false;

    // Whether the widget has been promoted to the HUD (3D widget hidden)
    bool bSimWidgetPinned = false;

    // Most recent formatted result string (produced by PushSimResultsText)
    FString LastSimResult;

    // Most recent solved electrical values, written by the transient solver
    float LastVoltageDrop = 0.f;
    float LastCurrent = 0.f;

    // Viewport-level widget instance while pinned; null otherwise
    UPROPERTY()
    USimResultsWidget* PinnedHUDWidget = nullptr;

    // Sets floating widget visibility. Pinned components are skipped because
    // their widget lives on the HUD and is controlled separately.
    UFUNCTION(BlueprintCallable, Category = "Simulation")
    void SetSimResultsWidgetVisible(bool bVisible);

    // Pins the floating widget to the HUD, or unpins it back to floating.
    UFUNCTION(BlueprintCallable, Category = "Simulation")
    bool TogglePinSimResultsToHUD();

    // Refreshes the sim results widget after a property change
    void UpdateSimResultsWidget() const;

private:
    // Refcount of active override widgets (polarity / details).
    // While > 0 the sim results widget is suppressed regardless of bSimWidgetVisible.
    int32 ActiveOverrideCount = 0;

    // Single source of truth for SimResultsWidgetComp visibility:
    //   visible if bSimWidgetVisible && !bSimWidgetPinned && ActiveOverrideCount == 0
    void ApplySimWidgetVisibility();

    FVector DetailsWidgetOriginalRelLoc = FVector::ZeroVector;
    FVector SimResultsWidgetOriginalRelLoc = FVector::ZeroVector;

    // Resets WidgetComp to OriginalRelLoc, then nudges it inward if its projected
    // screen position falls outside the viewport. No-op if already on screen.
    void ClampWidgetToScreen(UWidgetComponent* WidgetComp, const FVector& OriginalRelLoc);
};
