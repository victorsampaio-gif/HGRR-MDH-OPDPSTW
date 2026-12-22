import csv
import ssl
import json
import os
import sys
import time
import urllib.request
import urllib.error
import functools

print = functools.partial(print, flush=True)

SERVIDOR = "https://router.project-osrm.org"
BLOCO = 50
PAUSA = 1.2
TENTATIVAS = 6
SEM_VERIFICAR_SSL = False

try:
    import certifi
    CONTEXTO = ssl.create_default_context(cafile=certifi.where())
except ImportError:
    CONTEXTO = ssl.create_default_context()
if SEM_VERIFICAR_SSL or "--sem-verificar" in sys.argv:
    CONTEXTO = ssl._create_unverified_context()


def ler_pontos(caminho):
    with open(caminho, newline="", encoding="utf-8") as f:
        linhas = list(csv.DictReader(f))
    linhas.sort(key=lambda r: int(r["id"]))
    return [(float(r["lat"]), float(r["lon"])) for r in linhas]


def consultar(coords, origens, destinos):
    texto = ";".join(f"{lon:.6f},{lat:.6f}" for lat, lon in coords)
    s = ";".join(str(i) for i in origens)
    d = ";".join(str(i) for i in destinos)
    url = f"{SERVIDOR}/table/v1/driving/{texto}?sources={s}&destinations={d}&annotations=duration,distance"
    for tentativa in range(TENTATIVAS):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "pesquisa-hgrr"}), timeout=30, context=CONTEXTO) as r:
                dados = json.loads(r.read().decode())
            if dados.get("code") == "Ok":
                return dados["distances"], dados["durations"]
            print("resposta inesperada:", dados.get("code"), dados.get("message"))
        except Exception as e:
            print(f"  erro ({e}); nova tentativa em {5 * (tentativa + 1)} s")
        time.sleep(5 * (tentativa + 1))
    raise RuntimeError("falha ao consultar o OSRM")


def gerar(rotulo):
    saida = os.path.join("dados", f"matriz_{rotulo}.json")
    if os.path.exists(saida):
        print(f"{rotulo}: {saida} ja existe, pulando")
        return
    pontos = ler_pontos(os.path.join("dados", f"pontos_{rotulo}.csv"))
    print(f"{rotulo}: {len(pontos)} pontos lidos, consultando {SERVIDOR} ...")
    n = len(pontos)
    dist = [[None] * n for _ in range(n)]
    tempo = [[None] * n for _ in range(n)]
    blocos = [list(range(i, min(i + BLOCO, n))) for i in range(0, n, BLOCO)]
    total = len(blocos) ** 2
    k = 0
    for bo in blocos:
        for bd in blocos:
            k += 1
            idx = sorted(set(bo) | set(bd))
            if len(idx) < 2:
                idx = sorted(set(idx) | {0 if idx[0] != 0 else 1})
            pos = {g: j for j, g in enumerate(idx)}
            coords = [pontos[g] for g in idx]
            dd, tt = consultar(coords, [pos[g] for g in bo], [pos[g] for g in bd])
            for a, go in enumerate(bo):
                for b, gd in enumerate(bd):
                    dist[go][gd] = None if dd[a][b] is None else dd[a][b] / 1000.0
                    tempo[go][gd] = None if tt[a][b] is None else tt[a][b] / 60.0
            print(f"{rotulo}: bloco {k}/{total}")
            time.sleep(PAUSA)
    faltando = sum(1 for i in range(n) for j in range(n) if dist[i][j] is None)
    with open(saida, "w", encoding="utf-8") as f:
        json.dump({"n": n, "unidade_distancia": "km", "unidade_tempo": "min", "distancias": dist, "tempos": tempo}, f)
    print(f"{rotulo}: matriz {n}x{n} salva em {saida} ({faltando} pares sem rota)")


if __name__ == "__main__":
    os.chdir(os.path.dirname(os.path.abspath(__file__)))
    print("verificacao SSL desligada" if (SEM_VERIFICAR_SSL or "--sem-verificar" in sys.argv) else "verificacao SSL ligada")
    for rotulo in [a for a in sys.argv[1:] if not a.startswith("--")]:
        gerar(rotulo)
