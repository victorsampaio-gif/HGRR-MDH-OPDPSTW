# 📊 Results

Results reported in the article. `Results_HGRR.xlsx` has one sheet for each CSV file below.

| File | Content | Article |
|------|---------|---------|
| `literature_comparison.csv` | Average cost of HGRR over 10 runs and cost of MBILSA and MBILSA-T on each of the 720 instances, with the factors of each instance | Section 5.5, Tables 4 and 5, Figure 8 |
| `random_destruction_runs.csv` | Cost of each of the 10 runs of HGRR and RRR on the 144 instances of the comparison | Section 5.6, Table 6 |
| `milp_comparison.csv` | MILP (status, cost, gap and time) and HGRR (cost and time) on the 20 small instances | Section 5.4, Table 3 |
| `case_study_runs.csv` | Cost and number of services served in each run of the case study | Section 6, Tables 7 to 9 |

---

## 🔍 Notes

- Costs are the objective function of the article: travel cost, fixed cost of the vehicles used and time window penalties. In the case study, the cost is the distance in km plus the minutes of earliness and lateness.
- MBILSA and MBILSA-T have no random component, so each one has a single cost per instance.
- The relative percentage deviation of a method on an instance is RPD = 100 (z − z*)/z*, where z* is the lowest average cost among the compared methods. With `literature_comparison.csv`, the average RPD is 0.25% for HGRR, 9.07% for MBILSA and 8.72% for MBILSA-T, and HGRR has the lowest average cost, alone or tied, in 629 of the 720 instances.
- In `random_destruction_runs.csv`, z* is the best of the 20 runs of the two methods on each instance.
- In `milp_comparison.csv`, the HGRR columns are the values of Table 3 of the article. `Optimal` means that the solver proved optimality and `Limit` that it reached the time limit of 3,600 s. The times include the construction of the model. `dev_pct` = 100 (z_HGRR − z_MILP)/z_MILP.
- In `case_study_runs.csv`, the days are the typical day (19 September 2014), the peak day (1 July 2017) and five days of 2016. The settings are the main runs (`hgrr`), at most one booking on board (`one_booking_on_board`), routes of at most 10 hours (`max_route_10h`), the neighborhood filters of the generated instances (`with_neighborhood_filters`), 0% and 60% of customers with soft windows (`soft_0pct`, `soft_60pct`) and MBILSA-T (`mbilsa_t`, three runs).

---

## 📬 Contact

For questions or collaboration inquiries, please contact:
**Bruno de Athayde Prata** – baprata@ufc.br
