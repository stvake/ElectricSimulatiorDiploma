// Copyright Epic Games, Inc. All Rights Reserved.

#include "ElectricSimulatorCharacter.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Components/BoxComponent.h"

#include "WorkSpace/Workbench.h"
#include "ElectricComponents/ElectronicComponent.h"
#include "WorkSpace/Breadboard.h"
#include "MNASolvers/MNALinearSolver.h"
#include "MNASolvers/MNATransientSolver.h"
#include "MNASolvers/MNANonLinearSolver.h"
#include "Widgets/DetailsTooltipWidget.h"
#include "Widgets/TransientResultsOverlay.h"

#include "ElectricComponents/Linear/BatteryComponent.h"
#include "ElectricComponents/Linear/ResistorComponent.h"
#include "ElectricComponents/Linear/LedComponent.h"
#include "ElectricComponents/WireComponent.h"
#include "ElectricComponents/TimeDependant/CapacitorComponent.h"
#include "ElectricComponents/TimeDependant/InductorComponent.h"
#include "ElectricComponents/NonLinear/NLLedComponent.h"
#include "ElectricComponents/NonLinear/BJTComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogFPChar, Warning, All);

//////////////////////////////////////////////////////////////////////////
// AElectricSimulatorCharacter

AElectricSimulatorCharacter::AElectricSimulatorCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(55.f, 96.0f);

	BaseTurnRate = 45.f;
	BaseLookUpRate = 45.f;

	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCameraComponent->SetupAttachment(GetCapsuleComponent());
	FirstPersonCameraComponent->SetRelativeLocation(FVector(-39.56f, 1.75f, 64.f));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;

	PrimaryActorTick.bCanEverTick = true;
}

void AElectricSimulatorCharacter::BeginPlay()
{
	Super::BeginPlay();
}

//////////////////////////////////////////////////////////////////////////
// Input

void AElectricSimulatorCharacter::SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent)
{
	check(PlayerInputComponent);

	BindMovementInputs(PlayerInputComponent);
	BindWorkbenchInputs(PlayerInputComponent);
	BindSimulationInputs(PlayerInputComponent);
}

void AElectricSimulatorCharacter::BindMovementInputs(UInputComponent* PIC)
{
	// Jump
	PIC->BindAction("Jump", IE_Pressed, this, &ACharacter::Jump);
	PIC->BindAction("Jump", IE_Released, this, &ACharacter::StopJumping);

	// Translation
	PIC->BindAxis("MoveForward", this, &AElectricSimulatorCharacter::MoveForward);
	PIC->BindAxis("MoveRight", this, &AElectricSimulatorCharacter::MoveRight);

	// Two rotation binding flavours so different input devices behave correctly.
	// "Turn" handles devices supplying an absolute delta (e.g. mouse).
	// "TurnRate" is for devices treated as a rate of change (e.g. analog stick).
	PIC->BindAxis("Turn", this, &APawn::AddControllerYawInput);
	PIC->BindAxis("TurnRate", this, &AElectricSimulatorCharacter::TurnAtRate);
	PIC->BindAxis("LookUp", this, &APawn::AddControllerPitchInput);
	PIC->BindAxis("LookUpRate", this, &AElectricSimulatorCharacter::LookUpAtRate);

	// Zoom
	PIC->BindAction("Zoom", IE_Pressed,  this, &AElectricSimulatorCharacter::ZoomIn);
	PIC->BindAction("Zoom", IE_Released, this, &AElectricSimulatorCharacter::ZoomOut);
}

void AElectricSimulatorCharacter::BindWorkbenchInputs(UInputComponent* PIC)
{
	// Workbench interaction
	PIC->BindAction("Interact", IE_Pressed,  this, &AElectricSimulatorCharacter::ToggleWorkbenchView);

	// Component interactions
	PIC->BindAction("LeftClick", IE_Pressed, this, &AElectricSimulatorCharacter::InteractWithComponentStart);
	PIC->BindAction("LeftClick", IE_Released, this, &AElectricSimulatorCharacter::InteractWithComponentEnd);
	PIC->BindAction("RotateComponent", IE_Pressed, this, &AElectricSimulatorCharacter::RotateComponent);

	// Inspection mode
	PIC->BindAction("Inspect", IE_Pressed, this, &AElectricSimulatorCharacter::StartInspectionMode);
	PIC->BindAction("Inspect", IE_Released, this, &AElectricSimulatorCharacter::EndInspectionMode);
	
	PIC->BindAction("DetailedInspect", IE_Pressed, this, &AElectricSimulatorCharacter::StartDetailedInspection);
	PIC->BindAction("DetailedInspect", IE_Released, this, &AElectricSimulatorCharacter::EndDetailedInspection);
}

