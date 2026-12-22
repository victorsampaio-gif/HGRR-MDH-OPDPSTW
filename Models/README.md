# 🧠 Mathematical Model

| File | Description |
|------|-------------|
| `modelo_matematico.py` | MILP formulation of the MDH-OPDPSTW (Section 3 of the article), written in Pyomo |
| `rodar_milp.py` | Solves the 20 small instances and saves the results and the solver logs |

---

## 🔍 Formulation

The model uses one binary variable for each arc and vehicle, the service start time and the load of each vehicle at each vertex, and the earliness and lateness at each location. Open routes end at an artificial sink with zero cost and zero travel time. The script implements the tightened big-M constants of Section 3.3:

- arc-dependent constants for the time and load propagation constraints;
- the sets K_i of vehicles that can serve each request, with the variables of the other vehicles fixed to zero;
- the removal of arcs that cannot be used because of the hard time windows or the capacity.

The scheduling horizon used to deactivate the time window constraints is M^W = max_j (b_j + Γ_j⁺). The time limit is 3,600 s.

---

## 🚀 Getting Started

1. Install Pyomo and Gurobi with a full or academic license (the article used Gurobi 12.0.3; the free pip license is too small for these models):
   ```bash
   pip install pyomo gurobipy
   ```
2. Unzip `../Test instances/Test instances.zip` inside `../Test instances/`.
3. Solve one instance:
   ```bash
   python modelo_matematico.py "../Test instances/instancias_milp/Instancia_milp_01_nr5.json"
   ```
4. Solve all 20 instances:
   ```bash
   python rodar_milp.py
   ```
   The results go to `resultados_milp.csv` and the Gurobi logs to `logs_milp/`. If the script is stopped, it skips the instances already solved when started again.

The model prints the number of x variables (`variaveis_x`, column "Var. x" of Table 3 of the article), the status of the solver, the cost and the arcs used by each vehicle.
