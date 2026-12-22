#include <bits/stdc++.h>
#include <nlohmann/json.hpp>
#include <fstream>
using namespace std;
using namespace std::chrono;
using json = nlohmann::json;

static double ALPHA = 0.6485;
static double BETA = 1.6374;
static double THETA = 70;
static double GAMMA = 0.8414;
static double ALPHA_CURTA = 0.2596;
static double FRACAO_LEVA_NORMAL = 0.1256;
static int TAMANHO_LEVA_MAXIMO = 13;
static int TAMANHO_LEVA = 5;
static int TOPO_VIZINHOS = 4;
static int VIZINHANCA_GLOBAL = 10;
static double CHI0 = 0.5;
static double FRACAO_TEMPO_RESFRIAMENTO = 0.65;
static int AMOSTRAS_DELTA_MEDIO = 20;
static double T_TOTAL = 0;
static bool MODO_RRR = false;
static bool MODO_ESPERA = false;
static int MAX_RESERVAS_BORDO = 0;
static double DURACAO_MAX = 0;
static bool MODO_FORA = false;
static const double PESO_FORA = 1e6;

struct Contadores {
    long long iteracoes = 0;
    double tempo_melhor = 0.0, delta_medio = 0.0, T0 = 0.0;
};
static Contadores contadores;


static high_resolution_clock::time_point tempo_inicio;

static double tempo_decorrido_s() {
    return duration_cast<microseconds>(high_resolution_clock::now() - tempo_inicio).count() / 1e6;
}


struct Requisicao {
    double quantidade; int coleta, entrega;
    double janela_ini, janela_fim, tolerancia_ini, tolerancia_fim;
    double janela_ini_coleta, janela_fim_coleta, tolerancia_ini_coleta, tolerancia_fim_coleta;
    double penalidade_antecipacao, penalidade_atraso, penalidade_antecipacao_coleta, penalidade_atraso_coleta;
};

struct Deposito { double x, y; vector<int> frota; };

struct Rota { int id, deposito_id, tipo_veiculo; vector<int> eventos; vector<double> horario_chegada, carga_acumulada, distancia_evento, penalidade_evento; double custo, penalidade; double horario_partida = 0.0; };

static int proximo_id_rota = 0;

struct Solucao { vector<Rota> rotas; double custo_total; vector<vector<int>> frota_usada; vector<int> fora; };

static vector<array<double,2>> pontos;
static vector<double> tempos_servico;
static vector<int> capacidades;
static vector<double> velocidades;
static vector<double> custos_fixos;
static vector<Deposito> depositos;
static vector<Requisicao> requisicoes;
static int num_pontos, num_requisicoes, num_depositos, num_tipos, num_vertices;
static vector<vector<double>> distancias;
static vector<vector<double>> tempos_viagem;
static bool usar_matriz = false;
static vector<vector<bool>> vizinhos_globais;
static double sigma_global;
static mt19937 rng(42);

static inline int evento_coleta(int r) { return r; }
static inline int evento_entrega(int r) { return ~r; }
static inline bool eh_coleta(int ev) { return ev >= 0; }
static inline int requisicao_do_evento(int ev) { return ev >= 0 ? ev : ~ev; }
static inline int indice_ponto(int p) { return p; }
static inline int indice_deposito(int d) { return num_pontos + d; }

static void calcular_distancias() {
    num_vertices = num_pontos + num_depositos;
    if (usar_matriz) return;
    distancias.assign(num_vertices, vector<double>(num_vertices, 0.0));
    auto coord = [&](int idx) -> pair<double,double> {
        if (idx < num_pontos) return {pontos[idx][0], pontos[idx][1]};
        int d = idx - num_pontos;
        return {depositos[d].x, depositos[d].y};
    };
    for (int i = 0; i < num_vertices; i++) {
        auto [xi, yi] = coord(i);
        for (int j = 0; j < num_vertices; j++) {
            auto [xj, yj] = coord(j);
            double dx = xi - xj, dy = yi - yj;
            distancias[i][j] = sqrt(dx*dx + dy*dy);
        }
    }
}

static void calcular_vizinhos_globais() {
    vizinhos_globais.assign(num_pontos, vector<bool>(num_pontos, false));
    for (int p = 0; p < num_pontos; p++) {
        vector<pair<double,int>> ds;
        ds.reserve(num_pontos - 1);
        for (int q = 0; q < num_pontos; q++)
            if (q != p) ds.push_back({distancias[p][q], q});
        sort(ds.begin(), ds.end());
        int lim = min(VIZINHANCA_GLOBAL, (int)ds.size());
        for (int k = 0; k < lim; k++) vizinhos_globais[p][ds[k].second] = true;
    }
}

static inline bool eh_vizinho_global(int p, int q) { return vizinhos_globais[p][q]; }

static void calcular_sigma_global() {
    double cx = 0, cy = 0;
    for (auto& p : pontos) { cx += p[0]; cy += p[1]; }
    cx /= num_pontos; cy /= num_pontos;
    vector<double> ds;
    for (auto& p : pontos) ds.push_back(hypot(p[0]-cx, p[1]-cy));
    double media = 0;
    for (double d : ds) media += d;
    media /= num_pontos;
    double var = 0;
    for (double d : ds) var += (d-media)*(d-media);
    sigma_global = sqrt(var / num_pontos);
}

static inline double penalidade_janela(int r, double t, bool coleta) {
    double lo = coleta ? requisicoes[r].janela_ini_coleta : requisicoes[r].janela_ini;
    double hi = coleta ? requisicoes[r].janela_fim_coleta : requisicoes[r].janela_fim;
    double pi_e = coleta ? requisicoes[r].penalidade_antecipacao_coleta : requisicoes[r].penalidade_antecipacao;
    double pi_l = coleta ? requisicoes[r].penalidade_atraso_coleta : requisicoes[r].penalidade_atraso;
    if (t < lo) return pi_e * (lo - t);
    if (t > hi) return pi_l * (t - hi);
    return 0.0;
}

static inline bool janela_inviavel(int r, double t, bool coleta) {
    double lo = coleta ? requisicoes[r].janela_ini_coleta : requisicoes[r].janela_ini;
    double hi = coleta ? requisicoes[r].janela_fim_coleta : requisicoes[r].janela_fim;
    double tlo = coleta ? requisicoes[r].tolerancia_ini_coleta : requisicoes[r].tolerancia_ini;
    double thi = coleta ? requisicoes[r].tolerancia_fim_coleta : requisicoes[r].tolerancia_fim;
    return (t < lo - tlo - 1e-9) || (t > hi + thi + 1e-9);
}

static int ponto_do_evento(int ev) {
    int r = requisicao_do_evento(ev);
    return eh_coleta(ev) ? requisicoes[r].coleta : requisicoes[r].entrega;
}

static pair<double,double> coordenada_evento(int ev) {
    int p = ponto_do_evento(ev);
    return {pontos[p][0], pontos[p][1]};
}

static pair<double,double> coordenada_deposito(int d) { return {depositos[d].x, depositos[d].y}; }

