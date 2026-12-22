import json
import math
import sys
import pyomo.environ as pyo

caminho = sys.argv[1] if len(sys.argv) > 1 else "../Test instances/instancias_milp/Instancia_milp_01_nr5.json"
with open(caminho) as f:
    instancia = json.load(f)

pontos       = instancia["points"]
tempos_serv  = instancia.get("service_times", [0.0] * len(pontos))
capacidades  = instancia["vehicle_types"]
velocidades  = instancia.get("vehicle_speeds", [1.0] * len(capacidades))
custos_fixos = instancia.get("vehicle_costs", [0.0] * len(capacidades))
depositos    = instancia["depots"]
requisicoes  = instancia["requests"]

n  = len(requisicoes)
nF = len(capacidades)
nH = len(depositos)

def distancia(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])

sink = 2 * n + nH + 1

coordenadas      = {}
ponto_do_vertice = {}
for idx, r in enumerate(requisicoes):
    pk, dv = idx + 1, n + idx + 1
    coordenadas[pk] = pontos[r["pickup"] - 1]
    coordenadas[dv] = pontos[r["delivery"] - 1]
    ponto_do_vertice[pk] = r["pickup"] - 1
    ponto_do_vertice[dv] = r["delivery"] - 1
for idx, d in enumerate(depositos):
    coordenadas[2 * n + idx + 1] = [d["x"], d["y"]]

vertices_pickup   = pyo.RangeSet(n)
vertices_entrega  = pyo.RangeSet(n + 1, 2 * n)
vertices_clientes = pyo.RangeSet(2 * n)
vertices_depositos = pyo.RangeSet(2 * n + 1, 2 * n + nH)
vertices_todos    = pyo.RangeSet(sink)
tipos_veiculo     = pyo.RangeSet(nF)

frota_por_tipo = [sum(d["fleet"][f] for d in depositos) for f in range(nF)]
tipo_do_veiculo = {}
contador = 0
for f in range(nF):
    for _ in range(frota_por_tipo[f]):
        contador += 1
        tipo_do_veiculo[contador] = f + 1
veiculos = pyo.RangeSet(contador)

def veiculos_do_tipo(f):
    return [k for k in tipo_do_veiculo if tipo_do_veiculo[k] == f]

arcos = []
for h in vertices_depositos:
    for j in vertices_clientes:
        arcos.append((h, j))
for i in vertices_clientes:
    for j in vertices_clientes:
        if i != j:
            arcos.append((i, j))
for i in vertices_clientes:
    arcos.append((i, sink))
conjunto_arcos = set(arcos)

print(f"n={n}  depositos={nH}  tipos={nF}  veiculos={contador}  arcos={len(arcos)}  variaveis_x={len(arcos)*contador}")

demanda, servico = {}, {}
janela_a, janela_b, tolerancia_menos, tolerancia_mais = {}, {}, {}, {}
penalidade_cedo, penalidade_atraso = {}, {}
for i in vertices_clientes:
    if i <= n:
        r = requisicoes[i - 1]
        demanda[i] = r["qty"]
        janela_a[i], janela_b[i] = r["tw_lo_pk"], r["tw_hi_pk"]
        tolerancia_menos[i], tolerancia_mais[i] = r["tol_lo_pk"], r["tol_hi_pk"]
        penalidade_cedo[i], penalidade_atraso[i] = r["pen_early_pk"], r["pen_late_pk"]
    else:
        r = requisicoes[i - n - 1]
        demanda[i] = -r["qty"]
        janela_a[i], janela_b[i] = r["tw_lo"], r["tw_hi"]
        tolerancia_menos[i], tolerancia_mais[i] = r["tol_lo"], r["tol_hi"]
        penalidade_cedo[i], penalidade_atraso[i] = r["pen_early"], r["pen_late"]
    servico[i] = tempos_serv[ponto_do_vertice[i]]
for i in vertices_depositos:
    servico[i] = 0.0
servico[sink] = 0.0

custo_arco = {}
for (i, j) in arcos:
    custo_arco[i, j] = 0.0 if j == sink else distancia(coordenadas[i], coordenadas[j])

tempo_arco = {}
for (i, j) in arcos:
    for k in veiculos:
        if j == sink:
            tempo_arco[i, j, k] = 0.0
        else:
            tempo_arco[i, j, k] = distancia(coordenadas[i], coordenadas[j]) / velocidades[tipo_do_veiculo[k] - 1]

