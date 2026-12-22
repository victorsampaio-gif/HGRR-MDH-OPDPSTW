import json
import math
import os
import random
import subprocess
import tempfile

# ============================================================
# CONFIGURACAO -- EDITE AQUI
# ============================================================
PASTA_SAIDA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "instancias")

# Caminho para o executavel do solver (deixe "" para verificacao rapida apenas)
SOLVER_PATH = ""

MAX_TENTATIVAS = 20000

# ============================================================
# PARAMETROS FIXADOS (identicos ao gerador original)
# ============================================================
NV        = 4
CAP_MIN   = 16
CAP_MAX   = 60
FROTA_MIN = 1
FROTA_MAX = 8
QTY_MIN   = 1
QTY_MAX   = 8
X_MIN, X_MAX = -50, 50
Y_MIN, Y_MAX = -50, 50
DECIMAIS   = 2

S_MIN, S_MAX = 0.5, 3.0
COST_MIN, COST_MAX = 50.0, 300.0
PEN_MIN, PEN_MAX = 0.5, 2.5
VELOCIDADE_MIN, VELOCIDADE_MAX = 0.6, 1.4
PROPORCAO_PK_MIN = 0.4
PROPORCAO_PK_MAX = 0.6
FATOR_FOLGA_FROTA = 3.0

# ------------------------------------------------------------
# Parametros de clusterizacao espacial, seguindo o esquema de
# Uchoa et al. (2017): um numero PEQUENO de sementes (independente
# do tamanho da instancia) atrai os pontos via uma distribuicao que
# decai com a distancia (aqui, normal truncada aos limites do grid,
# reamostrada se cair fora).
# ------------------------------------------------------------
NUM_SEEDS_MIN, NUM_SEEDS_MAX = 2, 6
CLUSTER_DESVIO_PADRAO = 8.0  # desvio-padrao da normal em torno de cada semente

# ============================================================
# DESIGN EXPERIMENTAL
# ============================================================
# Pareamento fixo Nr <-> Np (NAO fatorial: cada Nr tem um Np proprio)
PARES_NR_NP = [(80, 40), (140, 80), (240, 120)]

NDS = [4, 8]

DISPOSICOES = ["uniforme", "clusterizada"]

# Amplitude da janela de tempo -- fator independente
JANELA_NIVEIS = [
    {"nome": "Apertada", "aD": 0.75, "aP": 0.75},
    {"nome": "Larga",    "aD": 1.5, "aP": 1.5},
]

# Tamanho da tolerancia (fracao da amplitude da janela) -- fator independente
TOLERANCIA_NIVEIS = [
    {"nome": "Pequena", "tlo_D": 0.25, "thi_D": 0.25, "tlo_P": 0.25, "thi_P": 0.25},
    {"nome": "Grande",  "tlo_D": 0.5, "thi_D": 0.5, "tlo_P": 0.5, "thi_P": 0.5},
]

# Percentual de clientes com janela "soft" (tolerancia > 0).
# Os demais clientes ficam com tolerancia = 0 nos quatro campos,
# independente do nivel de TOLERANCIA_NIVEIS sorteado para a instancia.
PERCENTUAIS_SOFT = [0.0, 0.30, 0.60]

INSTANCIAS_POR_COMBINACAO = 5

# ============================================================
# UTILITARIOS
# ============================================================

def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])

def nearest_depot(depot_coords, point):
    return min(dist(dep, point) for dep in depot_coords)

def farthest_depot(depot_coords, point):
    return max(dist(dep, point) for dep in depot_coords)

def rd(val):
    return round(val, DECIMAIS)

# ============================================================
# GERACAO DE PONTOS E DEPOSITOS
# ============================================================

def gerar_pontos_uniforme(np_val, rng):
    return [[rd(rng.uniform(X_MIN, X_MAX)), rd(rng.uniform(Y_MIN, Y_MAX))]
            for _ in range(np_val)]


