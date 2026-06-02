// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once 

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ElectricSimulatorHUD.generated.h"

UCLASS()
class AElectricSimulatorHUD : public AHUD
{
	GENERATED_BODY()

public:
	/** Primary draw call for the HUD */
	virtual void DrawHUD() override;
};