static bool recalcular_rota_a_partir(Rota& rt, int a_partir_de, double capacidade) {
    int n = (int)rt.eventos.size();
    if (n == 0) { rt.custo = 0.0; rt.penalidade = 0.0; rt.horario_chegada.clear(); rt.carga_acumulada.clear(); rt.distancia_evento.clear(); rt.penalidade_evento.clear(); return true; }
    rt.horario_chegada.resize(n);
    rt.carga_acumulada.resize(n);
    rt.distancia_evento.resize(n);
    rt.penalidade_evento.resize(n);
    double velocidade = velocidades[rt.tipo_veiculo];
    auto indice_anterior = [&](int k) -> int {
        if (k == 0) return indice_deposito(rt.deposito_id);
        return indice_ponto(ponto_do_evento(rt.eventos[k-1]));
    };
    if (a_partir_de == 0) {
        int ev0 = rt.eventos[0];
        int r0 = requisicao_do_evento(ev0);
        int p0 = indice_ponto(ponto_do_evento(ev0));
        double tau0 = (usar_matriz ? tempos_viagem[indice_deposito(rt.deposito_id)][p0] : distancias[indice_deposito(rt.deposito_id)][p0]) / velocidade;
        double lo0 = eh_coleta(ev0) ? requisicoes[r0].janela_ini_coleta : requisicoes[r0].janela_ini;
        rt.horario_partida = lo0 - tau0;
    }
    double t_partida = (a_partir_de == 0) ? rt.horario_partida : rt.horario_chegada[a_partir_de-1] + tempos_servico[ponto_do_evento(rt.eventos[a_partir_de-1])];
    double carga = (a_partir_de == 0) ? 0.0 : rt.carga_acumulada[a_partir_de-1];
    double soma_dist = 0.0;
    for (int k = 0; k < a_partir_de; k++) soma_dist += rt.distancia_evento[k];
    int a_bordo = 0;
    if (MAX_RESERVAS_BORDO > 0) for (int k = 0; k < a_partir_de; k++) a_bordo += eh_coleta(rt.eventos[k]) ? 1 : -1;
    double pen = 0.0;
    for (int k = 0; k < a_partir_de; k++) pen += rt.penalidade_evento[k];
    for (int k = a_partir_de; k < n; k++) {
        int ev = rt.eventos[k];
        int r = requisicao_do_evento(ev);
        int pt = ponto_do_evento(ev);
        double d = distancias[indice_anterior(k)][indice_ponto(pt)];
        double tau = (usar_matriz ? tempos_viagem[indice_anterior(k)][indice_ponto(pt)] : d) / velocidade;
        double t_chegada = t_partida + tau;
        if (MODO_ESPERA) t_chegada = max(t_chegada, eh_coleta(ev) ? requisicoes[r].janela_ini_coleta : requisicoes[r].janela_ini);
        carga += eh_coleta(ev) ? requisicoes[r].quantidade : -requisicoes[r].quantidade;
        if (carga < -1e-9 || carga > capacidade + 1e-9) return false;
        if (MAX_RESERVAS_BORDO > 0) { a_bordo += eh_coleta(ev) ? 1 : -1; if (a_bordo > MAX_RESERVAS_BORDO) return false; }
        if (janela_inviavel(r, t_chegada, eh_coleta(ev))) return false;
        rt.horario_chegada[k] = t_chegada;
        rt.carga_acumulada[k] = carga;
        rt.distancia_evento[k] = d;
        double penalidade_evento = penalidade_janela(r, t_chegada, eh_coleta(ev));
        rt.penalidade_evento[k] = penalidade_evento;
        soma_dist += d;
        pen += penalidade_evento;
        t_partida = t_chegada + tempos_servico[pt];
    }
    if (DURACAO_MAX > 0 && t_partida - rt.horario_partida > DURACAO_MAX + 1e-9) return false;
    rt.custo = soma_dist;
    rt.penalidade = pen;
    return true;
}

static bool recalcular_rota(Rota& rt) { return recalcular_rota_a_partir(rt, 0, capacidades[rt.tipo_veiculo]); }

static inline double custo_rota(const Rota& rt) { return rt.custo + rt.penalidade; }

static double custo_solucao(const Solucao& sol) {
    double c = 0.0;
    for (auto& rt : sol.rotas) {
        c += custo_rota(rt);
        if (!rt.eventos.empty()) c += custos_fixos[rt.tipo_veiculo];
    }
    return c;
}

static double melhor_insercao(const Rota& rt, int r, int& pos_coleta, int& pos_entrega) {
    int n = (int)rt.eventos.size();
    double capacidade = capacidades[rt.tipo_veiculo];
    double melhor = 1e18;
    pos_coleta = -1; pos_entrega = -1;
    for (int ip = 0; ip <= n; ip++) {
        for (int id = ip+1; id <= n+1; id++) {
            Rota tmp = rt;
            tmp.eventos.insert(tmp.eventos.begin() + ip, evento_coleta(r));
            tmp.eventos.insert(tmp.eventos.begin() + id, evento_entrega(r));
            if (!recalcular_rota_a_partir(tmp, ip, capacidade)) continue;
            double delta = custo_rota(tmp) - custo_rota(rt);
            if (delta < melhor) { melhor = delta; pos_coleta = ip; pos_entrega = id; }
        }
    }
    return melhor;
}

static Solucao construir_com_ordem(const vector<int>& ordem, vector<int>& falhas) {
    Solucao sol;
    sol.frota_usada.assign(num_depositos, vector<int>(num_tipos, 0));
    falhas.clear();
    for (int r : ordem) {
        double melhor_delta_existente = 1e18;
        int melhor_rota = -1, melhor_ip = -1, melhor_id = -1;
        for (int ri = 0; ri < (int)sol.rotas.size(); ri++) {
            int ip, id;
            double dc = melhor_insercao(sol.rotas[ri], r, ip, id);
            if (dc < melhor_delta_existente) { melhor_delta_existente = dc; melhor_rota = ri; melhor_ip = ip; melhor_id = id; }
        }
        double melhor_custo_novo = 1e18;
        int melhor_deposito = -1, melhor_tipo = -1;
        for (int d = 0; d < num_depositos; d++) {
            for (int t = 0; t < num_tipos; t++) {
                if (sol.frota_usada[d][t] >= depositos[d].frota[t]) continue;
                if (capacidades[t] < requisicoes[r].quantidade) continue;
                Rota tmp; tmp.deposito_id = d; tmp.tipo_veiculo = t;
                tmp.eventos = {evento_coleta(r), evento_entrega(r)};
                if (!recalcular_rota(tmp)) continue;
                double c = custo_rota(tmp) + custos_fixos[t];
                if (c < melhor_custo_novo) { melhor_custo_novo = c; melhor_deposito = d; melhor_tipo = t; }
            }
        }
        if (melhor_deposito >= 0 && melhor_custo_novo < melhor_delta_existente) {
            Rota nova; nova.id = proximo_id_rota++; nova.deposito_id = melhor_deposito; nova.tipo_veiculo = melhor_tipo;
            nova.eventos = {evento_coleta(r), evento_entrega(r)};
            recalcular_rota(nova);
            sol.frota_usada[melhor_deposito][melhor_tipo]++;
            sol.rotas.push_back(nova);
        } else if (melhor_rota >= 0) {
            Rota& rt = sol.rotas[melhor_rota];
            rt.eventos.insert(rt.eventos.begin() + melhor_ip, evento_coleta(r));
            rt.eventos.insert(rt.eventos.begin() + melhor_id, evento_entrega(r));
            recalcular_rota(rt);
        } else if (melhor_deposito >= 0) {
            Rota nova; nova.id = proximo_id_rota++; nova.deposito_id = melhor_deposito; nova.tipo_veiculo = melhor_tipo;
            nova.eventos = {evento_coleta(r), evento_entrega(r)};
            recalcular_rota(nova);
            sol.frota_usada[melhor_deposito][melhor_tipo]++;
            sol.rotas.push_back(nova);
        } else {
            falhas.push_back(r);
        }
    }
    sol.custo_total = custo_solucao(sol);
    return sol;
}

static vector<int> nao_atendidas;

static Solucao construir_solucao_inicial() {
    vector<int> ordem(num_requisicoes);
    iota(ordem.begin(), ordem.end(), 0);
    sort(ordem.begin(), ordem.end(), [](int a, int b){ return requisicoes[a].quantidade > requisicoes[b].quantidade; });
    Solucao sol = construir_com_ordem(ordem, nao_atendidas);
    sol.fora = nao_atendidas;
    return sol;
}