def gerar_pontos_clusterizado(np_val, rng):
    """
    Esquema de clusterizacao estilo Uchoa et al. (2017): sorteia um numero
    PEQUENO de sementes (independente de np_val), posicionadas uniformemente
    no grid. Cada ponto e atribuido a uma semente escolhida ao acaso e
    posicionado por uma normal bivariada centrada nela (desvio-padrao
    CLUSTER_DESVIO_PADRAO), reamostrada se cair fora dos limites do grid
    (em vez de simplesmente cortar no limite, o que distorceria a cauda
    da distribuicao perto das bordas).
    """
    num_seeds = rng.randint(NUM_SEEDS_MIN, NUM_SEEDS_MAX)
    seeds = [(rng.uniform(X_MIN, X_MAX), rng.uniform(Y_MIN, Y_MAX)) for _ in range(num_seeds)]

    pontos = []
    for _ in range(np_val):
        sx, sy = rng.choice(seeds)
        x = y = None
        for _tentativa in range(200):
            cx = rng.gauss(sx, CLUSTER_DESVIO_PADRAO)
            cy = rng.gauss(sy, CLUSTER_DESVIO_PADRAO)
            if X_MIN <= cx <= X_MAX and Y_MIN <= cy <= Y_MAX:
                x, y = cx, cy
                break
        if x is None:
            # fallback raro (semente muito perto da borda + desvio grande):
            # corta nos limites em vez de deixar o ponto de fora do grid.
            x = min(max(cx, X_MIN), X_MAX)
            y = min(max(cy, Y_MIN), Y_MAX)
        pontos.append([rd(x), rd(y)])
    return pontos


def gerar_pontos(np_val, disposicao, rng):
    if disposicao == "clusterizada":
        return gerar_pontos_clusterizado(np_val, rng)
    return gerar_pontos_uniforme(np_val, rng)


def gerar_depositos(nd, rng):
    return [[rd(rng.uniform(X_MIN, X_MAX)), rd(rng.uniform(Y_MIN, Y_MAX))]
            for _ in range(nd)]

# ============================================================
# GERACAO DA FROTA
# ============================================================

def gerar_tipos_veiculo(rng):
    return sorted(rng.randint(CAP_MIN, CAP_MAX) for _ in range(NV))


def gerar_velocidades(vehicle_types):
    span = CAP_MAX - CAP_MIN
    velocidades = []
    for cap in vehicle_types:
        frac = (cap - CAP_MIN) / span if span > 0 else 0.0
        v = VELOCIDADE_MAX - frac * (VELOCIDADE_MAX - VELOCIDADE_MIN)
        velocidades.append(rd(v))
    return velocidades


def gerar_custos_fixos(nv_count, rng):
    return [rd(rng.uniform(COST_MIN, COST_MAX)) for _ in range(nv_count)]


def gerar_frota(vehicle_types, nd, rng, soma_demanda):
    fleet = [[rng.randint(FROTA_MIN, FROTA_MAX) for _ in range(NV)]
              for _ in range(nd)]

    def cap_agregada():
        return sum(vehicle_types[t] * fleet[d][t]
                   for d in range(nd) for t in range(NV))

    cap_minima = soma_demanda * FATOR_FOLGA_FROTA
    deficit = cap_minima - cap_agregada()
    if deficit > 0:
        combinacoes = [(d, t) for d in range(nd) for t in range(NV)]
        pesos = [vehicle_types[t] for (d, t) in combinacoes]
        soma_pesos = sum(pesos)
        for (d, t), w in zip(combinacoes, pesos):
            extra = deficit * (w / soma_pesos)
            fleet[d][t] += math.ceil(extra / vehicle_types[t]) if extra > 1e-9 else 0
        while cap_agregada() < cap_minima - 1e-9:
            d, t = rng.choice(combinacoes)
            fleet[d][t] += 1

    return fleet

# ============================================================
# TEMPOS DE SERVICO E PENALIDADES
# ============================================================

def gerar_tempos_servico(np_val, rng):
    return [rd(rng.uniform(S_MIN, S_MAX)) for _ in range(np_val)]