void AElectricSimulatorCharacter::BindSimulationInputs(UInputComponent* PIC)
{
	// Simulation speed adjustment
	PIC->BindAction("IncreaseSimSpeed", IE_Pressed, this, &AElectricSimulatorCharacter::IncreaseSimulationSpeed);
	PIC->BindAction("DecreaseSimSpeed", IE_Pressed, this, &AElectricSimulatorCharacter::DecreaseSimulationSpeed);

	// Simulation run
	PIC->BindAction("SimulateLinear", IE_Pressed, this, &AElectricSimulatorCharacter::RunLinearSimulation);
	PIC->BindAction("SimulateTransient", IE_Pressed, this, &AElectricSimulatorCharacter::ToggleTransientSimulation);
	PIC->BindAction("SimulateNonLinear", IE_Pressed, this, &AElectricSimulatorCharacter::RunNonLinearSimulation);
	
	// Sim widget controls
	PIC->BindAction("ToggleSimWidget", IE_Pressed, this, &AElectricSimulatorCharacter::ToggleGlobalSimWidgets);
	PIC->BindAction("PinSimWidget", IE_Pressed, this, &AElectricSimulatorCharacter::PinHoveredComponentSimWidget);
}

//////////////////////////////////////////////////////////////////////////
// Camera / Movement

void AElectricSimulatorCharacter::ZoomIn()
{
	// Narrow FOV for the zoom-in effect
	FirstPersonCameraComponent->SetFieldOfView(30.0f);
}

void AElectricSimulatorCharacter::ZoomOut()
{
	// Restore the default FOV
	FirstPersonCameraComponent->SetFieldOfView(90.0f);
}

void AElectricSimulatorCharacter::MoveForward(float Value)
{
	if (Value != 0.0f)
		AddMovementInput(GetActorForwardVector(), Value);
}

void AElectricSimulatorCharacter::MoveRight(float Value)
{
	if (Value != 0.0f)
		AddMovementInput(GetActorRightVector(), Value);
}

void AElectricSimulatorCharacter::TurnAtRate(float Rate)
{
	// Frame delta = normalised rate * base turn rate * frame time
	AddControllerYawInput(Rate * BaseTurnRate * GetWorld()->GetDeltaSeconds());
}

void AElectricSimulatorCharacter::LookUpAtRate(float Rate)
{
	// Frame delta = normalised rate * base look-up rate * frame time
	AddControllerPitchInput(Rate * BaseLookUpRate * GetWorld()->GetDeltaSeconds());
}

//////////////////////////////////////////////////////////////////////////
// Workbench

void AElectricSimulatorCharacter::ToggleWorkbenchView()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	// Already at a workbench -> exit
	if (bIsLookingAtBoard)
	{
		ExitWorkbenchMode();
		return;
	}

	// Otherwise find the nearest workbench in range and enter it
	AWorkbench* NearestBench = FindNearestWorkbench();
	if (NearestBench)
		EnterWorkbenchMode(NearestBench);
}

AWorkbench* AElectricSimulatorCharacter::FindNearestWorkbench() const
{
	// Sphere overlap returning every AWorkbench within SearchRadius
	const float SearchRadius = 300.0f;

	TArray<FOverlapResult> Overlaps;
	FCollisionShape Sphere = FCollisionShape::MakeSphere(SearchRadius);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	GetWorld()->OverlapMultiByObjectType(
		Overlaps,
		GetActorLocation(),
		FQuat::Identity,
		FCollisionObjectQueryParams(ECC_WorldDynamic),
		Sphere,
		Params
	);

	AWorkbench* NearestBench = nullptr;
	float BestDist = FLT_MAX;

	for (const FOverlapResult& Result : Overlaps)
	{
		if (AWorkbench* Bench = Cast<AWorkbench>(Result.GetActor()))
		{
			const float Dist = FVector::Dist(GetActorLocation(), Bench->GetActorLocation());
			if (Dist < BestDist)
			{
				BestDist = Dist;
				NearestBench = Bench;
			}
		}
	}

	return NearestBench;
}