static double custo_ext(const Solucao& s) { return s.custo_total + PESO_FORA * (double)s.fora.size(); }

static bool inserir_livre(Solucao& sol, int r) {
    double melhor_delta = 1e18; int melhor_rota = -1, melhor_ip = -1, melhor_id = -1;
    for (int ri = 0; ri < (int)sol.rotas.size(); ri++) {
        int ip, id;
        double dc = melhor_insercao(sol.rotas[ri], r, ip, id);
        if (ip >= 0 && dc < melhor_delta) { melhor_delta = dc; melhor_rota = ri; melhor_ip = ip; melhor_id = id; }
    }
    double melhor_novo = 1e18; int melhor_deposito = -1, melhor_tipo = -1;
    for (int d = 0; d < num_depositos; d++) {
        for (int t = 0; t < num_tipos; t++) {
            if (sol.frota_usada[d][t] >= depositos[d].frota[t]) continue;
            if (capacidades[t] < requisicoes[r].quantidade) continue;
            Rota tmp; tmp.deposito_id = d; tmp.tipo_veiculo = t;
            tmp.eventos = {evento_coleta(r), evento_entrega(r)};
            if (!recalcular_rota(tmp)) continue;
            double c = custo_rota(tmp) + custos_fixos[t];
            if (c < melhor_novo) { melhor_novo = c; melhor_deposito = d; melhor_tipo = t; }
        }
    }
    if (melhor_deposito >= 0 && melhor_novo < melhor_delta) {
        Rota nova; nova.id = proximo_id_rota++; nova.deposito_id = melhor_deposito; nova.tipo_veiculo = melhor_tipo;
        nova.eventos = {evento_coleta(r), evento_entrega(r)};
        recalcular_rota(nova);
        sol.frota_usada[melhor_deposito][melhor_tipo]++;
        sol.rotas.push_back(nova);
    } else if (melhor_rota >= 0) {
        Rota& rt = sol.rotas[melhor_rota];
        rt.eventos.insert(rt.eventos.begin() + melhor_ip, evento_coleta(r));
        rt.eventos.insert(rt.eventos.begin() + melhor_id, evento_entrega(r));
        recalcular_rota(rt);
    } else {
        return false;
    }
    sol.custo_total = custo_solucao(sol);
    return true;
}

static void inserir_fora(Solucao& sol) {
    if (sol.fora.empty()) return;
    vector<int> ordem = sol.fora;
    stable_sort(ordem.begin(), ordem.end(), [](int a, int b){ return requisicoes[a].quantidade > requisicoes[b].quantidade; });
    vector<int> restantes;
    for (int r : ordem) if (!inserir_livre(sol, r)) restantes.push_back(r);
    sol.fora = restantes;
}

static pair<double,double> centroide(const Rota& rt) {
    double cx = 0, cy = 0;
    for (int ev : rt.eventos) { auto [x,y] = coordenada_evento(ev); cx += x; cy += y; }
    int n = (int)rt.eventos.size();
    return {cx/n, cy/n};
}

static double sigma_rota(const Rota& rt) {
    if (rt.eventos.size() < 2) return 0.0;
    auto [cx, cy] = centroide(rt);
    int n = (int)rt.eventos.size();
    vector<double> ds;
    for (int ev : rt.eventos) { auto [x,y] = coordenada_evento(ev); ds.push_back(hypot(x-cx, y-cy)); }
    double media = 0;
    for (double d : ds) media += d;
    media /= n;
    double var = 0;
    for (double d : ds) var += (d-media)*(d-media);
    return sqrt(var / n);
}

static bool segmentos_se_cruzam(double ax, double ay, double bx, double by, double cx, double cy, double dx, double dy) {
    if (max(ax,bx) < min(cx,dx) - 1e-9) return false;
    if (min(ax,bx) > max(cx,dx) + 1e-9) return false;
    if (max(ay,by) < min(cy,dy) - 1e-9) return false;
    if (min(ay,by) > max(cy,dy) + 1e-9) return false;
    auto sentido = [](double ax, double ay, double bx, double by, double cx, double cy) {
        return (cy-ay)*(bx-ax) > (by-ay)*(cx-ax);
    };
    return (sentido(ax,ay,cx,cy,dx,dy) != sentido(bx,by,cx,cy,dx,dy)) && (sentido(ax,ay,bx,by,cx,cy) != sentido(ax,ay,bx,by,dx,dy));
}

enum class TipoHotspot { CRUZAMENTO, ROTA_LONGA, DISPERSAO, ZIGZAG, CARGA_CRITICA, ROTA_CURTA };

struct Hotspot { TipoHotspot tipo; set<int> requisicoes; int id_rota_origem, id_rota_sugerida, posicao_zigzag; };


struct Limiares { double custo_medio, requisicoes_medio; };

static Limiares calcular_limiares(const Solucao& sol) {
    Limiares lim{0,0};
    int R = (int)sol.rotas.size();
    if (R == 0) return lim;
    double soma_custo = 0, soma_req = 0;
    for (auto& rt : sol.rotas) { soma_custo += custo_rota(rt); soma_req += (int)rt.eventos.size()/2; }
    lim.custo_medio = soma_custo / R;
    lim.requisicoes_medio = soma_req / R;
    return lim;
}

static int dono_do_ponto_mais_carregado(const Rota& rt, int pos) {
    set<int> abertas;
    for (int k = 0; k <= pos; k++) {
        int ev = rt.eventos[k];
        int r = requisicao_do_evento(ev);
        if (eh_coleta(ev)) abertas.insert(r); else abertas.erase(r);
    }
    int melhor_r = -1; double melhor_qtd = -1;
    for (int r : abertas) if (requisicoes[r].quantidade > melhor_qtd) { melhor_qtd = requisicoes[r].quantidade; melhor_r = r; }
    return melhor_r;
}

