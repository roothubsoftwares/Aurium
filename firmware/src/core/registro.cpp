#include "registro.h"

#include <Arduino.h>
#include <FS.h>
#include <esp_core_dump.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <stdarg.h>
#include <time.h>
#include "drives.h"
#include "relogio.h"
#include "wifi.h"

namespace registro {

namespace {

constexpr const char* PASTA = "/logs";
constexpr int PARTES = 4;
constexpr uint32_t GRAVAR_MS = 20000;   // no máximo isso até ir para a flash
constexpr uint32_t PARADO_MS = 1000;    // gravar na flash para tudo um instante: espera uma pausa
constexpr uint32_t LENTO_MS = 1500;
constexpr uint32_t MAGICA = 0x41524C32;  // "ARL2"
constexpr size_t LINHA_MAX = 260;

// Sobrevive a um travamento e a um reinício (não à chave).
struct Rtc {
    uint32_t magica;
    uint32_t tam, conferir;  // conferir = ~tam
    uint32_t ligadoSeg, livre, maior;
    char lugar[32];
    char usuario[24];
    char buf[1900];
};
RTC_NOINIT_ATTR Rtc g_r;

bool g_pronto = false;
int g_parte = 0;            // o número da parte em uso
size_t g_tamParte = 0;      // bytes já gravados nela
uint32_t g_gravouEm = 0, g_fimVolta = 0;
char g_teclas[120] = "";    // teclas seguidas viram uma linha só
char g_ultimaTecla[24] = "";
int g_repeticoes = 0;
uint32_t g_teclaEm = 0;
bool g_travou = false;
char g_detalhe[48] = "";    // o travamento em uma linha (tela azul)

size_t maxParte() { return (size_t)(drives::cTotal() / 16) / PARTES; }
void caminho(int n, char* out, size_t tam) { snprintf(out, tam, "%s/reg-%d.tsv", PASTA, n); }

void definirTam(uint32_t t) { g_r.tam = t; g_r.conferir = ~t; }

// Sem TAB nem quebra de linha dentro de uma coluna; UTF-8 cortado só no fim de um caractere.
void limpar(const char* in, char* out, size_t tam) {
    size_t n = 0;
    for (; *in && n + 1 < tam; in++) out[n++] = (uint8_t)*in < 0x20 ? ' ' : *in;
    if (*in) {
        while (n && ((uint8_t)out[n - 1] & 0xC0) == 0x80) n--;
        if (n && ((uint8_t)out[n - 1] & 0x80)) n--;
    }
    out[n] = 0;
}

void linha(const char* texto) {
    char quando[24], txt[180], b[LINHA_MAX];
    limpar(texto, txt, sizeof(txt));
    if (relogio::acertado()) {
        const time_t t = time(nullptr);
        struct tm m;
        localtime_r(&t, &m);
        strftime(quando, sizeof(quando), "%d/%m/%Y\t%H:%M:%S", &m);
    } else {
        int h, m;
        relogio::horaMinuto(h, m);
        snprintf(quando, sizeof(quando), "?\t%02d:%02d", h, m);  // a data não é conhecida (9.5)
    }
    int n = snprintf(b, sizeof(b), "%s\t%s\t%s\t%s\t%u\t%lu\n", quando, g_r.usuario[0] ? g_r.usuario : "-",
                     g_r.lugar[0] ? g_r.lugar : "-", txt, (unsigned)(ESP.getFreeHeap() / 1024), millis() / 1000);
    if (n >= (int)sizeof(b)) { n = sizeof(b) - 1; b[n - 1] = '\n'; }
    if (g_r.tam + n > sizeof(g_r.buf)) gravar();
    if (g_r.tam + n > sizeof(g_r.buf)) definirTam(0);  // o C: não gravou: vale o mais novo
    memcpy(g_r.buf + g_r.tam, b, n);
    definirTam(g_r.tam + n);
}

void soltarTeclas() {
    if (!g_teclas[0] && !g_ultimaTecla[0]) return;
    char b[180];
    char rep[8] = "";
    if (g_repeticoes > 1) snprintf(rep, sizeof(rep), " x%d", g_repeticoes);
    snprintf(b, sizeof(b), "Teclas: %s%s%s%s", g_teclas, g_teclas[0] && g_ultimaTecla[0] ? "  " : "", g_ultimaTecla, rep);
    g_teclas[0] = g_ultimaTecla[0] = 0;
    g_repeticoes = 0;
    linha(b);
}

// Os números das partes que existem (menor e maior); falso se não há nenhuma.
bool partes(int& menor, int& maior) {
    menor = 0x7FFFFFFF;
    maior = -1;
    File d = drives::existeEm(drives::c(), PASTA) ? drives::c().open(PASTA) : File();
    if (!d) return false;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        const char* nm = strrchr(f.name(), '/');
        nm = nm ? nm + 1 : f.name();
        int n;
        if (sscanf(nm, "reg-%d.tsv", &n) == 1) {
            if (n < menor) menor = n;
            if (n > maior) maior = n;
        }
        f.close();
    }
    return maior >= 0;
}

const char* nomeMotivo(int m) {
    switch (m) {
        case ESP_RST_POWERON: return "ligado pela chave";
        case ESP_RST_EXT: return "botão de reset";
        case ESP_RST_SW: return "reiniciado pelo sistema";
        case ESP_RST_PANIC: return "TRAVOU: erro no sistema";
        case ESP_RST_INT_WDT: return "TRAVOU: interrupção presa";
        case ESP_RST_TASK_WDT: return "TRAVOU: 5 s sem responder";
        case ESP_RST_WDT: return "TRAVOU: vigia do chip";
        case ESP_RST_DEEPSLEEP: return "acordou do Dormir";
        case ESP_RST_BROWNOUT: return "REINICIOU: queda de tensão (bateria fraca?)";
        default: return "motivo desconhecido (reset pela USB?)";
    }
}

bool travou(int m) {
    return m == ESP_RST_PANIC || m == ESP_RST_INT_WDT || m == ESP_RST_TASK_WDT || m == ESP_RST_WDT;
}

// O resumo do travamento que o núcleo do ESP32 deixou na flash. Os endereços viram linhas do
// código no PC, com o firmware.elf da mesma versão (o "firmware" identifica a compilação).
void resumoDoTravamento() {
    auto* s = (esp_core_dump_summary_t*)calloc(1, sizeof(esp_core_dump_summary_t));
    if (!s) return;
    if (esp_core_dump_get_summary(s) == ESP_OK) {
        snprintf(g_detalhe, sizeof(g_detalhe), "%08lx  ·  %.15s", (unsigned long)s->exc_pc, s->exc_task);
        evento("Travamento na tarefa %.15s, endereço 0x%08lx, causa %lu, dado 0x%08lx, firmware %.16s", s->exc_task,
               (unsigned long)s->exc_pc, (unsigned long)s->ex_info.exc_cause, (unsigned long)s->ex_info.exc_vaddr,
               (const char*)s->app_elf_sha256);
        String bt = "Backtrace:";
        for (uint32_t i = 0; i < s->exc_bt_info.depth && i < 14; i++) {
            char e[12];
            snprintf(e, sizeof(e), " %08lx", (unsigned long)s->exc_bt_info.bt[i]);
            bt += e;
        }
        if (s->exc_bt_info.corrupted) bt += " (incompleto)";
        evento("%s", bt.c_str());
    } else {
        evento("O travamento não deixou detalhes na flash");
    }
    free(s);
}

// Lê uma parte inteira e chama fn com cada linha, da última para a primeira.
template <typename F>
bool deTras(const char* txt, size_t tam, F fn) {
    size_t fim = tam;
    while (fim > 0) {
        if (txt[fim - 1] == '\n') fim--;
        size_t ini = fim;
        while (ini > 0 && txt[ini - 1] != '\n') ini--;
        if (fim > ini && !fn(txt + ini, fim - ini)) return false;
        fim = ini;
    }
    return true;
}

template <typename F>
int percorrer(F fn) {
    if (!drives::cMontado()) return -1;
    gravar();
    int menor, maior, total = 0;
    if (!partes(menor, maior)) return 0;
    for (int n = maior; n >= menor; n--) {
        char c[32];
        caminho(n, c, sizeof(c));
        if (!drives::existeEm(drives::c(), c)) continue;
        File f = drives::c().open(c, FILE_READ);
        if (!f) continue;
        const size_t tam = f.size();
        char* b = (char*)malloc(tam + 1);
        if (!b) { f.close(); return -1; }
        const size_t lidos = f.read((uint8_t*)b, tam);
        f.close();
        const bool segue = deTras(b, lidos, [&](const char* l, size_t t) { total++; return fn(l, t); });
        free(b);
        if (!segue) break;
    }
    return total;
}

// Junta a saída em blocos (o cartão é lento com 2 bytes por vez) e troca UTF-8 por UTF-16.
struct Utf16 {
    Print& p;
    uint8_t b[512];
    size_t n = 0;
    bool ok = true;
    explicit Utf16(Print& s) : p(s) {}
    void despejar() { if (n && p.write(b, n) != n) ok = false; n = 0; }
    void unidade(uint16_t u) {
        if (n + 2 > sizeof(b)) despejar();
        b[n++] = u & 0xFF;
        b[n++] = u >> 8;
    }
    void texto(const char* s, size_t t) {
        for (size_t i = 0; i < t;) {
            const uint8_t c = s[i];
            uint32_t u = c;
            int k = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
            if (i + k > t) k = 1;
            if (k == 2) u = c & 0x1F;
            else if (k == 3) u = c & 0x0F;
            else if (k == 4) u = c & 0x07;
            else if (c >= 0x80) u = '?';
            for (int j = 1; j < k; j++) u = (u << 6) | ((uint8_t)s[i + j] & 0x3F);
            i += k;
            if (u >= 0x10000) { u -= 0x10000; unidade(0xD800 | (u >> 10)); unidade(0xDC00 | (u & 0x3FF)); }
            else unidade((uint16_t)u);
        }
    }
};

const char* nomeSeta(teclado::Tecla t) {
    using teclado::Tecla;
    return t == Tecla::Cima ? "↑" : t == Tecla::Baixo ? "↓" : t == Tecla::Esquerda ? "←" : t == Tecla::Direita ? "→" : nullptr;
}

}  // namespace