void AElectricSimulatorCharacter::EnterWorkbenchMode(AWorkbench* Bench)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	CurrentWorkbench = Bench;
	bIsLookingAtBoard = true;
	currentEditorState = Default;

	PC->SetViewTargetWithBlend(CurrentWorkbench, 0.3f);
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);

	PC->bShowMouseCursor = true;
	PC->bEnableClickEvents = true;
	PC->bEnableMouseOverEvents = true;

	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(InputMode);
	
	OnEnterWorkbenchMode();
}

void AElectricSimulatorCharacter::ExitWorkbenchMode()
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	ReleaseComponent();
	bIsLookingAtBoard = false;

	PC->SetViewTargetWithBlend(this, 0.3f);
	PC->SetIgnoreMoveInput(false);
	PC->SetIgnoreLookInput(false);

	PC->bShowMouseCursor = false;
	PC->bEnableClickEvents = false;
	PC->bEnableMouseOverEvents = false;

	FInputModeGameOnly InputMode;
	PC->SetInputMode(InputMode);

	CurrentWorkbench = nullptr;

	OnExitWorkbenchMode();
}

//////////////////////////////////////////////////////////////////////////
// Editor state interactions

void AElectricSimulatorCharacter::InteractWithComponentStart()
{
	switch (currentEditorState)
	{
	case Default:
		GrabComponent();
		break;
	case Deletion:
		DeleteComponent();
		break;
	}
}

void AElectricSimulatorCharacter::InteractWithComponentEnd()
{
	if (currentEditorState == Default)
		ReleaseComponent();
}

void AElectricSimulatorCharacter::GrabComponent()
{
	if (!bIsLookingAtBoard) return;

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	FHitResult HitResult;
	PC->GetHitResultUnderCursor(ECC_Visibility, true, HitResult);

	if (HitResult.bBlockingHit && HitResult.GetActor())
	{
		if (AElectronicComponent* ClickedComp = Cast<AElectronicComponent>(HitResult.GetActor()))
		{
			ClearDraggedComponent();
			
			DraggedComponent = ClickedComp;

			// Disable the hitbox so the cursor trace passes through to the board
			if (DraggedComponent->HitboxComp)
				DraggedComponent->HitboxComp->SetCollisionProfileName(TEXT("NoCollision"));

			// Cache the click offset in local space
			GrabOffsetLocal = DraggedComponent->GetActorTransform().InverseTransformPosition(HitResult.Location);
		}
	}
}

void AElectricSimulatorCharacter::ReleaseComponent()
{
	ClearDraggedComponent();
}

void AElectricSimulatorCharacter::RotateComponent()
{
	if (currentEditorState != Default) return;
	if (!DraggedComponent) return;

	// Snapshot the rotation so it can be reverted if the move is invalid
	FRotator OriginalRotation = DraggedComponent->GetActorRotation();

	DraggedComponent->AddActorLocalRotation(FRotator(0.f, 90.f, 0.f));

	// Revert if the new rotation pushes any pin off the grid
	if (!IsComponentPlacementValid())
		DraggedComponent->SetActorRotation(OriginalRotation);
}

void AElectricSimulatorCharacter::DeleteComponent()
{
	if (!bIsLookingAtBoard) return;

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	FHitResult HitResult;
	PC->GetHitResultUnderCursor(ECC_Visibility, true, HitResult);

	if (HitResult.bBlockingHit && HitResult.GetActor())
	{
		if (AElectronicComponent* ClickedComp = Cast<AElectronicComponent>(HitResult.GetActor()))
		{
			ClearDraggedComponent();
			
			DraggedComponent = nullptr;

			if (ClickedComp->bSimWidgetPinned)
			{
				PinnedSimComponents.Remove(ClickedComp);
				ClickedComp->TogglePinSimResultsToHUD();
				ReflowPinnedWidgets();
			}

			ClickedComp->Destroy();
			
			PC->CurrentMouseCursor = EMouseCursor::Default;
		}
	}
}