static vector<Hotspot> detectar_hotspots(const Solucao& sol) {
    vector<Hotspot> hotspots;
    int R = (int)sol.rotas.size();
    if (R == 0) return hotspots;
    Limiares lim = calcular_limiares(sol);
    double theta_rad = THETA * acos(-1.0) / 180.0;
    vector<pair<double,double>> cents(R);
    for (int i = 0; i < R; i++) cents[i] = centroide(sol.rotas[i]);

    for (int i = 0; i < R; i++) {
        const Rota& ri = sol.rotas[i];
        int ni = (int)ri.eventos.size();
        for (int j = i+1; j < R; j++) {
            const Rota& rj = sol.rotas[j];
            int nj = (int)rj.eventos.size();
            for (int si = 0; si < ni; si++) {
                auto [ax,ay] = (si == 0) ? coordenada_deposito(ri.deposito_id) : coordenada_evento(ri.eventos[si-1]);
                auto [bx,by] = coordenada_evento(ri.eventos[si]);
                for (int sj = 0; sj < nj; sj++) {
                    auto [cx,cy] = (sj == 0) ? coordenada_deposito(rj.deposito_id) : coordenada_evento(rj.eventos[sj-1]);
                    auto [dx,dy] = coordenada_evento(rj.eventos[sj]);
                    if (!segmentos_se_cruzam(ax,ay,bx,by,cx,cy,dx,dy)) continue;
                    Hotspot h; h.tipo = TipoHotspot::CRUZAMENTO; h.id_rota_origem = ri.id; h.id_rota_sugerida = -1; h.posicao_zigzag = -1;
                    if (si > 0) h.requisicoes.insert(requisicao_do_evento(ri.eventos[si-1]));
                    h.requisicoes.insert(requisicao_do_evento(ri.eventos[si]));
                    if (sj > 0) h.requisicoes.insert(requisicao_do_evento(rj.eventos[sj-1]));
                    h.requisicoes.insert(requisicao_do_evento(rj.eventos[sj]));
                    hotspots.push_back(h);
                }
            }
        }
    }

    for (int i = 0; i < R; i++) {
        const Rota& rt = sol.rotas[i];
        if (custo_rota(rt) <= lim.custo_medio * (1.0 + ALPHA)) continue;
        int n = (int)rt.eventos.size();
        int melhor_k = -1; double maior_permanencia = -1;
        map<int,int> pos_coleta, pos_entrega;
        for (int k = 0; k < n; k++) {
            int ev = rt.eventos[k]; int r = requisicao_do_evento(ev);
            if (eh_coleta(ev)) pos_coleta[r] = k; else pos_entrega[r] = k;
        }
        for (auto& [r, kc] : pos_coleta) {
            double permanencia = rt.horario_chegada[pos_entrega[r]] - rt.horario_chegada[kc];
            if (permanencia > maior_permanencia) { maior_permanencia = permanencia; melhor_k = r; }
        }
        if (melhor_k < 0) continue;
        Hotspot h; h.tipo = TipoHotspot::ROTA_LONGA; h.id_rota_origem = rt.id; h.id_rota_sugerida = -1; h.posicao_zigzag = -1;
        h.requisicoes.insert(melhor_k);
        int p_coleta = requisicoes[melhor_k].coleta, p_entrega = requisicoes[melhor_k].entrega;
        for (auto& [r, kc] : pos_coleta) {
            if (requisicoes[r].coleta == p_coleta || requisicoes[r].coleta == p_entrega) h.requisicoes.insert(r);
            if (requisicoes[r].entrega == p_coleta || requisicoes[r].entrega == p_entrega) h.requisicoes.insert(r);
        }
        hotspots.push_back(h);
    }

    for (int i = 0; i < R; i++) {
        double sr = sigma_rota(sol.rotas[i]);
        if (sigma_global < 1e-9 || sr / sigma_global <= BETA) continue;
        auto [cx, cy] = cents[i];
        const Rota& rt = sol.rotas[i];
        double maior_d = -1; int req_mais_longe = -1;
        for (int ev : rt.eventos) {
            auto [x,y] = coordenada_evento(ev);
            double d = hypot(x-cx, y-cy);
            if (d > maior_d) { maior_d = d; req_mais_longe = requisicao_do_evento(ev); }
        }
        int rota_mais_proxima = -1; double dmin = 1e18;
        for (int j = 0; j < R; j++) {
            if (j == i) continue;
            double d = hypot(cents[i].first-cents[j].first, cents[i].second-cents[j].second);
            if (d < dmin) { dmin = d; rota_mais_proxima = j; }
        }
        Hotspot h; h.tipo = TipoHotspot::DISPERSAO; h.id_rota_origem = rt.id; h.id_rota_sugerida = (rota_mais_proxima>=0 ? sol.rotas[rota_mais_proxima].id : -1); h.posicao_zigzag = -1;
        h.requisicoes.insert(req_mais_longe);
        hotspots.push_back(h);
    }

    for (int i = 0; i < R; i++) {
        const Rota& rt = sol.rotas[i];
        int n = (int)rt.eventos.size();
        for (int k = 0; k < n; k++) {
            auto [ax,ay] = (k == 0) ? coordenada_deposito(rt.deposito_id) : coordenada_evento(rt.eventos[k-1]);
            auto [bx,by] = coordenada_evento(rt.eventos[k]);
            auto [cx,cy] = (k == n-1) ? coordenada_deposito(rt.deposito_id) : coordenada_evento(rt.eventos[k+1]);
            double v1x = ax-bx, v1y = ay-by, v2x = cx-bx, v2y = cy-by;
            double n1 = hypot(v1x,v1y), n2 = hypot(v2x,v2y);
            if (n1 < 1e-9 || n2 < 1e-9) continue;
            double cosang = max(-1.0, min(1.0, (v1x*v2x+v1y*v2y)/(n1*n2)));
            if (acos(cosang) >= theta_rad) continue;
            Hotspot h; h.tipo = TipoHotspot::ZIGZAG; h.id_rota_origem = rt.id; h.id_rota_sugerida = -1; h.posicao_zigzag = k;
            hotspots.push_back(h);
        }
    }

    for (int i = 0; i < R; i++) {
        const Rota& rt = sol.rotas[i];
        double cap = capacidades[rt.tipo_veiculo];
        if (cap < 1e-9) continue;
        int n = (int)rt.carga_acumulada.size();
        for (int k = 0; k < n; k++) {
            double carga = rt.carga_acumulada[k];
            if (carga / cap <= GAMMA) continue;
            bool sobe_ou_igual_antes = (k == 0) || (carga >= rt.carga_acumulada[k-1]);
            bool desce_depois = (k == n-1) || (carga >= rt.carga_acumulada[k+1]);
            bool eh_pico_de_verdade = (k == 0 || carga > rt.carga_acumulada[k-1]) && desce_depois;
            if (!sobe_ou_igual_antes || !eh_pico_de_verdade) continue;
            int r = dono_do_ponto_mais_carregado(rt, k);
            if (r < 0) continue;
            Hotspot h; h.tipo = TipoHotspot::CARGA_CRITICA; h.id_rota_origem = rt.id; h.id_rota_sugerida = -1; h.posicao_zigzag = -1;
            h.requisicoes.insert(r);
            hotspots.push_back(h);
        }
    }

    double limiar_curta = lim.requisicoes_medio * (1.0 - ALPHA_CURTA);
    for (int i = 0; i < R; i++) {
        int n_req = (int)sol.rotas[i].eventos.size() / 2;
        if ((double)n_req >= limiar_curta) continue;
        double dmin = 1e18; int mais_proxima = -1;
        for (int j = 0; j < R; j++) {
            if (j == i) continue;
            double d = hypot(cents[i].first-cents[j].first, cents[i].second-cents[j].second);
            if (d < dmin) { dmin = d; mais_proxima = j; }
        }
        Hotspot h; h.tipo = TipoHotspot::ROTA_CURTA; h.id_rota_origem = sol.rotas[i].id; h.id_rota_sugerida = (mais_proxima>=0 ? sol.rotas[mais_proxima].id : -1); h.posicao_zigzag = -1;
        for (int ev : sol.rotas[i].eventos) if (eh_coleta(ev)) h.requisicoes.insert(requisicao_do_evento(ev));
        hotspots.push_back(h);
    }

    return hotspots;
}

struct Etiqueta { TipoHotspot tipo; int id_rota_origem, id_rota_sugerida; };

static map<int, vector<Etiqueta>> montar_pool(const vector<Hotspot>& hotspots) {
    map<int, vector<Etiqueta>> pool;
    for (auto& h : hotspots) {
        if (h.tipo == TipoHotspot::ZIGZAG) continue;
        for (int r : h.requisicoes) {
            bool ja_tem = false;
            for (auto& et : pool[r]) if (et.tipo == h.tipo) { ja_tem = true; break; }
            if (!ja_tem) pool[r].push_back({h.tipo, h.id_rota_origem, h.id_rota_sugerida});
        }
    }
    return pool;
}

static vector<pair<int,Etiqueta>> sortear_leva(map<int, vector<Etiqueta>>& pool, const vector<Hotspot>& hotspots) {
    map<int, double> peso;
    array<double,6> total_tipo{};
    for (auto& h : hotspots)
        if (h.tipo != TipoHotspot::ZIGZAG) total_tipo[(int)h.tipo] += (double)h.requisicoes.size();
    for (auto& h : hotspots) {
        if (h.tipo == TipoHotspot::ZIGZAG) continue;
        for (int r : h.requisicoes) peso[r] += 1.0 / total_tipo[(int)h.tipo];
    }
    uniform_real_distribution<double> u01(1e-12, 1.0);
    vector<pair<double,int>> chaves;
    for (auto& [r, ets] : pool) {
        double w = max(1e-9, peso[r]);
        chaves.push_back({log(u01(rng)) / w, r});
    }
    sort(chaves.begin(), chaves.end(), greater<pair<double,int>>());
    int tamanho = min((int)chaves.size(), TAMANHO_LEVA);
    vector<pair<int,Etiqueta>> leva;
    for (int i = 0; i < tamanho; i++) {
        int r = chaves[i].second;
        auto& ets = pool[r];
        Etiqueta escolhida = ets[uniform_int_distribution<int>(0, (int)ets.size()-1)(rng)];
        leva.push_back({r, escolhida});
    }
    return leva;
}

