# 🎛️ Calibration

The six main parameters of HGRR were calibrated with irace (López-Ibáñez et al., 2016) in a 5-fold cross-validation (Section 5.3 of the article).

| File | Description |
|------|-------------|
| `calibracao_kfold.R` | Splits the 720 instances into five folds, runs irace on four folds and tests the best configuration on the fold left out |
| `target_runner.cpp` | Program called by irace for each run: calls HGRR and returns its cost |
| `rodar.bat` | Runs `calibracao_kfold.R` on Windows and restarts it if it stops before the end |

---

## 🔍 Procedure

- Instance `Instancia_k.json` belongs to fold ((k − 1) mod 5) + 1, so each fold has 144 instances, with exactly one replicate of each combination of factors.
- In each round, irace is trained on 576 instances with a budget of 1,500 runs, and the best configuration is tested on the other 144 instances with 10 runs per instance (seeds 1000 to 1009).
- The final configuration is the median of the five configurations, saved in `configuracao_final.csv`.
- Each run of HGRR uses the time limit of 2.4 × n seconds.

| Parameter | Option | Range | Final |
|-----------|--------|-------|-------|
| α, long route threshold | `--alpha` | [0.10, 0.80] | 0.6485 |
| β, dispersion threshold | `--beta` | [0.80, 2.00] | 1.6374 |
| γ, critical load threshold | `--gamma` | [0.50, 0.95] | 0.8414 |
| Ψ, short route threshold | `--alpha_curta` | [0.10, 0.60] | 0.2596 |
| φ, fraction of n removed per iteration | `--fracao_leva_normal` | [0.04, 0.20] | 0.1256 |
| B_max, maximum batch size | `--tamanho_leva_maximo` | {8, ..., 30} | 13 |

---

## 🚀 Getting Started

1. Install R, the `irace` package and a C++17 compiler (g++).
2. Unzip `../Test instances/Test instances.zip` inside `../Test instances/`.
3. Adjust the settings at the top of `calibracao_kfold.R` (for example, `NUCLEOS`, the number of runs in parallel).
4. Run:
   ```bash
   Rscript calibracao_kfold.R
   ```
   On Windows, `rodar.bat` does the same.

The script compiles `../Algorithms/hgrr.cpp`, `target_runner.cpp` and `../Algorithms/orquestrador.cpp` in this folder and writes the configurations of each fold to `configuracoes_kfold.csv` and the test results to `resultados_hgrr_kfold.csv`. If it is stopped, it continues from the last saved point.