def gerar_penalidades(rng):
    return {
        "pen_early":    rd(rng.uniform(PEN_MIN, PEN_MAX)),
        "pen_late":     rd(rng.uniform(PEN_MIN, PEN_MAX)),
        "pen_early_pk": rd(rng.uniform(PEN_MIN, PEN_MAX)),
        "pen_late_pk":  rd(rng.uniform(PEN_MIN, PEN_MAX)),
    }

# ============================================================
# GERACAO DAS JANELAS DE TEMPO
# ============================================================

MARGEM = 3.0 * (10 ** (-DECIMAIS))
MAX_TENTATIVAS_JANELA = 2000

def posicionar_janela(v_min, v_max, amplitude, rng, check_fn=None):
    v_min_seg = v_min + MARGEM
    v_max_seg = v_max - MARGEM
    vao = max(0.0, v_max_seg - v_min_seg)
    amplitude_ef = min(amplitude, vao)
    folga = max(0.0, vao - amplitude_ef)

    for _ in range(MAX_TENTATIVAS_JANELA):
        offset = rng.uniform(0.0, folga)
        lo = v_min_seg + offset
        hi = lo + amplitude_ef
        if check_fn is None or check_fn(rd(lo), rd(hi)):
            return rd(lo), rd(hi)

    return rd(lo), rd(hi)


def gerar_janelas(pk_point, dv_point, depot_coords, nivel_janela, nivel_tolerancia,
                   is_soft, velocidades, rng):
    """
    Mesma matematica do gerador original (vao->amplitude->tolerancia como
    fracao da amplitude->posicionamento com checagem de viabilidade), soh
    que agora 'amplitude' vem de nivel_janela e 'tolerancia' vem de
    nivel_tolerancia, dois fatores independentes. Se is_soft for False,
    a tolerancia e forcada a zero nos quatro campos (cliente rigido),
    mantendo a amplitude da janela normalmente.
    """
    v_max = max(velocidades)
    v_min = min(velocidades)

    near = nearest_depot(depot_coords, pk_point)
    far  = farthest_depot(depot_coords, pk_point)
    leg_dist = dist(pk_point, dv_point)

    # -- Delivery --------------------------------------------
    t_dv_min = near / v_max + leg_dist / v_max
    t_dv_max = far  / v_min + leg_dist / v_min
    vao_dv   = t_dv_max - t_dv_min
    amp_dv   = nivel_janela["aD"] * vao_dv
    if is_soft:
        tol_lo_dv = nivel_tolerancia["tlo_D"] * amp_dv
        tol_hi_dv = nivel_tolerancia["thi_D"] * amp_dv
    else:
        tol_lo_dv = 0.0
        tol_hi_dv = 0.0

    dist_deps_pk = [dist(dep, pk_point) for dep in depot_coords]

    def check_delivery(lo, hi):
        for d_pk in dist_deps_pk:
            t_dv_fast = d_pk / v_max + leg_dist / v_max
            t_dv_slow = d_pk / v_min + leg_dist / v_min
            if t_dv_fast <= hi + tol_hi_dv + 1e-9 and t_dv_slow >= lo - tol_lo_dv - 1e-9:
                return True
        return False

    tw_lo, tw_hi = posicionar_janela(
        t_dv_min, t_dv_max, amp_dv, rng, check_fn=check_delivery
    )
    tol_lo = rd(tol_lo_dv)
    tol_hi = rd(tol_hi_dv)

    # -- Pickup (derivado do delivery) ------------------------
    leg_fast = leg_dist / v_max
    leg_slow = leg_dist / v_min
    vao_pk_min = tw_lo - leg_slow
    vao_pk_max = tw_hi - leg_fast
    amp_pk     = nivel_janela["aP"] * (vao_pk_max - vao_pk_min)
    if is_soft:
        tol_lo_pk_v = nivel_tolerancia["tlo_P"] * amp_pk
        tol_hi_pk_v = nivel_tolerancia["thi_P"] * amp_pk
    else:
        tol_lo_pk_v = 0.0
        tol_hi_pk_v = 0.0

    def check_pickup(lo, hi):
        for d_pk in dist_deps_pk:
            t_pk_fast = d_pk / v_max
            t_pk_slow = d_pk / v_min
            if t_pk_fast <= hi + tol_hi_pk_v + 1e-9 and t_pk_slow >= lo - tol_lo_pk_v - 1e-9:
                return True
        return False

    tw_lo_pk, tw_hi_pk = posicionar_janela(
        vao_pk_min, vao_pk_max, amp_pk, rng, check_fn=check_pickup
    )

    return {
        "tw_lo": tw_lo, "tw_hi": tw_hi,
        "tol_lo": tol_lo, "tol_hi": tol_hi,
        "tw_lo_pk": tw_lo_pk, "tw_hi_pk": tw_hi_pk,
        "tol_lo_pk": rd(tol_lo_pk_v), "tol_hi_pk": rd(tol_hi_pk_v),
    }

