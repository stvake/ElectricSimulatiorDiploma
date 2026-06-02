#include "CircuitNetlistBuilder.h"
#include "Kismet/GameplayStatics.h"
#include "../ElectricComponents/WireComponent.h"

int32 UCircuitNetlistBuilder::GetNodeIdFromHole(int32 Col, int32 Row)
{
    // Horizontal power rails
    if (Row == 0) return 0;
    if (Row == 1) return 1;
    if (Row == 16) return 2;
    if (Row == 17) return 3;

    // Upper terminal strips (rows 3-7): all holes in the same column share one node
    if (Row >= 3 && Row <= 7)
        return 100 + Col;

    // Lower terminal strips (rows 10-14): same rule
    if (Row >= 10 && Row <= 14)
        return 200 + Col;

    // Gap rows (2, 8, 9, 15) are not connected to any node
    return -1;
}

int32 UCircuitNetlistBuilder::ResolveNodeID(int32 NodeID, const TMap<int32, int32>& NodeAliases)
{
    int32 CurrentID = NodeID;
    // Follow the alias chain until a node that is not merged into anything else
    while (NodeAliases.Contains(CurrentID))
        CurrentID = NodeAliases[CurrentID];

    return CurrentID;
}

TMap<int32, FNetlistNode> UCircuitNetlistBuilder::GenerateNetlist(ABreadboard* Board, UWorld* WorldContext)
{
    TMap<int32, FNetlistNode> Netlist;
    if (!Board || !WorldContext) return Netlist;

    TArray<AActor*> FoundActors;
    UGameplayStatics::GetAllActorsOfClass(WorldContext, AElectronicComponent::StaticClass(), FoundActors);

    // Tracks which raw nodes have been merged into a shared master node by a wire
    TMap<int32, int32> NodeAliases;

    // Pass 1: walk every wire and union the two nodes it bridges
    for (AActor* Actor : FoundActors)
    {
        if (AWireComponent* Wire = Cast<AWireComponent>(Actor))
        {
            TArray<FVector> Pins = Wire->GetAllPinWorldLocations();
            if (Pins.Num() >= 2)
            {
                int32 Col0, Row0, Col1, Row1;
                if (Board->GetHoleFromWorldLocation(Pins[0], Col0, Row0) &&
                    Board->GetHoleFromWorldLocation(Pins[1], Col1, Row1))
                {
                    int32 Node0 = GetNodeIdFromHole(Col0, Row0);
                    int32 Node1 = GetNodeIdFromHole(Col1, Row1);

                    if (Node0 != -1 && Node1 != -1)
                    {
                        // Resolve each endpoint to its current master node
                        int32 Master0 = ResolveNodeID(Node0, NodeAliases);
                        int32 Master1 = ResolveNodeID(Node1, NodeAliases);

                        // Merge by aliasing Master1 onto Master0
                        if (Master0 != Master1)
                            NodeAliases.Add(Master1, Master0);
                    }
                }
            }
        }
    }

    // Pass 2: assign every non-wire component pin to its (merged) node
    for (AActor* Actor : FoundActors)
    {
        // Wires are already baked into the node topology
        if (Cast<AWireComponent>(Actor)) continue;

        AElectronicComponent* Comp = Cast<AElectronicComponent>(Actor);
        if (!Comp) continue;

        TArray<FVector> Pins = Comp->GetAllPinWorldLocations();

        for (int32 i = 0; i < Pins.Num(); i++)
        {
            int32 Col, Row;
            if (Board->GetHoleFromWorldLocation(Pins[i], Col, Row))
            {
                int32 RawNodeID = GetNodeIdFromHole(Col, Row);

                if (RawNodeID != -1)
                {
                    // Resolve to the merged master node
                    int32 FinalNodeID = ResolveNodeID(RawNodeID, NodeAliases);

                    if (!Netlist.Contains(FinalNodeID))
                    {
                        FNetlistNode NewNode;
                        NewNode.NodeID = FinalNodeID;
                        Netlist.Add(FinalNodeID, NewNode);
                    }

                    FComponentPin PinData;
                    PinData.Component = Comp;
                    PinData.PinIndex = i;

                    Netlist[FinalNodeID].ConnectedPins.Add(PinData);
                }
            }
        }
    }

    return Netlist;
}