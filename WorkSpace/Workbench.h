#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Workbench.generated.h"

UCLASS()
class AWorkbench : public AActor
{
    GENERATED_BODY()

public:
    AWorkbench();

    // Empty root that anchors the mesh and camera
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Workbench")
    class USceneComponent* RootComp;

    // Visual mesh of the workbench
    UPROPERTY(VisibleAnywhere, Category = "Workbench")
    class UStaticMeshComponent* MainMesh;

    // Top-down camera used while the player is working on this bench
    UPROPERTY(VisibleAnywhere, Category = "Workbench")
    class UCameraComponent* TopDownCamera;
};