# ============================================================
# VERIFICACAO DE VIABILIDADE (identica ao gerador original)
# ============================================================

def viavel_rapido(dados):
    points     = dados["points"]
    dep_coords = [[d["x"], d["y"]] for d in dados["depots"]]
    vtypes     = dados["vehicle_types"]
    speeds     = dados["vehicle_speeds"]

    for r in dados["requests"]:
        pk  = points[r["pickup"] - 1]
        dv  = points[r["delivery"] - 1]
        leg_dist = dist(pk, dv)
        algum_viavel = False

        for dep in dep_coords:
            d_pk = dist(dep, pk)
            for t_idx, v in enumerate(speeds):
                if vtypes[t_idx] < r["qty"]:
                    continue
                t_pk = d_pk / v
                t_dv = t_pk + leg_dist / v

                pk_ok = (r["tw_lo_pk"] - r["tol_lo_pk"] - 1e-9
                         <= t_pk
                         <= r["tw_hi_pk"] + r["tol_hi_pk"] + 1e-9)
                dv_ok = (r["tw_lo"] - r["tol_lo"] - 1e-9
                         <= t_dv
                         <= r["tw_hi"] + r["tol_hi"] + 1e-9)

                if pk_ok and dv_ok:
                    algum_viavel = True
                    break
            if algum_viavel:
                break

        if not algum_viavel:
            return False

    return True


