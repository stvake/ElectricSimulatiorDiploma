#include "MNANonLinearSolver.h"

#include "../ElectricComponents/Linear/BatteryComponent.h"
#include "../ElectricComponents/Linear/ResistorComponent.h"
#include "../ElectricComponents/NonLinear/NLLedComponent.h"
#include "../ElectricComponents/NonLinear/BJTComponent.h"
#include "../ElectricComponents/WireComponent.h"

THIRD_PARTY_INCLUDES_START
#include "Eigen/Dense"
THIRD_PARTY_INCLUDES_END

bool UMNANonLinearSolver::RunNonLinearSimulation(
    ABreadboard* Board,
    UWorld* WorldContext,
    TMap<int32, float>& OutNodeVoltages)
{
    OutNodeVoltages.Empty();
    if (!Board || !WorldContext) return false;

    // 1. Build netlist
    TMap<int32, FNetlistNode> Netlist = UCircuitNetlistBuilder::GenerateNetlist(Board, WorldContext);

    if (Netlist.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("MNA NL: Netlist is empty."));
        return false;
    }

    // 2. Map components to their pin node IDs
    TMap<AElectronicComponent*, TArray<int32>> CompPinNodes;

    for (const auto& NodePair : Netlist)
    {
        for (const FComponentPin& Pin : NodePair.Value.ConnectedPins)
        {
            if (!Pin.Component) continue;
            TArray<int32>& Pins = CompPinNodes.FindOrAdd(Pin.Component);
            while (Pins.Num() <= Pin.PinIndex) Pins.Add(-1);
            Pins[Pin.PinIndex] = NodePair.Value.NodeID;
        }
    }

    // 3. Classify components
    TArray<ABatteryComponent*> VoltageSources;
    TArray<AResistorComponent*> Resistors;
    TArray<ANLLedComponent*> NLLeds;
    TArray<ABJTComponent*> BJTs;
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
        else if (AResistorComponent* Res = Cast<AResistorComponent>(Comp))
            Resistors.Add(Res);
        else if (ANLLedComponent* LED = Cast<ANLLedComponent>(Comp))
            NLLeds.Add(LED);
        else if (ABJTComponent* BJT = Cast<ABJTComponent>(Comp))
        {
            // BJT requires all three pins to be connected
            if (Pins.Num() >= 3 && Pins[2] != -1)
                BJTs.Add(BJT);
            else
                UE_LOG(LogTemp, Warning,
                    TEXT("MNA NL: BJT [%s] missing collector pin - skipped."),
                    *Comp->ComponentName);
        }
    }

    if (VoltageSources.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("MNA NL: No battery found - need a voltage source."));
        return false;
    }

    // 4. Build compact node index (ground excluded)
    TMap<int32, int32> NodeIndex; // RawNodeID -> 0-based Eigen row/col
    int32 NodeCount = 0;
    for (const auto& Pair : Netlist)
        if (Pair.Key != GroundNodeID)
            NodeIndex.Add(Pair.Key, NodeCount++);

    const int32 n = NodeCount;              // non-ground nodes
    const int32 m = VoltageSources.Num();   // voltage-source branch unknowns
    const int32 Size = n + m;

    if (Size == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("MNA NL: Nothing to solve."));
        return false;
    }

    // 5. Helper lambdas

    // Stamp a symmetric conductance G between two raw node IDs
    auto StampG = [&](Eigen::MatrixXd& A, int32 Na, int32 Nb, double G)
    {
        const bool aGnd = (Na == GroundNodeID);
        const bool bGnd = (Nb == GroundNodeID);
        if (!aGnd)
        {
            const int32 ia = NodeIndex[Na];
            A(ia, ia) += G;
            if (!bGnd) { const int32 ib = NodeIndex[Nb]; A(ia, ib) -= G; }
        }
        if (!bGnd)
        {
            const int32 ib = NodeIndex[Nb];
            A(ib, ib) += G;
            if (!aGnd) { const int32 ia = NodeIndex[Na]; A(ib, ia) -= G; }
        }
    };

    // Add a value to the b-vector at a raw node ID (no-op for ground)
    auto AddB = [&](Eigen::VectorXd& b, int32 Node, double val)
    {
        if (Node == GroundNodeID) return;
        b(NodeIndex[Node]) += val;
    };

    // Stamp a single non-symmetric Jacobian entry A[RowNode, ColNode]
    auto StampA = [&](Eigen::MatrixXd& A, int32 RowNode, int32 ColNode, double val)
    {
        if (RowNode == GroundNodeID || ColNode == GroundNodeID) return;
        A(NodeIndex[RowNode], NodeIndex[ColNode]) += val;
    };

    // Read the current voltage for a raw node ID from the solution vector x
    auto GetV = [&](const Eigen::VectorXd& x, int32 NodeID) -> double
    {
        if (NodeID == GroundNodeID) return 0.0;
        return x(NodeIndex[NodeID]);
    };

    // 6. Seed the initial guess
    Eigen::VectorXd x = Eigen::VectorXd::Zero(Size);
    for (int32 k = 0; k < VoltageSources.Num(); k++)
    {
        ABatteryComponent* Bat = VoltageSources[k];
        const TArray<int32>& Pins = CompPinNodes[Bat];
        const int32 NodePos = Pins[1]; // Pin_1 = positive terminal
        if (NodePos != GroundNodeID && NodeIndex.Contains(NodePos))
            x(NodeIndex[NodePos]) = static_cast<double>(Bat->Voltage) / SS_STEPS;
    }

    // 7. Source-stepping + Newton-Raphson.
    // Outer loop ramps battery voltage from Vbat*(1/SS_STEPS) to full Vbat in equal increments
    bool bConverged = false;

    for (int32 Step = 0; Step < SS_STEPS; ++Step)
    {
        const double StepFraction = static_cast<double>(Step + 1) / SS_STEPS;
        bConverged = false; // each sub-solve must converge on its own

        // Inner NR loop (runs once per source step)
        for (int32 Iter = 0; Iter < NR_MAX_ITER; Iter++)
        {
            Eigen::MatrixXd A = Eigen::MatrixXd::Zero(Size, Size);
            Eigen::VectorXd b = Eigen::VectorXd::Zero(Size);

            // 7a. Global GMIN_NODE shunt.
            // Stamps GMIN_NODE onto every non-ground node diagonal, preventing
            // near-singular matrices when a node is connected only by junction
            // conductances at cold start.
            for (const auto& Pair : NodeIndex)
                A(Pair.Value, Pair.Value) += GMIN_NODE;

            // 7b. Linear elements: stamp once per iteration

            // Resistors
            for (AResistorComponent* Res : Resistors)
            {
                const TArray<int32>& Pins = CompPinNodes[Res];
                StampG(A, Pins[0], Pins[1], 1.0 / FMath::Max(Res->Resistance, 1e-3f));
            }

            // Voltage sources (B/C sub-matrices and E vector)
            //
            //   For source k (Neg = Pin_0, Pos = Pin_1, voltage = V):
            //     B : A(idx_pos, n+k) += +1,  A(idx_neg, n+k) += -1
            //     C : A(n+k, idx_pos) += +1,  A(n+k, idx_neg) += -1   (= B^T)
            //     E : b(n+k) = V
            for (int32 k = 0; k < VoltageSources.Num(); k++)
            {
                ABatteryComponent* Bat = VoltageSources[k];
                const TArray<int32>& Pins = CompPinNodes[Bat];
                const int32 vsRow = n + k;

                auto StampVS = [&](int32 Node, double Sign)
                {
                    if (Node == GroundNodeID) return;
                    const int32 idx = NodeIndex[Node];
                    A(idx, vsRow) += Sign; // B
                    A(vsRow, idx) += Sign; // C
                };

                StampVS(Pins[1], +1.0);  // positive terminal
                StampVS(Pins[0], -1.0);  // negative terminal
                b(vsRow) = static_cast<double>(Bat->Voltage) * StepFraction; // scaled to current source step
            }

            // 7c. Nonlinear elements: linearized companion stamp.

            // NL LEDs (Shockley diode, Pin_0=Cathode, Pin_1=Anode)
            for (ANLLedComponent* LED : NLLeds)
            {
                const TArray<int32>& Pins = CompPinNodes[LED];
                const int32 nA = Pins[1]; // Anode
                const int32 nK = Pins[0]; // Cathode

                if (LED->bBlown)
                {
                    // Blown LED = open circuit. Stamp a near-infinite resistance
                    // so the node remains numerically defined without affecting
                    // other voltages.
                    StampG(A, nA, nK, 1.0 / 1e9);
                    continue;
                }

                const double V_AK  = GetV(x, nA) - GetV(x, nK);
                const double nVT = static_cast<double>(LED->IdealityFactor) * static_cast<double>(LED->V_T);

                // Dynamic conductance and diode current at V_k. GMIN_JUNCTION
                // models off-state leakage and guards against the conductance
                // reaching exactly zero at extreme reverse bias.
                const double exp_val = SafeExp(V_AK / nVT);
                const double I_D = static_cast<double>(LED->I_S) * (exp_val - 1.0);
                const double g_D = static_cast<double>(LED->I_S) / nVT * exp_val + GMIN_JUNCTION;

                // Norton offset: portion of I(V_k) not captured by g_D * V_AK
                const double I_eq = I_D - g_D * V_AK;

                StampG(A, nA, nK, g_D);
                AddB(b, nA, -I_eq); // leaves anode node
                AddB(b, nK, +I_eq); // enters cathode node
            }

            // NPN BJTs (Ebers-Moll transport, Pin_0=E, Pin_1=B, Pin_2=C)
            //
            // Terminal currents (all defined as LEAVING their circuit node):
            //
            //   I_T  = I_S * (exp(V_BE/V_T) - exp(V_BC/V_T))
            //   I_C  = I_T  - (I_S/betaR) * (exp(V_BC/V_T) - 1)
            //   I_B  = (I_S/betaF) * (exp(V_BE/V_T) - 1)
            //        + (I_S/betaR) * (exp(V_BC/V_T) - 1)
            //   I_E  = -(I_C + I_B)   [KCL]
            //
            // Jacobian building blocks:
            //   g_mf = I_S/V_T * exp(V_BE/V_T) + GMIN_JUNCTION  (fwd transconductance)
            //   g_mr = I_S/V_T * exp(V_BC/V_T) + GMIN_JUNCTION  (rev transconductance)
            //   g_be = I_S/(betaF*V_T) * exp(V_BE/V_T)          (B-E small-signal conductance)
            //   g_bc = I_S/(betaR*V_T) * exp(V_BC/V_T)          (B-C small-signal conductance)
            //
            // Jacobian rows (partial derivatives of current leaving each node):
            //   dI_B/d[V_B, V_E, V_C] = [+(g_be+g_bc),  -g_be,       -g_bc      ]
            //   dI_C/d[V_B, V_E, V_C] = [+(g_mf-g_mr-g_bc), -g_mf,  +(g_mr+g_bc)]
            //   dI_E/d[V_B, V_E, V_C] = [-(g_mf-g_mr+g_be), +(g_mf+g_be), -g_mr ]
            //
            for (ABJTComponent* BJT : BJTs)
            {
                const TArray<int32>& Pins = CompPinNodes[BJT];
                const int32 nE = Pins[0]; // Emitter
                const int32 nB = Pins[1]; // Base
                const int32 nC = Pins[2]; // Collector

                const double V_B = GetV(x, nB);
                const double V_E = GetV(x, nE);
                const double V_C = GetV(x, nC);
                const double V_BE = V_B - V_E;
                const double V_BC = V_B - V_C;
                const double VT = BJT->V_T;
                const double IS = BJT->I_S;
                const double bF = BJT->BetaF;
                const double bR = BJT->BetaR;

                // Safe exponentials of the two junction voltages
                const double exp_BE = SafeExp(V_BE / VT);
                const double exp_BC = SafeExp(V_BC / VT);

                // Terminal currents at V_k
                const double I_T = IS * (exp_BE - exp_BC);
                const double I_C = I_T - (IS / bR) * (exp_BC - 1.0);
                const double I_B = (IS / bF) * (exp_BE - 1.0)
                                 + (IS / bR) * (exp_BC - 1.0);
                const double I_E = -(I_C + I_B); // KCL

                // Dynamic conductances (Jacobian building blocks). GMIN_JUNCTION
                // is added to g_mf and g_mr to model junction leakage and guard
                // against the linearized conductance reaching zero at zero bias.
                const double g_mf = IS / VT * exp_BE + GMIN_JUNCTION;
                const double g_mr = IS / VT * exp_BC + GMIN_JUNCTION;
                const double g_be = IS / (bF * VT) * exp_BE;
                const double g_bc = IS / (bR * VT) * exp_BC;

                // Jacobian stamp.
                // Each StampA(A, RowNode, ColNode, val) adds val to A[RowNode, ColNode].

                // Row B (current I_B leaves node B into base terminal)
                StampA(A, nB, nB,  g_be + g_bc);
                StampA(A, nB, nE, -g_be);
                StampA(A, nB, nC, -g_bc);
                // Row C (current I_C leaves node C into collector terminal)
                StampA(A, nC, nB,  g_mf - g_mr - g_bc);
                StampA(A, nC, nE, -g_mf);
                StampA(A, nC, nC,  g_mr + g_bc);
                // Row E (current I_E leaves node E into emitter terminal)
                // When E is GND these are no-ops; the emitter KCL is the reference equation.
                StampA(A, nE, nB, -(g_mf - g_mr + g_be));
                StampA(A, nE, nE, g_mf + g_be);
                StampA(A, nE, nC,  -g_mr);

                // Norton RHS correction: b[t] -= (I_t - J_t . V_k).
                //
                // J_t . V_k is the linear part already accounted for by the
                // Jacobian stamp; the remainder (I_t - J_t . V_k) is the
                // constant Norton offset.
                //
                //   J_B . V_k = g_be*(V_B-V_E) + g_bc*(V_B-V_C)
                //             = g_be*V_BE + g_bc*V_BC
                //   J_C . V_k = g_mf*(V_B-V_E) - (g_mr+g_bc)*(V_B-V_C)
                //             = g_mf*V_BE - (g_mr+g_bc)*V_BC
                //   J_E . V_k = -(g_mf+g_be)*(V_B-V_E) + g_mr*(V_B-V_C)
                //             = -(g_mf+g_be)*V_BE + g_mr*V_BC
                //
                const double JB_dot_Vk = g_be * V_BE + g_bc * V_BC;
                const double JC_dot_Vk = g_mf * V_BE - (g_mr + g_bc) * V_BC;
                const double JE_dot_Vk = -(g_mf + g_be) * V_BE + g_mr * V_BC;

                AddB(b, nB, -(I_B - JB_dot_Vk));
                AddB(b, nC, -(I_C - JC_dot_Vk));
                AddB(b, nE, -(I_E - JE_dot_Vk));
            }

            // 7d. Solve
            Eigen::ColPivHouseholderQR<Eigen::MatrixXd> Solver(A);

            if (Solver.rank() < Size)
            {
                UE_LOG(LogTemp, Error,
                    TEXT("MNA NL: Singular matrix at NR iteration %d (rank %lld of %d). "
                         "Check for floating nodes or short circuits."),
                    Iter + 1, Solver.rank(), Size);
                return false;
            }

            const Eigen::VectorXd x_new = Solver.solve(b);

            // 7e. Per-step voltage damping.
            //
            // Clamps every node-voltage delta to +-NR_VDAMP_MAX per iteration.
            //
            // Branch-current unknowns (indices n..n+m-1) are not clamped: they
            // are linear and pose no overflow risk.
            Eigen::VectorXd delta = x_new - x;
            for (int32 i = 0; i < n; i++)
                delta(i) = FMath::Clamp(delta(i), -NR_VDAMP_MAX, NR_VDAMP_MAX);

            // Convergence check on node voltages only (indices 0 .. n-1)
            const double MaxDeltaV = delta.head(n).cwiseAbs().maxCoeff();

            x += delta;

            if (MaxDeltaV < NR_V_TOL)
            {
                bConverged = true;
                UE_LOG(LogTemp, Warning,
                    TEXT("MNA NL: Converged in %d iteration(s). Max deltaV = %.2e V"),
                    Iter + 1, MaxDeltaV);
                break;
            }
        }

        // If NR failed at this fraction, bail immediately: no point ramping to
        // a higher voltage when the circuit cannot solve at the current one.
        if (!bConverged)
        {
            UE_LOG(LogTemp, Error,
                TEXT("MNA NL: NR did not converge at source step %d/%d (%.0f%% Vbat) "
                     "after %d iterations. Check circuit topology."),
                Step + 1, SS_STEPS, StepFraction * 100.0, NR_MAX_ITER);
            return false;
        }
        // x now holds the converged operating point at StepFraction * Vbat.
        // The next source step reuses it as a warm start; no re-seeding needed.

    } // end source-step loop

    // 8. Decode solution into node voltages
    OutNodeVoltages.Add(GroundNodeID, 0.f);
    for (const auto& Pair : NodeIndex)
        OutNodeVoltages.Add(Pair.Key, static_cast<float>(x(Pair.Value)));

    // Helper: converged voltage at a raw node ID
    auto GetVFinal = [&](int32 NodeID) -> float
    {
        const float* V = OutNodeVoltages.Find(NodeID);
        return V ? *V : 0.f;
    };

    // 9. Dispatch results to all components

    // Resistors
    for (AResistorComponent* Res : Resistors)
    {
        const TArray<int32>& Pins = CompPinNodes[Res];
        const float VDrop   = GetVFinal(Pins[0]) - GetVFinal(Pins[1]);
        const float Current = VDrop / FMath::Max(Res->Resistance, 1e-3f);
        Res->ReceiveSimulationData(VDrop, Current);
    }

    // NL LEDs: recompute the final I_D from the Shockley equation at the
    // converged V_AK so the reported current is physically consistent.
    // ReceiveSimulationData handles bBlown internally
    for (ANLLedComponent* LED : NLLeds)
    {
        const TArray<int32>& Pins = CompPinNodes[LED];
        const float V_AK = GetVFinal(Pins[1]) - GetVFinal(Pins[0]); // Anode - Cathode
        const double nVT = static_cast<double>(LED->IdealityFactor) * static_cast<double>(LED->V_T);
        const float I_D = static_cast<float>(
            static_cast<double>(LED->I_S) * (SafeExp(static_cast<double>(V_AK) / nVT) - 1.0)
            );
        LED->ReceiveSimulationData(V_AK, I_D);
    }

    // BJTs: recompute terminal currents at the converged voltages
    for (ABJTComponent* BJT : BJTs)
    {
        const TArray<int32>& Pins = CompPinNodes[BJT];
        const float V_B = GetVFinal(Pins[1]);
        const float V_E = GetVFinal(Pins[0]);
        const float V_C = GetVFinal(Pins[2]);
        const float V_BE = V_B - V_E;
        const float V_BC = V_B - V_C;
        const float V_CE = V_C - V_E;

        const double VT = BJT->V_T;
        const double IS = BJT->I_S;
        const double bF = BJT->BetaF;
        const double bR = BJT->BetaR;

        const double exp_BE = SafeExp(static_cast<double>(V_BE) / VT);
        const double exp_BC = SafeExp(static_cast<double>(V_BC) / VT);

        const double I_T = IS * (exp_BE - exp_BC);
        const float I_C = static_cast<float>(I_T - (IS / bR) * (exp_BC - 1.0));
        const float I_B = static_cast<float>((IS / bF) * (exp_BE - 1.0) + (IS / bR) * (exp_BC - 1.0));
        const float I_E = -(I_C + I_B);
        
        BJT->ReceiveBJTData(V_BE, V_BC, V_CE, I_C, I_B, I_E);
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