static int localizar_rota_por_id(const Solucao& sol, int id) {
    if (id < 0) return -1;
    for (int i = 0; i < (int)sol.rotas.size(); i++) if (sol.rotas[i].id == id) return i;
    return -1;
}

static int localizar_rota_da_requisicao(const Solucao& sol, int r) {
    for (int i = 0; i < (int)sol.rotas.size(); i++)
        for (int ev : sol.rotas[i].eventos)
            if (requisicao_do_evento(ev) == r) return i;
    return -1;
}

static bool remover_requisicao(Solucao& sol, int r) {
    int idx = localizar_rota_da_requisicao(sol, r);
    if (idx < 0) return false;
    Rota& rt = sol.rotas[idx];
    double custo_antes = custo_rota(rt);
    int primeira_afetada = (int)rt.eventos.size();
    vector<int> novos;
    for (int k = 0; k < (int)rt.eventos.size(); k++) {
        if (requisicao_do_evento(rt.eventos[k]) == r) { primeira_afetada = min(primeira_afetada, k); continue; }
        novos.push_back(rt.eventos[k]);
    }
    if (novos.empty()) {
        sol.custo_total -= custo_antes + custos_fixos[rt.tipo_veiculo];
        sol.frota_usada[rt.deposito_id][rt.tipo_veiculo]--;
        sol.rotas.erase(sol.rotas.begin() + idx);
        return true;
    }
    Rota tmp = rt;
    tmp.eventos = novos;
    if (!recalcular_rota_a_partir(tmp, min(primeira_afetada, (int)tmp.eventos.size()), capacidades[tmp.tipo_veiculo])) return false;
    rt = tmp;
    sol.custo_total += custo_rota(rt) - custo_antes;
    return true;
}

static double g_tempo_ultima_melhoria = 0.0;

static double PROB_ESCAPE_MAXIMA = 0.3;
static double TEMPO_PARA_PROB_MAXIMA = 5.0;
static double FRACAO_ESCAPE = 0.15;
static int QTD_ESCAPE_MINIMO = 3;
static int QTD_ESCAPE_MAXIMO = 12;

static double calcular_prob_escape() {
    double tempo_estagnado = tempo_decorrido_s() - g_tempo_ultima_melhoria;
    if (tempo_estagnado <= 0) return 0.0;
    return min(PROB_ESCAPE_MAXIMA, PROB_ESCAPE_MAXIMA * tempo_estagnado / TEMPO_PARA_PROB_MAXIMA);
}

static vector<int> candidatos_insercao_coleta(const Rota& rt, int ponto_coleta) {
    int n = (int)rt.eventos.size();
    if (n == 0) return {0};
    vector<pair<double,int>> ranking;
    for (int k = 0; k < n; k++)
        ranking.push_back({distancias[indice_ponto(ponto_do_evento(rt.eventos[k]))][indice_ponto(ponto_coleta)], k});
    sort(ranking.begin(), ranking.end());
    set<int> candidatos;
    int lim = min(TOPO_VIZINHOS, (int)ranking.size());
    for (int i = 0; i < lim; i++) { candidatos.insert(ranking[i].second); candidatos.insert(ranking[i].second + 1); }

    static uniform_real_distribution<double> sorteio_escape(0.0, 1.0);
    if (lim < (int)ranking.size() && sorteio_escape(rng) < calcular_prob_escape()) {
        int qtd_extra = min(QTD_ESCAPE_MAXIMO, max(QTD_ESCAPE_MINIMO, (int)(n * FRACAO_ESCAPE)));
        vector<int> sobras;
        for (int i = lim; i < (int)ranking.size(); i++) sobras.push_back(ranking[i].second);
        shuffle(sobras.begin(), sobras.end(), rng);
        int qtd = min(qtd_extra, (int)sobras.size());
        for (int i = 0; i < qtd; i++) { candidatos.insert(sobras[i]); candidatos.insert(sobras[i] + 1); }
    }
    return vector<int>(candidatos.begin(), candidatos.end());
}

static vector<int> candidatos_insercao_entrega(const Rota& rt_com_coleta, int pos_coleta, int ponto_entrega) {
    int n = (int)rt_com_coleta.eventos.size();
    vector<pair<double,int>> ranking;
    for (int k = pos_coleta + 1; k < n; k++)
        ranking.push_back({distancias[indice_ponto(ponto_do_evento(rt_com_coleta.eventos[k]))][indice_ponto(ponto_entrega)], k});
    sort(ranking.begin(), ranking.end());
    set<int> candidatos; candidatos.insert(pos_coleta + 1);
    int lim = min(TOPO_VIZINHOS, (int)ranking.size());
    for (int i = 0; i < lim; i++) { candidatos.insert(ranking[i].second); candidatos.insert(ranking[i].second + 1); }

    static uniform_real_distribution<double> sorteio_escape2(0.0, 1.0);
    if (lim < (int)ranking.size() && sorteio_escape2(rng) < calcular_prob_escape()) {
        int qtd_extra = min(QTD_ESCAPE_MAXIMO, max(QTD_ESCAPE_MINIMO, (int)((n - 1) * FRACAO_ESCAPE)));
        vector<int> sobras;
        for (int i = lim; i < (int)ranking.size(); i++) sobras.push_back(ranking[i].second);
        shuffle(sobras.begin(), sobras.end(), rng);
        int qtd = min(qtd_extra, (int)sobras.size());
        for (int i = 0; i < qtd; i++) { candidatos.insert(sobras[i]); candidatos.insert(sobras[i] + 1); }
    }
    return vector<int>(candidatos.begin(), candidatos.end());
}

static bool rota_eh_pertinente(const Rota& rt, int ponto_coleta, int ponto_entrega, int id_preferida) {
    if (rt.id == id_preferida) return true;
    for (int ev : rt.eventos) {
        int p = ponto_do_evento(ev);
        if (eh_vizinho_global(ponto_coleta, p) || eh_vizinho_global(ponto_entrega, p)) return true;
    }
    return false;
}

static inline double carga_max_intervalo(const vector<double>& carga_acumulada, int l, int r) {
    if (l >= r) return -1e18;
    double m = carga_acumulada[l];
    for (int i = l + 1; i < r; i++) m = max(m, carga_acumulada[i]);
    return m;
}

static bool abrir_nova_rota(Solucao& sol, int r) {
    double melhor_custo_novo = 1e18; int melhor_deposito = -1, melhor_tipo = -1;
    for (int d = 0; d < num_depositos; d++) {
        for (int t = 0; t < num_tipos; t++) {
            if (sol.frota_usada[d][t] >= depositos[d].frota[t]) continue;
            if (capacidades[t] < requisicoes[r].quantidade) continue;
            Rota tmp; tmp.deposito_id = d; tmp.tipo_veiculo = t;
            tmp.eventos = {evento_coleta(r), evento_entrega(r)};
            if (!recalcular_rota(tmp)) continue;
            double c = custo_rota(tmp) + custos_fixos[t];
            if (c < melhor_custo_novo) { melhor_custo_novo = c; melhor_deposito = d; melhor_tipo = t; }
        }
    }
    if (melhor_deposito < 0) return false;
    Rota nova; nova.id = proximo_id_rota++; nova.deposito_id = melhor_deposito; nova.tipo_veiculo = melhor_tipo;
    nova.eventos = {evento_coleta(r), evento_entrega(r)};
    recalcular_rota(nova);
    sol.custo_total += custo_rota(nova) + custos_fixos[melhor_tipo];
    sol.frota_usada[melhor_deposito][melhor_tipo]++;
    sol.rotas.push_back(nova);
    return true;
}

