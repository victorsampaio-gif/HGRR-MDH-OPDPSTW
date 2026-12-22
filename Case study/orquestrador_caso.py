import csv
import json
import os
import re
import subprocess
import threading
import time
from concurrent.futures import ThreadPoolExecutor

os.chdir(os.path.dirname(os.path.abspath(__file__)))
PARALELO = 5
EXE = ".exe" if os.name == "nt" else ""
HGRR = os.path.abspath("hgrr_caso" + EXE)
MBILSA_T = os.path.abspath("mbilsa_t_caso" + EXE)
SEMENTES = range(1, 11)
DIAS_PRINCIPAIS = ["tipico", "pico"]
OUTROS_DIAS = ["d20160114", "d20160317", "d20160524", "d20160711", "d20161005"]
PASTA_SAIDA = "saidas"
ARQUIVO_CSV = "resultados_caso.csv"
TRAVA = threading.Lock()


def n_req(caminho):
    with open(caminho, encoding="utf-8") as f:
        return len(json.load(f)["requests"])


def tarefas():
    t = []
    for dia in DIAS_PRINCIPAIS:
        inst = f"caso_{dia}.json"
        for s in SEMENTES:
            t.append((f"{dia}_hgrr_s{s}", HGRR, inst, [f"--semente={s}"]))
            t.append((f"{dia}_um_a_bordo_s{s}", HGRR, inst, [f"--semente={s}", "--max_reservas_bordo=1"]))
            t.append((f"{dia}_jornada10h_s{s}", HGRR, inst, [f"--semente={s}", "--duracao_max=600"]))
            t.append((f"{dia}_filtros_s{s}", HGRR, inst, [f"--semente={s}", "--filtros"]))
            t.append((f"{dia}_soft0_s{s}", HGRR, f"caso_{dia}_soft0.json", [f"--semente={s}"]))
            t.append((f"{dia}_soft60_s{s}", HGRR, f"caso_{dia}_soft60.json", [f"--semente={s}"]))
        for r in range(1, 4):
            t.append((f"{dia}_mbilsa_t_r{r}", MBILSA_T, inst, []))
    for dia in OUTROS_DIAS:
        for s in SEMENTES:
            t.append((f"{dia}_hgrr_s{s}", HGRR, f"caso_{dia}.json", [f"--semente={s}"]))
    return t


def pronto(nome):
    caminho = os.path.join(PASTA_SAIDA, f"{nome}.out")
    if not os.path.exists(caminho):
        return False
    texto = open(caminho, encoding="utf-8", errors="replace").read()
    return "FIM" in texto or "Solucao final" in texto


def ler_resultado(texto):
    custo = re.findall(r"^custo=([\d.]+)", texto, re.M) or re.findall(r"Custo total: ([\d.]+)", texto)
    atendidas = re.findall(r"^atendidos=(\d+)", texto, re.M) or [a for a, _ in re.findall(r"Requisicoes atendidas: (\d+) de (\d+)", texto)]
    veiculos = re.findall(r"^veiculos=(\d+)", texto, re.M)
    return (custo[-1] if custo else "", atendidas[-1] if atendidas else "", veiculos[-1] if veiculos else "")


def rodar(t):
    nome, exe, inst, flags = t
    tempo = 2.4 * n_req(inst)
    argumentos = [exe, inst, f"--tempo={tempo:.1f}"] + flags if exe == HGRR else [exe, inst, f"{tempo:.1f}"]
    inicio = time.time()
    with open(os.path.join(PASTA_SAIDA, f"{nome}.out"), "w", encoding="utf-8") as f:
        subprocess.run(argumentos, stdout=f, stderr=subprocess.DEVNULL)
    texto = open(os.path.join(PASTA_SAIDA, f"{nome}.out"), encoding="utf-8", errors="replace").read()
    custo, atendidas, veiculos = ler_resultado(texto)
    linha = [nome, inst, f"{tempo:.1f}", custo, atendidas, n_req(inst), veiculos, f"{time.time() - inicio:.1f}"]
    with TRAVA:
        with open(ARQUIVO_CSV, "a", newline="") as f:
            csv.writer(f).writerow(linha)
        print(time.strftime("%H:%M:%S"), *linha, flush=True)


if __name__ == "__main__":
    os.makedirs(PASTA_SAIDA, exist_ok=True)
    if not os.path.exists(ARQUIVO_CSV):
        with open(ARQUIVO_CSV, "w", newline="") as f:
            csv.writer(f).writerow(["execucao", "instancia", "limite_s", "custo", "atendidas", "total", "veiculos", "tempo_real_s"])
    todas = [t for t in tarefas() if os.path.exists(t[2])]
    pendentes = [t for t in todas if not pronto(t[0])]
    pendentes.sort(key=lambda t: -n_req(t[2]))
    total_s = sum(2.4 * n_req(t[2]) for t in pendentes)
    print(f"{len(todas)} execucoes, {len(pendentes)} pendentes, cerca de {total_s / PARALELO / 3600:.1f} h com {PARALELO} em paralelo", flush=True)
    with ThreadPoolExecutor(PARALELO) as ex:
        list(ex.map(rodar, pendentes))
    print("Concluido.")
