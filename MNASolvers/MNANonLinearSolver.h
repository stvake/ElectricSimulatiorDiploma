#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "../WorkSpace/CircuitNetlistBuilder.h"
#include "MNANonLinearSolver.generated.h"

class ABatteryComponent;
class AResistorComponent;
class ANLLedComponent;
class ABJTComponent;

/**
 * Nonlinear DC operating-point solver. Modified Nodal Analysis combined with
 * Newton-Raphson iteration for nonlinear components.
 *
 * Supported components:
 *   Linear    : ABatteryComponent (voltage source), AResistorComponent
 *   Nonlinear : ANLLedComponent (Shockley diode), ABJTComponent (Ebers-Moll NPN)
 *
 * Algorithm:
 *   1. Build netlist, classify every component.
 *   2. Seed the initial guess. Voltage-source nodes get their battery voltages;
 *      all other nodes start at 0 V.
 *   3. Each NR iteration:
 *        a. Stamp GMIN_NODE on every non-ground node diagonal (stability shunt).
 *        b. Stamp linear elements unchanged (resistors, voltage sources).
 *        c. For each nonlinear element, evaluate I(V_k) and g(V_k) = dI/dV at
 *           the current node voltages and stamp the linearized companion model
 *           (conductance g + Norton current I_eq).
 *        d. Solve the MNA system with Eigen.
 *        e. Clamp each node-voltage step to +-NR_VDAMP_MAX (damping).
 *        f. Check convergence: max |deltaV| < NR_V_TOL.
 *   4. Dispatch results via ReceiveSimulationData().
 *
 * Numerical safeguards:
 *   GMIN_NODE     : tiny parallel conductance from every non-ground node to
 *                   ground. Primary guard against cold-start near-singular
 *                   matrices. At 1e-9 S (1 GOhm) it is invisible to any real
 *                   circuit element.
 *   GMIN_JUNCTION : minimum conductance across each junction (models off-state
 *                   leakage; secondary numerical safeguard).
 *   SafeExp       : clamps the exponential argument to EXP_LIMIT so double
 *                   precision cannot overflow during large-voltage NR steps.
 *   NR_VDAMP_MAX  : maximum node-voltage change allowed per NR step. Without
 *                   it the first iterations over a near-flat Jacobian can fling
 *                   voltages by hundreds of volts and explode the exponentials
 *                   even after SafeExp clamping.
 */
UCLASS()
class UMNANonLinearSolver : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    /**
     * Solves the DC operating point of the nonlinear circuit on the given board.
     *
     * @param Board           Breadboard to scan for components
     * @param WorldContext    World reference for actor iteration
     * @param OutNodeVoltages Filled with RawNodeID -> voltage [V]
     * @return true if NR converged; false on setup failure or divergence
     */
    UFUNCTION(BlueprintCallable, Category = "Simulation|MNA")
    static bool RunNonLinearSimulation(
        ABreadboard*        Board,
        UWorld*             WorldContext,
        TMap<int32, float>& OutNodeVoltages);

private:
    // Maximum Newton-Raphson iterations before declaring divergence
    static constexpr int32 NR_MAX_ITER = 150;

    // Number of source-stepping sub-solves (standard SPICE technique).
    // Battery voltage is ramped from Vbat/SS_STEPS to full Vbat in equal
    // increments; each sub-solve warm-starts from the previous converged result.
    static constexpr int32  SS_STEPS = 10;

    // Convergence criterion: all node-voltage changes below this many volts
    static constexpr double NR_V_TOL = 1e-6;

    // Maximum node-voltage change allowed per NR step (volts). Damping guard
    // that prevents the first few iterations (over a near-flat Jacobian) from
    // overshooting into extreme-nonlinearity regions.
    static constexpr double NR_VDAMP_MAX = 1.0;

    // Global node-to-ground stability shunt in siemens. Stamped on the diagonal
    // of every non-ground node every iteration. 1e-9 S = 1 GOhm: negligible
    // versus any real circuit element, yet large enough to keep
    // the matrix non-singular at cold start.
    static constexpr double GMIN_NODE = 1e-9;

    // Minimum parallel conductance across each junction in siemens. Models
    // off-state leakage; secondary safeguard. Smaller than GMIN_NODE so it
    // does not distort the junction I-V curve.
    static constexpr double GMIN_JUNCTION = 1e-12;

    // Upper bound on the exponent passed to exp() to avoid double overflow.
    static constexpr double EXP_LIMIT = 80.0;

    // Clamp the exponent before evaluating exp() to prevent overflow
    static double SafeExp(double x)
    {
        return FMath::Exp(FMath::Min(x, EXP_LIMIT));
    }
};