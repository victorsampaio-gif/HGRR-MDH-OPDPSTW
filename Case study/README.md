# 🚌 Case Study

Code used in the case study of Section 6 of the article, with data from a European tourist passenger transport company. **The data of the company are not included because of a confidentiality agreement.** The code shows how the instances were built and how the algorithms were run.

| File | Description |
|------|-------------|
| `gerar_matrizes_osrm.py` | Builds the road distance (km) and travel time (min) matrices with the OSRM router |
| `montar_instancia.py` | Builds the instance of one day from the service records |
| `hgrr_caso.cpp` | HGRR with the settings of the case study |
| `mbilsa_t_caso.cpp` | MBILSA-T adapted in the same way |
| `orquestrador_caso.py` | Runs all tests of Section 6 |

---

## 🔍 Settings

HGRR uses the parameters of the calibration and the time limit of 2.4 × n seconds, with three changes:

1. Initial acceptance probability P_0 = 0.5.
2. No neighborhood filters: all routes and all positions are tested in the reinsertion, so the escape mechanism has no effect. With `--filtros`, the filters of the generated instances are used.
3. Waiting is allowed: the vehicles may wait for the beginning of the soft window, a_i, and each vehicle leaves home at the time needed to reach its first location at the beginning of the window.

The distances and times come from road matrices, and the crossing, dispersion and zigzag criteria use the coordinates of the points. The cost is the distance in km plus the minutes of earliness and lateness, with no fixed cost per vehicle. Each driver's home is a depot with one vehicle.

Options of `hgrr_caso` used in the additional tests:

| Option | Test |
|--------|------|
| `--max_reservas_bordo=1` | At most one booking on board at a time |
| `--duracao_max=600` | Routes of at most 10 hours; services that do not fit are left out and inserted again at each iteration |
| `--filtros` | Neighborhood filters of the generated instances |

---

## 📄 Input Data (not included)

`montar_instancia.py` reads, from a folder `dados/`, for each day:

- `pontos_<day>.csv`: `id`, `lat`, `lon` of each location;
- `servicos_<day>.csv`: `hora` (scheduled time), `ipk` and `idr` (pickup and delivery locations), `adults`, `children`, `babies`;
- `depositos_<day>.csv`: `ponto` (location of the driver's home) and `cap` (capacity of the vehicle);
- `matriz_<day>.json`: output of `gerar_matrizes_osrm.py`.

The pickup window is [h, h + 30] minutes at the airport and [h − 15, h + 30] at the other locations, where h is the scheduled time. The delivery has no lower limit, and its deadline is h + 30 plus the service time and 1.5 times the direct travel time. A fraction of the customers (30% by default, `--soft`) has soft windows with a tolerance of 15 minutes. The sets are nested: the 60% set contains the 30% set plus customers drawn from the others with a new generator started from the same seed, and the 0% instance has none.

The orchestrator expects the files `caso_tipico.json`, `caso_pico.json`, their versions with 0% and 60% of soft windows (`caso_tipico_soft0.json`, ...) and `caso_d20160114.json` to `caso_d20161005.json` in this folder. For the typical day:

```bash
python gerar_matrizes_osrm.py tipico
python montar_instancia.py tipico --aeroporto=<lat>,<lon>
python montar_instancia.py tipico --aeroporto=<lat>,<lon> --soft=0 --saida=caso_tipico_soft0.json
python montar_instancia.py tipico --aeroporto=<lat>,<lon> --soft=0.6 --saida=caso_tipico_soft60.json
g++ -O3 -std=c++17 -I ../Algorithms -o hgrr_caso hgrr_caso.cpp
g++ -O3 -std=c++17 -I ../Algorithms -o mbilsa_t_caso mbilsa_t_caso.cpp
python orquestrador_caso.py
```
