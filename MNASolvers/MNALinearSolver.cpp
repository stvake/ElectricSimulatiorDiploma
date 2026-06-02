#include "MNALinearSolver.h"

#include "../ElectricComponents/Linear/BatteryComponent.h"
#include "../ElectricComponents/Linear/ResistorComponent.h"
#include "../ElectricComponents/Linear/LedComponent.h"
#include "../ElectricComponents/WireComponent.h"

// Eigen is header-only; THIRD_PARTY macros suppress UE4's strict warning flags
// so Eigen compiles cleanly.
THIRD_PARTY_INCLUDES_START
#include "Eigen/Dense"
THIRD_PARTY_INCLUDES_END

bool UMNALinearSolver::RunLinearSimulation(
    ABreadboard* Board,
    UWorld* WorldContext,
    TMap<int32, float>& OutNodeVoltages)
{
    OutNodeVoltages.Empty();
    if (!Board || !WorldContext) return false;

    // 1. Build the netlist
    TMap<int32, FNetlistNode> Netlist = UCircuitNetlistBuilder::GenerateNetlist(Board, WorldContext);

    if (Netlist.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("MNA: Netlist is empty."));
        return false;
    }

    // 2. Map each component to its pin node IDs
    TMap<AElectronicComponent*, TArray<int32>> CompPinNodes;

    for (const auto& NodePair : Netlist)
    {
        for (const FComponentPin& Pin : NodePair.Value.ConnectedPins)
        {
            if (!Pin.Component) continue;
            TArray<int32>& Pins = CompPinNodes.FindOrAdd(Pin.Component);
            while (Pins.Num() <= Pin.PinIndex) 
                Pins.Add(-1);
            Pins[Pin.PinIndex] = NodePair.Value.NodeID;
        }
    }

    // 3. Classify: voltage sources vs. passives
    TArray<ABatteryComponent*> VoltageSources;
    TArray<AElectronicComponent*> Passives;
    int32 GroundNodeID = -1;

    for (auto& Entry : CompPinNodes)
    {
        AElectronicComponent* Comp = Entry.Key;
        const TArray<int32>& Pins = Entry.Value;

        if (Cast<AWireComponent>(Comp)) continue;
        if (Pins.Num() < 2 || Pins[0] == -1 || Pins[1] == -1) continue;

        if (ABatteryComponent* Bat = Cast<ABatteryComponent>(Comp))
        {
            VoltageSources.Add(Bat);
            if (GroundNodeID == -1)
                GroundNodeID = Pins[0]; // Pin_0 = negative terminal -> ground reference
        }
        else
        {
            Passives.Add(Comp);
        }
    }

    if (VoltageSources.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("MNA: No battery found - need a voltage source."));
        return false;
    }

    // 4. Assign compact matrix indices (ground node excluded)
    TMap<int32, int32> NodeIndex; // RawNodeID -> 0-based matrix row/col
    int32 NodeCount = 0;
    for (const auto& Pair : Netlist)
        if (Pair.Key != GroundNodeID)
            NodeIndex.Add(Pair.Key, NodeCount++);

    const int32 n = NodeCount;            // non-ground nodes
    const int32 m = VoltageSources.Num(); // voltage sources
    const int32 Size = n + m;

    if (Size == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("MNA: Nothing to solve."));
        return false;
    }

    // 5. Allocate MNA matrix and RHS vector via Eigen.
    //
    //   Layout:
    //     Rows/cols 0    .. n-1     -> conductance (G) and source stamps (B/C)
    //     Rows/cols n    .. n+m-1   -> voltage-source branch currents
    //
    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(Size, Size);
    Eigen::VectorXd b = Eigen::VectorXd::Zero(Size);

    // Stamp a symmetric conductance between two raw node IDs
    auto StampG = [&](int32 Na, int32 Nb, double G)
    {
        const bool aGnd = (Na == GroundNodeID);
        const bool bGnd = (Nb == GroundNodeID);

        if (!aGnd)
        {
            const int32 ia = NodeIndex[Na];
            A(ia, ia) += G;
            if (!bGnd)
            {
                const int32 ib = NodeIndex[Nb]; 
                A(ia, ib) -= G;
            }
        }
        if (!bGnd)
        {
            const int32 ib = NodeIndex[Nb];
            A(ib, ib) += G;
            if (!aGnd)
            {
                const int32 ia = NodeIndex[Na]; 
                A(ib, ia) -= G;
            }
        }
    };

    // 6. Stamp passives (resistors, LEDs treated as fixed resistors)
    for (AElectronicComponent* Comp : Passives)
    {
        const TArray<int32>& Pins = CompPinNodes[Comp];
        float R = 1000.f;

        if (AResistorComponent* Res = Cast<AResistorComponent>(Comp))
        {
            R = FMath::Max(Res->Resistance, 1e-3f);
        }
        else if (ALedComponent* LED = Cast<ALedComponent>(Comp))
        {
            if (LED->bBlown)
                // Blown LED = open circuit. Stamp as a near-infinite resistance so
                // the node is not truly floating (which would cause a singular matrix).
                R = 1e9f;
            else
                R = FMath::Max(LED->ForwardVoltageDrop / FMath::Max(LED->MaxCurrent, 1e-6f), 1e-3f);
        }

        StampG(Pins[0], Pins[1], 1.0 / R);
    }

    // 7. Stamp voltage sources into the B / C submatrices.
    //
    //   For source k (NodeNeg -> NodePos, voltage = V):
    //     B : A(idx_pos, n+k) += +1,  A(idx_neg, n+k) += -1
    //     C : A(n+k, idx_pos) += +1,  A(n+k, idx_neg) += -1   (= B^T)
    //     E : b(n+k) = V
    //
    for (int32 k = 0; k < VoltageSources.Num(); k++)
    {
        ABatteryComponent* Bat = VoltageSources[k];
        const TArray<int32>& Pins = CompPinNodes[Bat];
        const int32 NodeNeg = Pins[0];
        const int32 NodePos = Pins[1];
        const int32 vsRow = n + k;

        auto StampVS = [&](int32 Node, double Sign)
        {
            if (Node == GroundNodeID) return;
            const int32 idx = NodeIndex[Node];
            A(idx, vsRow) += Sign; // B
            A(vsRow, idx) += Sign; // C
        };

        StampVS(NodePos, +1.0);
        StampVS(NodeNeg, -1.0);
        b(vsRow) = static_cast<double>(Bat->Voltage);
    }

    // 8. Solve with Eigen.
    Eigen::ColPivHouseholderQR<Eigen::MatrixXd> Solver(A);

    if (Solver.rank() < Size)
    {
        UE_LOG(LogTemp, Error,
            TEXT("MNA: Matrix is singular (rank %lld of %d). "
                 "Check for open circuits or floating nodes."),
            Solver.rank(), Size
            );
        return false;
    }

    Eigen::VectorXd x = Solver.solve(b);

    // 9. Decode solution into node voltages
    OutNodeVoltages.Add(GroundNodeID, 0.f);

    for (const auto& Pair : NodeIndex)
    {
        const int32 RawID = Pair.Key;
        const int32 idx = Pair.Value;
        OutNodeVoltages.Add(RawID, static_cast<float>(x(idx)));
    }

    // 10. Dispatch results to each component
    auto GetV = [&](int32 NodeID) -> float
    {
        const float* V = OutNodeVoltages.Find(NodeID);
        return V ? *V : 0.f;
    };

    // Passives: compute voltage drop and current, then notify
    for (AElectronicComponent* Comp : Passives)
    {
        const TArray<int32>& Pins = CompPinNodes[Comp];
        float VDrop = 0.f;
        float Current = 0.f;

        if (AResistorComponent* Res = Cast<AResistorComponent>(Comp))
        {
            // Symmetric: direction is arbitrary
            VDrop = GetV(Pins[0]) - GetV(Pins[1]);
            Current = VDrop / FMath::Max(Res->Resistance, 1e-3f);
        }
        else if (ALedComponent* LED = Cast<ALedComponent>(Comp))
        {
            // Pin_0 = Cathode (-), Pin_1 = Anode (+).
            // Forward voltage V_f = V(Pin_1) - V(Pin_0); positive value = forward biased.
            VDrop   = GetV(Pins[1]) - GetV(Pins[0]);
            const float R = FMath::Max(
                LED->ForwardVoltageDrop / FMath::Max(LED->MaxCurrent, 1e-6f),
                1e-3f
                );
            Current = VDrop / R;
        }
        
        Comp->ReceiveSimulationData(VDrop, Current);
    }

    // Batteries: branch current is in x(n + k)
    for (int32 k = 0; k < VoltageSources.Num(); k++)
    {
        ABatteryComponent* Bat = VoltageSources[k];
        const float Current = static_cast<float>(x(n + k));
        Bat->ReceiveSimulationData(Bat->Voltage, Current);
    }

    return true;
}