capacidade_veiculo = {k: capacidades[tipo_do_veiculo[k] - 1] for k in veiculos}
custo_fixo_veiculo = {k: custos_fixos[tipo_do_veiculo[k] - 1] for k in veiculos}
frota_maxima = {(h, f): depositos[h - (2 * n + 1)]["fleet"][f - 1]
                for h in vertices_depositos for f in tipos_veiculo}

m_janela = max(janela_b[i] + tolerancia_mais[i] for i in vertices_clientes)

inicio_rigido = {i: janela_a[i] - tolerancia_menos[i] for i in vertices_clientes}
fim_rigido = {i: janela_b[i] + tolerancia_mais[i] for i in vertices_clientes}
for h in vertices_depositos:
    inicio_rigido[h] = 0.0

veiculos_aptos = {}
for i in vertices_pickup:
    veiculos_aptos[i] = {k for k in veiculos
                         if capacidade_veiculo[k] >= demanda[i]
                         and inicio_rigido[i] + servico[i] + tempo_arco[i, n + i, k] <= fim_rigido[n + i]}
    veiculos_aptos[n + i] = veiculos_aptos[i]

m_tempo, m_carga = {}, {}
for (i, j) in arcos:
    for k in veiculos:
        if i in vertices_depositos:
            m_tempo[i, j, k] = max(0.0, tempo_arco[i, j, k] - (janela_a[j] - tolerancia_menos[j]))
        elif j != sink:
            m_tempo[i, j, k] = max(0.0, janela_b[i] + tolerancia_mais[i] + servico[i] + tempo_arco[i, j, k]
                                    - (janela_a[j] - tolerancia_menos[j]))
        else:
            m_tempo[i, j, k] = 0.0
        Qk = capacidade_veiculo[k]
        carga_max_i = 0.0 if i in vertices_depositos else min(Qk, Qk + demanda[i])
        carga_min_j = max(0.0, demanda[j]) if j in vertices_clientes else 0.0
        m_carga[i, j, k] = max(0.0, carga_max_i + (demanda[j] if j in vertices_clientes else 0.0) - carga_min_j)

arcos_proibidos = set()
for (i, j) in arcos:
    if j == sink:
        continue
    for k in veiculos:
        if k not in veiculos_aptos[j] or (i in vertices_clientes and k not in veiculos_aptos[i]):
            arcos_proibidos.add((i, j, k))
            continue
        if inicio_rigido[i] + servico[i] + tempo_arco[i, j, k] > fim_rigido[j]:
            arcos_proibidos.add((i, j, k))
            continue
        Qk = capacidade_veiculo[k]
        carga_min_i = max(0.0, demanda[i]) if i in vertices_clientes else 0.0
        if carga_min_i + demanda[j] > min(Qk, Qk + demanda[j]):
            arcos_proibidos.add((i, j, k))

modelo = pyo.ConcreteModel()

modelo.x = pyo.Var(arcos, veiculos, domain=pyo.Binary)
modelo.B = pyo.Var(vertices_todos, veiculos, domain=pyo.NonNegativeReals)
modelo.L = pyo.Var(vertices_todos, veiculos, domain=pyo.NonNegativeReals)
modelo.antecipacao = pyo.Var(vertices_clientes, domain=pyo.NonNegativeReals)
modelo.atraso = pyo.Var(vertices_clientes, domain=pyo.NonNegativeReals)

for (i, j, k) in arcos_proibidos:
    modelo.x[i, j, k].fix(0)
for h in vertices_depositos:
    for k in veiculos:
        modelo.B[h, k].fix(0.0)

print(f"variaveis_x_fixadas_em_zero={len(arcos_proibidos)}  variaveis_x_livres={len(arcos)*contador - len(arcos_proibidos)}")