static bool reconstruir_requisicao(Solucao& sol, int r, const Etiqueta& etiqueta) {
    int ponto_coleta = requisicoes[r].coleta, ponto_entrega = requisicoes[r].entrega;
    int id_proibido = (etiqueta.tipo == TipoHotspot::ROTA_LONGA || etiqueta.tipo == TipoHotspot::CARGA_CRITICA) ? etiqueta.id_rota_origem : -1;
    int id_preferida = (etiqueta.tipo == TipoHotspot::DISPERSAO || etiqueta.tipo == TipoHotspot::ROTA_CURTA) ? etiqueta.id_rota_sugerida : -1;

    double melhor_delta = 1e18; int melhor_rota_idx = -1; Rota melhor_rota;
    for (int idx = 0; idx < (int)sol.rotas.size(); idx++) {
        if (sol.rotas[idx].id == id_proibido) continue;
        if (!rota_eh_pertinente(sol.rotas[idx], ponto_coleta, ponto_entrega, id_preferida)) continue;
        const Rota& rt = sol.rotas[idx];
        double capacidade = capacidades[rt.tipo_veiculo];
        for (int ip : candidatos_insercao_coleta(rt, ponto_coleta)) {
            Rota tmp = rt;
            tmp.eventos.insert(tmp.eventos.begin() + ip, evento_coleta(r));
            for (int id_ : candidatos_insercao_entrega(tmp, ip, ponto_entrega)) {
                int orig_r_id = id_ - 1;
                if (orig_r_id > ip) {
                    double carga_max = carga_max_intervalo(rt.carga_acumulada, ip, orig_r_id) + requisicoes[r].quantidade;
                    if (carga_max > capacidade + 1e-9) continue;
                }
                Rota tmp2 = tmp;
                tmp2.eventos.insert(tmp2.eventos.begin() + id_, evento_entrega(r));
                if (!recalcular_rota_a_partir(tmp2, ip, capacidade)) continue;
                double delta = custo_rota(tmp2) - custo_rota(rt);
                if (delta < melhor_delta) { melhor_delta = delta; melhor_rota_idx = idx; melhor_rota = tmp2; }
            }
        }
    }

    if (melhor_rota_idx >= 0) {
        sol.custo_total += melhor_delta;
        sol.rotas[melhor_rota_idx] = melhor_rota;
        return true;
    }

    return abrir_nova_rota(sol, r);
}


static bool par_em_ordem(const Rota& rt, int requisicao_movida) {
    int pos_coleta = -1, pos_entrega = -1;
    for (int k = 0; k < (int)rt.eventos.size(); k++) {
        int ev = rt.eventos[k];
        if (requisicao_do_evento(ev) != requisicao_movida) continue;
        if (eh_coleta(ev)) pos_coleta = k; else pos_entrega = k;
    }
    return pos_coleta >= 0 && pos_entrega >= 0 && pos_coleta < pos_entrega;
}

static bool corrigir_zigzag(Rota& rt, int k) {
    int n = (int)rt.eventos.size();
    double capacidade = capacidades[rt.tipo_veiculo];
    double custo_atual = custo_rota(rt);
    int requisicao_movida = requisicao_do_evento(rt.eventos[k]);
    for (int pos_ins : {k - 2, k - 1, k + 1}) {
        if (pos_ins < 0 || pos_ins > n - 1) continue;
        Rota tmp = rt;
        int ev = tmp.eventos[k];
        tmp.eventos.erase(tmp.eventos.begin() + k);
        tmp.eventos.insert(tmp.eventos.begin() + pos_ins, ev);
        if (!par_em_ordem(tmp, requisicao_movida)) continue;
        if (!recalcular_rota_a_partir(tmp, min(k, pos_ins), capacidade)) continue;
        if (custo_rota(tmp) < custo_atual - 1e-9) { rt = tmp; return true; }
    }
    return false;
}


static vector<int> requisicoes_ativas(const Solucao& sol);


static bool reconstruir_aleatoria(Solucao& sol, int r) {
    double melhor_delta = 1e18; int melhor_idx = -1, melhor_ip = -1, melhor_id = -1;
    for (int idx = 0; idx < (int)sol.rotas.size(); idx++) {
        int ip, id;
        double delta = melhor_insercao(sol.rotas[idx], r, ip, id);
        if (ip >= 0 && delta < melhor_delta) { melhor_delta = delta; melhor_idx = idx; melhor_ip = ip; melhor_id = id; }
    }
    if (melhor_idx >= 0) {
        Rota& rt = sol.rotas[melhor_idx];
        double custo_antes = custo_rota(rt);
        rt.eventos.insert(rt.eventos.begin() + melhor_ip, evento_coleta(r));
        rt.eventos.insert(rt.eventos.begin() + melhor_id, evento_entrega(r));
        recalcular_rota_a_partir(rt, melhor_ip, capacidades[rt.tipo_veiculo]);
        sol.custo_total += custo_rota(rt) - custo_antes;
        return true;
    }
    return abrir_nova_rota(sol, r);
}

static bool iteracao_aleatoria(Solucao& sol) {
    auto ativas = requisicoes_ativas(sol);
    if (ativas.empty()) return false;
    shuffle(ativas.begin(), ativas.end(), rng);
    int tamanho = min((int)ativas.size(), TAMANHO_LEVA);
    Solucao antes = sol;
    vector<int> removidas;
    for (int i = 0; i < tamanho; i++)
        if (remover_requisicao(sol, ativas[i])) removidas.push_back(ativas[i]);
    for (int r : removidas) {
        if (!reconstruir_aleatoria(sol, r)) { sol = antes; return false; }
    }
    return true;
}

static bool hgrr_iteracao(Solucao& sol) {
    if (MODO_RRR) return iteracao_aleatoria(sol);
    auto hotspots = detectar_hotspots(sol);
    bool mudou = false;
    for (auto& h : hotspots) {
        if (h.tipo != TipoHotspot::ZIGZAG) continue;
        int idx = localizar_rota_por_id(sol, h.id_rota_origem);
        if (idx < 0) continue;
        double custo_antes = custo_rota(sol.rotas[idx]);
        if (corrigir_zigzag(sol.rotas[idx], h.posicao_zigzag)) {
            sol.custo_total += custo_rota(sol.rotas[idx]) - custo_antes;
            mudou = true;
        }
    }

    auto pool = montar_pool(hotspots);
    if (pool.empty()) return mudou;
    auto leva = sortear_leva(pool, hotspots);
    if (leva.empty()) return mudou;

    Solucao antes = sol;
    vector<pair<int,Etiqueta>> removidas;
    for (auto& [r, etiqueta] : leva)
        if (remover_requisicao(sol, r)) removidas.push_back({r, etiqueta});
    if (MODO_FORA) {
        inserir_fora(sol);
        for (auto& [r, etiqueta] : removidas)
            if (!reconstruir_requisicao(sol, r, etiqueta)) sol.fora.push_back(r);
        inserir_fora(sol);
        if (sol.fora.size() > antes.fora.size()) { sol = antes; return mudou; }
        return true;
    }
    for (auto& [r, etiqueta] : removidas) {
        if (!reconstruir_requisicao(sol, r, etiqueta)) { sol = antes; return mudou; }
    }
    return true;
}

static vector<int> requisicoes_ativas(const Solucao& sol) {
    vector<int> ativas;
    for (auto& rt : sol.rotas)
        for (int ev : rt.eventos)
            if (eh_coleta(ev)) ativas.push_back(requisicao_do_evento(ev));
    return ativas;
}

