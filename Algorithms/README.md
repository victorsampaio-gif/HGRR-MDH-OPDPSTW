# ⚙️ Algorithms

C++17 implementations of the heuristics compared in the article. All programs read an instance in the JSON format described in `../Test instances/README.md` and use a time limit of 2.4 × n seconds, where n is the number of requests.

| File | Description |
|------|-------------|
| `hgrr.cpp` | Heuristic-guided ruin-and-recreate (HGRR). With `--rrr`, ruin-and-recreate with random destruction (RRR) |
| `mbilsa.cpp` | Memory-based iterated local search of Brandão (2020), adapted to the MDH-OPDPSTW |
| `mbilsa_t.cpp` | MBILSA with the capacity test of HGRR before each insertion (MBILSA-T) |
| `orquestrador.cpp` | Runs several methods on a folder of instances, in parallel, and saves the costs |
| `nlohmann/json.hpp` | JSON for Modern C++, version 3.11.3 (MIT license) |

---

## 🔧 Compilation

The code uses `bits/stdc++.h`, so it needs g++ (GCC or MinGW).

```bash
g++ -O3 -std=c++17 -I . -o hgrr hgrr.cpp
g++ -O3 -std=c++17 -I . -o mbilsa mbilsa.cpp
g++ -O3 -std=c++17 -I . -o mbilsa_t mbilsa_t.cpp
g++ -O2 -std=c++17 -pthread -o orquestrador orquestrador.cpp
```

The experiments of the article were compiled with `g++ -O3` and run on Windows 11.

---

## 🚀 HGRR

```bash
./hgrr instance.json [--semente=1000] [--rrr] [--espera] [--saida=file.txt] [--silencioso]
```

| Option | Meaning |
|--------|---------|
| `--semente=s` | Seed of the random number generator (the article used 1000 to 1009) |
| `--rrr` | Random destruction: requests drawn uniformly and reinserted at the cheapest position of all routes |
| `--espera` | Allows waiting: service starts at max(t, a_i), as in the test of Section 5.4 |
| `--tempo=s` or `--fator_tempo=f` | Time limit in seconds, or as a multiple of n (default 2.4) |
| `--saida=file` | Writes the result to a file instead of the screen |
| `--silencioso` | Prints only the cost |

The output lists the cost of the best solution, a check of its feasibility with all routes recomputed from scratch (`viavel`, `atendidos`, `veiculos`), the number of iterations, the initial temperature and the routes (`ROTA depot type : +pickup -delivery ...`, with requests numbered from 0).

The default parameters are the final configuration of the article:

| Parameter | Option | Value |
|-----------|--------|-------|
| α, long route threshold | `--alpha` | 0.6485 |
| β, dispersion threshold | `--beta` | 1.6374 |
| γ, critical load threshold | `--gamma` | 0.8414 |
| Ψ, short route threshold | `--alpha_curta` | 0.2596 |
| φ, fraction of n removed per iteration | `--fracao_leva_normal` | 0.1256 |
| B_max, maximum batch size | `--tamanho_leva_maximo` | 13 |
| B_min, minimum batch size | – | 3 |
| θ, zigzag angle (degrees) | `--theta` | 70 |
| η_local, closest points in the route | `--topo_vizinhos` | 4 |
| η_global, closest points of each point | `--vizinhanca_global` | max(10, ⌊0.15 n_p⌋) |
| P_max, maximum escape probability | `--prob_escape_maxima` | 0.3 |
| t_max, stagnation time for P_max (s) | `--tempo_para_prob_maxima` | 5 |
| ω, fraction of the route for extra positions | `--fracao_escape` | 0.15 |
| E_min and E_max, extra positions | `--qtd_escape_minimo`, `--qtd_escape_maximo` | 3 and 12 |
| P_0, initial acceptance probability | `--chi0` | 0.95 |
| ξ, fraction of the time to reach 1% of T_0 | `--fracao_tempo_resfriamento` | 0.65 |
| Samples for Δ_mean | `--amostras_delta_medio` | 20 |

---

## 🚀 MBILSA and MBILSA-T

```bash
./mbilsa instance.json [--silencioso]
./mbilsa_t instance.json [--silencioso]
```

Both use the parameters reported by Brandão (2020): at most 3 requests moved in the shift perturbation and 10 in the swap perturbation, an elite set of five solutions, a restart from the elite set after 100 iterations without improvement, seven phases, four swap cycles and an initial neighborhood of 10 points. They have no random component. The moves between routes act on whole requests, and the 3-opt move and the exchange of route segments cut the routes only where no passenger is on board.

---

## 🚀 Orchestrator

```bash
./orquestrador --metodos=hgrr,rrr,mbilsa,mbilsa_t --instancias="../Test instances/instancias" \
               --repeticoes=10 --semente_base=1000 --nucleos=5 --saida=resultados.csv
```

The orchestrator compiles the programs if needed, runs each method `--repeticoes` times on each instance with seeds `semente_base`, `semente_base + 1`, ..., and saves the average cost per instance in `resultados.csv` and the cost of each run in `resultados_execucoes.csv`. If it is stopped, it continues from where it stopped when started again. The article ran five runs in parallel, each on a single thread.