modelo.p_custo_arco = pyo.Param(arcos, initialize=lambda modelo, i, j: custo_arco[i, j])
modelo.p_tempo_arco = pyo.Param(arcos, veiculos, initialize=lambda modelo, i, j, k: tempo_arco[i, j, k])
modelo.p_custo_fixo = pyo.Param(veiculos, initialize=lambda modelo, k: custo_fixo_veiculo[k])
modelo.p_capacidade = pyo.Param(veiculos, initialize=lambda modelo, k: capacidade_veiculo[k])
modelo.p_demanda = pyo.Param(vertices_clientes, initialize=lambda modelo, i: demanda[i])
modelo.p_servico = pyo.Param(vertices_todos, initialize=lambda modelo, i: servico[i])
modelo.p_janela_a = pyo.Param(vertices_clientes, initialize=lambda modelo, i: janela_a[i])
modelo.p_janela_b = pyo.Param(vertices_clientes, initialize=lambda modelo, i: janela_b[i])
modelo.p_tolerancia_menos = pyo.Param(vertices_clientes, initialize=lambda modelo, i: tolerancia_menos[i])
modelo.p_tolerancia_mais = pyo.Param(vertices_clientes, initialize=lambda modelo, i: tolerancia_mais[i])
modelo.p_penalidade_cedo = pyo.Param(vertices_clientes, initialize=lambda modelo, i: penalidade_cedo[i])
modelo.p_penalidade_atraso = pyo.Param(vertices_clientes, initialize=lambda modelo, i: penalidade_atraso[i])
modelo.p_frota_maxima = pyo.Param(vertices_depositos, tipos_veiculo, initialize=lambda modelo, h, f: frota_maxima[h, f])

def funcao_objetivo(modelo):
    transporte = sum(modelo.p_custo_arco[i, j] * modelo.x[i, j, k] for (i, j) in arcos for k in veiculos)
    fixo = sum(modelo.p_custo_fixo[k] * modelo.x[h, j, k]
               for h in vertices_depositos for j in vertices_clientes if (h, j) in conjunto_arcos for k in veiculos)
    penalidade = sum(modelo.p_penalidade_cedo[i] * modelo.antecipacao[i]
                      + modelo.p_penalidade_atraso[i] * modelo.atraso[i] for i in vertices_clientes)
    return transporte + fixo + penalidade
modelo.Obj = pyo.Objective(rule=funcao_objetivo, sense=pyo.minimize)

def rest_atendimento_pickup(modelo, j):
    return sum(modelo.x[i, j, k] for k in veiculos for i in vertices_todos if (i, j) in conjunto_arcos) == 1
modelo.rest_atendimento_pickup = pyo.Constraint(vertices_pickup, rule=rest_atendimento_pickup)

def rest_pareamento(modelo, i, k):
    saida_pickup = sum(modelo.x[i, j, k] for j in vertices_todos if (i, j) in conjunto_arcos)
    saida_entrega = sum(modelo.x[n + i, j, k] for j in vertices_todos if (n + i, j) in conjunto_arcos)
    return saida_pickup - saida_entrega == 0
modelo.rest_pareamento = pyo.Constraint(vertices_pickup, veiculos, rule=rest_pareamento)

def rest_um_deposito(modelo, k):
    return sum(modelo.x[h, j, k] for h in vertices_depositos for j in vertices_clientes if (h, j) in conjunto_arcos) <= 1
modelo.rest_um_deposito = pyo.Constraint(veiculos, rule=rest_um_deposito)

def rest_conservacao_fluxo(modelo, j, k):
    entra = sum(modelo.x[i, j, k] for i in vertices_todos if (i, j) in conjunto_arcos)
    sai = sum(modelo.x[j, i, k] for i in vertices_todos if (j, i) in conjunto_arcos)
    return entra - sai == 0
modelo.rest_conservacao_fluxo = pyo.Constraint(vertices_clientes, veiculos, rule=rest_conservacao_fluxo)

def rest_rota_aberta(modelo, k):
    chega_sink = sum(modelo.x[i, sink, k] for i in vertices_clientes if (i, sink) in conjunto_arcos)
    sai_deposito = sum(modelo.x[h, j, k] for h in vertices_depositos for j in vertices_clientes if (h, j) in conjunto_arcos)
    return chega_sink - sai_deposito == 0
modelo.rest_rota_aberta = pyo.Constraint(veiculos, rule=rest_rota_aberta)

def rest_limite_frota(modelo, h, f):
    return sum(modelo.x[h, j, k] for k in veiculos_do_tipo(f) for j in vertices_clientes
               if (h, j) in conjunto_arcos) <= modelo.p_frota_maxima[h, f]
modelo.rest_limite_frota = pyo.Constraint(vertices_depositos, tipos_veiculo, rule=rest_limite_frota)