static double calcular_delta_medio(const Solucao& inicial, int amostras) {
    vector<double> deltas_positivos;
    for (int i = 0; i < amostras; i++) {
        Solucao tentativa = inicial;
        hgrr_iteracao(tentativa);
        double delta = custo_ext(tentativa) - custo_ext(inicial);
        if (delta > 1e-9) deltas_positivos.push_back(delta);
    }
    if (deltas_positivos.empty()) return 1.0;
    return accumulate(deltas_positivos.begin(), deltas_positivos.end(), 0.0) / deltas_positivos.size();
}

static Solucao hgrr(const Solucao& inicial) {
    Solucao melhor = inicial;
    Solucao atual = inicial;
    double delta_medio = calcular_delta_medio(inicial, AMOSTRAS_DELTA_MEDIO);
    double T0 = -delta_medio / log(CHI0);
    double alfa = pow(0.01, 1.0 / max(1e-6, FRACAO_TEMPO_RESFRIAMENTO * T_TOTAL));
    contadores.delta_medio = delta_medio; contadores.T0 = T0;
    uniform_real_distribution<double> sorteio(0.0, 1.0);
    g_tempo_ultima_melhoria = 0.0;
    while (tempo_decorrido_s() < T_TOTAL) {
        double temperatura = T0 * pow(alfa, tempo_decorrido_s());
        Solucao tentativa = atual;
        hgrr_iteracao(tentativa);
        double delta = custo_ext(tentativa) - custo_ext(atual);
        if (delta < 0 || sorteio(rng) < exp(-delta / temperatura)) atual = tentativa;
        if (custo_ext(atual) < custo_ext(melhor) - 1e-9) {
            melhor = atual;
            g_tempo_ultima_melhoria = tempo_decorrido_s();
            contadores.tempo_melhor = g_tempo_ultima_melhoria;
        }
        contadores.iteracoes++;
    }
    return melhor;
}


static void carregar_instancia(const string& caminho) {
    ifstream f(caminho);
    if (!f.is_open()) { fprintf(stderr, "Erro: nao foi possivel abrir '%s'\n", caminho.c_str()); exit(1); }
    json j; f >> j;
    pontos.clear();
    for (auto& p : j["points"]) pontos.push_back({p[0].get<double>(), p[1].get<double>()});
    num_pontos = (int)pontos.size();
    tempos_servico.assign(num_pontos, 0.0);
    if (j.contains("service_times")) { auto& js = j["service_times"]; for (int i = 0; i < num_pontos && i < (int)js.size(); i++) tempos_servico[i] = js[i].get<double>(); }
    capacidades.clear();
    for (auto& v : j["vehicle_types"]) capacidades.push_back(v.get<int>());
    num_tipos = (int)capacidades.size();
    velocidades.assign(num_tipos, 1.0);
    if (j.contains("vehicle_speeds")) { auto& jv = j["vehicle_speeds"]; for (int t = 0; t < num_tipos && t < (int)jv.size(); t++) velocidades[t] = jv[t].get<double>(); }
    custos_fixos.assign(num_tipos, 0.0);
    if (j.contains("vehicle_costs")) { auto& jc = j["vehicle_costs"]; for (int t = 0; t < num_tipos && t < (int)jc.size(); t++) custos_fixos[t] = jc[t].get<double>(); }
    auto& jd = j["depots"];
    depositos.resize(jd.size());
    for (int d = 0; d < (int)jd.size(); d++) {
        depositos[d].x = jd[d]["x"].get<double>(); depositos[d].y = jd[d]["y"].get<double>();
        depositos[d].frota.resize(num_tipos);
        for (int t = 0; t < num_tipos; t++) depositos[d].frota[t] = jd[d]["fleet"][t].get<int>();
    }
    num_depositos = (int)depositos.size();
    auto& jr = j["requests"];
    requisicoes.resize(jr.size());
    for (int i = 0; i < (int)jr.size(); i++) {
        requisicoes[i].quantidade = jr[i]["qty"].get<double>();
        requisicoes[i].coleta = jr[i]["pickup"].get<int>() - 1;
        requisicoes[i].entrega = jr[i]["delivery"].get<int>() - 1;
        requisicoes[i].janela_ini = jr[i]["tw_lo"].get<double>(); requisicoes[i].janela_fim = jr[i]["tw_hi"].get<double>();
        requisicoes[i].tolerancia_ini = jr[i]["tol_lo"].get<double>(); requisicoes[i].tolerancia_fim = jr[i]["tol_hi"].get<double>();
        requisicoes[i].janela_ini_coleta = jr[i]["tw_lo_pk"].get<double>(); requisicoes[i].janela_fim_coleta = jr[i]["tw_hi_pk"].get<double>();
        requisicoes[i].tolerancia_ini_coleta = jr[i]["tol_lo_pk"].get<double>(); requisicoes[i].tolerancia_fim_coleta = jr[i]["tol_hi_pk"].get<double>();
        requisicoes[i].penalidade_antecipacao = jr[i].value("pen_early", 1.0);
        requisicoes[i].penalidade_atraso = jr[i].value("pen_late", 1.0);
        requisicoes[i].penalidade_antecipacao_coleta = jr[i].value("pen_early_pk", 1.0);
        requisicoes[i].penalidade_atraso_coleta = jr[i].value("pen_late_pk", 1.0);
    }
    num_requisicoes = (int)requisicoes.size();
    MODO_ESPERA = j.value("allow_wait", false);
    if (j.contains("distance_matrix") && j.contains("time_matrix")) {
        int nv = num_pontos + num_depositos;
        auto& jm = j["distance_matrix"]; auto& jt = j["time_matrix"];
        if ((int)jm.size() != nv || (int)jt.size() != nv) { fprintf(stderr, "Erro: matrizes devem ter %d linhas\n", nv); exit(1); }
        distancias.assign(nv, vector<double>(nv, 0.0));
        tempos_viagem.assign(nv, vector<double>(nv, 0.0));
        for (int a = 0; a < nv; a++) for (int b = 0; b < nv; b++) { distancias[a][b] = jm[a][b].get<double>(); tempos_viagem[a][b] = jt[a][b].get<double>(); }
        usar_matriz = true;
    }
}

struct Verificacao { bool viavel; double custo; int atendidos, veiculos; string motivo; };

static Verificacao verificar(const Solucao& sol) {
    Verificacao v{true, 0.0, 0, 0, ""};
    vector<int> vistos_coleta(num_requisicoes, 0), vistos_entrega(num_requisicoes, 0);
    vector<vector<int>> usados(num_depositos, vector<int>(num_tipos, 0));
    for (auto& rt0 : sol.rotas) {
        if (rt0.eventos.empty()) continue;
        Rota rt = rt0;
        if (!recalcular_rota(rt)) { v.viavel = false; v.motivo = "rota_inviavel"; }
        v.custo += custo_rota(rt) + custos_fixos[rt.tipo_veiculo];
        usados[rt.deposito_id][rt.tipo_veiculo]++;
        v.veiculos++;
        map<int,int> pos;
        for (int k = 0; k < (int)rt.eventos.size(); k++) {
            int ev = rt.eventos[k]; int r = requisicao_do_evento(ev);
            if (eh_coleta(ev)) { vistos_coleta[r]++; pos[r] = k; }
            else { vistos_entrega[r]++; if (!pos.count(r)) { v.viavel = false; v.motivo = "precedencia"; } }
        }
    }
    for (int r = 0; r < num_requisicoes; r++) {
        if (vistos_coleta[r] == 1 && vistos_entrega[r] == 1) v.atendidos++;
        else if (vistos_coleta[r] > 1 || vistos_entrega[r] > 1 || vistos_coleta[r] != vistos_entrega[r]) { v.viavel = false; v.motivo = "pedido_repetido"; }
    }
    for (int d = 0; d < num_depositos; d++)
        for (int t = 0; t < num_tipos; t++)
            if (usados[d][t] > depositos[d].frota[t]) { v.viavel = false; v.motivo = "frota"; }
    return v;
}