bool travamento(char* out, unsigned tam) {
    if (g_travou) strlcpy(out, g_detalhe, tam);
    return g_travou;
}

void iniciar(int motivo) {
    const bool inteira = motivo != ESP_RST_POWERON && g_r.magica == MAGICA && g_r.tam == ~g_r.conferir &&
                         g_r.tam <= sizeof(g_r.buf);
    if (!inteira) {
        memset(&g_r, 0, sizeof(g_r));
        g_r.magica = MAGICA;
        definirTam(0);
    }
    g_r.lugar[sizeof(g_r.lugar) - 1] = g_r.usuario[sizeof(g_r.usuario) - 1] = 0;
    g_travou = travou(motivo);
    if (!drives::cMontado()) return;
    if (!drives::existeEm(drives::c(), PASTA)) drives::c().mkdir(PASTA);
    int menor, maior;
    if (partes(menor, maior)) {
        g_parte = maior;
        char c[32];
        caminho(g_parte, c, sizeof(c));
        File f = drives::c().open(c, FILE_READ);
        if (f) { g_tamParte = f.size(); f.close(); }
    }
    g_pronto = true;
    char sha[17];
    esp_ota_get_app_elf_sha256(sha, sizeof(sha));
    evento("Aurium OS %s ligou: %s (firmware %s)", AURIUM_VERSAO, nomeMotivo(motivo), sha);
    if (inteira && (travou(motivo) || motivo == ESP_RST_BROWNOUT))
        evento("Antes de parar: em %s, ligado há %lu s, RAM livre %lu KB, maior bloco %lu KB",
               g_r.lugar[0] ? g_r.lugar : "-", (unsigned long)g_r.ligadoSeg, (unsigned long)g_r.livre, (unsigned long)g_r.maior);
    if (g_travou) resumoDoTravamento();
    usuario("");
    lugar("Início");
    gravar();
}