def rest_horario_viagem(modelo, i, j, k):
    if (i, j) not in conjunto_arcos or j == sink or (i, j, k) in arcos_proibidos:
        return pyo.Constraint.Skip
    return modelo.B[j, k] >= modelo.B[i, k] + modelo.p_servico[i] + modelo.p_tempo_arco[i, j, k] \
        - m_tempo[i, j, k] * (1 - modelo.x[i, j, k])
modelo.rest_horario_viagem = pyo.Constraint(vertices_todos, vertices_clientes, veiculos, rule=rest_horario_viagem)

def rest_precedencia(modelo, i, k):
    if k not in veiculos_aptos[i]:
        return pyo.Constraint.Skip
    return modelo.B[i, k] + modelo.p_servico[i] + modelo.p_tempo_arco[i, n + i, k] <= modelo.B[n + i, k]
modelo.rest_precedencia = pyo.Constraint(vertices_pickup, veiculos, rule=rest_precedencia)

def rest_propagacao_carga(modelo, i, j, k):
    if j not in vertices_clientes or (i, j, k) in arcos_proibidos:
        return pyo.Constraint.Skip
    return modelo.L[j, k] >= modelo.L[i, k] + modelo.p_demanda[j] - m_carga[i, j, k] * (1 - modelo.x[i, j, k])
modelo.rest_propagacao_carga = pyo.Constraint(arcos, veiculos, rule=rest_propagacao_carga)

def rest_capacidade_veiculo(modelo, i, k):
    if k not in veiculos_aptos[i]:
        return pyo.Constraint.Skip
    Qk = modelo.p_capacidade[k]
    qi = modelo.p_demanda[i]
    return (max(0.0, qi), modelo.L[i, k], min(Qk, Qk + qi))
modelo.rest_capacidade_veiculo = pyo.Constraint(vertices_clientes, veiculos, rule=rest_capacidade_veiculo)

def rest_carga_deposito(modelo, h, k):
    return modelo.L[h, k] == 0
modelo.rest_carga_deposito = pyo.Constraint(vertices_depositos, veiculos, rule=rest_carga_deposito)

def rest_janela_antecipacao(modelo, i, k):
    visita = sum(modelo.x[j, i, k] for j in vertices_todos if (j, i) in conjunto_arcos)
    return modelo.B[i, k] >= modelo.p_janela_a[i] - modelo.antecipacao[i] - m_janela * (1 - visita)
modelo.rest_janela_antecipacao = pyo.Constraint(vertices_clientes, veiculos, rule=rest_janela_antecipacao)

def rest_janela_atraso(modelo, i, k):
    visita = sum(modelo.x[j, i, k] for j in vertices_todos if (j, i) in conjunto_arcos)
    return modelo.B[i, k] <= modelo.p_janela_b[i] + modelo.atraso[i] + m_janela * (1 - visita)
modelo.rest_janela_atraso = pyo.Constraint(vertices_clientes, veiculos, rule=rest_janela_atraso)

def rest_limite_antecipacao(modelo, i):
    return modelo.antecipacao[i] <= modelo.p_tolerancia_menos[i]
modelo.rest_limite_antecipacao = pyo.Constraint(vertices_clientes, rule=rest_limite_antecipacao)

def rest_limite_atraso(modelo, i):
    return modelo.atraso[i] <= modelo.p_tolerancia_mais[i]
modelo.rest_limite_atraso = pyo.Constraint(vertices_clientes, rule=rest_limite_atraso)

solver = pyo.SolverFactory('gurobi')
solver.options['TimeLimit'] = 3600
resultado = solver.solve(modelo, tee=True)

print(f"\nstatus: {resultado.solver.termination_condition}")
condicoes = (pyo.TerminationCondition.optimal, pyo.TerminationCondition.feasible, pyo.TerminationCondition.maxTimeLimit)
if resultado.solver.termination_condition in condicoes and modelo.x[arcos[0], 1].value is not None:
    print(f"custo total: {pyo.value(modelo.Obj):.4f}")
    for k in veiculos:
        rota = [(i, j) for (i, j) in arcos if pyo.value(modelo.x[i, j, k]) > 0.5]
        if rota:
            print(f"veiculo {k} (tipo {tipo_do_veiculo[k]}, capacidade {capacidade_veiculo[k]}): {rota}")