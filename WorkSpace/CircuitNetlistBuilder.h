#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "../ElectricComponents/ElectronicComponent.h"
#include "Breadboard.h"
#include "CircuitNetlistBuilder.generated.h"

USTRUCT(BlueprintType)
struct FComponentPin
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Netlist")
    AElectronicComponent* Component = nullptr;

    UPROPERTY(BlueprintReadOnly, Category = "Netlist")
    int32 PinIndex = 0;
};

USTRUCT(BlueprintType)
struct FNetlistNode
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Netlist")
    int32 NodeID = -1;

    UPROPERTY(BlueprintReadOnly, Category = "Netlist")
    TArray<FComponentPin> ConnectedPins;
};

UCLASS()
class UCircuitNetlistBuilder : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // Scans the breadboard and all electronic components in the world, returning
    // the resulting netlist keyed by node ID. Wires are absorbed into node topology.
    UFUNCTION(BlueprintCallable, Category = "Simulation|Netlist")
    static TMap<int32, FNetlistNode> GenerateNetlist(ABreadboard* Board, UWorld* WorldContext);

private:
    // Maps a (Col, Row) hole to its raw electrical node ID. Returns -1 for gaps.
    static int32 GetNodeIdFromHole(int32 Col, int32 Row);

    // Follows the alias chain to find the master node ID for a given raw node
    static int32 ResolveNodeID(int32 NodeID, const TMap<int32, int32>& NodeAliases);
};