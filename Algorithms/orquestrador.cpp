#include <bits/stdc++.h>
#include <filesystem>
#include <cstdio>
using namespace std;
namespace fs = std::filesystem;

static const string PASTA_INSTANCIAS = "../Test instances/instancias";
static const string ARQUIVO_SAIDA    = "resultados.csv";
static const string COMPILACAO       = "g++ -O3 -std=c++17";
static const int    NUCLEOS          = 5;
static const int    REPETICOES       = 10;
static const unsigned SEMENTE_BASE   = 1000;
static const string METODOS          = "hgrr,mbilsa,mbilsa_t";
static const string PARAMETROS_EXTRA = "";

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
static const string SUFIXO_EXE = ".exe";
static const string NULO = "NUL";
#else
static const string SUFIXO_EXE = "";
static const string NULO = "/dev/null";
#endif

struct Metodo { string fonte, executavel, flags; };

static const map<string, Metodo> CATALOGO = {
    {"hgrr",     {"hgrr.cpp",     "hgrr",     ""}},
    {"rrr",      {"hgrr.cpp",     "hgrr",     "--rrr"}},
    {"mbilsa",   {"mbilsa.cpp",   "mbilsa",   ""}},
    {"mbilsa_t", {"mbilsa_t.cpp", "mbilsa_t", ""}},
};

struct Tarefa { string instancia, caminho, metodo; int repeticao; unsigned semente; };

static string ler_flag(int argc, char* argv[], const string& nome, const string& padrao) {
    string prefixo = "--" + nome + "=";
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a.rfind(prefixo, 0) == 0) return a.substr(prefixo.size());
    }
    return padrao;
}

static vector<string> dividir(const string& s, char sep) {
    vector<string> partes; string atual; stringstream ss(s);
    while (getline(ss, atual, sep)) if (!atual.empty()) partes.push_back(atual);
    return partes;
}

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

static fs::path resolver(const fs::path& base, const string& p) {
    fs::path c(p);
    if (c.is_absolute()) return c;
    if (fs::exists(c)) return fs::absolute(c);
    return base / c;
}

static long numero_no_nome(const string& nome) {
    string dig;
    for (char c : nome) { if (isdigit((unsigned char)c)) dig += c; else if (!dig.empty()) break; }
    return dig.empty() ? LONG_MAX : stol(dig);
}

static bool converter_double(const string& s, double& v) {
    char* fim = nullptr;
    v = strtod(s.c_str(), &fim);
    return fim != s.c_str() && isfinite(v);
}

static bool executar(const string& comando, double& custo) {
    FILE* p = popen(comando_shell(comando).c_str(), "r");
    if (!p) return false;
    string saida; char buf[4096];
    while (fgets(buf, sizeof(buf), p)) saida += buf;
    int status = pclose(p);
    if (status != 0) return false;
    auto linhas = dividir(saida, '\n');
    if (linhas.empty()) return false;
    string ultima = linhas.back();
    if (!ultima.empty() && ultima.back() == '\r') ultima.pop_back();
    return converter_double(ultima, custo);
}

static bool compilar(const fs::path& fontes, const fs::path& binarios, const Metodo& m) {
    fs::path fonte = fontes / m.fonte;
    fs::path exe = binarios / (m.executavel + SUFIXO_EXE);
    bool precisa = !fs::exists(exe) || (fs::exists(fonte) && fs::last_write_time(fonte) > fs::last_write_time(exe));
    if (!precisa) return true;
    if (!fs::exists(fonte)) { fprintf(stderr, "Fonte nao encontrado: %s\n", fonte.string().c_str()); return false; }
    string cmd = COMPILACAO + " -I " + aspas(fontes.string()) + " -o " + aspas(exe.string()) + " " + aspas(fonte.string());
    fprintf(stderr, "Compilando: %s\n", cmd.c_str());
    return system(comando_shell(cmd).c_str()) == 0 && fs::exists(exe);
}