void usuario(const char* nome) {
    soltarTeclas();
    limpar(nome ? nome : "", g_r.usuario, sizeof(g_r.usuario));
    // Uma planilha trata como fórmula o que começa com estes sinais.
    if (strchr("=+-@", g_r.usuario[0]) && g_r.usuario[0]) g_r.usuario[0] = '_';
}

void lugar(const char* onde) {
    soltarTeclas();
    limpar(onde ? onde : "", g_r.lugar, sizeof(g_r.lugar));
}

void evento(const char* fmt, ...) {
    char b[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    soltarTeclas();
    linha(b);
}

void tecla(const teclado::Evento& ev) {
    using teclado::Tecla;
    using teclado::Tipo;
    char b[24] = "";
    const bool atalho = ev.tipo == Tipo::Atalho;
    const char* mod = atalho ? "Opt + " : ev.ctrl ? "Ctrl + " : ev.alt ? "Alt + " : "";
    if (ev.tipo == Tipo::ToqueOpt) strlcpy(b, "Opt", sizeof(b));
    else if (ev.tipo == Tipo::MenuOpcoes) strlcpy(b, "OK (segurado)", sizeof(b));
    else if (const char* s = nomeSeta(ev.tecla)) snprintf(b, sizeof(b), "%sFN %s", mod, s);
    else switch (ev.tecla) {
        case Tecla::Enter: snprintf(b, sizeof(b), "%sOK", mod); break;
        case Tecla::Del: snprintf(b, sizeof(b), "%sDel", mod); break;
        case Tecla::Tab: snprintf(b, sizeof(b), "%sTab", mod); break;
        case Tecla::Esc: snprintf(b, sizeof(b), "%sEsc", mod); break;
        case Tecla::Espaco: if (mod[0]) snprintf(b, sizeof(b), "%sEspaço", mod); break;
        case Tecla::Caractere:
            // Uma letra sozinha é escrita: nunca entra. As setas sem o Fn, só fora das caixas de texto.
            // (Alt + letra numa caixa ainda digita a letra: também fica de fora.)
            if (mod[0]) {
                if ((atalho || ev.ctrl || !teclado::digitando()) && ev.c > ' ' && ev.c < 0x7F) snprintf(b, sizeof(b), "%s%c", mod, toupper(ev.c));
            } else if (!teclado::digitando()) {
                const char* s = ev.c == ';' ? "; ↑" : ev.c == '.' ? ". ↓" : ev.c == ',' ? ", ←" : ev.c == '/' ? "/ →"
                              : ev.c == '`' ? "Esc" : nullptr;
                if (s) strlcpy(b, s, sizeof(b));
            }
            break;
        default: break;
    }
    if (!b[0]) return;
    g_teclaEm = millis();
    if (!strcmp(b, g_ultimaTecla)) { g_repeticoes++; return; }
    if (strlen(g_teclas) + strlen(g_ultimaTecla) + strlen(b) + 12 > sizeof(g_teclas)) soltarTeclas();
    if (g_ultimaTecla[0]) {
        if (g_teclas[0]) strlcat(g_teclas, "  ", sizeof(g_teclas));
        strlcat(g_teclas, g_ultimaTecla, sizeof(g_teclas));
        if (g_repeticoes > 1) snprintf(g_teclas + strlen(g_teclas), sizeof(g_teclas) - strlen(g_teclas), " x%d", g_repeticoes);
    }
    strlcpy(g_ultimaTecla, b, sizeof(g_ultimaTecla));
    g_repeticoes = 1;
}

void gravar() {
    g_gravouEm = millis();
    if (!g_pronto || !g_r.tam) return;
    char c[32];
    if (g_tamParte && g_tamParte + g_r.tam > maxParte()) {
        // A parte encheu: começa outra e apaga as mais antigas.
        g_parte++;
        g_tamParte = 0;
        int menor, maior;
        if (partes(menor, maior))
            for (int n = menor; n <= g_parte - PARTES; n++) {
                caminho(n, c, sizeof(c));
                if (drives::existeEm(drives::c(), c)) drives::c().remove(c);
            }
    }
    caminho(g_parte, c, sizeof(c));
    File f = drives::c().open(c, FILE_APPEND);
    const size_t n = f ? f.write((const uint8_t*)g_r.buf, g_r.tam) : 0;
    if (f) f.close();
    if (n != g_r.tam) { Serial.println("[registro] nao gravou no C:"); return; }
    g_tamParte += n;
    definirTam(0);
}

void atualizar() {
    const uint32_t agora = millis();
    static uint32_t visto = 0;
    if (agora - visto >= 1000) {
        visto = agora;
        g_r.ligadoSeg = agora / 1000;
        g_r.livre = ESP.getFreeHeap() / 1024;
        g_r.maior = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024;
        static bool conectado = false, pouca = false, hora = relogio::acertado();
        if (!hora && relogio::acertado()) { hora = true; evento("A hora foi acertada"); }
        const bool c = wifi::estado() == wifi::Estado::Conectado;
        if (c != conectado) {
            conectado = c;
            const char* rede = c ? wifi::conectadaEm() : nullptr;
            if (c) evento("Wi-Fi conectado: %s", rede ? rede : "?");
            else evento("Wi-Fi desconectado");
        }
        const bool p = g_r.maior < 20;
        if (p && !pouca) evento("Pouca memória: %lu KB livres, maior bloco %lu KB", (unsigned long)g_r.livre, (unsigned long)g_r.maior);
        if (p || g_r.maior > 30) pouca = p;
    }
    if (g_ultimaTecla[0] && agora - g_teclaEm > 5000) soltarTeclas();
    if (g_r.tam && agora - g_gravouEm > GRAVAR_MS && agora - teclado::ultimaAtividade() > PARADO_MS) gravar();
}

void inicioDaVolta() {
    const uint32_t d = millis() - g_fimVolta;
    if (g_fimVolta && d >= LENTO_MS) evento("Lento: %lu ms sem responder", (unsigned long)d);
}
void fimDaVolta() { g_fimVolta = millis(); }

int exportar(Print& saida) {
    Utf16 u(saida);
    u.unidade(0xFEFF);
    static const char CAB[] = "Data\tHora\tUsuário\tOnde\tO que aconteceu\tRAM livre (KB)\tLigado há (s)";
    u.texto(CAB, sizeof(CAB) - 1);
    u.unidade('\r'); u.unidade('\n');
    const int n = percorrer([&](const char* l, size_t t) {
        u.texto(l, t);
        u.unidade('\r'); u.unidade('\n');
        return u.ok;
    });
    u.despejar();
    return u.ok ? n : -1;
}

int listar(Print& saida, int n) {
    int k = 0;
    return percorrer([&](const char* l, size_t t) {
        saida.write((const uint8_t*)l, t);
        saida.println();
        return ++k < n;
    });
}

int listarPartes(Parte* out, int max) {
    if (!drives::cMontado()) return 0;
    soltarTeclas();
    gravar();
    int menor, maior, k = 0;
    if (!partes(menor, maior)) return 0;
    if (menor < maior - max + 1) menor = maior - max + 1;
    for (int n = menor; n <= maior && k < max; n++) {
        char c[32];
        caminho(n, c, sizeof(c));
        if (!drives::existeEm(drives::c(), c)) continue;
        File f = drives::c().open(c, FILE_READ);
        if (!f) continue;
        out[k++] = {n, (uint32_t)f.size()};
        f.close();
    }
    return k;
}

size_t ler(int parte, uint32_t pos, uint8_t* out, size_t tam) {
    if (!drives::cMontado() || parte < 0) return 0;
    char c[32];
    caminho(parte, c, sizeof(c));
    if (!drives::existeEm(drives::c(), c)) return 0;
    File f = drives::c().open(c, FILE_READ);
    if (!f) return 0;
    const size_t n = pos < f.size() && f.seek(pos) ? f.read(out, tam) : 0;
    f.close();
    return n;
}

}  // namespace registro
