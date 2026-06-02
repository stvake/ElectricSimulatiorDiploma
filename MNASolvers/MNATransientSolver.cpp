#include "MNATransientSolver.h"

#include "../ElectricComponents/Linear/BatteryComponent.h"
#include "../ElectricComponents/Linear/ResistorComponent.h"
#include "../ElectricComponents/Linear/LedComponent.h"
#include "../ElectricComponents/WireComponent.h"
#include "../ElectricComponents/TimeDependant/CapacitorComponent.h"
#include "../ElectricComponents/TimeDependant/InductorComponent.h"

THIRD_PARTY_INCLUDES_START
#include "Eigen/Dense"
THIRD_PARTY_INCLUDES_END

bool UMNATransientSolver::SetupTransientSimulation(
    ABreadboard* Board,
    UWorld* WorldContext,
    FTransientSimContext& OutContext)
{
    OutContext = FTransientSimContext(); // clear any previous run

    if (!Board || !WorldContext) return false;

    // 1. Build netlist
    TMap<int32, FNetlistNode> Netlist = UCircuitNetlistBuilder::GenerateNetlist(Board, WorldContext);

    if (Netlist.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("MNA Transient Setup: Netlist is empty."));
        return false;
    }

    // 2. Map components to pin node IDs
    for (const auto& NodePair : Netlist)
    {
        for (const FComponentPin& Pin : NodePair.Value.ConnectedPins)
        {
            if (!Pin.Component) continue;
            TArray<int32>& Pins = OutContext.CompPinNodes.FindOrAdd(Pin.Component);
            while (Pins.Num() <= Pin.PinIndex) 
                Pins.Add(-1);
            Pins[Pin.PinIndex] = NodePair.Value.NodeID;
        }
    }

    // 3. Classify components
    for (auto& Entry : OutContext.CompPinNodes)
    {
        AElectronicComponent* Comp = Entry.Key;
        const TArray<int32>& Pins = Entry.Value;

        if (Cast<AWireComponent>(Comp)) continue;
        if (Pins.Num() < 2 || Pins[0] == -1 || Pins[1] == -1) continue;

        if (ABatteryComponent* Bat = Cast<ABatteryComponent>(Comp))
        {
            OutContext.VoltageSources.Add(Bat);
            if (OutContext.GroundNodeID == -1)
                OutContext.GroundNodeID = Pins[0]; // Pin_0 = negative terminal
        }
        else if (ACapacitorComponent* Cap = Cast<ACapacitorComponent>(Comp))
            OutContext.Capacitors.Add(Cap);
        else if (AInductorComponent* Ind = Cast<AInductorComponent>(Comp))
            OutContext.Inductors.Add(Ind);
        else
            OutContext.Passives.Add(Comp);
    }

    if (OutContext.VoltageSources.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("MNA Transient Setup: No battery found."));
        return false;
    }

    // 4. Build compact node index (ground excluded)
    for (const auto& Pair : Netlist)
        if (Pair.Key != OutContext.GroundNodeID)
            OutContext.NodeIndex.Add(Pair.Key, OutContext.n++);

    OutContext.m = OutContext.VoltageSources.Num();
    OutContext.bIsValid = (OutContext.n + OutContext.m) > 0;

    if (!OutContext.bIsValid) return false;

    // 5. Reset transient state on every reactive component.
    //    ResetTransientDisplay() guards bBlown internally, so blown components
    //    retain their destroyed state across simulation restarts.
    for (ACapacitorComponent* Cap : OutContext.Capacitors)
    {
        Cap->V_prev = 0.f;
        Cap->I_prev = 0.f;
        Cap->ResetTransientDisplay();
    }
    for (AInductorComponent* Ind : OutContext.Inductors)
    {
        Ind->I_prev = 0.f;
        Ind->V_prev = 0.f;
        Ind->ResetTransientDisplay();
    }
    for (AElectronicComponent* Comp : OutContext.Passives)
        Comp->ResetTransientDisplay();

    OutContext.ElapsedSimTime = 0.f;

    UE_LOG(LogTemp, Warning,
        TEXT("MNA Transient: Ready. %d nodes | %d VS | %d caps | %d inductors | %d passives"),
        OutContext.n, OutContext.m,
        OutContext.Capacitors.Num(), OutContext.Inductors.Num(), OutContext.Passives.Num());

    return true;
}

