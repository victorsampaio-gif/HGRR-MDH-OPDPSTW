# 📄 Article

**Title:** A Heuristic-Guided Ruin-and-Recreate Algorithm for Passenger Transfers with Open Routes, Multiple Depots, a Heterogeneous Fleet and Soft Time Windows

**Authors:**
- Victor do Amaral Sampaio Pinheiro – Department of Industrial Engineering, Federal University of Ceará (victorsampaio@alu.ufc.br)
- Luciano Costa – Department of Industrial Engineering, Federal University of Paraíba (luciano.costa@academico.ufpb.br)
- Bruno de Athayde Prata – Department of Industrial Engineering, Federal University of Ceará (baprata@ufc.br)

**Status:** submitted.

---

## 🔍 Abstract

We study a pickup and delivery problem that arises in passenger transfer services, which we call the multi-depot heterogeneous-fleet open pickup and delivery problem with soft time windows (MDH-OPDPSTW). Requests are served by a heterogeneous fleet based at multiple depots, routes are open, and each pickup and delivery location has a soft time window nested in a hard one. We formulate the MDH-OPDPSTW as a mixed-integer linear program and propose a heuristic-guided ruin-and-recreate (HGRR) algorithm. Unlike other ruin-and-recreate methods, which choose the requests to be removed at random or by measures computed for each request, such as its removal gain or its relatedness to other requests, HGRR diagnoses structural deficiencies of the current solution, such as crossing routes, dispersed routes and load peaks, removes only the requests involved, and uses the diagnosis to restrict where they are reinserted. On 720 generated instances, HGRR found the lowest average cost over ten runs, alone or tied, in 87.4% of the instances, with an average deviation of 0.25% from the best solution, while two versions of a memory-based iterated local search adapted to the problem deviated by 9.07% and 8.72%. On seven days of operation of a transfer company, HGRR reduced the total distance by 36.4% to 54.5% relative to the company's own fleet, while also serving the services it outsourced, mostly by combining bookings in the same vehicle. With at most one booking on board, as in the current operation, the reduction was 12.0% on a typical day and 5.2% on the peak day.

**Keywords:** Pickup and delivery; Open routes; Soft time windows; Ruin and recreate; Passenger transportation.

---

## 🏛️ Citation

If you use this code, the instances or the results, please cite the article.