def viavel_via_solver(dados):
    points  = dados["points"]
    vtypes  = dados["vehicle_types"]
    speeds  = dados["vehicle_speeds"]
    vcosts  = dados["vehicle_costs"]
    service = dados["service_times"]
    depots  = dados["depots"]
    reqs    = dados["requests"]
    nd = len(depots); nv = len(vtypes); nr = len(reqs)
    dep_coords = [[d["x"], d["y"]] for d in depots]

    def tw_hard_infeasible(t, lo, hi, tlo, thi):
        return (t < lo - tlo - 1e-9) or (t > hi + thi + 1e-9)

    def tw_penalty(t, lo, hi, pi_e, pi_l):
        if t < lo:
            return pi_e * (lo - t)
        if t > hi:
            return pi_l * (t - hi)
        return 0.0

    def recalc(eventos, depot_idx, vtype_idx):
        cap   = vtypes[vtype_idx]
        speed = speeds[vtype_idx]
        t_dep = 0.0
        load = 0.0
        prev = dep_coords[depot_idx]
        arr = []; loads = []
        for (ri, is_pk) in eventos:
            r = reqs[ri]
            pt_idx = (r["pickup"] - 1) if is_pk else (r["delivery"] - 1)
            pt = points[pt_idx]
            tau = dist(prev, pt) / speed
            t_arr = t_dep + tau
            load += r["qty"] if is_pk else -r["qty"]
            if load < -1e-9 or load > cap + 1e-9:
                return None
            lo  = r["tw_lo_pk"]  if is_pk else r["tw_lo"]
            hi  = r["tw_hi_pk"]  if is_pk else r["tw_hi"]
            tlo = r["tol_lo_pk"] if is_pk else r["tol_lo"]
            thi = r["tol_hi_pk"] if is_pk else r["tol_hi"]
            if tw_hard_infeasible(t_arr, lo, hi, tlo, thi):
                return None
            arr.append(t_arr); loads.append(load)
            prev = pt
            t_dep = t_arr + service[pt_idx]
        pen = 0.0
        for (ri, is_pk), t_ev in zip(eventos, arr):
            r = reqs[ri]
            lo   = r["tw_lo_pk"]    if is_pk else r["tw_lo"]
            hi   = r["tw_hi_pk"]    if is_pk else r["tw_hi"]
            pi_e = r["pen_early_pk"] if is_pk else r["pen_early"]
            pi_l = r["pen_late_pk"]  if is_pk else r["pen_late"]
            pen += tw_penalty(t_ev, lo, hi, pi_e, pi_l)
        return arr, loads, pen

    def custo_rota(arr, pt_idx_last):
        if not arr:
            return 0.0
        return arr[-1] + service[pt_idx_last]

    def route_total(arr, pen, pt_idx_last):
        return custo_rota(arr, pt_idx_last) + pen

    def ultimo_ponto_idx(eventos):
        ri, is_pk = eventos[-1]
        r = reqs[ri]
        return (r["pickup"] - 1) if is_pk else (r["delivery"] - 1)

    def tentar_insercao(rota, ri):
        evs = rota["eventos"]
        n   = len(evs)
        melhor = None; melhor_delta = 1e18
        rota_total_atual = route_total(rota["arr"], rota["penalty"], ultimo_ponto_idx(evs))
        for ip in range(n + 1):
            for id_ in range(ip + 1, n + 2):
                novos = evs[:ip] + [(ri, True)] + evs[ip:id_-1] + [(ri, False)] + evs[id_-1:]
                res = recalc(novos, rota["depot"], rota["vtype"])
                if res is None:
                    continue
                arr, loads, pen = res
                delta = route_total(arr, pen, ultimo_ponto_idx(novos)) - rota_total_atual
                if delta < melhor_delta:
                    melhor_delta = delta
                    melhor = (ip, id_, novos, arr, loads, pen)
        return melhor, melhor_delta

    rotas = []
    used  = [[0]*nv for _ in range(nd)]

    ordem = sorted(range(nr), key=lambda i: -reqs[i]["qty"])

    for ri in ordem:
        r = reqs[ri]

        melhor_rota = -1; melhor_ins = None; melhor_delta = 1e18
        for k, rota in enumerate(rotas):
            ins, delta = tentar_insercao(rota, ri)
            if ins and delta < melhor_delta:
                melhor_delta = delta; melhor_rota = k; melhor_ins = ins

        melhor_nova_custo = 1e18; melhor_nova_slack = 1e18
        melhor_nd = -1; melhor_nt = -1; melhor_nova_res = None
        for d in range(nd):
            for t in range(nv):
                if used[d][t] >= depots[d]["fleet"][t]:
                    continue
                if vtypes[t] < r["qty"]:
                    continue
                evs = [(ri, True), (ri, False)]
                res = recalc(evs, d, t)
                if res is None:
                    continue
                arr, loads, pen = res
                c = route_total(arr, pen, ultimo_ponto_idx(evs)) + vcosts[t]
                slack = vtypes[t] - r["qty"]
                if c < melhor_nova_custo - 1e-9 or \
                   (c < melhor_nova_custo + 1e-9 and slack < melhor_nova_slack - 1e-9):
                    melhor_nova_custo = c; melhor_nova_slack = slack
                    melhor_nd = d; melhor_nt = t; melhor_nova_res = (evs, arr, loads, pen)

        inserted = False
        if melhor_nd >= 0 and melhor_nova_custo < melhor_delta:
            evs, arr, loads, pen = melhor_nova_res
            rotas.append({"depot": melhor_nd, "vtype": melhor_nt,
                          "eventos": evs, "arr": arr, "loads": loads,
                          "custo": custo_rota(arr, ultimo_ponto_idx(evs)), "penalty": pen})
            used[melhor_nd][melhor_nt] += 1
            inserted = True
        elif melhor_rota >= 0:
            ip, id_, novos, arr, loads, pen = melhor_ins
            rotas[melhor_rota]["eventos"] = novos
            rotas[melhor_rota]["arr"]     = arr
            rotas[melhor_rota]["loads"]   = loads
            rotas[melhor_rota]["custo"]   = custo_rota(arr, ultimo_ponto_idx(novos))
            rotas[melhor_rota]["penalty"] = pen
            inserted = True
        elif melhor_nd >= 0:
            evs, arr, loads, pen = melhor_nova_res
            rotas.append({"depot": melhor_nd, "vtype": melhor_nt,
                          "eventos": evs, "arr": arr, "loads": loads,
                          "custo": custo_rota(arr, ultimo_ponto_idx(evs)), "penalty": pen})
            used[melhor_nd][melhor_nt] += 1
            inserted = True

        if not inserted:
            return False

    return True