void AElectricSimulatorCharacter::ClearDraggedComponent()
{
	if (DraggedComponent)
	{
		if (DraggedComponent->HitboxComp)
			DraggedComponent->HitboxComp->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		DraggedComponent = nullptr;
	}
}

//////////////////////////////////////////////////////////////////////////
// Inspection

void AElectricSimulatorCharacter::StartInspectionMode()
{
	bIsInspectionMode = true;
	if (CurrentHoveredComponent)
		CurrentHoveredComponent->SetPolarityUIVisible(true);
}

void AElectricSimulatorCharacter::EndInspectionMode()
{
	bIsInspectionMode = false;
	if (CurrentHoveredComponent)
		CurrentHoveredComponent->SetPolarityUIVisible(false);
}

void AElectricSimulatorCharacter::StartDetailedInspection()
{
	bIsDetailedInspectionMode = true;
	if (CurrentHoveredComponent)
		CurrentHoveredComponent->SetDetailsUIVisible(true);
}

void AElectricSimulatorCharacter::EndDetailedInspection()
{
	bIsDetailedInspectionMode = false;
	if (CurrentHoveredComponent)
		CurrentHoveredComponent->SetDetailsUIVisible(false);
}

//////////////////////////////////////////////////////////////////////////
// Tick

void AElectricSimulatorCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	TickTransientSimulation(DeltaTime);
	TickHoverDetection();
	TickDraggedComponentMovement();
}

void AElectricSimulatorCharacter::TickTransientSimulation(float DeltaTime)
{
	if (!bTransientRunning || !TransientContext.bIsValid) return;

	AccumulatedSimTime += DeltaTime * SimulationSpeed;

	int32 StepsThisFrame = 0;
	while (AccumulatedSimTime >= TransientTimeStep && StepsThisFrame < MaxStepsPerFrame)
	{
		TMap<int32, float> NodeVoltages;
		if (!UMNATransientSolver::StepTransientSimulation(TransientContext, TransientTimeStep, NodeVoltages))
		{
			bTransientRunning = false;
			GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Red,
				TEXT("Transient: Solver failed - simulation stopped."));
			break;
		}

		// Log one sample per solver step for every tracked component.
		const float T = TransientContext.ElapsedSimTime;

		for (AElectronicComponent* Comp : TransientContext.Passives)
			TransientContext.SampleLog.FindOrAdd(Comp).Add(
				{ T, Comp->LastVoltageDrop, Comp->LastCurrent });
		for (ACapacitorComponent* Cap : TransientContext.Capacitors)
			TransientContext.SampleLog.FindOrAdd(Cap).Add(
				{ T, Cap->LastVoltageDrop, Cap->LastCurrent });
		for (AInductorComponent* Ind : TransientContext.Inductors)
			TransientContext.SampleLog.FindOrAdd(Ind).Add(
				{ T, Ind->LastVoltageDrop, Ind->LastCurrent });
		for (ABatteryComponent* Bat : TransientContext.VoltageSources)
			TransientContext.SampleLog.FindOrAdd(Bat).Add(
				{ T, Bat->LastVoltageDrop, Bat->LastCurrent });

		AccumulatedSimTime -= TransientTimeStep;
		StepsThisFrame++;
	}
}

void AElectricSimulatorCharacter::TickHoverDetection()
{
	// Drop the hover state immediately if a component was grabbed
	if (DraggedComponent && CurrentHoveredComponent)
	{
		CurrentHoveredComponent->SetPolarityUIVisible(false);
		CurrentHoveredComponent = nullptr;
		return;
	}

	if (!bIsLookingAtBoard || DraggedComponent) return;

	if (bIsInspectionMode || bIsDetailedInspectionMode)
	{
		APlayerController* PC = Cast<APlayerController>(GetController());
		if (!PC) return;

		FHitResult HitResult;
		PC->GetHitResultUnderCursor(ECC_Visibility, true, HitResult);

		AElectronicComponent* HitComp = Cast<AElectronicComponent>(HitResult.GetActor());

		// Cursor moved from one component to smth
		if (HitComp != CurrentHoveredComponent)
		{
			// Hide UI on the previous component
			if (CurrentHoveredComponent)
			{
				CurrentHoveredComponent->SetPolarityUIVisible(false);
				CurrentHoveredComponent->SetDetailsUIVisible(false);
			}

			CurrentHoveredComponent = HitComp;

			// Show UI on the new one
			if (CurrentHoveredComponent)
			{
				if (bIsInspectionMode)
					CurrentHoveredComponent->SetPolarityUIVisible(true);
				if (bIsDetailedInspectionMode)
					CurrentHoveredComponent->SetDetailsUIVisible(true);
			}
		}
	}
}

