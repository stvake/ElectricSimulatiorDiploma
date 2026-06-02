// Copyright Epic Games, Inc. All Rights Reserved.

#include "ElectricSimulatorGameMode.h"
#include "ElectricSimulatorHUD.h"
#include "ElectricSimulatorCharacter.h"
#include "UObject/ConstructorHelpers.h"

AElectricSimulatorGameMode::AElectricSimulatorGameMode()
	: Super()
{
	// set default pawn class to our Blueprinted character
	static ConstructorHelpers::FClassFinder<APawn> PlayerPawnClassFinder(TEXT("/Game/FirstPersonCPP/Blueprints/FirstPersonCharacter"));
	DefaultPawnClass = PlayerPawnClassFinder.Class;

	// use our custom HUD class
	HUDClass = AElectricSimulatorHUD::StaticClass();
}