bool UMNATransientSolver::StepTransientSimulation(
    FTransientSimContext& Context,
    float TimeStep,
    TMap<int32, float>& OutNodeVoltages)
{
    if (!Context.bIsValid) return false;

    const int32 Size = Context.n + Context.m;

    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(Size, Size);
    Eigen::VectorXd b = Eigen::VectorXd::Zero(Size);

    // Stamp conductance between two raw node IDs
    auto StampG = [&](int32 Na, int32 Nb, double G)
    {
        const bool aGnd = (Na == Context.GroundNodeID);
        const bool bGnd = (Nb == Context.GroundNodeID);
        if (!aGnd)
        {
            const int32 ia = Context.NodeIndex[Na];
            A(ia, ia) += G;
            if (!bGnd)
            {
                const int32 ib = Context.NodeIndex[Nb]; 
                A(ia, ib) -= G;
            }
        }
        if (!bGnd)
        {
            const int32 ib = Context.NodeIndex[Nb];
            A(ib, ib) += G;
            if (!aGnd)
            {
                const int32 ia = Context.NodeIndex[Na]; 
                A(ib, ia) -= G;
            }
        }
    };

    // Inject current into a node
    auto StampI = [&](int32 Node, double I)
    {
        if (Node == Context.GroundNodeID) return;
        b(Context.NodeIndex[Node]) += I;
    };

    // Passives (resistors, LEDs as fixed R)
    for (AElectronicComponent* Comp : Context.Passives)
    {
        const TArray<int32>& Pins = Context.CompPinNodes[Comp];
        float R = 1000.f;
        if (AResistorComponent* Res = Cast<AResistorComponent>(Comp))
        {
            R = FMath::Max(Res->Resistance, 1e-3f);
        }
        else if (ALedComponent* LED = Cast<ALedComponent>(Comp))
        {
            if (LED->bBlown)
                R = 1e9f;
            else
                R = FMath::Max(LED->ForwardVoltageDrop / FMath::Max(LED->MaxCurrent, 1e-6f), 1e-3f);
        }
        StampG(Pins[0], Pins[1], 1.0 / R);
    }

    // Voltage sources
    for (int32 k = 0; k < Context.VoltageSources.Num(); k++)
    {
        ABatteryComponent* Bat = Context.VoltageSources[k];
        const TArray<int32>& Pins = Context.CompPinNodes[Bat];
        const int32 vsRow = Context.n + k;

        auto StampVS = [&](int32 Node, double Sign)
        {
            if (Node == Context.GroundNodeID) return;
            const int32 idx = Context.NodeIndex[Node];
            A(idx, vsRow) += Sign;
            A(vsRow, idx) += Sign;
        };

        StampVS(Pins[1], +1.0);
        StampVS(Pins[0], -1.0);
        b(vsRow) = static_cast<double>(Bat->Voltage);
    }
    
    // Capacitors: trapezoidal-rule (TR) companion model.
    //   G_eq   = 2C / h
    //   I_hist = G_eq * V_prev + I_prev  (history carries both V and I)
    // Pin_0 = Negative plate (-), Pin_1 = Positive plate (+).
    // V_prev = V(Pin_1) - V(Pin_0); positive when correctly charged.
    //
    // Blown capacitor: stamp as a short circuit instead of the companion model.
    for (ACapacitorComponent* Cap : Context.Capacitors)
    {
        const TArray<int32>& Pins = Context.CompPinNodes[Cap];
    
        if (Cap->bBlown)
        {
            // Blown capacitor = short circuit. Use the same 1 mOhm minimum
            // resistance floor as the rest of the solver for consistency.
            StampG(Pins[0], Pins[1], 1.0 / 1e-3);
        }
        else
        {
            const double G_eq   = 2.0 * static_cast<double>(Cap->Capacitance) / TimeStep;
            const double I_hist = G_eq * static_cast<double>(Cap->V_prev) + static_cast<double>(Cap->I_prev);
            StampG(Pins[0], Pins[1], G_eq);
            StampI(Pins[1], +I_hist);
            StampI(Pins[0], -I_hist);
        }
    }
    
    // Inductors: trapezoidal-rule (TR) companion model.
    //   G_eq   = h / (2L)
    //   I_hist = I_prev + G_eq * V_prev  (history carries both I and V)
    // Sign convention: I_prev flows Pin_0 -> Pin_1.
    for (AInductorComponent* Ind : Context.Inductors)
    {
        const TArray<int32>& Pins = Context.CompPinNodes[Ind];
        const double G_eq = TimeStep / (2.0 * static_cast<double>(Ind->Inductance));
        const double I_hist = static_cast<double>(Ind->I_prev) + G_eq * static_cast<double>(Ind->V_prev);
        StampG(Pins[0], Pins[1], G_eq);
        StampI(Pins[0], -I_hist);
        StampI(Pins[1], +I_hist);
    }

    // Solve
    Eigen::ColPivHouseholderQR<Eigen::MatrixXd> Solver(A);
    if (Solver.rank() < Size)
    {
        UE_LOG(LogTemp, Error, TEXT("MNA Transient Step: Singular matrix at t=%.4f s."),
            Context.ElapsedSimTime);
        return false;
    }

    Eigen::VectorXd x = Solver.solve(b);

    // Read voltage for a raw node ID
    auto GetV = [&](int32 NodeID) -> double
    {
        if (NodeID == Context.GroundNodeID) return 0.0;
        return x(Context.NodeIndex[NodeID]);
    };

    // Decode node voltages
    OutNodeVoltages.Empty();
    OutNodeVoltages.Add(Context.GroundNodeID, 0.f);
    for (const auto& Pair : Context.NodeIndex)
        OutNodeVoltages.Add(Pair.Key, static_cast<float>(x(Pair.Value)));

    const float SimTime = Context.ElapsedSimTime;

    // Update capacitors: compute V_new and I_cap from the TR companion relation,
    // store for the next step, then notify. V_new = V(Pin_1) - V(Pin_0).
    // Blown capacitors are skipped (short circuit; no meaningful V_prev / I_prev).
    for (ACapacitorComponent* Cap : Context.Capacitors)
    {
        if (Cap->bBlown) continue;

        const TArray<int32>& Pins = Context.CompPinNodes[Cap];
        const double V_new = GetV(Pins[1]) - GetV(Pins[0]);
        const double G_eq = 2.0 * static_cast<double>(Cap->Capacitance) / TimeStep;
        const double I_hist = G_eq * static_cast<double>(Cap->V_prev) + static_cast<double>(Cap->I_prev);
        const double I_cap = G_eq * V_new - I_hist;
        Cap->I_prev = I_cap;
        Cap->V_prev = V_new;
        
        // Cache solved values for the transient sample logger.
        Cap->LastVoltageDrop = static_cast<float>(V_new);
        Cap->LastCurrent = static_cast<float>(I_cap);

        Cap->ReceiveSimulationData(static_cast<float>(V_new), static_cast<float>(I_cap));
    }

    // Update inductors: compute V_L and I_new from the TR companion relation,
    // store for the next step, then notify. V_L = V(Pin_0) - V(Pin_1).
    for (AInductorComponent* Ind : Context.Inductors)
    {
        const TArray<int32>& Pins = Context.CompPinNodes[Ind];
        const double V_L = GetV(Pins[0]) - GetV(Pins[1]);
        const double G_eq = TimeStep / (2.0 * static_cast<double>(Ind->Inductance));
        const double I_hist = static_cast<double>(Ind->I_prev) + G_eq * static_cast<double>(Ind->V_prev);
        const double I_new = G_eq * V_L + I_hist;
        Ind->I_prev = I_new;
        Ind->V_prev = V_L;

        Ind->LastVoltageDrop = static_cast<float>(V_L);
        Ind->LastCurrent = static_cast<float>(I_new);

        Ind->ReceiveSimulationData(static_cast<float>(V_L), static_cast<float>(I_new));
    }

    // Notify passives.
    for (AElectronicComponent* Comp : Context.Passives)
    {
        const TArray<int32>& Pins = Context.CompPinNodes[Comp];
        float VDrop = 0.f;
        float Current = 0.f;

        if (AResistorComponent* Res = Cast<AResistorComponent>(Comp))
        {
            VDrop = static_cast<float>(GetV(Pins[0]) - GetV(Pins[1]));
            Current = VDrop / FMath::Max(Res->Resistance, 1e-3f);
        }
        else if (ALedComponent* LED = Cast<ALedComponent>(Comp))
        {
            // Pin_0 = Cathode (-), Pin_1 = Anode (+)
            VDrop = static_cast<float>(GetV(Pins[1]) - GetV(Pins[0]));
            const float R = FMath::Max(
                LED->ForwardVoltageDrop / FMath::Max(LED->MaxCurrent, 1e-6f),
                1e-3f
                );
            Current = VDrop / R;
        }

        Comp->LastVoltageDrop = VDrop;
        Comp->LastCurrent     = Current;

        Comp->ReceiveSimulationData(VDrop, Current);
    }

    // Notify batteries
    for (int32 k = 0; k < Context.VoltageSources.Num(); k++)
    {
        ABatteryComponent* Bat = Context.VoltageSources[k];
        const float BatCurrent = static_cast<float>(x(Context.n + k));

        Bat->LastVoltageDrop = Bat->Voltage;
        Bat->LastCurrent = -BatCurrent;

        Bat->ReceiveSimulationData(Bat->Voltage, BatCurrent);
    }

    Context.ElapsedSimTime += TimeStep;
    return true;
}