void AElectricSimulatorCharacter::TickDraggedComponentMovement()
{
	if (!bIsLookingAtBoard || !DraggedComponent) return;

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	// Pass 1: refresh CurrentHoveredBoard via a cursor trace
	UpdateHoveredBoardFromCursor(PC);
	if (!CurrentHoveredBoard) return;

	const FTransform OriginTransform = CurrentHoveredBoard->BoardMesh->GetSocketTransform(FName("GridOrigin"));

	// Pass 2: stable cursor position via ray-plane intersection
	FVector CursorOnBoard;
	if (!ProjectCursorOntoBoard(PC, OriginTransform, CursorOnBoard)) return;

	// Pass 3: convert world cursor position to snapped grid indices
	int32 Col, Row;
	SnapCursorToGrid(CursorOnBoard, OriginTransform, Col, Row);

	// Passes 4-6: compute actor position, validate, apply
	PlaceDraggedComponentAtGrid(Col, Row, OriginTransform);
}

void AElectricSimulatorCharacter::UpdateHoveredBoardFromCursor(APlayerController* PC)
{
	FHitResult BoardTrace;
	PC->GetHitResultUnderCursor(ECC_Visibility, true, BoardTrace);

	if (BoardTrace.bBlockingHit)
		if (ABreadboard* Found = Cast<ABreadboard>(BoardTrace.GetActor()))
			CurrentHoveredBoard = Found;
}

bool AElectricSimulatorCharacter::ProjectCursorOntoBoard(
	APlayerController* PC, const FTransform& OriginTransform, FVector& OutCursorOnBoard) const
{
	FVector RayOrigin, RayDir;
	if (!PC->DeprojectMousePositionToWorld(RayOrigin, RayDir)) return false;

	const float BoardZ = OriginTransform.GetLocation().Z;

	// Ray-plane intersection: t = (PlaneZ - Origin.Z) / Dir.Z
	if (FMath::Abs(RayDir.Z) < KINDA_SMALL_NUMBER) return false; // ray parallel to board
	const float RayT = (BoardZ - RayOrigin.Z) / RayDir.Z;
	if (RayT < 0.f) return false; // plane is behind the camera

	OutCursorOnBoard = RayOrigin + RayDir * RayT;
	return true;
}

void AElectricSimulatorCharacter::SnapCursorToGrid(
	const FVector& CursorOnBoard, const FTransform& OriginTransform, int32& OutCol, int32& OutRow) const
{
	FVector LocalHit = OriginTransform.InverseTransformPosition(CursorOnBoard);
	OutCol = FMath::RoundToInt(LocalHit.X / CurrentHoveredBoard->GridSize);
	OutRow = FMath::RoundToInt(LocalHit.Y / CurrentHoveredBoard->GridSize);
	CurrentHoveredBoard->GetNearestValidHole(OutCol, OutRow);
}

void AElectricSimulatorCharacter::PlaceDraggedComponentAtGrid(
	int32 Col, int32 Row, const FTransform& OriginTransform)
{
	// Pass 4: convert snapped grid indices to a world-space Pin_0 target
	FVector SnappedLocal(Col * CurrentHoveredBoard->GridSize,
	                     Row * CurrentHoveredBoard->GridSize,
	                     0.f);
	FVector TargetPin0World  = OriginTransform.TransformPosition(SnappedLocal);
	TargetPin0World.Z += DraggedComponent->DragHeightOffset;

	// Pass 5: back-calculate the actor root location from the Pin_0 target
	FVector Pin0LocalOffset = DraggedComponent->GetPrimaryPinLocalOffset();
	FVector ProposedLocation = TargetPin0World - DraggedComponent->GetActorRotation().RotateVector(Pin0LocalOffset);

	// Pass 6: validate; revert if any pin would land off-grid
	FVector PreviousLocation = DraggedComponent->GetActorLocation();
	DraggedComponent->SetActorLocation(ProposedLocation);

	if (!IsComponentPlacementValid())
		DraggedComponent->SetActorLocation(PreviousLocation);
}

