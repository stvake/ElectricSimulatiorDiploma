#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Breadboard.generated.h"

UCLASS()
class ABreadboard : public AActor
{
    GENERATED_BODY()

public:
    ABreadboard();

    UPROPERTY(VisibleAnywhere, Category = "Breadboard")
    class UStaticMeshComponent* BoardMesh;

    // Editor-only debug visualization of every valid hole
    UPROPERTY(VisibleAnywhere, Category = "Breadboard|Grid")
    class UInstancedStaticMeshComponent* GridVisualizer;

    // -- Grid settings ------------------------------------------------------

    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    bool bShowGrid = false;

    // Distance between adjacent holes, in UE units
    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    float GridSize = 25.3f;

    // Number of hole columns along the board's long edge
    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    int32 TotalColumns = 29;

    // Number of hole rows along the board's short edge
    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    int32 TotalRows = 18;

    // Column indices that are physical gaps (no holes)
    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    TArray<int32> SkippedColumns;

    // Row indices that are physical gaps (no holes)
    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    TArray<int32> SkippedRows;

    // -- Power rail settings ------------------------------------------------

    // Rows that act as continuous power rails
    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    TArray<int32> PowerRailRows;

    // Number of hole columns per power-rail group before the next gap
    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    int32 PowerRailGroupSize = 5;

    // Width of the gap (in columns) between power-rail groups
    UPROPERTY(EditAnywhere, Category = "Breadboard|Grid")
    int32 PowerRailGapSize = 1;

    // Returns true if (Col, Row) is a real, connectable hole on this board
    bool IsHoleValid(int32 Col, int32 Row) const;

    // Runs live in the editor when a property is changed
    virtual void OnConstruction(const FTransform& Transform) override;

    // Nudges (InOutCol, InOutRow) onto the nearest valid hole. Used during snapping.
    void GetNearestValidHole(int32& InOutCol, int32& InOutRow) const;

    // Converts a 3D world location into breadboard grid coordinates.
    // Returns true when the result lies inside the board's column/row bounds.
    UFUNCTION(BlueprintCallable, Category = "Breadboard")
    bool GetHoleFromWorldLocation(FVector WorldLocation, int32& OutCol, int32& OutRow);
};