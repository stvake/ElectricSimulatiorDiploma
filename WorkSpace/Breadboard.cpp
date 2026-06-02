#include "Breadboard.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"

ABreadboard::ABreadboard()
{
    PrimaryActorTick.bCanEverTick = false;

    BoardMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoardMesh"));
    RootComponent = BoardMesh;
    BoardMesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));

    // Grid visualizer is purely visual, no collision
    GridVisualizer = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GridVisualizer"));
    GridVisualizer->SetupAttachment(RootComponent);
    GridVisualizer->SetCollisionProfileName(TEXT("NoCollision"));
}

void ABreadboard::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);

    GridVisualizer->ClearInstances();

    if (!bShowGrid || !GridVisualizer->GetStaticMesh()) return;

    FTransform SocketTransform = BoardMesh->GetSocketTransform(FName("GridOrigin"), RTS_Component);
    FVector SocketLocation = SocketTransform.GetLocation();
    FVector AxisX = SocketTransform.GetRotation().GetAxisX();
    FVector AxisY = SocketTransform.GetRotation().GetAxisY();

    for (int32 Col = 0; Col < TotalColumns; ++Col)
    {
        for (int32 Row = 0; Row < TotalRows; ++Row)
        {
            // Single source of truth for hole validity
            if (!IsHoleValid(Col, Row)) continue;

            FVector DotLocation = SocketLocation + (AxisX * Col * GridSize) + (AxisY * Row * GridSize);
            FTransform InstanceTransform(FRotator::ZeroRotator, DotLocation, FVector(0.1f));
            GridVisualizer->AddInstance(InstanceTransform);
        }
    }
}

bool ABreadboard::IsHoleValid(int32 Col, int32 Row) const
{
    // Bounds check
    if (Col < 0 || Col >= TotalColumns || Row < 0 || Row >= TotalRows) return false;

    // Globally skipped rows/columns
    if (SkippedRows.Contains(Row) || SkippedColumns.Contains(Col)) return false;

    // Power-rail gap pattern
    if (PowerRailRows.Contains(Row))
    {
        int32 PatternLength = PowerRailGroupSize + PowerRailGapSize;
        if (PatternLength > 0)
        {
            int32 PositionInPattern = Col % PatternLength;
            // Indices past the group size fall inside the gap and are invalid
            if (PositionInPattern >= PowerRailGroupSize) return false;
        }
    }

    return true;
}

void ABreadboard::GetNearestValidHole(int32& InOutCol, int32& InOutRow) const
{
    // Clamp to bounds
    InOutCol = FMath::Clamp(InOutCol, 0, TotalColumns - 1);
    InOutRow = FMath::Clamp(InOutRow, 0, TotalRows - 1);

    // If landed on a fully skipped row, advance downward to the next row
    while (SkippedRows.Contains(InOutRow) && InOutRow < TotalRows - 1)
        InOutRow++;

    // Advance right until the column hole is valid
    while (!IsHoleValid(InOutCol, InOutRow) && InOutCol < TotalColumns - 1)
        InOutCol++;
}

bool ABreadboard::GetHoleFromWorldLocation(FVector WorldLocation, int32& OutCol, int32& OutRow)
{
    // Grid origin socket in world space
    FTransform SocketTransform = BoardMesh->GetSocketTransform(FName("GridOrigin"), RTS_World);

    // Transform the world location into grid-local space
    FVector LocalPos = SocketTransform.InverseTransformPosition(WorldLocation);

    OutCol = FMath::RoundToInt(LocalPos.X / GridSize);
    OutRow = FMath::RoundToInt(LocalPos.Y / GridSize);

    // True if the result lies inside the board's column/row bounds
    return (OutCol >= 0 && OutCol < TotalColumns && OutRow >= 0 && OutRow < TotalRows);
}