bool AElectricSimulatorCharacter::IsComponentPlacementValid() const
{
	if (!DraggedComponent || !CurrentHoveredBoard) return false;

	TArray<FVector> AllPins = DraggedComponent->GetAllPinWorldLocations();

	for (const FVector& PinLoc : AllPins)
	{
		int32 PinCol, PinRow;

		// Pin must land over the board
		if (!CurrentHoveredBoard->GetHoleFromWorldLocation(PinLoc, PinCol, PinRow))
			return false;

		// Hole must be valid (bounds, skipped rows/cols, power-rail gaps)
		if (!CurrentHoveredBoard->IsHoleValid(PinCol, PinRow))
			return false;
	}

	return true;
}

//////////////////////////////////////////////////////////////////////////
// Depot

void AElectricSimulatorCharacter::RestoreAfterSpawn()
{
	// Restore GameAndUI so the release click registers immediately
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (PC)
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
		PC->bShowMouseCursor = true;
	}
}

void AElectricSimulatorCharacter::SpawnComponentFromDepot(
	TSubclassOf<AElectronicComponent> ClassToSpawn,
	FString CustomName,
	TMap<FString, float> Properties)
{
	if (!ClassToSpawn || !CurrentWorkbench) return;

	// Spawn just below the top-down camera so the component appears on the board
	FVector SpawnLoc = CurrentWorkbench->TopDownCamera->GetComponentLocation()
	                 + CurrentWorkbench->TopDownCamera->GetForwardVector() * 100.f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AElectronicComponent* NewComp = GetWorld()->SpawnActor<AElectronicComponent>(
		ClassToSpawn, SpawnLoc, FRotator::ZeroRotator, SpawnParams);

	if (!NewComp) return;

	NewComp->ComponentName = CustomName;
	NewComp->SetProperties(Properties);
	NewComp->UpdateDetailsWidget();
	NewComp->UpdateSimResultsWidget();

	ClearDraggedComponent();
	
	// Begin dragging immediately so the player can place without an extra click
	DraggedComponent = NewComp;
	if (DraggedComponent->HitboxComp)
		DraggedComponent->HitboxComp->SetCollisionProfileName(TEXT("NoCollision"));

	// Seed CurrentHoveredBoard if needed
	if (!CurrentHoveredBoard)
		CurrentHoveredBoard = GetTargetBoard();

	RestoreAfterSpawn();
}

TMap<FString, TSubclassOf<AElectronicComponent>> AElectricSimulatorCharacter::GetDepotForCurrentMode() const
{
	const TArray<UClass*> LinearAllowed = {
		ABatteryComponent::StaticClass(),
		AResistorComponent::StaticClass(),
		ALedComponent::StaticClass(),
		AWireComponent::StaticClass()
	};

	const TArray<UClass*> TransientAllowed = {
		ABatteryComponent::StaticClass(),
		AResistorComponent::StaticClass(),
		ALedComponent::StaticClass(),
		ACapacitorComponent::StaticClass(),
		AInductorComponent::StaticClass(),
		AWireComponent::StaticClass()
	};

	const TArray<UClass*> NonLinearAllowed = {
		ABatteryComponent::StaticClass(),
		AResistorComponent::StaticClass(),
		ANLLedComponent::StaticClass(),
		ABJTComponent::StaticClass(),
		AWireComponent::StaticClass()
	};

	const TArray<UClass*>* Allowed = nullptr;
	switch (CurrentSimMode)
	{
	case ESimulationMode::Linear:
		Allowed = &LinearAllowed;
		break;
	case ESimulationMode::Transient:
		Allowed = &TransientAllowed;
		break;
	case ESimulationMode::NonLinear:
		Allowed = &NonLinearAllowed;
		break;
	}

	TMap<FString, TSubclassOf<AElectronicComponent>> Result;
	if (!Allowed) return Result;

	for (const auto& Pair : DepotRegistry)
	{
		if (!Pair.Value) continue;
		for (UClass* AllowedClass : *Allowed)
		{
			if (Pair.Value->IsChildOf(AllowedClass))
			{
				Result.Add(Pair.Key, Pair.Value);
				break;
			}
		}
	}

	return Result;
}

