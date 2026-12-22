# 🚐 Heuristic-Guided Ruin-and-Recreate for Passenger Transfers

This repository contains the code, test instances and results of the article **"A Heuristic-Guided Ruin-and-Recreate Algorithm for Passenger Transfers with Open Routes, Multiple Depots, a Heterogeneous Fleet and Soft Time Windows"**, by Victor do Amaral Sampaio Pinheiro, Luciano Costa and Bruno de Athayde Prata.

It includes the mixed-integer linear programming (MILP) model, the heuristic-guided ruin-and-recreate algorithm (HGRR), the two versions of the memory-based iterated local search (MBILSA and MBILSA-T) used in the comparison, the instance generator and the 740 test instances, the irace calibration scripts, the code of the case study and the results reported in the article.

---

## 🧠 Problem Overview

The multi-depot heterogeneous-fleet open pickup and delivery problem with soft time windows (MDH-OPDPSTW) arises in passenger transfer services. Each request has a pickup location, a delivery location and a number of passengers. The vehicles belong to several types, with different capacities, speeds and fixed costs, and are based at several depots with a limited number of vehicles of each type. Routes are open: they start at a depot and end at the last delivery. Each location has a soft time window nested in a hard time window. Service may start outside the soft window at a cost per unit of time, but never outside the hard window. The objective is to minimize the travel cost, the fixed cost of the vehicles used and the time window penalties.

HGRR starts from a greedy insertion solution and repeats three steps until a time limit of 2.4 × n seconds is reached. Six criteria (crossing, long route, dispersion, zigzag, critical load and short route) scan the routes for structural deficiencies. The zigzag criterion corrects its deficiency at once, and the other five mark the requests involved. Part of the marked requests is removed and reinserted in candidate routes restricted by the criterion that marked them, and a simulated annealing rule decides whether the new solution replaces the current one.

---

## 📁 Repository Structure

### `Article/`
Title, authors and abstract of the article.

### `Algorithms/`
C++17 implementations of the heuristics used in the computational experiments.

- `hgrr.cpp`: HGRR. With `--rrr`, the same program runs the ruin-and-recreate algorithm with random destruction (RRR).
- `mbilsa.cpp` and `mbilsa_t.cpp`: MBILSA of Brandão (2020) adapted to the MDH-OPDPSTW, and the version with the capacity test (MBILSA-T).
- `orquestrador.cpp`: runs the methods on a folder of instances, with several runs in parallel, and saves the costs.
- `nlohmann/json.hpp`: JSON library used to read the instances (MIT license).

### `Models/`
- `modelo_matematico.py`: MILP formulation with the tightened big-M constants, written in Pyomo and solved with Gurobi.
- `rodar_milp.py`: solves the 20 small instances with a limit of 3,600 s and saves the results and the solver logs.

### `Test instances/`
- `Test instances.zip`: the 720 generated instances (`instancias/`) and the 20 small instances used to validate the MILP model (`instancias_milp/`).
- `gerador_instancias.py`: instance generator.

### `Calibration/`
- `calibracao_kfold.R`: irace calibration of HGRR with 5-fold cross-validation.
- `target_runner.cpp`: target runner called by irace.

### `Case study/`
Code used in the case study. The data of the company are not included because of a confidentiality agreement.

### `Results/`
Results reported in the article, by instance and by run.

---

## ⚙️ Quick Start

Compile HGRR with g++ (GCC, C++17):

```bash
cd Algorithms
g++ -O3 -std=c++17 -I . -o hgrr hgrr.cpp
```

Unzip `Test instances/Test instances.zip` inside `Test instances/` and solve one instance:

```bash
./hgrr "../Test instances/instancias/Instancia_1.json" --semente=1000
```

The time limit is 2.4 × n seconds by default. Run the whole experiment with the orchestrator:

```bash
g++ -O2 -std=c++17 -pthread -o orquestrador orquestrador.cpp
./orquestrador --metodos=hgrr,mbilsa,mbilsa_t --repeticoes=10 --nucleos=5
```

MBILSA and MBILSA-T have no random component, so `--metodos=mbilsa,mbilsa_t --repeticoes=1` gives practically the same costs in a tenth of the time (their phases are timed, so small differences between runs come only from machine speed).

---

## 📊 Features

- MILP formulation of the MDH-OPDPSTW with tightened big-M constants
- HGRR with six structural criteria, guided reconstruction, neighborhood filters and an escape mechanism
- Random-destruction version (RRR) for comparison
- MBILSA and MBILSA-T adapted from the literature
- 720 generated instances in a full factorial design, plus 20 small instances
- irace calibration with cross-validation
- Results by instance and by run

---

## 📬 Contact

For questions or collaboration inquiries, please contact:
**Victor do Amaral Sampaio Pinheiro** – victorsampaio@alu.ufc.br
**Bruno de Athayde Prata** – baprata@ufc.br
