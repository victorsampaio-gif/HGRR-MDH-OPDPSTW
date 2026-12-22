# 🧪 Test Instances

`Test instances.zip` contains two sets of instances:

1. **Generated instances** (`instancias/Instancia_1.json` to `Instancia_720.json`), used in the calibration and in the comparison of the heuristics.
2. **Small instances** (`instancias_milp/Instancia_milp_01_nr5.json` to `Instancia_milp_20_nr6.json`), used to compare HGRR with the MILP formulation.

`gerador_instancias.py` is the generator of the 720 instances. It writes the files to a folder `instancias/` next to the script. It has no fixed seed, so a new run produces new instances with the same design; the instances of the article are the ones in the zip.

---

## 🔹 Generated Instances

The points lie in the square [-50, 50] × [-50, 50]. Distances are Euclidean, the travel cost equals the distance for all vehicle types, and the travel time is the distance divided by the speed of the vehicle. The instances follow a full factorial design with six factors and five instances per combination (720 instances).

| Factor | Levels |
|--------|--------|
| Requests and points (n, n_p) | (80, 40), (140, 80), (240, 120) |
| Depots | 4, 8 |
| Arrangement of the points | uniform, clustered |
| Width of the time windows | tight (75% of the base window), wide (whole base window) |
| Tolerance | small, large |
| Customers with soft time windows | 0%, 30%, 60% |

The instances are numbered in the order of the loops of the generator: n, depots, arrangement, window, tolerance, percentage of soft windows and replicate. Instances 1 to 240 have n = 80, 241 to 480 have n = 140 and 481 to 720 have n = 240, and consecutive groups of five instances share the same combination of factors. `../Results/literature_comparison.csv` lists the factors of each instance.

Other rules:
- 40% to 60% of the points are pickup points, and each point is used by at least one request.
- In the clustered arrangement, two to six seeds are drawn, and each point follows a normal distribution with standard deviation 8 around one of them.
- Demand of each request in {1, ..., 8}; service time of each point in [0.5, 3.0].
- Four vehicle types with capacities in {16, ..., 60}, fixed costs in [50, 300] and speed 1.4 − 0.8 (Q − 16)/44.
- One to eight vehicles of each type per depot, increased until the total capacity is at least three times the total demand.
- Earliness and lateness penalties in [0.5, 2.5].
- An instance is accepted only if each request can be served alone by some depot and vehicle type and a greedy insertion serves all requests.

## 🔸 Small Instances

The 20 small instances have 5 to 10 requests, 3 to 5 points, 2 depots and 4 vehicle types, with the other characteristics drawn at random. The number of requests is the last part of the file name (`nr5` to `nr10`).

---

## 📄 File Format

Each instance is a JSON file with the fields below. Points and requests are numbered from 1 in the file.

| Field | Content |
|-------|---------|
| `points` | Coordinates [x, y] of each point |
| `service_times` | Service time of each point, applied to each visit |
| `vehicle_types` | Capacity of each vehicle type |
| `vehicle_speeds` | Speed of each vehicle type |
| `vehicle_costs` | Fixed cost of each vehicle type |
| `depots` | For each depot, `x`, `y` and `fleet` (number of vehicles of each type) |
| `requests` | For each request, the fields below |

| Request field | Content |
|---------------|---------|
| `qty` | Number of passengers |
| `pickup`, `delivery` | Pickup and delivery points |
| `tw_lo_pk`, `tw_hi_pk` | Soft time window of the pickup, [a_i, b_i] |
| `tol_lo_pk`, `tol_hi_pk` | Maximum earliness and lateness at the pickup, Γ⁻ and Γ⁺ |
| `tw_lo`, `tw_hi`, `tol_lo`, `tol_hi` | The same for the delivery |
| `pen_early_pk`, `pen_late_pk`, `pen_early`, `pen_late` | Unit penalties for earliness and lateness |

The hard time window of a location is [a_i − Γ⁻, b_i + Γ⁺]. Locations with Γ⁻ = Γ⁺ = 0 have hard time windows.

---

## 📬 Contact

For questions or collaboration inquiries, please contact:
**Bruno de Athayde Prata** – baprata@ufc.br
