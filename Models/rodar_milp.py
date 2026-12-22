import csv
import os
import re
import subprocess
import sys
import time

pasta = os.path.dirname(os.path.abspath(__file__))
modelo = os.path.join(pasta, "modelo_matematico.py")
pasta_instancias = os.path.join(pasta, "..", "Test instances", "instancias_milp")
pasta_logs = os.path.join(pasta, "logs_milp")
arquivo_csv = os.path.join(pasta, "resultados_milp.csv")

colunas = ["instancia", "n", "variaveis_x", "variaveis_x_livres", "status", "atingiu_limite",
           "tempo_s", "objetivo", "melhor_limite", "gap_pct"]


def numero(padrao, texto):
    achados = re.findall(padrao, texto)
    if not achados:
        return None
    try:
        return float(achados[-1])
    except ValueError:
        return None


def extrair(saida, nome, tempo):
    n = numero(r"n=(\d+)", saida)
    total_x = numero(r"variaveis_x=(\d+)", saida)
    livres_x = numero(r"variaveis_x_livres=(\d+)", saida)
    status = re.findall(r"status:\s*(\S+)", saida)
    status = status[-1] if status else "erro"
    objetivo = numero(r"Best objective\s*([-\d.eE+]+)", saida)
    limite = numero(r"best bound\s*([-\d.eE+]+)", saida)
    gap = numero(r"gap\s*([-\d.eE+]+)%", saida)
    return {
        "instancia": nome,
        "n": int(n) if n is not None else "",
        "variaveis_x": int(total_x) if total_x is not None else "",
        "variaveis_x_livres": int(livres_x) if livres_x is not None else "",
        "status": status,
        "atingiu_limite": "True" if "timelimit" in status.lower() else "False",
        "tempo_s": f"{tempo:.2f}",
        "objetivo": f"{objetivo:.6f}" if objetivo is not None else "",
        "melhor_limite": f"{limite:.6f}" if limite is not None else "",
        "gap_pct": f"{gap:.4f}" if gap is not None else "",
    }


def ler_existentes():
    if not os.path.isfile(arquivo_csv):
        return []
    with open(arquivo_csv, newline="", encoding="utf-8") as f:
        return [r for r in csv.DictReader(f, delimiter=";") if r.get("status") not in ("", "erro")]


def salvar(resultados):
    with open(arquivo_csv, "w", newline="", encoding="utf-8") as f:
        escritor = csv.DictWriter(f, fieldnames=colunas, delimiter=";")
        escritor.writeheader()
        escritor.writerows(resultados)


def main():
    instancias = sorted(nome for nome in os.listdir(pasta_instancias) if nome.endswith(".json"))
    os.makedirs(pasta_logs, exist_ok=True)
    resultados = ler_existentes()
    feitas = {r["instancia"] for r in resultados}
    pendentes = [nome for nome in instancias if nome not in feitas]
    print(f"{len(feitas)} já resolvidas, {len(pendentes)} para resolver.")

    for posicao, nome in enumerate(pendentes, 1):
        print(f"[{posicao}/{len(pendentes)}] {nome} ... iniciado às {time.strftime('%H:%M:%S')}", flush=True)
        inicio = time.time()
        processo = subprocess.run([sys.executable, modelo, os.path.join(pasta_instancias, nome)], cwd=pasta,
                                  capture_output=True, text=True, encoding="utf-8", errors="replace")
        tempo = time.time() - inicio
        saida = processo.stdout + "\n" + processo.stderr
        with open(os.path.join(pasta_logs, nome.replace(".json", ".log")), "w", encoding="utf-8") as f:
            f.write(saida)
        resultado = extrair(saida, nome, tempo)
        resultados.append(resultado)
        resultados.sort(key=lambda r: r["instancia"])
        salvar(resultados)
        print(f"    status={resultado['status']}  objetivo={resultado['objetivo']}  gap={resultado['gap_pct']}%  "
              f"tempo={resultado['tempo_s']}s", flush=True)

    print(f"\nPronto. Resultados em {arquivo_csv} e logs do Gurobi em {pasta_logs}")


if __name__ == "__main__":
    main()