int main(int argc, char* argv[]) {
    fs::path base = fs::absolute(fs::path(argv[0])).parent_path();
    if (!fs::exists(base / "hgrr.cpp") && fs::exists(fs::current_path() / "hgrr.cpp")) base = fs::current_path();

    const fs::path fontes = resolver(base, ler_flag(argc, argv, "fontes", base.string()));
    const fs::path binarios = resolver(base, ler_flag(argc, argv, "binarios", base.string()));
    const string pasta = resolver(base, ler_flag(argc, argv, "instancias", PASTA_INSTANCIAS)).string();
    const string saida = resolver(base, ler_flag(argc, argv, "saida", ARQUIVO_SAIDA)).string();
    const int nucleos = stoi(ler_flag(argc, argv, "nucleos", to_string(NUCLEOS)));
    const int repeticoes = stoi(ler_flag(argc, argv, "repeticoes", to_string(REPETICOES)));
    const unsigned semente_base = (unsigned)stoul(ler_flag(argc, argv, "semente_base", to_string(SEMENTE_BASE)));
    const string extra = ler_flag(argc, argv, "extra", PARAMETROS_EXTRA);
    const vector<string> metodos = dividir(ler_flag(argc, argv, "metodos", METODOS), ',');
    const string arquivo_execucoes = fs::path(saida).replace_extension("").string() + "_execucoes.csv";

    for (auto& m : metodos) {
        auto it = CATALOGO.find(m);
        if (it == CATALOGO.end()) { fprintf(stderr, "Metodo desconhecido: %s (use hgrr, rrr, mbilsa ou mbilsa_t)\n", m.c_str()); return 1; }
        fs::create_directories(binarios);
        if (!compilar(fontes, binarios, it->second)) { fprintf(stderr, "Falha ao compilar %s.\n", it->second.fonte.c_str()); return 1; }
    }
    if (!fs::is_directory(pasta)) { fprintf(stderr, "Pasta de instancias nao encontrada: %s\n", pasta.c_str()); return 1; }
    fprintf(stderr, "Instancias: %s\nSaida: %s\n", pasta.c_str(), saida.c_str());

    vector<pair<string,string>> instancias;
    for (auto& e : fs::directory_iterator(pasta))
        if (e.is_regular_file() && e.path().extension() == ".json")
            instancias.push_back({e.path().filename().string(), e.path().string()});
    sort(instancias.begin(), instancias.end(), [](auto& a, auto& b) {
        long na = numero_no_nome(a.first), nb = numero_no_nome(b.first);
        return na != nb ? na < nb : a.first < b.first;
    });

    set<string> concluidas;
    {
        ifstream f(saida); string linha; bool cabecalho = true;
        while (getline(f, linha)) {
            if (cabecalho) { cabecalho = false; continue; }
            auto campos = dividir(linha, ',');
            if ((int)campos.size() == 1 + (int)metodos.size()) concluidas.insert(campos[0]);
        }
    }

    map<tuple<string,string,int>, double> feitas;
    {
        ifstream f(arquivo_execucoes); string linha; bool cabecalho = true;
        while (getline(f, linha)) {
            if (cabecalho) { cabecalho = false; continue; }
            auto c = dividir(linha, ',');
            double v;
            if (c.size() >= 5 && converter_double(c[4], v)) feitas[{c[0], c[1], stoi(c[2])}] = v;
        }
    }

    bool novo_csv = !fs::exists(saida) || fs::file_size(saida) == 0;
    ofstream csv(saida, ios::app);
    if (novo_csv) {
        csv << "instancia";
        for (auto& m : metodos) csv << "," << m;
        csv << "\n" << flush;
    }
    bool novo_exec = !fs::exists(arquivo_execucoes) || fs::file_size(arquivo_execucoes) == 0;
    ofstream execs(arquivo_execucoes, ios::app);
    if (novo_exec) execs << "instancia,metodo,repeticao,semente,custo,tempo_s\n" << flush;

    mutex trava;
    map<string, map<string, vector<double>>> resultados;
    map<string, int> faltam;
    vector<Tarefa> tarefas;

    auto gravar_linha = [&](const string& inst) {
        csv << inst;
        for (auto& m : metodos) {
            auto& xs = resultados[inst][m];
            if (xs.empty()) { csv << ",NA"; continue; }
            double media = accumulate(xs.begin(), xs.end(), 0.0) / xs.size();
            csv << "," << fixed << setprecision(6) << media;
        }
        csv << "\n" << flush;
        resultados.erase(inst);
    };

    int puladas = 0;
    for (auto& [nome, caminho] : instancias) {
        if (concluidas.count(nome)) { puladas++; continue; }
        int pendentes = 0;
        for (auto& m : metodos)
            for (int rep = 0; rep < repeticoes; rep++) {
                auto it = feitas.find({nome, m, rep});
                if (it != feitas.end()) resultados[nome][m].push_back(it->second);
                else { tarefas.push_back({nome, caminho, m, rep, semente_base + (unsigned)rep}); pendentes++; }
            }
        if (pendentes == 0) gravar_linha(nome);
        else faltam[nome] = pendentes;
    }

    fprintf(stderr, "Instancias: %zu | ja concluidas: %d | execucoes pendentes: %zu | em paralelo: %d\n",
            instancias.size(), puladas, tarefas.size(), nucleos);

    atomic<size_t> proxima{0}, terminadas{0};
    auto trabalhador = [&]() {
        while (true) {
            size_t i = proxima++;
            if (i >= tarefas.size()) return;
            const Tarefa& t = tarefas[i];
            const Metodo& m = CATALOGO.at(t.metodo);
            fs::path exe = binarios / (m.executavel + SUFIXO_EXE);
            string comando = aspas(exe.string()) + " " + aspas(t.caminho) + " " + m.flags +
                             " --semente=" + to_string(t.semente) + " --silencioso " + extra + " 2>" + NULO;
            double custo = NAN; bool ok = false;
            auto inicio = chrono::steady_clock::now();
            for (int tentativa = 0; tentativa < 3 && !ok; tentativa++) ok = executar(comando, custo);
            double segundos = chrono::duration<double>(chrono::steady_clock::now() - inicio).count();

            lock_guard<mutex> g(trava);
            execs << t.instancia << "," << t.metodo << "," << t.repeticao << "," << t.semente << ","
                  << (ok ? to_string(custo) : string("NA")) << "," << fixed << setprecision(2) << segundos << "\n" << flush;
            if (ok) resultados[t.instancia][t.metodo].push_back(custo);
            else fprintf(stderr, "[FALHA] %s %s rep=%d\n", t.instancia.c_str(), t.metodo.c_str(), t.repeticao);
            size_t n = ++terminadas;
            fprintf(stderr, "[%zu/%zu] %s %s rep=%d custo=%s\n", n, tarefas.size(), t.instancia.c_str(),
                    t.metodo.c_str(), t.repeticao, ok ? to_string(custo).c_str() : "NA");
            if (--faltam[t.instancia] == 0) { gravar_linha(t.instancia); faltam.erase(t.instancia); }
        }
    };

    vector<thread> threads;
    for (int k = 0; k < max(1, nucleos); k++) threads.emplace_back(trabalhador);
    for (auto& th : threads) th.join();
    fprintf(stderr, "Concluido. Medias por instancia em %s e execucoes em %s\n", saida.c_str(), arquivo_execucoes.c_str());
    return 0;
}
