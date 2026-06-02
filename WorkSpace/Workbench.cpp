#include "Workbench.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"

AWorkbench::AWorkbench()
{
    PrimaryActorTick.bCanEverTick = false;

    // Empty root
    RootComp = CreateDefaultSubobject<USceneComponent>(TEXT("RootComp"));
    RootComponent = RootComp;

    // Main mesh
    MainMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MainMesh"));
    MainMesh->SetupAttachment(RootComponent);

    // Camera positioned above the bench, pointing straight down
    TopDownCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("TopDownCamera"));
    TopDownCamera->SetupAttachment(RootComponent);
    TopDownCamera->SetRelativeLocation(FVector(0.f, 0.f, 300.f));
    TopDownCamera->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
}