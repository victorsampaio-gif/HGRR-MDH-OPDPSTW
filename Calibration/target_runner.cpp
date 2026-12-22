#include <bits/stdc++.h>
#include <filesystem>
using namespace std;
namespace fs = std::filesystem;

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
static const string SUFIXO_EXE = ".exe";
static const string NULO = "NUL";
#else
static const string SUFIXO_EXE = "";
static const string NULO = "/dev/null";
#endif

static const string EXECUTAVEL_HGRR = "hgrr";
static const string ARQUIVO_FIXOS = "parametros_fixos.txt";

static string aspas(const string& s) {
#ifdef _WIN32
    return "\"" + s + "\"";
#else
    string r = "'";
    for (char c : s) { if (c == '\'') r += "'\\''"; else r += c; }
    return r + "'";
#endif
}

static string comando_shell(const string& c) {
#ifdef _WIN32
    return "\"" + c + "\"";
#else
    return c;
#endif
}

int main(int argc, char* argv[]) {
    if (argc < 5) {
        fprintf(stderr, "Uso: target_runner <id_configuracao> <id_instancia> <semente> <instancia> [parametros...]\n");
        return 1;
    }
    fs::path base = fs::absolute(fs::path(argv[0])).parent_path();
    fs::path exe = base / (EXECUTAVEL_HGRR + SUFIXO_EXE);
    if (!fs::exists(exe)) { fprintf(stderr, "HGRR nao encontrado: %s\n", exe.string().c_str()); return 1; }

    string fixos;
    ifstream f(base / ARQUIVO_FIXOS);
    if (f) getline(f, fixos);

    unsigned long semente = strtoul(argv[3], nullptr, 10) % 2147483647UL;
    string comando = aspas(exe.string()) + " " + aspas(argv[4]) + " --semente=" + to_string(semente) + " --silencioso " + fixos;
    for (int i = 5; i < argc; i++) {
        string a = argv[i];
        if (a.rfind("--", 0) == 0) comando += " " + a;
    }
    comando += " 2>" + NULO;

    FILE* p = popen(comando_shell(comando).c_str(), "r");
    if (!p) { fprintf(stderr, "Falha ao executar: %s\n", comando.c_str()); return 1; }
    string saida, ultima; char buf[4096];
    while (fgets(buf, sizeof(buf), p)) saida += buf;
    int status = pclose(p);
    stringstream ss(saida); string linha;
    while (getline(ss, linha)) if (!linha.empty() && linha != "\r") ultima = linha;
    char* fim = nullptr;
    double custo = strtod(ultima.c_str(), &fim);
    if (status != 0 || fim == ultima.c_str() || !isfinite(custo)) {
        fprintf(stderr, "Execucao invalida (status %d): %s\nSaida: %s\n", status, comando.c_str(), saida.c_str());
        return 1;
    }
    printf("%.6f\n", custo);
    return 0;
}
