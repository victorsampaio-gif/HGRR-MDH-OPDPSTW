import argparse
import json
import os
import random

import numpy as np
import pandas as pd


def montar(pasta, dia, aeroporto, fracao_soft, semente, saida):
    pontos = pd.read_csv(os.path.join(pasta, f"pontos_{dia}.csv")).sort_values("id").reset_index(drop=True)
    servicos = pd.read_csv(os.path.join(pasta, f"servicos_{dia}.csv"))
    depositos = pd.read_csv(os.path.join(pasta, f"depositos_{dia}.csv"))
    matriz = json.load(open(os.path.join(pasta, f"matriz_{dia}.json"), encoding="utf-8"))
    distancia = np.array(matriz["distancias"], dtype=float)
    tempo = np.array(matriz["tempos"], dtype=float)

    lat0, lon0 = pontos.lat.mean(), pontos.lon.mean()
    x = (pontos.lon - lon0) * 111.32 * np.cos(np.radians(lat0))
    y = (pontos.lat - lat0) * 110.574
    n = len(pontos)

    no_aeroporto = set(pontos.index[(pontos.lat.round(6) == round(aeroporto[0], 6)) & (pontos.lon.round(6) == round(aeroporto[1], 6))])
    casas = set(depositos.ponto) - set(servicos.ipk) - set(servicos.idr)
    tempo_servico = [10.0 if i in no_aeroporto else (0.0 if i in casas else 5.0) for i in range(n)]

    tipos = sorted(depositos.cap.unique())
    indice_tipo = {c: k for k, c in enumerate(tipos)}
    lista_depositos = [dict(x=float(x[d.ponto]), y=float(y[d.ponto]),
                            fleet=[1 if indice_tipo[d.cap] == k else 0 for k in range(len(tipos))])
                       for d in depositos.itertuples()]

    vertices = list(range(n)) + list(depositos.ponto)
    matriz_d = np.nan_to_num(distancia[np.ix_(vertices, vertices)], nan=1e6).round(3).tolist()
    matriz_t = np.nan_to_num(tempo[np.ix_(vertices, vertices)], nan=1e6).round(3).tolist()

    servicos["t"] = pd.to_timedelta(servicos.hora).dt.total_seconds() / 60
    servicos["pax"] = servicos.adults.fillna(0) + servicos.children.fillna(0) + servicos.babies.fillna(0)
    sorteio = random.Random(semente)
    base = sorteio.sample(range(len(servicos)), round(0.30 * len(servicos)))
    alvo = round(fracao_soft * len(servicos))
    if alvo <= len(base):
        com_tolerancia = set(base[:alvo])
    else:
        restantes = sorted(set(range(len(servicos))) - set(base))
        com_tolerancia = set(base) | set(random.Random(semente).sample(restantes, alvo - len(base)))

    requisicoes = []
    for i, s in enumerate(servicos.itertuples()):
        coleta, entrega, h = int(s.ipk), int(s.idr), float(s.t)
        inicio, fim = (h, h + 30) if coleta in no_aeroporto else (h - 15, h + 30)
        prazo_entrega = fim + tempo_servico[coleta] + 1.5 * tempo[coleta, entrega]
        tolerancia = 15.0 if i in com_tolerancia else 0.0
        requisicoes.append(dict(qty=int(max(1, min(s.pax, max(tipos)))), pickup=coleta + 1, delivery=entrega + 1,
                                tw_lo_pk=inicio, tw_hi_pk=fim, tol_lo_pk=tolerancia, tol_hi_pk=tolerancia,
                                tw_lo=0.0, tw_hi=round(float(prazo_entrega), 3), tol_lo=0.0, tol_hi=tolerancia,
                                pen_early=1.0, pen_late=1.0, pen_early_pk=1.0, pen_late_pk=1.0))

    instancia = dict(name=f"caso_{dia}", points=[[float(a), float(b)] for a, b in zip(x, y)],
                     service_times=tempo_servico, vehicle_types=[int(c) for c in tipos],
                     vehicle_speeds=[1.0] * len(tipos), vehicle_costs=[0.0] * len(tipos),
                     depots=lista_depositos, requests=requisicoes, allow_wait=True,
                     distance_matrix=matriz_d, time_matrix=matriz_t)
    with open(saida, "w", encoding="utf-8") as f:
        json.dump(instancia, f)
    print(f"{dia}: {len(requisicoes)} requisicoes, {n} pontos, {len(lista_depositos)} depositos, "
          f"tipos {tipos}, {len(com_tolerancia)} com tolerancia -> {saida}")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("dia")
    p.add_argument("--pasta", default="dados")
    p.add_argument("--aeroporto", required=True, help="lat,lon do aeroporto")
    p.add_argument("--soft", type=float, default=0.30)
    p.add_argument("--semente", type=int, default=2026)
    p.add_argument("--saida", default=None)
    a = p.parse_args()
    lat, lon = (float(v) for v in a.aeroporto.split(","))
    montar(a.pasta, a.dia, (lat, lon), a.soft, a.semente, a.saida or f"caso_{a.dia}.json")