//////////////////////////////////////////////////////////////////////////
// Circuit Simulation

ABreadboard* AElectricSimulatorCharacter::GetTargetBoard() const
{
	if (CurrentHoveredBoard) return CurrentHoveredBoard;

	TArray<AActor*> FoundBoards;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), ABreadboard::StaticClass(), FoundBoards);
	return FoundBoards.Num() > 0 ? Cast<ABreadboard>(FoundBoards[0]) : nullptr;
}

void AElectricSimulatorCharacter::RunLinearSimulation()
{
	ABreadboard* TargetBoard = GetTargetBoard();
	if (!TargetBoard)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red,
			TEXT("Linear MNA: No breadboard found in the level."));
		return;
	}

	// Run the solver
	TMap<int32, float> NodeVoltages;
	const bool bOK = UMNALinearSolver::RunLinearSimulation(TargetBoard, GetWorld(), NodeVoltages);

	if (!bOK)
	{
		GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Red,
			TEXT("Linear MNA: Simulation failed. "
			     "Check for open circuits, missing battery, or floating nodes."));
		return;
	}

	// Log node potentials in ascending node order for readability
	TArray<int32> SortedNodes;
	NodeVoltages.GetKeys(SortedNodes);
	SortedNodes.Sort();

	for (const int32 NodeID : SortedNodes)
	{
		FString Line = FString::Printf(TEXT("  Node %4d :  %.4f V"), NodeID, NodeVoltages[NodeID]);
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Line);
	}
}

void AElectricSimulatorCharacter::RunNonLinearSimulation()
{
	ABreadboard* TargetBoard = GetTargetBoard();
	if (!TargetBoard)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red,
			TEXT("Non Linear MNA: No breadboard found in the level."));
		return;
	}

	// Run the solver
	TMap<int32, float> NodeVoltages;
	const bool bOK = UMNANonLinearSolver::RunNonLinearSimulation(TargetBoard, GetWorld(), NodeVoltages);

	if (!bOK)
	{
		GEngine->AddOnScreenDebugMessage(-1, 8.f, FColor::Red,
			TEXT("Non Linear MNA: Simulation failed. "
				 "Check for open circuits, missing battery, or floating nodes."));
		return;
	}

	// Log node potentials in ascending node order for readability
	TArray<int32> SortedNodes;
	NodeVoltages.GetKeys(SortedNodes);
	SortedNodes.Sort();

	for (const int32 NodeID : SortedNodes)
	{
		FString Line = FString::Printf(TEXT("  Node %4d :  %.4f V"), NodeID, NodeVoltages[NodeID]);
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Line);
	}
}

void AElectricSimulatorCharacter::ToggleTransientSimulation()
{
	// STOP
	if (bTransientRunning)
	{
		bTransientRunning  = false;
		AccumulatedSimTime = 0.f;
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::White,
			FString::Printf(TEXT("Transient: Stopped at t = %.3f s.  (%d samples logged)"),
				TransientContext.ElapsedSimTime,
				TransientContext.SampleLog.Num() > 0
					? TransientContext.SampleLog.CreateConstIterator()->Value.Num()
					: 0));
		OnTransientStopped.Broadcast();

		// Show the post-simulation plot overlay. Skipped when the log is empty
		if (TransientContext.SampleLog.Num() > 0)
			ShowTransientResultsOverlay();

		return;
	}

	// START
	ABreadboard* TargetBoard = GetTargetBoard();
	if (!TargetBoard)
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red,
			TEXT("Transient: No breadboard found."));
		return;
	}

	if (!UMNATransientSolver::SetupTransientSimulation(TargetBoard, GetWorld(), TransientContext))
	{
		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red,
			TEXT("Transient: Setup failed. Check circuit has a battery and no open nodes."));
		return;
	}

	AccumulatedSimTime = 0.f;
	bTransientRunning  = true;
	OnTransientStarted.Broadcast();

	GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Green,
		FString::Printf(
			TEXT("Transient: Running at %.2fx speed."),
			SimulationSpeed)
			);
}

void AElectricSimulatorCharacter::RunSimulation()
{
	switch (CurrentSimMode)
	{
	case ESimulationMode::Linear:
		RunLinearSimulation();
		break;
	case ESimulationMode::Transient: 
		ToggleTransientSimulation();
		break;
	case ESimulationMode::NonLinear:
		RunNonLinearSimulation();
		break;
	}
}