def instancia_viavel(dados):
    if not viavel_rapido(dados):
        return False
    return viavel_via_solver(dados)

# ============================================================
# PARTICIONAMENTO DE PONTOS COM COBERTURA GARANTIDA
# ============================================================

def particionar_pontos(np_val, rng):
    """
    Divide os indices de pontos [0, np_val) em dois pools disjuntos
    (pickup e delivery), na mesma proporcao aleatoria de antes.
    """
    indices = list(range(np_val))
    rng.shuffle(indices)

    proporcao_pk = rng.uniform(PROPORCAO_PK_MIN, PROPORCAO_PK_MAX)
    corte = round(np_val * proporcao_pk)
    corte = max(1, min(np_val - 1, corte))

    pickup_pool   = indices[:corte]
    delivery_pool = indices[corte:]
    return pickup_pool, delivery_pool


def gerar_indices_cobertura_completa(pool, quantidade, rng):
    """
    Gera uma lista de `quantidade` indices sorteados de `pool`, garantindo
    que TODO elemento de `pool` apareca pelo menos uma vez -- necessario
    porque agora Np < Nr sempre (cada ponto fisico e reaproveitado por
    varias requisicoes), e sem essa garantia alguns pontos poderiam nunca
    ser usados, por puro acaso do sorteio livre.
    """
    assert quantidade >= len(pool), (
        f"quantidade ({quantidade}) menor que o pool ({len(pool)}) -- "
        "nao e possivel garantir cobertura completa."
    )
    pool_embaralhado = pool[:]
    rng.shuffle(pool_embaralhado)
    indices = list(pool_embaralhado)          # garante 1a cobertura
    faltam = quantidade - len(pool)
    for _ in range(faltam):
        indices.append(rng.choice(pool))       # completa o resto livremente
    rng.shuffle(indices)
    return indices

# ============================================================
# GERACAO DE UMA INSTANCIA
# ============================================================

def gerar_instancia(np_val, nd, nr, disposicao, nivel_janela, nivel_tolerancia,
                     percentual_soft, rng):
    points     = gerar_pontos(np_val, disposicao, rng)
    dep_coords = gerar_depositos(nd, rng)

    qty_hi = min(QTY_MAX, CAP_MIN)
    qtys   = [rng.randint(QTY_MIN, qty_hi) for _ in range(nr)]
    soma_demanda = sum(qtys)

    vehicle_types  = gerar_tipos_veiculo(rng)
    fleet          = gerar_frota(vehicle_types, nd, rng, soma_demanda)
    vehicle_speeds = gerar_velocidades(vehicle_types)
    vehicle_costs  = gerar_custos_fixos(NV, rng)
    service_times  = gerar_tempos_servico(np_val, rng)

    pickup_pool, delivery_pool = particionar_pontos(np_val, rng)
    pk_indices = gerar_indices_cobertura_completa(pickup_pool, nr, rng)
    dv_indices = gerar_indices_cobertura_completa(delivery_pool, nr, rng)

    requests = []
    for i, qty in enumerate(qtys):
        pk_idx = pk_indices[i]
        dv_idx = dv_indices[i]
        pk = points[pk_idx]
        dv = points[dv_idx]
        is_soft = rng.random() < percentual_soft
        jw = gerar_janelas(pk, dv, dep_coords, nivel_janela, nivel_tolerancia,
                            is_soft, vehicle_speeds, rng)
        req = {"qty": qty, "pickup": pk_idx + 1, "delivery": dv_idx + 1}
        req.update(jw)
        req.update(gerar_penalidades(rng))
        requests.append(req)

    return {
        "points": points,
        "service_times": service_times,
        "vehicle_types": vehicle_types,
        "vehicle_speeds": vehicle_speeds,
        "vehicle_costs": vehicle_costs,
        "depots": [
            {"x": rd(dep_coords[d][0]), "y": rd(dep_coords[d][1]),
             "fleet": fleet[d]}
            for d in range(nd)
        ],
        "requests": requests,
    }

