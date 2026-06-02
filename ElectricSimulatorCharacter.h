// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MNASolvers/MNATransientSolver.h"		// FTransientSimContext, FTransientSample
#include "Widgets/TransientResultsOverlay.h"
#include "ElectricSimulatorCharacter.generated.h"

class UInputComponent;
class USkeletalMeshComponent;
class USceneComponent;
class UCameraComponent;
class UMotionControllerComponent;
class UAnimMontage;
class USoundBase;

UENUM(BlueprintType)
enum class ESimulationMode : uint8
{
	Linear UMETA(DisplayName = "Linear"),
	Transient UMETA(DisplayName = "Transient"),
	NonLinear UMETA(DisplayName = "Non-Linear")
};

UCLASS(config=Game)
class AElectricSimulatorCharacter : public ACharacter
{
	GENERATED_BODY()

	/** First person camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCameraComponent;

public:
	AElectricSimulatorCharacter();

	/** Base turn rate, in deg/sec. Other scaling may affect final turn rate. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category=Camera)
	float BaseTurnRate;

	/** Base look up/down rate, in deg/sec. Other scaling may affect final rate. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category=Camera)
	float BaseLookUpRate;
	
	/** Returns FirstPersonCameraComponent subobject **/
	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }

protected:
	virtual void BeginPlay() override;

	/** Handles moving forward/backward */
	void MoveForward(float Val);

	/** Handles strafing movement, left and right */
	void MoveRight(float Val);

	/**
	 * Called via input to turn at a given rate.
	 * @param Rate	This is a normalized rate, i.e. 1.0 means 100% of desired turn rate
	 */
	void TurnAtRate(float Rate);

	/**
	 * Called via input to turn look up/down at a given rate.
	 * @param Rate	This is a normalized rate, i.e. 1.0 means 100% of desired turn rate
	 */
	void LookUpAtRate(float Rate);

	// APawn interface
	virtual void SetupPlayerInputComponent(UInputComponent* InputComponent) override;
	// End of APawn interface

	// Called for zoom input
	void ZoomIn();
	void ZoomOut();

public:
	// Workbench the player is currently standing next to
	UPROPERTY()
	class AWorkbench* CurrentWorkbench = nullptr;

	// True while the player is looking down at a workbench
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Aux vars")
	bool bIsLookingAtBoard = false;

	// Enters or exits workbench top-down view
	void ToggleWorkbenchView();

	// Component currently being dragged
	UPROPERTY()
	AElectronicComponent* DraggedComponent;
	// Offset between the actor center and the exact click position on the hitbox
	FVector GrabOffsetLocal;

	// Breadboard the cursor is over or last hovered
	UPROPERTY()
	ABreadboard* CurrentHoveredBoard;

	// Component interaction press/release dispatchers
	void InteractWithComponentStart();
	void InteractWithComponentEnd();

	virtual void Tick(float DeltaTime) override;

	// Returns true when every pin of the dragged component lands on a valid hole
	bool IsComponentPlacementValid() const;

	// Registry of components the player can spawn
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Depot")
	TMap<FString, TSubclassOf<AElectronicComponent>> DepotRegistry;

	// Called by the depot widget to spawn a component 
	// and immediately attach it to the cursor for placement.
	UFUNCTION(BlueprintCallable, Category = "Depot")
	void SpawnComponentFromDepot(
		TSubclassOf<AElectronicComponent> ClassToSpawn, 
		FString CustomName, 
		TMap<FString, float> Properties
		);

	// Restores GameAndUI input mode after spawning a component from the depot
	UFUNCTION(BlueprintCallable, Category = "Depot")
	void RestoreAfterSpawn();

	// Subset of DepotRegistry containing only the components valid for the
	// currently selected simulation mode
	UFUNCTION(BlueprintPure, Category = "Depot")
	TMap<FString, TSubclassOf<AElectronicComponent>> GetDepotForCurrentMode() const;

	// -- Transient simulation state --------------------------------------------

	// Cached topology built on Start, reused every tick
	FTransientSimContext TransientContext;

	// True while the tick-driven simulation is running
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Circuit Simulation")
	bool bTransientRunning = false;

	// Simulation playback rate.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Circuit Simulation")
	float SimulationSpeed = 0.05f;

	// Trapezoidal step size in seconds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Circuit Simulation")
	float TransientTimeStep = 0.001f;

	// -- Simulation run ------------------------------------------------------
	UFUNCTION(BlueprintCallable, Category = "Circuit Simulation")
	void RunLinearSimulation();
	
	UFUNCTION(BlueprintCallable, Category = "Circuit Simulation")
	void RunNonLinearSimulation();
	
	// Toggles the transient simulation on/off
	UFUNCTION(BlueprintCallable, Category = "Circuit Simulation")
	void ToggleTransientSimulation();

	UFUNCTION(BlueprintCallable, Category = "SimulationSpeed")
	void IncreaseSimulationSpeed();
	UFUNCTION(BlueprintCallable, Category = "SimulationSpeed")
	void DecreaseSimulationSpeed();

	// -- Inspection state ------------------------------------------------------

	// True while the inspect input is held (polarity overlays)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	bool bIsInspectionMode = false;

	// Component currently under the mouse cursor
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	class AElectronicComponent* CurrentHoveredComponent = nullptr;

	// Press/release handlers for the inspect input
	void StartInspectionMode();
	void EndInspectionMode();

	// True while the detailed-inspect input is held (full property tooltip)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	bool bIsDetailedInspectionMode = false;

	// Press/release handlers for the detailed-inspect input
	void StartDetailedInspection();
	void EndDetailedInspection();

	// -- Transient results overlay ---------------------------------------------

	// Widget class instantiated to display post-simulation plots
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Circuit Simulation")
	TSubclassOf<UTransientResultsOverlay> TransientResultsOverlayClass;

	// Active overlay instance
	UPROPERTY()
	UTransientResultsOverlay* ActiveTransientOverlay = nullptr;

	// Creates the overlay, populates it from TransientContext.SampleLog, and adds it to the viewport.
	UFUNCTION(BlueprintCallable, Category = "Circuit Simulation")
	void ShowTransientResultsOverlay();

	// -- Sim widget controls ---------------------------------------------------

	// True while every component's sim-result widget is globally visible
	bool bGlobalSimWidgetVisible = false;

	// Ordered list of components whose sim widget is pinned to the HUD.
	// Used by ReflowPinnedWidgets to keep them stacked without overlap.
	UPROPERTY()
	TArray<AElectronicComponent*> PinnedSimComponents;

	// Toggles every component's sim widget on/off at once
	void ToggleGlobalSimWidgets();

	// Pins or unpins the sim widget of the component under the cursor to the HUD
	void PinHoveredComponentSimWidget();

	// -- Simulation mode -------------------------------------------------------

	// Which solver the run button dispatches
	UPROPERTY(BlueprintReadWrite, Category = "Circuit Simulation")
	ESimulationMode CurrentSimMode = ESimulationMode::Linear;

	// Single entry point for the run button. Dispatches based on CurrentSimMode.
	UFUNCTION(BlueprintCallable, Category = "Circuit Simulation")
	void RunSimulation();

	// Transient simulation events broadcast
	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FSimTransientEvent);

	UPROPERTY(BlueprintAssignable, Category = "Simulation")
	FSimTransientEvent OnTransientStarted;

	UPROPERTY(BlueprintAssignable, Category = "Simulation")
	FSimTransientEvent OnTransientStopped;

	// -- Editor mode ----------------------------------------------------------

	// Drives the private editor state machine into Default mode
	UFUNCTION(BlueprintCallable, Category = "Editor")
	void SetEditorModeDefault();

	// Drives the private editor state machine into Deletion mode
	UFUNCTION(BlueprintCallable, Category = "Editor")
	void SetEditorModeDeletion();

	// Blueprint query so widgets can show the correct mode on construct
	UFUNCTION(BlueprintPure, Category = "Editor")
	bool IsInDeletionMode() const { return currentEditorState == Deletion; }

	// -- Workbench lifecycle events ----------------------------------------------------------

	// Fired at the end of EnterWorkbenchMode. Implemented in Blueprint to show the HUD.
	UFUNCTION(BlueprintImplementableEvent, Category = "Workbench")
	void OnEnterWorkbenchMode();

	// Fired at the end of ExitWorkbenchMode. Implemented in Blueprint to hide the HUD.
	UFUNCTION(BlueprintImplementableEvent, Category = "Workbench")
	void OnExitWorkbenchMode();