void AElectricSimulatorCharacter::SetEditorModeDefault()
{
	currentEditorState = Default;
}

void AElectricSimulatorCharacter::SetEditorModeDeletion()
{
	currentEditorState = Deletion;
}

void AElectricSimulatorCharacter::IncreaseSimulationSpeed()
{
	SimulationSpeed = FMath::Clamp(SimulationSpeed + 0.05f, 0.f, 1.f);
}

void AElectricSimulatorCharacter::DecreaseSimulationSpeed()
{
	SimulationSpeed = FMath::Clamp(SimulationSpeed - 0.05f, 0.05f, 1.0f);
}

void AElectricSimulatorCharacter::ToggleGlobalSimWidgets()
{
	if (!bIsLookingAtBoard) return;

	bGlobalSimWidgetVisible = !bGlobalSimWidgetVisible;

	TArray<AActor*> FoundActors;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), AElectronicComponent::StaticClass(), FoundActors);

	for (AActor* Actor : FoundActors)
		if (AElectronicComponent* Comp = Cast<AElectronicComponent>(Actor))
			Comp->SetSimResultsWidgetVisible(bGlobalSimWidgetVisible);
}

void AElectricSimulatorCharacter::PinHoveredComponentSimWidget()
{
	if (!bIsLookingAtBoard) return;

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	FHitResult Hit;
	PC->GetHitResultUnderCursor(ECC_Visibility, true, Hit);

	AElectronicComponent* Comp = Cast<AElectronicComponent>(Hit.GetActor());
	if (!Comp) return;

	if (Comp->bSimWidgetPinned)
	{
		// Unpin: drop from the tracking array first, then destroy the HUD widget
		PinnedSimComponents.Remove(Comp);
		Comp->TogglePinSimResultsToHUD(); // sets bSimWidgetPinned = false and removes from viewport

		// After unpin the component would default to showing its 3D widget;
		// force it to respect the current global visibility instead.
		Comp->SetSimResultsWidgetVisible(bGlobalSimWidgetVisible);
	}
	else
	{
		// Pin: create the HUD widget, track the component, then reflow positions.
		// Only add to the list if the pin actually succeeded.
		if (Comp->TogglePinSimResultsToHUD())
			PinnedSimComponents.Add(Comp);
	}

	ReflowPinnedWidgets();
}

void AElectricSimulatorCharacter::ReflowPinnedWidgets()
{
	// Each pinned widget is stacked vertically on the left side of the screen.
	constexpr float StartX = 20.f;
	constexpr float StartY = 80.f;
	constexpr float WidgetHeight = 115.f;

	for (int32 i = 0; i < PinnedSimComponents.Num(); ++i)
	{
		AElectronicComponent* Comp = PinnedSimComponents[i];
		if (Comp && Comp->PinnedHUDWidget)
			Comp->PinnedHUDWidget->SetPositionInViewport(
				FVector2D(StartX, StartY + i * WidgetHeight), false);
	}
}

//////////////////////////////////////////////////////////////////////////
// Transient Results Overlay

void AElectricSimulatorCharacter::ShowTransientResultsOverlay()
{
	if (!TransientResultsOverlayClass)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("ShowTransientResultsOverlay: TransientResultsOverlayClass is not set. "
			     "Assign WBP_TransientResults in the Blueprint CDO Details panel."));
		return;
	}

	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	// Close any leftover overlay from a previous simulation run
	if (ActiveTransientOverlay)
	{
		ActiveTransientOverlay->RemoveFromParent();
		ActiveTransientOverlay = nullptr;
	}

	ActiveTransientOverlay = CreateWidget<UTransientResultsOverlay>(PC, TransientResultsOverlayClass);
	if (!ActiveTransientOverlay) return;

	// Add to viewport at a high Z-order so it renders above the workbench HUD
	ActiveTransientOverlay->AddToViewport(20);

	// Populate must be called AFTER AddToViewport so GetOwningPlayer() is valid
	// inside CreateWidget calls that happen inside PopulateResults.
	ActiveTransientOverlay->PopulateResults(TransientContext.SampleLog);
}
