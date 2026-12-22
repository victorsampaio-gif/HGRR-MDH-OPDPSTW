#include <bits/stdc++.h>
#include <nlohmann/json.hpp>
#include <fstream>
using namespace std;
using namespace std::chrono;
using json = nlohmann::json;
static int ALPHA = 3;
static int BETA = 10;
static int E_MAX = 5;
static int K_RESTART = 100;
static int P_PHASES = 7;
static int SWAP_CYCLES = 4;
static int DELTA_INIT = 10;
static double T_TOTAL = 0;
static double g_t_fase = 0.0;
static double g_t_fim_total = 0.0;
static high_resolution_clock::time_point g_t0;
static double elapsed_ms() {
    return duration_cast<microseconds>(
               high_resolution_clock::now() - g_t0).count() / 1000.0;
}
static double elapsed_s() { return elapsed_ms() / 1000.0; }
static inline bool tempo_esgotado() {
    return elapsed_s() >= g_t_fim_total;
}
struct Request {
    double qty; int pickup; int delivery;
    double tw_lo, tw_hi, tol_lo, tol_hi;
    double tw_lo_pk, tw_hi_pk, tol_lo_pk, tol_hi_pk;
    double pen_early, pen_late;
    double pen_early_pk, pen_late_pk;
};
struct Depot { double x, y; vector<int> fleet; };
inline int pickup_event(int r)   { return r; }
inline int delivery_event(int r) { return ~r; }
inline bool is_pickup(int ev)    { return ev >= 0; }
inline int  req_of(int ev)       { return ev >= 0 ? ev : ~ev; }
struct Route { int depot_id; int vtype; vector<int> events; vector<double> arr_time, cum_load; double cost, penalty; };
struct Solution { vector<Route> routes; double total_cost; vector<vector<int>> used; };
static vector<array<double,2>> g_points;
static vector<Request> g_reqs;
static vector<Depot> g_depots;
static vector<int> g_vtypes;
static vector<double> g_service;
static vector<double> g_vspeeds;
static vector<double> g_vcost;
static int g_nP, g_nR, g_nD, g_nT, g_N;
static vector<vector<double>> g_dist;
static vector<vector<double>> g_time;
static bool g_matriz = false;
static bool g_espera = false;
static json g_jm, g_jt;
static int g_delta_cur = DELTA_INIT;
static vector<vector<bool>> g_delta_nb;
static vector<int> g_FREQ;
static vector<int> g_FREQ_FILL;
static void escalonar_parametros() {
    g_delta_cur = DELTA_INIT;
    g_t_fase = T_TOTAL / max(1, P_PHASES);
}
inline int dist_idx_point(int p) { return p; }
inline int dist_idx_depot(int d) { return g_nP + d; }
static void precompute_distances() {
    g_N = g_nP + g_nD;
    if (g_matriz) {
        g_dist.assign(g_N, vector<double>(g_N, 0.0));
        g_time.assign(g_N, vector<double>(g_N, 0.0));
        for (int a = 0; a < g_N; a++) for (int b = 0; b < g_N; b++) { g_dist[a][b] = g_jm[a][b].get<double>(); g_time[a][b] = g_jt[a][b].get<double>(); }
        return;
    }
    g_dist.assign(g_N, vector<double>(g_N, 0.0));
    auto coord = [&](int idx) -> pair<double,double> {
        if (idx < g_nP) return {g_points[idx][0], g_points[idx][1]};
        int d = idx - g_nP;
        return {g_depots[d].x, g_depots[d].y};
    };
    for (int i = 0; i < g_N; i++) {
        auto [xi, yi] = coord(i);
        for (int j = 0; j < g_N; j++) {
            auto [xj, yj] = coord(j);
            double dx = xi - xj, dy = yi - yj;
            g_dist[i][j] = sqrt(dx*dx + dy*dy);
        }
    }
}
static void precompute_delta(int delta) {
    g_delta_nb.assign(g_nP, vector<bool>(g_nP, false));
    for (int p = 0; p < g_nP; p++) {
        vector<pair<double,int>> dists;
        dists.reserve(g_nP - 1);
        for (int q = 0; q < g_nP; q++)
            if (q != p) dists.push_back({g_dist[p][q], q});
        sort(dists.begin(), dists.end());
        int lim = min(delta, (int)dists.size());
        for (int k = 0; k < lim; k++) g_delta_nb[p][dists[k].second] = true;
    }
    g_delta_cur = delta;
}
static map<int, vector<vector<bool>>> g_delta_cache;
static void set_delta(int delta) {
    if (delta == g_delta_cur) return;
    auto it = g_delta_cache.find(delta);
    if (it != g_delta_cache.end()) {
        g_delta_nb  = it->second;
        g_delta_cur = delta;
    } else {
        precompute_delta(delta);
        g_delta_cache[delta] = g_delta_nb;
    }
}
inline bool is_delta_nb(int p, int q) {
    if (p < 0 || p >= g_nP || q < 0 || q >= g_nP) return false;
    return g_delta_nb[p][q];
}
static inline double tw_penalty(int r, double t, bool pk) {
    double lo   = pk ? g_reqs[r].tw_lo_pk    : g_reqs[r].tw_lo;
    double hi   = pk ? g_reqs[r].tw_hi_pk    : g_reqs[r].tw_hi;
    double pi_e = pk ? g_reqs[r].pen_early_pk : g_reqs[r].pen_early;
    double pi_l = pk ? g_reqs[r].pen_late_pk  : g_reqs[r].pen_late;
    if (t < lo) return pi_e * (lo - t);
    if (t > hi) return pi_l * (t - hi);
    return 0.0;
}
static inline bool tw_hard_infeasible(int r, double t, bool pk) {
    double lo  = pk ? g_reqs[r].tw_lo_pk  : g_reqs[r].tw_lo;
    double hi  = pk ? g_reqs[r].tw_hi_pk  : g_reqs[r].tw_hi;
    double tlo = pk ? g_reqs[r].tol_lo_pk : g_reqs[r].tol_lo;
    double thi = pk ? g_reqs[r].tol_hi_pk : g_reqs[r].tol_hi;
    return (t < lo - tlo - 1e-9) || (t > hi + thi + 1e-9);
}
static bool recalc_from(Route& rt, int from_k, double cap) {
    int n = (int)rt.events.size();
    if (n == 0) { rt.cost = 0.0; rt.penalty = 0.0; return true; }
    rt.arr_time.resize(n);
    rt.cum_load.resize(n);
    double speed = g_vspeeds[rt.vtype];
    auto prev_dist_idx = [&](int k) -> int {
        if (k == 0) return dist_idx_depot(rt.depot_id);
        int ev = rt.events[k-1];
        return dist_idx_point(is_pickup(ev) ? g_reqs[req_of(ev)].pickup
                                            : g_reqs[req_of(ev)].delivery);
    };
    double t_dep = 0.0;
    if (g_matriz) {
        int ev0 = rt.events[0]; int r0 = req_of(ev0);
        int pt0 = is_pickup(ev0) ? g_reqs[r0].pickup : g_reqs[r0].delivery;
        double lo0 = is_pickup(ev0) ? g_reqs[r0].tw_lo_pk : g_reqs[r0].tw_lo;
        t_dep = lo0 - g_time[dist_idx_depot(rt.depot_id)][dist_idx_point(pt0)] / speed;
    }
    double load  = 0.0;
    double dist_sum = 0.0;
    static vector<int> marca; static int carimbo = 0;
    if ((int)marca.size() < g_nR) marca.assign(g_nR, 0);
    carimbo++;
    for (int k = from_k; k < n; k++) {
        int ev = rt.events[k];
        int r  = req_of(ev);
        if (is_pickup(ev)) { if (marca[r] == carimbo) return false; marca[r] = carimbo; } else { if (marca[r] != carimbo) return false; marca[r] = -carimbo; }
        int pt = is_pickup(ev) ? g_reqs[r].pickup : g_reqs[r].delivery;
        double d     = g_dist[prev_dist_idx(k)][dist_idx_point(pt)];
        double tau   = (g_matriz ? g_time[prev_dist_idx(k)][dist_idx_point(pt)] : d) / speed;
        double t_arr = t_dep + tau;
        if (g_espera) { double lo_ev = is_pickup(ev) ? g_reqs[r].tw_lo_pk : g_reqs[r].tw_lo; if (t_arr < lo_ev) t_arr = lo_ev; }
        load += is_pickup(ev) ? g_reqs[r].qty : -g_reqs[r].qty;
        if (load < -1e-9 || load > cap + 1e-9) return false;
        if (tw_hard_infeasible(r, t_arr, is_pickup(ev))) return false;
        rt.arr_time[k] = t_arr;
        rt.cum_load[k] = load;
        dist_sum += d;
        t_dep = t_arr + g_service[pt];
    }
    rt.cost = dist_sum;
    double pen = 0.0;
    for (int k = 0; k < n; k++) {
        int ev2 = rt.events[k];
        pen += tw_penalty(req_of(ev2), rt.arr_time[k], is_pickup(ev2));
    }
    rt.penalty = pen;
    return true;
}
static bool recalc_route(Route& rt) {
    return recalc_from(rt, 0, g_vtypes[rt.vtype]);
}
static inline double route_total(const Route& rt) { return rt.cost + rt.penalty; }
static double solution_cost(const Solution& sol) {
    double c = 0.0;
    for (auto& rt : sol.routes) {
        c += route_total(rt);
        if (!rt.events.empty()) c += g_vcost[rt.vtype];
    }
    return c;
}
static inline double carga_max_intervalo(const vector<double>& cum_load, int l, int r) {
    if (l >= r) return -1e18;
    double m = cum_load[l];
    for (int i = l + 1; i < r; i++) m = max(m, cum_load[i]);
    return m;
}
static double best_insertion_cost(const Route& rt, int r, int& pos_pk, int& pos_dv) {
    int n = (int)rt.events.size();
    double best = 1e18;
    pos_pk = -1; pos_dv = -1;
    double capacidade = g_vtypes[rt.vtype];
    for (int ip = 0; ip <= n; ip++) {
        for (int id = ip+1; id <= n+1; id++) {
            int orig_r_id = id - 1;
            if (orig_r_id > ip && !rt.cum_load.empty()) {
                double carga_max = carga_max_intervalo(rt.cum_load, ip, orig_r_id) + g_reqs[r].qty;
                if (carga_max > capacidade + 1e-9) continue;
            }
            Route tmp = rt;
            tmp.events.insert(tmp.events.begin() + ip, pickup_event(r));
            tmp.events.insert(tmp.events.begin() + id, delivery_event(r));
            if (!recalc_route(tmp)) continue;
            double delta = route_total(tmp) - route_total(rt);
            if (delta < best) { best = delta; pos_pk = ip; pos_dv = id; }
        }
    }
    return best;
}
static Solution build_initial_solution() {
    Solution sol;
    sol.used.assign(g_nD, vector<int>(g_nT, 0));
    vector<int> unrouted;
    for (int r = 0; r < g_nR; r++) unrouted.push_back(r);
    sort(unrouted.begin(), unrouted.end(), [](int a, int b){ return g_reqs[a].qty > g_reqs[b].qty; });
    vector<bool> routed(g_nR, false);
    while (true) {
        int chosen = -1;
        for (int r : unrouted) if (!routed[r]) { chosen = r; break; }
        if (chosen == -1) break;
        double best_existing_delta = 1e18;
        int best_route = -1, best_ip = -1, best_id = -1;
        for (int ri = 0; ri < (int)sol.routes.size(); ri++) {
            int ip, id;
            double dc = best_insertion_cost(sol.routes[ri], chosen, ip, id);
            if (dc < best_existing_delta) {
                best_existing_delta = dc; best_route = ri; best_ip = ip; best_id = id;
            }
        }
        double best_new_cost = 1e18;
        int best_new_depot = -1, best_new_vtype = -1;
        double best_new_slack = 1e18;
        for (int d = 0; d < g_nD; d++) {
            for (int t = 0; t < g_nT; t++) {
                if (sol.used[d][t] >= g_depots[d].fleet[t]) continue;
                if (g_vtypes[t] < g_reqs[chosen].qty) continue;
                Route tmp; tmp.depot_id = d; tmp.vtype = t;
                tmp.events = {pickup_event(chosen), delivery_event(chosen)};
                if (!recalc_route(tmp)) continue;
                double c = route_total(tmp) + g_vcost[t];
                double slack = g_vtypes[t] - g_reqs[chosen].qty;
                if (c < best_new_cost - 1e-9 ||
                    (c < best_new_cost + 1e-9 && slack < best_new_slack - 1e-9)) {
                    best_new_cost  = min(best_new_cost, c);
                    best_new_slack = slack;
                    best_new_depot = d; best_new_vtype = t;
                }
            }
        }
        bool inserted = false;
        if (best_new_depot >= 0 && best_new_cost < best_existing_delta) {
            Route nr; nr.depot_id = best_new_depot; nr.vtype = best_new_vtype;
            nr.events = {pickup_event(chosen), delivery_event(chosen)};
            recalc_route(nr);
            sol.used[best_new_depot][best_new_vtype]++;
            sol.routes.push_back(nr);
            routed[chosen] = true; inserted = true;
        } else if (best_route >= 0) {
            Route& rt = sol.routes[best_route];
            rt.events.insert(rt.events.begin() + best_ip, pickup_event(chosen));
            rt.events.insert(rt.events.begin() + best_id, delivery_event(chosen));
            recalc_route(rt);
            routed[chosen] = true; inserted = true;
        } else if (best_new_depot >= 0) {
            Route nr; nr.depot_id = best_new_depot; nr.vtype = best_new_vtype;
            nr.events = {pickup_event(chosen), delivery_event(chosen)};
            recalc_route(nr);
            sol.used[best_new_depot][best_new_vtype]++;
            sol.routes.push_back(nr);
            routed[chosen] = true; inserted = true;
        }
        if (!inserted) {
            fprintf(stderr, "AVISO: req %d nao pode ser roteada\n", chosen);
            routed[chosen] = true;
        }
    }
    sol.total_cost = solution_cost(sol);
    return sol;
}
static bool remove_request(Route& rt, int r) {
    auto& ev = rt.events;
    ev.erase(remove_if(ev.begin(), ev.end(), [&](int e){ return req_of(e) == r; }), ev.end());
    if (ev.empty()) { rt.cost = 0; rt.penalty = 0; rt.arr_time.clear(); rt.cum_load.clear(); return true; }
    return recalc_route(rt);
}
static bool insert_request(Route& rt, int r, int ip, int id) {
    rt.events.insert(rt.events.begin() + ip, pickup_event(r));
    rt.events.insert(rt.events.begin() + id, delivery_event(r));
    return recalc_route(rt);
}
static double best_insertion_delta(const Route& rt, int r, int& pos_pk, int& pos_dv, bool use_delta = true) {
    int n = (int)rt.events.size();
    double best = 1e18;
    pos_pk = -1; pos_dv = -1;
    if (use_delta) {
        bool has_nb = false;
        int pk_pt = g_reqs[r].pickup, dv_pt = g_reqs[r].delivery;
        for (int ev : rt.events) {
            int rr = req_of(ev);
            int pt = is_pickup(ev) ? g_reqs[rr].pickup : g_reqs[rr].delivery;
            if (is_delta_nb(pk_pt, pt) || is_delta_nb(dv_pt, pt)) { has_nb = true; break; }
        }
        if (!has_nb) return 1e18;
    }
    for (int ip = 0; ip <= n; ip++) {
        for (int id = ip+1; id <= n+1; id++) {
            int orig_r_id = id - 1;
            if (orig_r_id > ip && !rt.cum_load.empty()) {
                double capacidade = g_vtypes[rt.vtype];
                double carga_max = carga_max_intervalo(rt.cum_load, ip, orig_r_id) + g_reqs[r].qty;
                if (carga_max > capacidade + 1e-9) continue;
            }
            Route tmp = rt;
            tmp.events.insert(tmp.events.begin() + ip, pickup_event(r));
            tmp.events.insert(tmp.events.begin() + id, delivery_event(r));
            if (!recalc_route(tmp)) continue;
            double delta = route_total(tmp) - route_total(rt);
            if (delta < best) { best = delta; pos_pk = ip; pos_dv = id; }
        }
    }
    return best;
}
static set<int> reqs_in_route(const Route& rt) {
    set<int> s;
    for (int ev : rt.events) s.insert(req_of(ev));
    return s;
}
static inline bool intra_swap_breaks_precedence(const Route& rt, int i, int j, const vector<int>& pk_pos, const vector<int>& dv_pos) {
    int ev_i = rt.events[i], ev_j = rt.events[j];
    int ra = req_of(ev_i), rb = req_of(ev_j);
    if (ra == rb) return true;
    if (is_pickup(ev_i))  { if (dv_pos[ra] <= j) return true; }
    else                  { if (pk_pos[ra] >= j) return true; }
    if (is_pickup(ev_j))  { if (dv_pos[rb] <= i) return true; }
    else                  { if (pk_pos[rb] >= i) return true; }
    return false;
}
static bool op_intra_swap(Route& rt) {
    bool improved = false;
    int n = (int)rt.events.size();
    vector<int> pk_pos(g_nR, -1), dv_pos(g_nR, -1);
    for (int k = 0; k < n; k++) {
        int ev = rt.events[k], r = req_of(ev);
        if (is_pickup(ev)) pk_pos[r] = k; else dv_pos[r] = k;
    }
    for (int i = 0; i < n-1; i++) {
        if (tempo_esgotado()) return improved;
        for (int j = i+1; j < n; j++) {
            if (intra_swap_breaks_precedence(rt, i, j, pk_pos, dv_pos)) continue;
            Route tmp = rt;
            swap(tmp.events[i], tmp.events[j]);
            if (!recalc_route(tmp)) continue;
            if (route_total(tmp) < route_total(rt) - 1e-9) {
                rt = tmp; improved = true;
                for (int k = 0; k < n; k++) {
                    int ev = rt.events[k], r = req_of(ev);
                    if (is_pickup(ev)) pk_pos[r] = k; else dv_pos[r] = k;
                }
            }
        }
    }
    return improved;
}
static bool op_intra_shift(Route& rt) {
    bool improved = false;
    int n = (int)rt.events.size();
    for (int i = 0; i < n; i++) {
        if (tempo_esgotado()) return improved;
        for (int j = 0; j < n; j++) {
            if (i == j) continue;
            Route tmp = rt;
            int ev = tmp.events[i];
            tmp.events.erase(tmp.events.begin() + i);
            int ins_pos = (j > i) ? j-1 : j;
            tmp.events.insert(tmp.events.begin() + ins_pos, ev);
            if (!recalc_route(tmp)) continue;
            if (route_total(tmp) < route_total(rt) - 1e-9) { rt = tmp; improved = true; }
        }
    }
    return improved;
}
static bool op_nenbhp(Route& rt) {
    int n = (int)rt.events.size();
    if (n <= 1) return false;
    if (tempo_esgotado()) return false;
    set<int> inserted_pickups;
    vector<int> new_order;
    new_order.reserve(n);
    vector<bool> used(n, false);
    int cur_idx = dist_idx_depot(rt.depot_id);
    for (int step = 0; step < n; step++) {
        double best_d = 1e18; int best_k = -1;
        for (int k = 0; k < n; k++) {
            if (used[k]) continue;
            int ev = rt.events[k], r = req_of(ev);
            if (!is_pickup(ev) && inserted_pickups.find(r) == inserted_pickups.end()) continue;
            int pt = is_pickup(ev) ? g_reqs[r].pickup : g_reqs[r].delivery;
            double d = g_dist[cur_idx][dist_idx_point(pt)];
            if (d < best_d) { best_d = d; best_k = k; }
        }
        if (best_k == -1) for (int k = 0; k < n; k++) if (!used[k]) { best_k = k; break; }
        int ev = rt.events[best_k], r = req_of(ev);
        if (is_pickup(ev)) inserted_pickups.insert(r);
        new_order.push_back(ev);
        used[best_k] = true;
        int pt = is_pickup(ev) ? g_reqs[r].pickup : g_reqs[r].delivery;
        cur_idx = dist_idx_point(pt);
    }
    Route tmp = rt; tmp.events = new_order;
    if (!recalc_route(tmp)) return false;
    if (route_total(tmp) < route_total(rt) - 1e-9) { rt = tmp; return true; }
    return false;
}
static vector<int> safe_cut_points(const Route& rt) {
    int n = (int)rt.events.size();
    vector<int> cuts;
    cuts.push_back(0);
    int open_count = 0;
    for (int k = 0; k < n; k++) {
        open_count += is_pickup(rt.events[k]) ? 1 : -1;
        if (open_count == 0) cuts.push_back(k + 1);
    }
    return cuts;
}
static bool op_3opt(Route& rt) {
    int n = (int)rt.events.size();
    if (n < 2) return false;
    bool improved = false;
    bool any_improved = true;
    while (any_improved) {
        any_improved = false;
        vector<int> cuts = safe_cut_points(rt);
        int nc = (int)cuts.size();
        if (nc < 4) break;
        for (int a = 0; a < nc - 2 && !any_improved; a++) {
            if (tempo_esgotado()) return improved;
            int p1 = cuts[a];
            for (int b = a + 1; b < nc - 1 && !any_improved; b++) {
                int p2 = cuts[b];
                for (int c2 = b + 1; c2 < nc && !any_improved; c2++) {
                    int p3 = cuts[c2];
                    vector<int> G1(rt.events.begin(), rt.events.begin() + p1);
                    vector<int> G2(rt.events.begin() + p1, rt.events.begin() + p2);
                    vector<int> G3(rt.events.begin() + p2, rt.events.begin() + p3);
                    vector<int> G4(rt.events.begin() + p3, rt.events.end());
                    Route tmp = rt;
                    tmp.events.clear();
                    tmp.events.reserve(n);
                    tmp.events.insert(tmp.events.end(), G1.begin(), G1.end());
                    tmp.events.insert(tmp.events.end(), G3.begin(), G3.end());
                    tmp.events.insert(tmp.events.end(), G2.begin(), G2.end());
                    tmp.events.insert(tmp.events.end(), G4.begin(), G4.end());
                    if (!recalc_route(tmp)) continue;
                    if (route_total(tmp) < route_total(rt) - 1e-9) {
                        rt = tmp; improved = true; any_improved = true;
                    }
                }
            }
        }
    }
    return improved;
}
static bool op_crossover(Solution& sol) {
    bool improved = false;
    int nR = (int)sol.routes.size();
    for (int ri = 0; ri < nR-1; ri++) {
        if (tempo_esgotado()) return improved;
        for (int rj = ri+1; rj < nR; rj++) {
            Route& A = sol.routes[ri]; Route& B = sol.routes[rj];
            vector<int> cutsA = safe_cut_points(A);
            vector<int> cutsB = safe_cut_points(B);
            bool pair_changed = false;
            for (size_t ai = 0; ai < cutsA.size() && !pair_changed; ai++) {
                int ia = cutsA[ai];
                for (size_t bi = 0; bi < cutsB.size() && !pair_changed; bi++) {
                    int ib = cutsB[bi];
                    Route newA = A, newB = B;
                    newA.events.resize(ia);
                    for (int k = ib; k < (int)B.events.size(); k++) newA.events.push_back(B.events[k]);
                    newB.events.resize(ib);
                    for (int k = ia; k < (int)A.events.size(); k++) newB.events.push_back(A.events[k]);
                    if (newA.events.empty() || newB.events.empty()) continue;
                    if (!recalc_route(newA) || !recalc_route(newB)) continue;
                    double old_c = route_total(A) + route_total(B);
                    double new_c = route_total(newA) + route_total(newB);
                    if (new_c < old_c - 1e-9) {
                        A = newA; B = newB;
                        sol.total_cost += new_c - old_c;
                        improved = true; pair_changed = true;
                    }
                }
            }
        }
    }
    return improved;
}
static bool op_insertion(Solution& sol, bool update_freq = true) {
    bool improved = false;
    int nRoutes = (int)sol.routes.size();
    for (int ri = 0; ri < nRoutes; ri++) {
        if (tempo_esgotado()) return improved;
        auto reqs = reqs_in_route(sol.routes[ri]);
        for (int r : reqs) {
            Route src_backup = sol.routes[ri];
            double old_src_cost = route_total(src_backup);
            Route src_after_remove = src_backup;
            if (!remove_request(src_after_remove, r)) continue;
            double delta_src = route_total(src_after_remove) - old_src_cost;
            double best_delta = 0.0;
            int best_rj = -1, best_ip = -1, best_id = -1;
            for (int rj = 0; rj < nRoutes; rj++) {
                if (rj == ri) continue;
                int ip, id;
                double dc = best_insertion_delta(sol.routes[rj], r, ip, id, true);
                if (dc + delta_src < best_delta) {
                    best_delta = dc + delta_src; best_rj = rj; best_ip = ip; best_id = id;
                }
            }
            double best_new_delta = best_delta;
            int best_new_depot = -1, best_new_vtype = -1;
            double best_new_slack = 1e18;
            for (int d = 0; d < g_nD; d++) {
                for (int t = 0; t < g_nT; t++) {
                    if (sol.used[d][t] >= g_depots[d].fleet[t]) continue;
                    if (g_vtypes[t] < g_reqs[r].qty) continue;
                    Route nr; nr.depot_id = d; nr.vtype = t;
                    nr.events = {pickup_event(r), delivery_event(r)};
                    if (!recalc_route(nr)) continue;
                    double dc = route_total(nr) + delta_src + g_vcost[t];
                    double slack = g_vtypes[t] - g_reqs[r].qty;
                    if (dc < best_new_delta - 1e-9 ||
                        (dc < best_new_delta + 1e-9 && slack < best_new_slack - 1e-9)) {
                        best_new_delta = min(best_new_delta, dc);
                        best_new_slack = slack;
                        best_new_depot = d; best_new_vtype = t;
                    }
                }
            }
            bool moved = false;
            if (best_new_depot >= 0 && best_new_delta < best_delta) {
                sol.routes[ri] = src_after_remove;
                Route nr; nr.depot_id = best_new_depot; nr.vtype = best_new_vtype;
                nr.events = {pickup_event(r), delivery_event(r)};
                recalc_route(nr);
                sol.used[best_new_depot][best_new_vtype]++;
                sol.routes.push_back(nr); nRoutes++;
                sol.total_cost += best_new_delta;
                if (update_freq) g_FREQ[r]++;
                improved = true; moved = true;
            } else if (best_rj >= 0) {
                Route dst_try = sol.routes[best_rj];
                if (!insert_request(dst_try, r, best_ip, best_id)) continue;
                sol.routes[ri] = src_after_remove;
                sol.routes[best_rj] = dst_try;
                sol.total_cost += best_delta;
                if (update_freq) g_FREQ[r]++;
                improved = true; moved = true;
            }
            if (moved) {
                if (sol.routes[ri].events.empty()) {
                    sol.used[sol.routes[ri].depot_id][sol.routes[ri].vtype]--;
                    sol.routes.erase(sol.routes.begin() + ri);
                    ri--; nRoutes--;
                }
                break;
            }
        }
    }
    return improved;
}
static bool op_shift_perturb(Solution& sol) {
    int nRoutes = (int)sol.routes.size();
    vector<int> ord(g_nR); iota(ord.begin(), ord.end(), 0);
    sort(ord.begin(), ord.end(), [](int a, int b){ return g_FREQ[a] > g_FREQ[b]; });
    int moves = 0;
    for (int ri = 0; ri < nRoutes; ri++) {
        if (tempo_esgotado()) return moves > 0;
        bool route_removed = false;
        Route& src = sol.routes[ri];
        auto reqs_set = reqs_in_route(src);
        for (int r : ord) {
            if (reqs_set.find(r) == reqs_set.end()) continue;
            if (moves >= ALPHA) break;
            Route src_bk = src;
            double old_src = route_total(src);
            if (!remove_request(src, r)) { src = src_bk; continue; }
            double delta_src = route_total(src) - old_src;
            double best_delta = 1e18;
            int best_rj = -1, best_ip = -1, best_id = -1;
            for (int rj = 0; rj < nRoutes; rj++) {
                if (rj == ri) continue;
                int ip, id;
                double dc = best_insertion_delta(sol.routes[rj], r, ip, id, false);
                if (dc + delta_src < best_delta) {
                    best_delta = dc + delta_src; best_rj = rj; best_ip = ip; best_id = id;
                }
            }
            if (best_rj >= 0 && best_delta < 1e17) {
                Route dst_bk = sol.routes[best_rj];
                if (!insert_request(sol.routes[best_rj], r, best_ip, best_id)) {
                    sol.routes[best_rj] = dst_bk; src = src_bk; continue;
                }
                sol.total_cost += best_delta;
                g_FREQ[r]++; moves++; reqs_set.erase(r);
                if (src.events.empty()) {
                    sol.used[src.depot_id][src.vtype]--;
                    sol.routes.erase(sol.routes.begin() + ri);
                    nRoutes--; route_removed = true; break;
                }
            } else {
                src = src_bk;
            }
        }
        if (route_removed) ri--;
    }
    return moves > 0;
}
static bool op_swap(Solution& sol, bool update_freq = true) {
    bool improved = false;
    int nRoutes = (int)sol.routes.size();
    int cycles = 0;
    while (cycles < SWAP_CYCLES) {
        if (tempo_esgotado()) return improved;
        bool any = false;
        for (int ri = 0; ri < nRoutes && !any; ri++) {
            auto reqs_i = reqs_in_route(sol.routes[ri]);
            for (int rj = ri+1; rj < nRoutes && !any; rj++) {
                auto reqs_j = reqs_in_route(sol.routes[rj]);
                if (reqs_i.size() <= 1 && reqs_j.size() <= 1) continue;
                bool has_nb = false;
                for (int ra : reqs_i) {
                    for (int rb : reqs_j) {
                        if (is_delta_nb(g_reqs[ra].pickup, g_reqs[rb].pickup) || is_delta_nb(g_reqs[ra].pickup, g_reqs[rb].delivery) || is_delta_nb(g_reqs[ra].delivery, g_reqs[rb].pickup) || is_delta_nb(g_reqs[ra].delivery, g_reqs[rb].delivery)) {
                            has_nb = true; break;
                        }
                    }
                    if (has_nb) break;
                }
                if (!has_nb) continue;
                for (int ra : reqs_i) {
                    for (int rb : reqs_j) {
                        Route A = sol.routes[ri], B = sol.routes[rj];
                        double old_c = route_total(A) + route_total(B);
                        if (!remove_request(A, ra) || !remove_request(B, rb)) continue;
                        int ip, id;
                        double dc_a = best_insertion_delta(A, rb, ip, id, false);
                        if (dc_a >= 1e17 || !insert_request(A, rb, ip, id)) continue;
                        double dc_b = best_insertion_delta(B, ra, ip, id, false);
                        if (dc_b >= 1e17 || !insert_request(B, ra, ip, id)) continue;
                        double new_c = route_total(A) + route_total(B);
                        if (new_c < old_c - 1e-9) {
                            sol.routes[ri] = A; sol.routes[rj] = B;
                            sol.total_cost += new_c - old_c;
                            if (update_freq) { g_FREQ[ra]++; g_FREQ[rb]++; }
                            improved = true; any = true;
                        }
                    }
                    if (any) break;
                }
            }
        }
        if (!any) break;
        cycles++;
    }
    return improved;
}
static bool op_interchange(Solution& sol) {
    bool improved = false;
    int nRoutes = (int)sol.routes.size();
    for (int ri = 0; ri < nRoutes; ri++) {
        if (tempo_esgotado()) return improved;
        for (int rj = ri+1; rj < nRoutes; rj++) {
            Route& A = sol.routes[ri]; Route& B = sol.routes[rj];
            int na = (int)A.events.size();
            for (int i = 0; i < na-1 && !improved; i++) {
                int rA1 = req_of(A.events[i]);
                int ptA1 = is_pickup(A.events[i]) ? g_reqs[rA1].pickup : g_reqs[rA1].delivery;
                bool nb_ok = false;
                for (int ev : B.events) {
                    int rB = req_of(ev);
                    int ptB = is_pickup(ev) ? g_reqs[rB].pickup : g_reqs[rB].delivery;
                    if (is_delta_nb(ptA1, ptB)) { nb_ok = true; break; }
                }
                if (!nb_ok) continue;
                Route Atmp = A, Btmp = B;
                int ev1 = Atmp.events[i], ev2 = Atmp.events[i+1];
                int r1 = req_of(ev1), r2 = req_of(ev2);
                Atmp.events.erase(Atmp.events.begin() + i, Atmp.events.begin() + i + 2);
                auto count_in = [&](const Route& rt, int r) {
                    int c = 0; for (int ev : rt.events) if (req_of(ev) == r) c++; return c;
                };
                if (count_in(Atmp, r1) > 0 || count_in(Atmp, r2) > 0) continue;
                if (!recalc_route(Atmp)) continue;
                double best_d = 1e18; int bpos = -1;
                for (int pos = 0; pos <= (int)Btmp.events.size()-1; pos++) {
                    Route Btry = Btmp;
                    Btry.events.insert(Btry.events.begin() + pos, ev2);
                    Btry.events.insert(Btry.events.begin() + pos, ev1);
                    if (!recalc_route(Btry)) continue;
                    double dc = route_total(Btry) - route_total(Btmp);
                    if (dc < best_d) { best_d = dc; bpos = pos; }
                }
                if (bpos < 0) continue;
                Route Btry = Btmp;
                Btry.events.insert(Btry.events.begin() + bpos, ev2);
                Btry.events.insert(Btry.events.begin() + bpos, ev1);
                if (!recalc_route(Btry)) continue;
                double old_c = route_total(A) + route_total(B);
                double new_c = route_total(Atmp) + route_total(Btry);
                if (new_c < old_c - 1e-9) {
                    A = Atmp; B = Btry;
                    sol.total_cost += new_c - old_c;
                    improved = true;
                }
            }
        }
    }
    return improved;
}
static bool op_swap_perturb(Solution& sol) {
    vector<int> ord(g_nR); iota(ord.begin(), ord.end(), 0);
    sort(ord.begin(), ord.end(), [](int a, int b){ return g_FREQ[a] > g_FREQ[b]; });
    int moves = 0; set<int> moved;
    int nRoutes = (int)sol.routes.size();
    for (int r1 : ord) {
        if (tempo_esgotado()) return moves > 0;
        if (moves >= BETA || moved.count(r1)) continue;
        int ri = -1;
        for (int i = 0; i < nRoutes; i++) {
            for (int ev : sol.routes[i].events) if (req_of(ev) == r1) { ri = i; break; }
            if (ri >= 0) break;
        }
        if (ri < 0) continue;
        double best_delta = 1e18; int best_rj = -1, best_r2 = -1;
        for (int rj = 0; rj < nRoutes; rj++) {
            if (rj == ri) continue;
            for (int ev : sol.routes[rj].events) {
                int r2 = req_of(ev);
                if (moved.count(r2)) continue;
                Route A = sol.routes[ri], B = sol.routes[rj];
                double old_c = route_total(A) + route_total(B);
                if (!remove_request(A, r1) || !remove_request(B, r2)) continue;
                int ip, id;
                double dc_a = best_insertion_delta(A, r2, ip, id, false);
                if (dc_a >= 1e17 || !insert_request(A, r2, ip, id)) continue;
                double dc_b = best_insertion_delta(B, r1, ip, id, false);
                if (dc_b >= 1e17 || !insert_request(B, r1, ip, id)) continue;
                double delta = route_total(A) + route_total(B) - old_c;
                if (delta < best_delta) { best_delta = delta; best_rj = rj; best_r2 = r2; }
            }
        }
        if (best_rj >= 0 && best_delta < 1e17) {
            Route A = sol.routes[ri], B = sol.routes[best_rj];
            remove_request(A, r1); remove_request(B, best_r2);
            int ip, id;
            best_insertion_delta(A, best_r2, ip, id, false); insert_request(A, best_r2, ip, id);
            best_insertion_delta(B, r1, ip, id, false); insert_request(B, r1, ip, id);
            sol.total_cost += best_delta;
            sol.routes[ri] = A; sol.routes[best_rj] = B;
            g_FREQ[r1]++; g_FREQ[best_r2]++;
            moved.insert(r1); moved.insert(best_r2); moves++;
        }
    }
    return moves > 0;
}
static bool op_filling(Solution& sol, int variant) {
    int nRoutes = (int)sol.routes.size();
    if (nRoutes < 2) return false;
    int theta = max(1, g_nR / 20);
    int dest_ri = 0, min_val = INT_MAX;
    for (int i = 0; i < nRoutes; i++) {
        int val;
        if (variant == 3) {
            double load = 0;
            for (int ev : sol.routes[i].events)
                if (is_pickup(ev)) load += g_reqs[req_of(ev)].qty;
            val = (int)load;
        } else {
            val = (int)reqs_in_route(sol.routes[i]).size();
        }
        if (val < min_val) { min_val = val; dest_ri = i; }
    }
    vector<int> candidates;
    for (int i = 0; i < nRoutes; i++) {
        if (i == dest_ri) continue;
        for (int ev : sol.routes[i].events)
            if (is_pickup(ev)) candidates.push_back(req_of(ev));
    }
    sort(candidates.begin(), candidates.end());
    candidates.erase(unique(candidates.begin(), candidates.end()), candidates.end());
    if (variant == 1 || variant == 3)
        sort(candidates.begin(), candidates.end(), [](int a, int b){ return g_FREQ[a] > g_FREQ[b]; });
    else
        sort(candidates.begin(), candidates.end(), [](int a, int b){ return g_FREQ_FILL[a] < g_FREQ_FILL[b]; });
    int moves = 0, limit = (variant == 2) ? INT_MAX : theta;
    bool any = false;
    for (int r : candidates) {
        if (tempo_esgotado()) return any;
        if (moves >= limit) break;
        int src_ri = -1;
        for (int i = 0; i < nRoutes; i++) {
            if (i == dest_ri) continue;
            for (int ev : sol.routes[i].events) if (req_of(ev) == r) { src_ri = i; break; }
            if (src_ri >= 0) break;
        }
        if (src_ri < 0) continue;
        Route src_bk = sol.routes[src_ri], dst_bk = sol.routes[dest_ri];
        double old_c = route_total(src_bk) + route_total(dst_bk);
        if (!remove_request(sol.routes[src_ri], r)) { sol.routes[src_ri] = src_bk; continue; }
        int ip, id;
        double dc = best_insertion_delta(sol.routes[dest_ri], r, ip, id, false);
        if (dc >= 1e17) { sol.routes[src_ri] = src_bk; continue; }
        if (!insert_request(sol.routes[dest_ri], r, ip, id)) {
            sol.routes[src_ri] = src_bk; sol.routes[dest_ri] = dst_bk; continue;
        }
        double new_c = route_total(sol.routes[src_ri]) + route_total(sol.routes[dest_ri]);
        sol.total_cost += new_c - old_c;
        if (variant == 2) g_FREQ_FILL[r]++; else g_FREQ[r]++;
        moves++; any = true;
        if (sol.routes[src_ri].events.empty()) {
            sol.used[sol.routes[src_ri].depot_id][sol.routes[src_ri].vtype]--;
            sol.routes.erase(sol.routes.begin() + src_ri);
            nRoutes--;
            if (src_ri < dest_ri) dest_ri--;
        }
    }
    return any;
}
static void local_search(Solution& sol, Solution& sb, int iter = -1) {
    bool stop = false;
    while (!stop) {
        if (tempo_esgotado()) return;
        double cost_before = sol.total_cost;
        op_interchange(sol);
        op_crossover(sol);
        bool inner_improved = true;
        while (inner_improved) {
            if (tempo_esgotado()) return;
            double c0 = sol.total_cost;
            op_insertion(sol, true);
            for (auto& rt : sol.routes) {
                if (tempo_esgotado()) { sol.total_cost = solution_cost(sol); return; }
                op_intra_shift(rt);
            }
            sol.total_cost = solution_cost(sol);
            for (auto& rt : sol.routes) {
                if (tempo_esgotado()) { sol.total_cost = solution_cost(sol); return; }
                op_intra_swap(rt);
            }
            sol.total_cost = solution_cost(sol);
            inner_improved = (sol.total_cost < c0 - 1e-9);
        }
        op_swap(sol, true);
        for (auto& rt : sol.routes) {
            if (tempo_esgotado()) { sol.total_cost = solution_cost(sol); return; }
            op_nenbhp(rt);
        }
        sol.total_cost = solution_cost(sol);
        if (sol.total_cost < sb.total_cost - 1e-9) {
            sb = sol;
            if (tempo_esgotado()) return;
            int delta1 = g_delta_cur;
            set_delta(g_nP / 2);
            op_crossover(sol); op_swap(sol, true); op_interchange(sol);
            bool inner2 = true;
            while (inner2) {
                if (tempo_esgotado()) { set_delta(delta1); return; }
                double c0 = sol.total_cost;
                op_insertion(sol, true);
                for (auto& rt : sol.routes) {
                    if (tempo_esgotado()) { sol.total_cost = solution_cost(sol); set_delta(delta1); return; }
                    op_intra_shift(rt);
                }
                sol.total_cost = solution_cost(sol);
                for (auto& rt : sol.routes) {
                    if (tempo_esgotado()) { sol.total_cost = solution_cost(sol); set_delta(delta1); return; }
                    op_intra_swap(rt);
                }
                sol.total_cost = solution_cost(sol);
                inner2 = (sol.total_cost < c0 - 1e-9);
            }
            for (auto& rt : sol.routes) {
                if (tempo_esgotado()) { sol.total_cost = solution_cost(sol); set_delta(delta1); return; }
                op_3opt(rt);
            }
            sol.total_cost = solution_cost(sol);
            set_delta(delta1);
            if (sol.total_cost < sb.total_cost - 1e-9) {
                sb = sol;
            }
        }
        stop = (sol.total_cost >= cost_before - 1e-9);
    }
}
static vector<Solution> g_elite;
static void update_elite(const Solution& sol) {
    for (auto& e : g_elite)
        if (fabs(e.total_cost - sol.total_cost) < 1e-9) return;
    g_elite.push_back(sol);
    sort(g_elite.begin(), g_elite.end(),
         [](const Solution& a, const Solution& b){ return a.total_cost < b.total_cost; });
    if ((int)g_elite.size() > E_MAX) g_elite.pop_back();
}
static Solution mbilsa(const Solution& init) {
    Solution s = init, sb = init;
    g_FREQ.assign(g_nR, 0);
    g_FREQ_FILL.assign(g_nR, 0);
    g_elite.clear();
    set_delta(DELTA_INIT);
    int phase = 1;
    while (phase <= P_PHASES) {
        double t_inicio_fase = elapsed_s();
        double t_fim_fase    = t_inicio_fase + g_t_fase;
        int k = 1, elite_idx = 0;
        while (elapsed_s() < t_fim_fase && !tempo_esgotado()) {
            local_search(s, sb, k);
            if (tempo_esgotado()) break;
            if (k % K_RESTART == 0) {
                int new_delta = g_delta_cur + 5;
                if (new_delta > 50) new_delta = 13;
                set_delta(new_delta);
                if (!g_elite.empty()) { s = g_elite[elite_idx % (int)g_elite.size()]; elite_idx++; }
                else s = sb;
                if (k % 3 <= 1) {
                    bool moved = op_filling(s, 1);
                    if (!moved && (phase == 4 || phase == 5)) op_filling(s, 3);
                } else {
                    bool moved = op_filling(s, 2);
                    if (!moved && (phase == 4 || phase == 5)) op_filling(s, 3);
                }
                s.total_cost = solution_cost(s);
                k++; continue;
            }
            update_elite(s);
            if (s.total_cost < sb.total_cost - 1e-9) {
                sb = s;
                k = 1; continue;
            }
            if (phase % 2 == 1) op_shift_perturb(s); else op_swap_perturb(s);
            s.total_cost = solution_cost(s);
            k++;
        }
        if (tempo_esgotado()) break;
        s = sb; phase++;
        set_delta(DELTA_INIT);
        g_elite.clear();
        g_FREQ.assign(g_nR, 0);
        g_FREQ_FILL.assign(g_nR, 0);
    }
    return sb;
}
static void carregar_instancia(const string& caminho) {
    ifstream f(caminho);
    if (!f.is_open()) {
        fprintf(stderr, "Erro: nao foi possivel abrir '%s'\n", caminho.c_str());
        exit(1);
    }
    json j;
    f >> j;
    g_points.clear();
    for (auto& p : j["points"])
        g_points.push_back({ p[0].get<double>(), p[1].get<double>() });
    g_nP = (int)g_points.size();
    g_service.assign(g_nP, 0.0);
    if (j.contains("service_times")) {
        auto& js = j["service_times"];
        for (int i = 0; i < g_nP && i < (int)js.size(); i++)
            g_service[i] = js[i].get<double>();
    }
    g_vtypes.clear();
    for (auto& v : j["vehicle_types"])
        g_vtypes.push_back(v.get<int>());
    g_nT = (int)g_vtypes.size();
    g_vspeeds.assign(g_nT, 1.0);
    if (j.contains("vehicle_speeds")) {
        auto& jv = j["vehicle_speeds"];
        for (int t = 0; t < g_nT && t < (int)jv.size(); t++)
            g_vspeeds[t] = jv[t].get<double>();
    }
    g_vcost.assign(g_nT, 0.0);
    if (j.contains("vehicle_costs")) {
        auto& jc = j["vehicle_costs"];
        for (int t = 0; t < g_nT && t < (int)jc.size(); t++)
            g_vcost[t] = jc[t].get<double>();
    }
    auto& jd = j["depots"];
    g_depots.resize(jd.size());
    for (int d = 0; d < (int)jd.size(); d++) {
        g_depots[d].x = jd[d]["x"].get<double>(); g_depots[d].y = jd[d]["y"].get<double>();
        g_depots[d].fleet.resize(g_nT);
        for (int t = 0; t < g_nT; t++) g_depots[d].fleet[t] = jd[d]["fleet"][t].get<int>();
    }
    g_nD = (int)g_depots.size();
    auto& jr = j["requests"];
    g_reqs.resize(jr.size());
    for (int i = 0; i < (int)jr.size(); i++) {
        g_reqs[i].qty = jr[i]["qty"].get<double>();
        g_reqs[i].pickup = jr[i]["pickup"].get<int>() - 1;
        g_reqs[i].delivery = jr[i]["delivery"].get<int>() - 1;
        g_reqs[i].tw_lo = jr[i]["tw_lo"].get<double>(); g_reqs[i].tw_hi = jr[i]["tw_hi"].get<double>();
        g_reqs[i].tol_lo = jr[i]["tol_lo"].get<double>(); g_reqs[i].tol_hi = jr[i]["tol_hi"].get<double>();
        g_reqs[i].tw_lo_pk = jr[i]["tw_lo_pk"].get<double>(); g_reqs[i].tw_hi_pk = jr[i]["tw_hi_pk"].get<double>();
        g_reqs[i].tol_lo_pk = jr[i]["tol_lo_pk"].get<double>(); g_reqs[i].tol_hi_pk = jr[i]["tol_hi_pk"].get<double>();
        g_reqs[i].pen_early    = jr[i].value("pen_early", 1.0);
        g_reqs[i].pen_late     = jr[i].value("pen_late", 1.0);
        g_reqs[i].pen_early_pk = jr[i].value("pen_early_pk", 1.0);
        g_reqs[i].pen_late_pk  = jr[i].value("pen_late_pk", 1.0);
    }
    g_nR = (int)g_reqs.size();
    g_espera = j.value("allow_wait", false);
    if (j.contains("distance_matrix") && j.contains("time_matrix")) {
        g_jm = j["distance_matrix"]; g_jt = j["time_matrix"];
        if ((int)g_jm.size() != g_nP + g_nD) { fprintf(stderr, "Erro: matrizes devem ter %d linhas\n", g_nP + g_nD); exit(1); }
        g_matriz = true;
    }
}
static void print_solution(const Solution& sol, const string& label) {
    printf("=== %s ===\n", label.c_str());
    printf("Custo total: %.4f\n", sol.total_cost);
    { int at = 0; for (auto& rt : sol.routes) for (int ev : rt.events) if (is_pickup(ev)) at++; printf("Requisicoes atendidas: %d de %d\n", at, g_nR); }
    for (int i = 0; i < (int)sol.routes.size(); i++) {
        const Route& rt = sol.routes[i];
        printf("  Rota %d [deposito %d, tipo %d (cap=%d)]: ",
               i, rt.depot_id, rt.vtype, g_vtypes[rt.vtype]);
        for (int ev : rt.events) {
            if (is_pickup(ev)) printf("+%d ", req_of(ev));
            else               printf("-%d ", req_of(ev));
        }
        printf("  (dist=%.3f pen=%.3f)\n", rt.cost, rt.penalty);
    }
    printf("\n");
}
int main(int argc, char* argv[]) {
    const string instancia = (argc > 1) ? argv[1] : "caso_tipico.json";
    carregar_instancia(instancia);
    T_TOTAL = (argc > 2 && argv[2][0] != '-') ? atof(argv[2]) : 2.4 * g_nR;
    escalonar_parametros();
    precompute_distances();
    precompute_delta(DELTA_INIT);
    g_delta_cache[DELTA_INIT] = g_delta_nb;
    g_t0 = high_resolution_clock::now();
    g_t_fim_total = T_TOTAL;
    Solution sol_init = build_initial_solution();
    print_solution(sol_init, "Solucao inicial");
    Solution sol_final = mbilsa(sol_init);
    auto t1 = high_resolution_clock::now();
    double ms = duration_cast<microseconds>(t1 - g_t0).count() / 1000.0;
    print_solution(sol_final, "Solucao final");
    printf("Tempo de execucao: %.2f ms\n", ms);
    return 0;
}