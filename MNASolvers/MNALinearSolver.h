#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "../WorkSpace/CircuitNetlistBuilder.h"
#include "MNALinearSolver.generated.h"

/**
 * Linear DC analysis via Modified Nodal Analysis (MNA).
 * Uses Eigen for matrix assembly and solving.
 */
UCLASS()
class UMNALinearSolver : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    /**
     * Solves the linear circuit on the given breadboard.
     * Calls ReceiveSimulationData() on every component when done.
     *
     * @param Board Breadboard to scan
     * @param WorldContext World reference for actor iteration
     * @param OutNodeVoltages Filled with RawNodeID -> voltage [V] for debug display
     * @return true if the system was built and solved successfully
     */
    UFUNCTION(BlueprintCallable, Category = "Simulation|MNA")
    static bool RunLinearSimulation(
        ABreadboard* Board,
        UWorld* WorldContext,
        TMap<int32, float>& OutNodeVoltages
        );
};
