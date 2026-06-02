#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "../WorkSpace/CircuitNetlistBuilder.h"
#include "MNATransientSolver.generated.h"

class ABatteryComponent;
class ACapacitorComponent;
class AInductorComponent;

// One recorded data point for a single component at a single moment in time.
// Stored per-component in FTransientSimContext::SampleLog.
struct FTransientSample
{
    float Time;         // simulation time in seconds when this sample was taken
    float VoltageDrop;  // voltage across the component in volts
    float Current;      // current through the component in amps
};

/**
 * Cached simulation topology. Built once by SetupTransientSimulation() and
 * reused on every StepTransientSimulation() call.
 */
struct FTransientSimContext
{
    TMap<AElectronicComponent*, TArray<int32>> CompPinNodes;
    TMap<int32, int32> NodeIndex;   // RawNodeID -> 0-based Eigen matrix index
    int32 GroundNodeID = -1;
    int32 n = 0;    // non-ground node count
    int32 m = 0;    // voltage source count

    TArray<ABatteryComponent*> VoltageSources;
    TArray<AElectronicComponent*> Passives;     // resistors, LEDs
    TArray<ACapacitorComponent*> Capacitors;
    TArray<AInductorComponent*> Inductors;

    float ElapsedSimTime = 0.f;     // total simulated seconds
    bool bIsValid = false;

    // Time-series log: one FTransientSample appended per solver step, per component.
    TMap<AElectronicComponent*, TArray<FTransientSample>> SampleLog;
};

UCLASS()
class UMNATransientSolver : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    /**
     * Call once when the player starts the simulation. Scans the board,
     * classifies every component, and resets V_prev / I_prev to zero.
     * Returns false if the circuit has no battery or is otherwise unsolvable.
     */
    static bool SetupTransientSimulation(
        ABreadboard* Board,
        UWorld* WorldContext,
        FTransientSimContext& OutContext
        );

    /**
     * Call every tick.
     * Runs exactly one Trapezoidal-rule MNA step, invokes ReceiveSimulationData()
     * on every component, and advances ElapsedSimTime by TimeStep.
     * Returns false on solver failure; the caller should stop the simulation.
     */
    static bool StepTransientSimulation(
        FTransientSimContext& Context,
        float TimeStep,
        TMap<int32, float>& OutNodeVoltages
        );
};