private:
	// -- Editor state ----------------------------------------------------------

	enum Editor_State { Default, Deletion };
	Editor_State currentEditorState;

	// Default editor mode actions
	void GrabComponent();
	void ReleaseComponent();
	void RotateComponent();

	// Deletion editor mode actions
	void DeleteComponent();
	
	// Re-enables HitboxComp on DraggedComponent and clears the pointer.
	void ClearDraggedComponent();

	// -- Input binding helpers -------------------------------------------------

	void BindMovementInputs(UInputComponent* PIC);
	void BindWorkbenchInputs(UInputComponent* PIC);
	void BindSimulationInputs(UInputComponent* PIC);

	// -- Workbench helpers -----------------------------------------------------

	// Sphere overlap that returns the closest AWorkbench within search range
	AWorkbench* FindNearestWorkbench() const;
	void EnterWorkbenchMode(AWorkbench* Bench);
	void ExitWorkbenchMode();

	// -- Board helpers ---------------------------------------------------------

	// Returns CurrentHoveredBoard if valid; otherwise the first board in the level
	ABreadboard* GetTargetBoard() const;

	// -- Tick sub-routines -----------------------------------------------------

	void TickTransientSimulation(float DeltaTime);
	void TickHoverDetection();
	void TickDraggedComponentMovement();

	// -- Component drag helpers -----------------------------------------------------

	// Pass 1: refresh CurrentHoveredBoard from a cursor trace
	void UpdateHoveredBoardFromCursor(APlayerController* PC);

	// Pass 2: project the mouse ray onto the board's grid plane
	bool ProjectCursorOntoBoard(APlayerController* PC, const FTransform& OriginTransform, FVector& OutCursorOnBoard) const;

	// Pass 3: convert world-space cursor position into snapped grid indices
	void SnapCursorToGrid(const FVector& CursorOnBoard, const FTransform& OriginTransform, int32& OutCol, int32& OutRow) const;

	// Passes 4-6: compute the actor location from the snapped grid, validate, apply
	void PlaceDraggedComponentAtGrid(int32 Col, int32 Row, const FTransform& OriginTransform);

	// -- Pinned widget layout --------------------------------------------------

	// Recomputes the screen position of every pinned HUD widget so they stack
	// vertically instead of overlapping.
	void ReflowPinnedWidgets();

	// -- Internal simulation state ---------------------------------------------

	// Accumulates real delta time scaled by SimulationSpeed
	float AccumulatedSimTime = 0.f;

	// Hard cap on MNA steps per frame; prevents issues on lag spikes
	static constexpr int32 MaxStepsPerFrame = 50;
};