# ============================================================
# GERACAO COM LOOP DE VERIFICACAO
# ============================================================

def gerar_instancia_viavel(np_val, nd, nr, disposicao, nivel_janela, nivel_tolerancia,
                            percentual_soft, rng):
    for tentativa in range(MAX_TENTATIVAS):
        dados = gerar_instancia(np_val, nd, nr, disposicao, nivel_janela,
                                 nivel_tolerancia, percentual_soft, rng)
        if instancia_viavel(dados):
            return dados, tentativa + 1
    return None, MAX_TENTATIVAS

# ============================================================
# LOOP PRINCIPAL
# ============================================================

def main():
    os.makedirs(PASTA_SAIDA, exist_ok=True)
    rng = random.Random()

    total = (len(PARES_NR_NP) * len(NDS) * len(DISPOSICOES) *
             len(JANELA_NIVEIS) * len(TOLERANCIA_NIVEIS) *
             len(PERCENTUAIS_SOFT) * INSTANCIAS_POR_COMBINACAO)
    print(f"Gerando instancias em: {PASTA_SAIDA}")
    print(f"Total esperado       : {total} instancias")
    if SOLVER_PATH and os.path.exists(SOLVER_PATH):
        print(f"Solver              : {SOLVER_PATH} (verificacao combinatoria ATIVA)")
    else:
        print("Solver              : NAO configurado (apenas verificacao individual)")
    print()

    idx              = 1
    total_tentativas = 0
    falhas           = 0

    for (nr_val, np_val) in PARES_NR_NP:
        for nd_val in NDS:
            for disposicao in DISPOSICOES:
                for nivel_janela in JANELA_NIVEIS:
                    for nivel_tolerancia in TOLERANCIA_NIVEIS:
                        for percentual_soft in PERCENTUAIS_SOFT:
                            for i in range(INSTANCIAS_POR_COMBINACAO):
                                dados, tentativas = gerar_instancia_viavel(
                                    np_val, nd_val, nr_val, disposicao,
                                    nivel_janela, nivel_tolerancia,
                                    percentual_soft, rng
                                )
                                total_tentativas += tentativas

                                if dados is None:
                                    print(f"[FALHA] Nr={nr_val} Np={np_val} Nd={nd_val} "
                                          f"Disp={disposicao} Janela={nivel_janela['nome']} "
                                          f"Tol={nivel_tolerancia['nome']} Soft={percentual_soft:.0%} "
                                          f"i={i+1} -- inviavel apos {MAX_TENTATIVAS} tentativas")
                                    falhas += 1
                                    continue

                                nome    = f"Instancia_{idx}.json"
                                caminho = os.path.join(PASTA_SAIDA, nome)
                                with open(caminho, "w", encoding="utf-8") as f:
                                    json.dump(dados, f, indent=2, ensure_ascii=False)

                                print(f"[{idx:4d}] {nome}  "
                                      f"Nr={nr_val:3d} Np={np_val:3d} Nd={nd_val}  "
                                      f"Disp={disposicao:12s} Janela={nivel_janela['nome']:8s} "
                                      f"Tol={nivel_tolerancia['nome']:8s} Soft={percentual_soft:4.0%}  "
                                      f"i={i+1}/{INSTANCIAS_POR_COMBINACAO}  tent={tentativas}")
                                idx += 1

    print(f"\nConcluido.")
    print(f"  Instancias geradas : {idx - 1}")
    print(f"  Falhas             : {falhas}")
    print(f"  Total tentativas   : {total_tentativas}")
    print(f"  Media por instancia: {total_tentativas / max(1, idx-1):.1f}")

if __name__ == "__main__":
    main()