static string texto_solucao(const Solucao& sol) {
    string out;
    char buf[64];
    for (auto& rt : sol.rotas) {
        if (rt.eventos.empty()) continue;
        snprintf(buf, sizeof(buf), "ROTA %d %d :", rt.deposito_id, rt.tipo_veiculo);
        out += buf;
        for (int ev : rt.eventos) {
            snprintf(buf, sizeof(buf), " %c%d", eh_coleta(ev) ? '+' : '-', requisicao_do_evento(ev));
            out += buf;
        }
        out += "\n";
    }
    return out;
}

static string ler_flag_string(int argc, char* argv[], const string& nome, const string& padrao) {
    string prefixo = "--" + nome + "=";
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a.rfind(prefixo, 0) == 0) return a.substr(prefixo.size());
    }
    return padrao;
}

static double ler_flag_double(int argc, char* argv[], const string& nome, double padrao) {
    string prefixo = "--" + nome + "=";
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a.rfind(prefixo, 0) == 0) return atof(a.substr(prefixo.size()).c_str());
    }
    return padrao;
}

static int ler_flag_int(int argc, char* argv[], const string& nome, int padrao) {
    string prefixo = "--" + nome + "=";
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a.rfind(prefixo, 0) == 0) return atoi(a.substr(prefixo.size()).c_str());
    }
    return padrao;
}

static bool ler_flag_bool(int argc, char* argv[], const string& nome) {
    for (int i = 1; i < argc; i++) if (string(argv[i]) == "--" + nome) return true;
    return false;
}

int main(int argc, char* argv[]) {
    if (argc < 2) { fprintf(stderr, "uso: hgrr_caso instancia.json [--semente=1] [--filtros] [--max_reservas_bordo=k] [--duracao_max=minutos] [--saida=arquivo] [--silencioso]\n"); return 2; }
    const string instancia = argv[1];
    carregar_instancia(instancia);
    T_TOTAL = ler_flag_double(argc, argv, "tempo", ler_flag_double(argc, argv, "fator_tempo", 2.4) * num_requisicoes);
    ALPHA = ler_flag_double(argc, argv, "alpha", ALPHA);
    BETA = ler_flag_double(argc, argv, "beta", BETA);
    THETA = ler_flag_double(argc, argv, "theta", THETA);
    GAMMA = ler_flag_double(argc, argv, "gamma", GAMMA);
    ALPHA_CURTA = ler_flag_double(argc, argv, "alpha_curta", ALPHA_CURTA);
    bool filtros = ler_flag_bool(argc, argv, "filtros");
    TOPO_VIZINHOS = ler_flag_int(argc, argv, "topo_vizinhos", filtros ? TOPO_VIZINHOS : 2 * num_requisicoes + 2);
    VIZINHANCA_GLOBAL = ler_flag_int(argc, argv, "vizinhanca_global", filtros ? max(10, (int)(num_pontos * 0.15)) : num_pontos);
    FRACAO_LEVA_NORMAL = ler_flag_double(argc, argv, "fracao_leva_normal", FRACAO_LEVA_NORMAL);
    TAMANHO_LEVA_MAXIMO = ler_flag_int(argc, argv, "tamanho_leva_maximo", TAMANHO_LEVA_MAXIMO);
    TAMANHO_LEVA = ler_flag_int(argc, argv, "tamanho_leva", min(TAMANHO_LEVA_MAXIMO, max(3, (int)(num_requisicoes * FRACAO_LEVA_NORMAL))));
    CHI0 = ler_flag_double(argc, argv, "chi0", CHI0);
    FRACAO_TEMPO_RESFRIAMENTO = ler_flag_double(argc, argv, "fracao_tempo_resfriamento", FRACAO_TEMPO_RESFRIAMENTO);
    AMOSTRAS_DELTA_MEDIO = ler_flag_int(argc, argv, "amostras_delta_medio", AMOSTRAS_DELTA_MEDIO);
    PROB_ESCAPE_MAXIMA = ler_flag_double(argc, argv, "prob_escape_maxima", PROB_ESCAPE_MAXIMA);
    TEMPO_PARA_PROB_MAXIMA = ler_flag_double(argc, argv, "tempo_para_prob_maxima", TEMPO_PARA_PROB_MAXIMA);
    FRACAO_ESCAPE = ler_flag_double(argc, argv, "fracao_escape", FRACAO_ESCAPE);
    QTD_ESCAPE_MINIMO = ler_flag_int(argc, argv, "qtd_escape_minimo", QTD_ESCAPE_MINIMO);
    QTD_ESCAPE_MAXIMO = ler_flag_int(argc, argv, "qtd_escape_maximo", QTD_ESCAPE_MAXIMO);
    MODO_RRR = ler_flag_bool(argc, argv, "rrr");
    if (ler_flag_bool(argc, argv, "espera")) MODO_ESPERA = true;
    MAX_RESERVAS_BORDO = ler_flag_int(argc, argv, "max_reservas_bordo", 0);
    DURACAO_MAX = ler_flag_double(argc, argv, "duracao_max", 0.0);
    int semente = ler_flag_int(argc, argv, "semente", 1);
    string saida = ler_flag_string(argc, argv, "saida", "");
    rng.seed((unsigned)semente);
    calcular_distancias();
    calcular_vizinhos_globais();
    calcular_sigma_global();
    tempo_inicio = high_resolution_clock::now();
    Solucao inicial = construir_solucao_inicial();
    MODO_FORA = !inicial.fora.empty();
    Verificacao vi = verificar(inicial);
    Solucao final = hgrr(inicial);
    double tempo_total = tempo_decorrido_s();
    Verificacao vf = verificar(final);
    if (ler_flag_bool(argc, argv, "silencioso")) { printf("%.6f\n", vf.custo); return 0; }
    string nome = instancia;
    size_t barra = nome.find_last_of("/\\");
    if (barra != string::npos) nome = nome.substr(barra + 1);
    char cab[2048];
    snprintf(cab, sizeof(cab),
        "instancia=%s\nmetodo=%s\nespera=%d\nsemente=%d\nn=%d\ntempo_limite=%.3f\ntempo=%.3f\n"
        "custo=%.6f\nviavel=%d\nmotivo=%s\natendidos=%d\nveiculos=%d\n"
        "custo_inicial=%.6f\natendidos_inicial=%d\n"
        "iteracoes=%lld\ntempo_melhor=%.3f\ndelta_medio=%.6f\nT0=%.6f\n",
        nome.c_str(), MODO_RRR ? "RRR" : "HGRR", MODO_ESPERA ? 1 : 0, semente, num_requisicoes, T_TOTAL, tempo_total,
        vf.custo, vf.viavel ? 1 : 0, vf.motivo.empty() ? "ok" : vf.motivo.c_str(), vf.atendidos, vf.veiculos,
        vi.custo, vi.atendidos,
        contadores.iteracoes, contadores.tempo_melhor, contadores.delta_medio, contadores.T0);
    string texto = string(cab) + texto_solucao(final) + "FIM\n";
    if (saida.empty()) { fputs(texto.c_str(), stdout); return 0; }
    string tmp = saida + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) { fprintf(stderr, "Erro ao escrever %s\n", tmp.c_str()); return 1; }
    fputs(texto.c_str(), f);
    fclose(f);
    remove(saida.c_str());
    if (rename(tmp.c_str(), saida.c_str()) != 0) { fprintf(stderr, "Erro ao renomear %s\n", tmp.c_str()); return 1; }
    return 0;
}
