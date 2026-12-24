#include "teclado.h"

#include <Arduino.h>
#include <M5Cardputer.h>

namespace teclado {

namespace {

constexpr int COLUNAS = 14, LINHAS = 4, TOTAL = COLUNAS * LINHAS;

constexpr int id(int x, int y) { return y * COLUNAS + x; }

// Posições fixas na matriz (x = coluna, y = linha), iguais nos dois modelos.
constexpr int K_ESC = id(0, 0), K_DEL = id(13, 0);
constexpr int K_TAB = id(0, 1);
constexpr int K_FN = id(0, 2), K_SHIFT = id(1, 2), K_ENTER = id(13, 2);
constexpr int K_CTRL = id(0, 3), K_OPT = id(1, 3), K_ALT = id(2, 3), K_ESPACO = id(13, 3);

constexpr uint32_t SEGURAR_ENTER_MS = 600;
constexpr uint32_t REPETIR_APOS_MS = 400;
constexpr uint32_t REPETIR_CADA_MS = 80;

bool g_agora[TOTAL];
bool g_antes[TOTAL];

bool g_fnFixado = false;
bool g_caps = false;

bool g_fnUsado = false;   // outra tecla foi apertada enquanto o Fn estava seguro
bool g_optUsado = false;  // idem para o Opt

uint32_t g_enterDesde = 0;
bool g_enterMenuEnviado = false;

// Atividade (para apagar a tela e bloquear por tempo sem uso, seção 9.9).
uint32_t g_ultimaAtividade = 0;
// Depois de acordar a tela, a tecla que acordou não vale: ignora tudo até soltar.
bool g_ignorar = false;

// Teclas do PC (Aurium Remote). g_remotaVista: já passou por uma varredura; g_soltarRemota: o PC
// soltou antes disso, então solta na próxima.
bool g_remota[TOTAL];
bool g_remotaVista[TOTAL];
bool g_soltarRemota[TOTAL];

bool g_externa[TOTAL];  // apertadas num teclado USB: só para apertada()

int g_repetirTecla = -1;
uint32_t g_repetirProxima = 0;

// Fila circular pequena de eventos.
constexpr int FILA = 16;
Evento g_fila[FILA];
int g_ini = 0, g_fim = 0;

void enfileirar(const Evento& ev) {
    int prox = (g_fim + 1) % FILA;
    if (prox == g_ini) return;  // cheia: descarta (não deve acontecer)
    g_fila[g_fim] = ev;
    g_fim = prox;
}

bool ehModificador(int k) {
    return k == K_FN || k == K_SHIFT || k == K_CTRL || k == K_OPT || k == K_ALT;
}

char caractereDe(int k, bool maiuscula) {
    const KeyValue_t& v = _key_value_map[k / COLUNAS][k % COLUNAS];
    char c = maiuscula ? v.value_second : v.value_first;
    return c;
}

// Monta o evento de uma tecla que não é modificador nem Enter.
Evento eventoDe(int k, bool repeticao) {
    Evento ev;
    ev.shift = g_agora[K_SHIFT];
    ev.ctrl = g_agora[K_CTRL];
    ev.alt = g_agora[K_ALT];
    ev.repeticao = repeticao;
    ev.fn = g_fnFixado || g_agora[K_FN];
    const bool comFn = g_fnFixado || g_agora[K_FN];
    const bool optSeguro = g_agora[K_OPT];

    if (k == K_DEL) {
        ev.tecla = Tecla::Del;
    } else if (k == K_TAB) {
        ev.tecla = Tecla::Tab;
    } else if (k == K_ESPACO) {
        ev.tecla = Tecla::Espaco;
        ev.c = ' ';
    } else {
        char base = caractereDe(k, false);
        if (comFn && !optSeguro) {
            switch (base) {
                case ';': ev.tecla = Tecla::Cima; break;
                case '.': ev.tecla = Tecla::Baixo; break;
                case ',': ev.tecla = Tecla::Esquerda; break;
                case '/': ev.tecla = Tecla::Direita; break;
                case '`': ev.tecla = Tecla::Esc; break;
                default: break;
            }
        }
        if (ev.tecla == Tecla::Nenhuma) {
            bool letra = base >= 'a' && base <= 'z';
            bool maiuscula = ev.shift || (letra && g_caps);
            ev.tecla = Tecla::Caractere;
            ev.c = caractereDe(k, maiuscula);
        }
    }

    if (optSeguro) {
        ev.tipo = Tipo::Atalho;
        // Atalhos valem em maiúscula ou minúscula: o sistema recebe sempre minúscula.
        if (ev.c >= 'A' && ev.c <= 'Z') ev.c = ev.c - 'A' + 'a';
        if (k == id(0, 0)) ev.tecla = Tecla::Esc;  // Opt + Esc
    }
    return ev;
}

}  // namespace

void iniciar() {
    memset(g_agora, 0, sizeof(g_agora));
    memset(g_antes, 0, sizeof(g_antes));
}

void atualizar() {
    M5Cardputer.Keyboard.updateKeyList();
    memcpy(g_antes, g_agora, sizeof(g_agora));
    memset(g_agora, 0, sizeof(g_agora));
    for (const auto& p : M5Cardputer.Keyboard.keyList()) {
        if (p.x >= 0 && p.x < COLUNAS && p.y >= 0 && p.y < LINHAS) g_agora[id(p.x, p.y)] = true;
    }
    for (int k = 0; k < TOTAL; k++) {
        if (g_soltarRemota[k] && g_remotaVista[k]) g_remota[k] = g_soltarRemota[k] = false;
        if (g_remota[k]) { g_agora[k] = true; g_remotaVista[k] = true; }
    }
    const uint32_t agora = millis();

    bool algumaApertada = false;
    for (int k = 0; k < TOTAL; k++) algumaApertada |= g_agora[k];
    if (algumaApertada || memcmp(g_agora, g_antes, sizeof(g_agora)) != 0) g_ultimaAtividade = agora;
    if (g_ignorar) {
        if (!algumaApertada) g_ignorar = false;
        g_repetirTecla = -1;
        g_enterMenuEnviado = true;  // o Enter que acordou não vira Enter ao soltar
        return;
    }

#ifdef AURIUM_LOG_TECLADO_CRU
    if (memcmp(g_agora, g_antes, sizeof(g_agora)) != 0) {
        Serial.print("[cru]");
        for (int k = 0; k < TOTAL; k++)
            if (g_agora[k]) Serial.printf(" (%d,%d)", k % COLUNAS, k / COLUNAS);
        Serial.println();
    }
#endif

    // --- Fn: toque trava/destrava; usado junto com outra tecla, não mexe no estado.
    if (g_agora[K_FN] && !g_antes[K_FN]) g_fnUsado = false;
    if (!g_agora[K_FN] && g_antes[K_FN] && !g_fnUsado) g_fnFixado = !g_fnFixado;

    // --- Opt: toque sozinho vira ToqueOpt ao soltar.
    if (g_agora[K_OPT] && !g_antes[K_OPT]) g_optUsado = false;
    if (!g_agora[K_OPT] && g_antes[K_OPT] && !g_optUsado) {
        Evento ev;
        ev.tipo = Tipo::ToqueOpt;
        enfileirar(ev);
    }

    // --- Caps Lock: Shift apertado com o Fn seguro.
    if (g_agora[K_SHIFT] && !g_antes[K_SHIFT] && g_agora[K_FN]) {
        g_caps = !g_caps;
        g_fnUsado = true;
    }

    // --- Enter: curto = Enter (ao soltar); longo = MenuOpcoes (ao completar 0,6 s).
    if (g_agora[K_ENTER] && !g_antes[K_ENTER]) {
        g_enterDesde = agora;
        g_enterMenuEnviado = false;
        if (g_agora[K_FN]) g_fnUsado = true;
        if (g_agora[K_OPT]) g_optUsado = true;
    }
    if (g_agora[K_ENTER] && !g_enterMenuEnviado && agora - g_enterDesde >= SEGURAR_ENTER_MS) {
        g_enterMenuEnviado = true;
        Evento ev;
        ev.tipo = Tipo::MenuOpcoes;
        ev.tecla = Tecla::Enter;
        enfileirar(ev);
    }
    if (!g_agora[K_ENTER] && g_antes[K_ENTER] && !g_enterMenuEnviado) {
        Evento ev;
        ev.tecla = Tecla::Enter;
        ev.shift = g_agora[K_SHIFT];
        ev.ctrl = g_agora[K_CTRL];
        ev.alt = g_agora[K_ALT];
        if (g_agora[K_OPT]) ev.tipo = Tipo::Atalho;
        enfileirar(ev);
    }

    // --- Demais teclas: evento ao apertar.
    for (int k = 0; k < TOTAL; k++) {
        if (!g_agora[k] || g_antes[k]) continue;
        if (ehModificador(k) || k == K_ENTER) continue;
        if (g_agora[K_FN]) g_fnUsado = true;
        if (g_agora[K_OPT]) g_optUsado = true;
        enfileirar(eventoDe(k, false));
        g_repetirTecla = k;
        g_repetirProxima = agora + REPETIR_APOS_MS;
    }

    // --- Repetição da última tecla segurada (não repete atalhos com Opt).
    if (g_repetirTecla >= 0) {
        if (!g_agora[g_repetirTecla]) {
            g_repetirTecla = -1;
        } else if (!g_agora[K_OPT] && (int32_t)(agora - g_repetirProxima) >= 0) {
            enfileirar(eventoDe(g_repetirTecla, true));
            g_repetirProxima = agora + REPETIR_CADA_MS;
        }
    }
}

namespace {
Filtro (*g_filtro)(Evento&) = nullptr;
bool (*g_parado)() = nullptr;
uint32_t g_digitouEm = 0;
bool g_digitou = false;
constexpr uint32_t DIGITANDO_MS = 1000;
}  // namespace

void definirFiltro(Filtro (*filtro)(Evento&), bool (*parado)()) {
    g_filtro = filtro;
    g_parado = parado;
}

void marcarDigitacao() { g_digitouEm = millis(); g_digitou = true; }
bool digitando() {
    if (g_digitou && millis() - g_digitouEm > DIGITANDO_MS) g_digitou = false;
    return g_digitou;
}

void injetar(const Evento& ev) {
    if (g_ignorar) return;
    if (ev.tipo != Tipo::ToqueOpt) g_optUsado = g_fnUsado = true;
    enfileirar(ev);
}
void externa(int x, int y, bool sim) { if (x >= 0 && x < COLUNAS && y >= 0 && y < LINHAS) g_externa[id(x, y)] = sim; }
void soltarExternas() { memset(g_externa, 0, sizeof(g_externa)); }
bool posicaoDe(char c, int& x, int& y) {
    for (int k = 0; k < TOTAL; k++) {
        if (ehModificador(k) || (caractereDe(k, false) != c && caractereDe(k, true) != c)) continue;
        x = k % COLUNAS;
        y = k / COLUNAS;
        return true;
    }
    return false;
}
void alternarCaps() { g_caps = !g_caps; }
bool pendente() { return g_ini != g_fim; }

bool proximo(Evento& ev) {
    while (g_ini != g_fim) {
        if (g_parado && g_parado()) return false;
        ev = g_fila[g_ini];
        g_ini = (g_ini + 1) % FILA;
        const Filtro f = g_filtro ? g_filtro(ev) : Filtro::Passar;
        if (f == Filtro::Passar) return true;
        if (f == Filtro::Parar) return false;
    }
    return false;
}

void marcarAtividade() { g_ultimaAtividade = millis(); }
uint32_t ultimaAtividade() { return g_ultimaAtividade; }

void ignorarAteSoltar() {
    g_ignorar = true;
    g_ini = g_fim = 0;  // descarta a fila
    // Fn e Opt seguros agora não devem virar "toque" ao soltar.
    g_fnUsado = true;
    g_optUsado = true;
}

void religar() {
    M5Cardputer.Keyboard.begin();
    for (int k = 0; k < TOTAL; k++) g_remota[k] = g_remotaVista[k] = g_soltarRemota[k] = false;
    g_fnFixado = g_caps = false;
    g_repetirTecla = -1;
    ignorarAteSoltar();
}

void remota(int x, int y, bool apertada) {
    if (x < 0 || x >= COLUNAS || y < 0 || y >= LINHAS) return;
    const int k = id(x, y);
    if (apertada) {
        g_remota[k] = true;
        g_remotaVista[k] = false;
        g_soltarRemota[k] = false;
    } else if (g_remota[k]) {
        if (g_remotaVista[k]) g_remota[k] = false;
        else g_soltarRemota[k] = true;
    }
}

void soltarRemotas() {
    for (int k = 0; k < TOTAL; k++)
        if (g_remota[k]) { if (g_remotaVista[k]) g_remota[k] = false; else g_soltarRemota[k] = true; }
}

bool simular(const char* s) {
    static const struct { const char* nome; int k; } NOMES[] = {
        {"opt", K_OPT}, {"fn", K_FN}, {"shift", K_SHIFT}, {"ctrl", K_CTRL}, {"alt", K_ALT}, {"esc", id(0, 0)},
        {"del", id(13, 0)}, {"tab", id(0, 1)}, {"enter", id(13, 2)}, {"espaco", id(13, 3)}};
    // "aperta:enter" e "solta:enter": as duas metades, para testar uma tecla segurada.
    const bool soAperta = !strncmp(s, "aperta:", 7), soSolta = !strncmp(s, "solta:", 6);
    s += soAperta ? 7 : soSolta ? 6 : 0;
    int ks[5], n = 0;
    while (*s) {
        const char* f = strchr(s + 1, '+');
        const size_t t = f ? f - s : strlen(s);
        int k = -1;
        for (const auto& x : NOMES)
            if (strlen(x.nome) == t && !strncmp(s, x.nome, t)) k = x.k;
        for (int i = 0; k < 0 && t == 1 && i < TOTAL; i++)
            if (!ehModificador(i) && caractereDe(i, false) == *s) k = i;
        if (k < 0 || n == 5) return false;
        ks[n++] = k;
        s += t;
        if (*s == '+') s++;
    }
    for (int i = 0; i < n && !soSolta; i++) remota(ks[i] % COLUNAS, ks[i] / COLUNAS, true);
    for (int i = 0; i < n && !soAperta; i++) remota(ks[i] % COLUNAS, ks[i] / COLUNAS, false);
    return n > 0;
}

bool fnFixado() { return g_fnFixado; }
bool apertada(int x, int y) {
    return !g_ignorar && x >= 0 && x < COLUNAS && y >= 0 && y < LINHAS && (g_agora[id(x, y)] || g_externa[id(x, y)]);
}
bool altApertado() { return g_agora[K_ALT]; }

bool capsLock() { return g_caps; }

const char* nomeTecla(Tecla t) {
    switch (t) {
        case Tecla::Caractere: return "car";
        case Tecla::Enter: return "Enter";
        case Tecla::Del: return "Del";
        case Tecla::Tab: return "Tab";
        case Tecla::Espaco: return "Espaco";
        case Tecla::Esc: return "Esc";
        case Tecla::Cima: return "Cima";
        case Tecla::Baixo: return "Baixo";
        case Tecla::Esquerda: return "Esquerda";
        case Tecla::Direita: return "Direita";
        default: return "-";
    }
}

}  // namespace teclado
