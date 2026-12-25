#include "radio.h"

#include <Arduino.h>
#include <M5Cardputer.h>
#include <errno.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <new>

#include "m5remote.h"
#include "memoria.h"
#include "rede.h"
#include "registro.h"
#include "wifi.h"

namespace { void* g_rascunho = nullptr; }
#define MINIMP3_SCRATCH g_rascunho
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_NO_STDIO
#define MINIMP3_IMPLEMENTATION
#pragma GCC push_options
#pragma GCC optimize("O3")
#include "../../lib/minimp3/minimp3.h"
#pragma GCC pop_options

namespace radio {

namespace {

constexpr size_t ENTRADA_MIN = 8 * 1024, ENTRADA_MAX = 24 * 1024;  // 0,5 a 1,5 s a 128 kbps, conforme a RAM
size_t g_entrada = ENTRADA_MIN;
constexpr int AMOSTRAS = 1152, SAIDAS = 3;
constexpr uint8_t CANAL = 6;              // os bips do sistema usam os outros
constexpr uint32_t CONECTAR_MS = 8000, PARADO_MS = 9000;
constexpr int TENTATIVAS = 4;
constexpr size_t SOBRAR = 28 * 1024;      // o que tem de ficar livre para o sistema e o app

struct Memoria {
    mp3dec_t dec;
    mp3dec_scratch_t rascunho;
    int16_t saida[SAIDAS][AMOSTRAS];
};

// O pedido: escrito pela tarefa principal, lido pela da rádio.
portMUX_TYPE g_trava = portMUX_INITIALIZER_UNLOCKED;
char g_url[MAX_URL + 1] = "", g_nome[64] = "", g_app[24] = "";
volatile bool g_quer = false;             // a tarefa deve existir
volatile uint32_t g_pedido = 0;           // muda a cada tocar() e parar()
volatile bool g_viva = false;             // a tarefa existe
Info g_info;

bool g_ligada = false;                    // a pessoa quer ouvir (mesmo pausada)
int g_pausas = 0;
volatile uint32_t g_cedeAte = 0;          // 0 = não cedeu
volatile bool g_cedeu = false;

void estado(Estado e, Falha f = Falha::Nenhuma) {
    portENTER_CRITICAL(&g_trava);
    g_info.estado = e;
    g_info.falha = f;
    if (e != Estado::Tocando) g_info.nivel = 0;
    portEXIT_CRITICAL(&g_trava);
}

void titulo(const char* s) {
    portENTER_CRITICAL(&g_trava);
    strlcpy(g_info.titulo, s, sizeof(g_info.titulo));
    portEXIT_CRITICAL(&g_trava);
}

// StreamTitle='Artista - Música';  Vira UTF-8 só com o que a fonte do aparelho tem (Latin-1). As rádios
// mandam UTF-8 ou Latin-1; um título de outro alfabeto fica vazio.
void lerTitulo(const char* b) {
    const char* p = strstr(b, "StreamTitle='");
    if (!p) return;
    p += 13;
    const char* fim = strstr(p, "';");
    if (!fim) fim = p + strlen(p);
    bool utf8 = true;
    for (const uint8_t* q = (const uint8_t*)p; q < (const uint8_t*)fim;) {
        const int n = *q < 0x80 ? 0 : (*q & 0xE0) == 0xC0 ? 1 : (*q & 0xF0) == 0xE0 ? 2 : (*q & 0xF8) == 0xF0 ? 3 : -1;
        if (n < 0) { utf8 = false; break; }
        q++;
        for (int i = 0; i < n; i++, q++)
            if (q >= (const uint8_t*)fim || (*q & 0xC0) != 0x80) { utf8 = false; break; }
        if (!utf8) break;
    }
    char s[sizeof(g_info.titulo)];
    size_t k = 0;
    int perdidas = 0;
    for (const uint8_t* q = (const uint8_t*)p; q < (const uint8_t*)fim && k + 3 < sizeof(s);) {
        uint32_t c = *q++;
        if (utf8 && c >= 0x80) {
            const int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= 0x3F >> n;
            for (int i = 0; i < n; i++) c = c << 6 | (*q++ & 0x3F);
        }
        if (c == 0x2018 || c == 0x2019) c = '\'';
        else if (c == 0x201C || c == 0x201D) c = '"';
        else if (c == 0x2013 || c == 0x2014) c = '-';
        if (c < 32 || c == 127) c = ' ';
        if (c < 0x80) s[k++] = (char)c;
        else if (c >= 0xA1 && c <= 0xFF) { s[k++] = 0xC0 | c >> 6; s[k++] = 0x80 | (c & 0x3F); }
        else perdidas++;
    }
    s[k] = 0;
    char* ini = s;
    while (*ini == ' ' || *ini == '-') ini++;
    while (k && s + k > ini && (s[k - 1] == ' ' || s[k - 1] == '-')) s[--k] = 0;
    titulo(perdidas > (int)strlen(ini) / 4 ? "" : ini);
}

constexpr size_t MAX_DESTINO = 480;

// Uma ligação. Tudo sem bloquear, para poder parar no meio.
struct Fluxo {
    int s = -1;
    uint32_t pedido;
    int intervalo = 0, faltaMeta = 0;     // bytes de som até o próximo título
    int meta = 0, metaLidos = 0;          // o título que está chegando
    char texto[400];

    ~Fluxo() { fechar(); }
    void fechar() { if (s >= 0) { lwip_close(s); s = -1; } }
    bool parou() const { return g_pedido != pedido || !g_quer; }

    bool pronto(bool escrever, uint32_t ms) {
        const uint32_t t0 = millis();
        while (!parou() && millis() - t0 < ms) {
            fd_set f;
            FD_ZERO(&f);
            FD_SET(s, &f);
            timeval t = {0, 100000};
            if (lwip_select(s + 1, escrever ? nullptr : &f, escrever ? &f : nullptr, nullptr, &t) > 0) return true;
        }
        return false;
    }

    int byte() {  // do cabeçalho
        uint8_t c;
        for (;;) {
            const int n = lwip_recv(s, &c, 1, MSG_DONTWAIT);
            if (n == 1) return c;
            if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) return -1;
            if (!pronto(false, CONECTAR_MS)) return -1;
        }
    }

    // Uma linha do cabeçalho; a que não cabe é cortada. 'resta' limita o cabeçalho inteiro.
    bool linha(char* b, size_t max, int& resta) {
        size_t n = 0;
        for (;;) {
            const int c = byte();
            if (c < 0 || --resta <= 0) return false;
            if (c == '\n') break;
            if (c != '\r' && n + 1 < max) b[n++] = (char)c;
        }
        b[n] = 0;
        return true;
    }

    // 'url' (MAX_DESTINO + 1) é mudada pelos redirecionamentos, que podem ser bem mais compridos que o endereço
    // da lista: os da rádio SWR passam de 230 letras. 'b' e 'destino' são espaço de trabalho.
    Falha ligar(char* url, char (&b)[640], char (&destino)[MAX_DESTINO + 1]) {
        for (int salto = 0; salto < 5 && !parou(); salto++) {
            fechar();
            if (strncmp(url, "http://", 7)) return Falha::SemResposta;
            char host[100];
            const char* h = url + 7;
            const size_t n = strcspn(h, ":/?#");
            if (!n || n >= sizeof(host) || memchr(h, '@', strcspn(h, "/?#"))) return Falha::SemResposta;
            memcpy(host, h, n);
            host[n] = 0;
            const char* p = h + n;
            int porta = 80;
            if (*p == ':') { porta = atoi(++p); p += strspn(p, "0123456789"); }
            if (porta < 1 || porta > 65535) return Falha::SemResposta;

            addrinfo quer = {}, *r = nullptr;
            quer.ai_family = AF_INET;
            quer.ai_socktype = SOCK_STREAM;
            if (lwip_getaddrinfo(host, nullptr, &quer, &r) || !r) return Falha::SemResposta;
            sockaddr_in para = *(sockaddr_in*)r->ai_addr;
            lwip_freeaddrinfo(r);
            para.sin_port = htons(porta);
            if (!rede::publico(IPAddress(para.sin_addr.s_addr))) {  // nunca a rede local (6.1)
                Serial.println("[radio] recusada: o endereco nao e da internet");
                return Falha::SemResposta;
            }
            if (parou()) return Falha::SemResposta;
            s = lwip_socket(AF_INET, SOCK_STREAM, 0);
            if (s < 0) return Falha::SemMemoria;
            lwip_fcntl(s, F_SETFL, lwip_fcntl(s, F_GETFL, 0) | O_NONBLOCK);
            if (lwip_connect(s, (sockaddr*)&para, sizeof(para)) < 0 && errno != EINPROGRESS) return Falha::SemResposta;
            int erro = 0;
            socklen_t t = sizeof(erro);
            if (!pronto(true, CONECTAR_MS) || lwip_getsockopt(s, SOL_SOCKET, SO_ERROR, &erro, &t) || erro) return Falha::SemResposta;

            const int m = snprintf(b, sizeof(b), "GET %s%s HTTP/1.0\r\nHost: %.*s\r\nUser-Agent: AuriumOS\r\nIcy-MetaData: 1\r\n"
                                   "Accept: */*\r\nConnection: close\r\n\r\n", *p == '/' ? "" : "/", p, (int)strcspn(h, "/?#"), h);
            if (m >= (int)sizeof(b) || lwip_send(s, b, m, 0) != m) return Falha::SemResposta;

            int resta = 8192;
            if (!linha(b, sizeof(b), resta)) return Falha::SemResposta;
            const char* esp = strchr(b, ' ');
            const int codigo = esp ? atoi(esp + 1) : 0;
            destino[0] = 0;
            bool pedacos = false;
            intervalo = 0;
            for (;;) {
                if (!linha(b, sizeof(b), resta)) return Falha::SemResposta;
                if (!b[0]) break;
                char* v = strchr(b, ':');
                if (!v) continue;
                *v++ = 0;
                while (*v == ' ') v++;
                if (!strcasecmp(b, "icy-metaint")) intervalo = constrain(atoi(v), 0, 1 << 20);
                else if (!strcasecmp(b, "location")) { if (strlcpy(destino, v, sizeof(destino)) >= sizeof(destino)) destino[0] = 0; }
                else if (!strcasecmp(b, "transfer-encoding") && strcasestr(v, "chunked")) pedacos = true;
            }
            if (codigo >= 301 && codigo <= 308 && destino[0]) {
                if (destino[0] == '/' && destino[1] != '/') {  // no mesmo servidor
                    const size_t base = 7 + strcspn(h, "/?#");
                    if (base + strlen(destino) > MAX_DESTINO) return Falha::SemResposta;
                    strcpy(url + base, destino);
                } else {
                    strlcpy(url, destino, MAX_DESTINO + 1);
                }
                continue;
            }
            if (codigo != 200) return Falha::SemResposta;
            if (pedacos) return Falha::Formato;
            faltaMeta = intervalo;
            meta = metaLidos = 0;
            return Falha::Nenhuma;
        }
        return Falha::SemResposta;
    }

    // Lê o que já chegou, sem esperar. Separa os títulos do som. -1 = a ligação caiu.
    int ler(uint8_t* b, size_t max) {
        size_t total = 0;
        while (total < max) {
            int n;
            if (intervalo && !faltaMeta) {
                if (!meta) {
                    uint8_t t;
                    n = lwip_recv(s, &t, 1, MSG_DONTWAIT);
                    if (n == 1) { meta = t * 16; metaLidos = 0; if (!meta) faltaMeta = intervalo; continue; }
                } else {
                    char resto[64];
                    const bool cabe = metaLidos < (int)sizeof(texto) - 1;
                    n = cabe ? lwip_recv(s, texto + metaLidos, min(meta - metaLidos, (int)sizeof(texto) - 1 - metaLidos), MSG_DONTWAIT)
                             : lwip_recv(s, resto, min(meta - metaLidos, (int)sizeof(resto)), MSG_DONTWAIT);
                    if (n > 0) {
                        metaLidos += n;
                        if (metaLidos >= meta) {
                            texto[min(meta, (int)sizeof(texto) - 1)] = 0;
                            lerTitulo(texto);
                            meta = 0;
                            faltaMeta = intervalo;
                        }
                        continue;
                    }
                }
            } else {
                const size_t quero = intervalo ? min(max - total, (size_t)faltaMeta) : max - total;
                n = lwip_recv(s, b + total, quero, MSG_DONTWAIT);
                if (n > 0) { total += n; if (intervalo) faltaMeta -= n; continue; }
            }
            if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) return total ? (int)total : -1;
            break;
        }
        return total;
    }
};

// Toca até pedirem para parar ou a ligação cair. Devolve se chegou a tocar.
bool tocarFluxo(Fluxo& f, Memoria& m, uint8_t* ent, Falha& falha) {
    size_t ini = 0, fim = 0;
    int vez = 0, ruins = 0;
    bool enchendo = true, tocou = false;
    uint32_t chegou = millis(), encheEm = millis(), usDecod = 0, quadros = 0, medir = millis();
    int secas = 0;
    mp3dec_init(&m.dec);
    falha = Falha::SemResposta;
    while (!f.parou()) {
        if (ini > g_entrada / 2 || (ini && fim == g_entrada)) { memmove(ent, ent + ini, fim - ini); fim -= ini; ini = 0; }
        const int n = f.ler(ent + fim, g_entrada - fim);
        if (n > 0) { fim += n; chegou = millis(); }
        const size_t tem = fim - ini;
        if (n < 0 && tem < 2048) return tocou;
        if (millis() - chegou > PARADO_MS) return tocou;
        if (enchendo) {
            if (tem < g_entrada * 3 / 5 && !(tem > 4096 && millis() - encheEm > 1200)) { delay(10); continue; }
            enchendo = false;
        }
        if (tem < 1500 && n >= 0) {  // a rede não acompanhou: guarda de novo antes de tocar
            enchendo = true;
            encheEm = millis();
            secas++;
            continue;
        }
        mp3dec_frame_info_t q;
        const uint32_t t0 = micros();
        int16_t* s = m.saida[vez];  // os dois canais já vêm juntos
        const int amostras = mp3dec_decode_frame(&m.dec, ent + ini, tem, s, &q);
        usDecod += micros() - t0;
        ini += q.frame_bytes;
        if (!amostras) {
            if (!q.frame_bytes) {  // precisa de mais dados
                if (fim - ini >= g_entrada - 1024) { falha = Falha::Formato; return false; }
                delay(5);
            }
            if (!tocou && ++ruins > 60) { falha = Falha::Formato; return false; }
            continue;
        }
        quadros++;
        int maior = 0;
        for (int i = 0; i < amostras; i++) maior = max(maior, abs((int)s[i]));
        vez = (vez + 1) % SAIDAS;
        // Espera aqui quando já há dois na fila: é o que dá o ritmo.
        if (!M5Cardputer.Speaker.playRaw(s, amostras, q.hz, false, 1, CANAL)) delay(20);
        if (!tocou) {
            tocou = true;
            estado(Estado::Tocando);
            Serial.printf("[radio] tocando: %d kbps, %d Hz, %d canal(is)\n", q.bitrate_kbps, q.hz, q.channels);
        }
        portENTER_CRITICAL(&g_trava);
        g_info.kbps = q.bitrate_kbps;
        g_info.nivel = max(maior * 100 / 32768, g_info.nivel * 7 / 8);
        portEXIT_CRITICAL(&g_trava);
        if (millis() - medir >= 30000) {
            Serial.printf("[radio] processador %u%%, guardado %u de %u bytes, %d falta(s) de rede, pilha livre %u\n",
                          (unsigned)(usDecod / ((millis() - medir) * 10)), (unsigned)(fim - ini), (unsigned)g_entrada, secas,
                          (unsigned)uxTaskGetStackHighWaterMark(nullptr));
            medir = millis();
            usDecod = quadros = secas = 0;
        }
    }
    return tocou;
}

void rodar(Memoria& m, uint8_t* ent) {
    while (g_quer) {
        char url[MAX_URL + 1];
        portENTER_CRITICAL(&g_trava);
        const uint32_t pedido = g_pedido;
        strlcpy(url, g_url, sizeof(url));
        g_info.titulo[0] = 0;
        g_info.kbps = 0;
        portEXIT_CRITICAL(&g_trava);
        estado(Estado::Conectando);
        Falha falha = Falha::SemResposta;
        for (int t = 0; t < TENTATIVAS; t++) {
            const uint32_t t0 = millis();
            {
                // Os títulos e o cabeçalho ficam na pilha desta tarefa.
                Fluxo f;
                f.pedido = pedido;
                // Os endereços ficam na guarda de som, que ainda está vazia.
                struct Trabalho { char url[MAX_DESTINO + 1], destino[MAX_DESTINO + 1], b[640]; };
                static_assert(sizeof(Trabalho) <= ENTRADA_MIN, "nao cabe");
                Trabalho& w = *(Trabalho*)ent;
                strlcpy(w.url, url, sizeof(w.url));
                falha = f.ligar(w.url, w.b, w.destino);
                if (falha == Falha::Nenhuma && tocarFluxo(f, m, ent, falha)) {
                    if (millis() - t0 > 20000) t = 0;  // tocou bem: as tentativas recomeçam
                }
                M5Cardputer.Speaker.stop(CANAL);
                if (f.parou()) break;
            }
            if (falha == Falha::Formato) break;
            Serial.printf("[radio] caiu ou nao respondeu (tentativa %d)\n", t + 1);
            estado(Estado::Conectando);
            for (int k = 0; k < 10 * (t + 1) && g_quer && g_pedido == pedido; k++) delay(100);
            if (!g_quer || g_pedido != pedido) break;
        }
        if (!g_quer || g_pedido != pedido) continue;
        estado(Estado::Erro, wifi::estado() == wifi::Estado::Conectado ? falha : Falha::SemWifi);
        // Fica no erro até outro pedido, sem segurar a RAM.
        portENTER_CRITICAL(&g_trava);
        if (g_pedido == pedido) g_quer = false;
        portEXIT_CRITICAL(&g_trava);
    }
}

void tarefa(void*) {
    for (;;) {
        if (!M5Cardputer.Speaker.isRunning()) M5Cardputer.Speaker.begin();  // já com a RAM dele na conta
        Memoria* m = new (std::nothrow) Memoria;
        // A guarda de som cresce com a RAM que sobra: com mais, a música aguenta uma rede pior.
        uint8_t* ent = nullptr;
        for (g_entrada = ENTRADA_MAX; m && !ent && g_entrada >= ENTRADA_MIN; g_entrada -= ent ? 0 : 4096)
            if (g_entrada == ENTRADA_MIN || memoria::ler().livre >= g_entrada + SOBRAR + 4 * 1024) ent = (uint8_t*)malloc(g_entrada);
        if (m && ent) {
            memoria::imprimir("radio");
            g_rascunho = &m->rascunho;
            rodar(*m, ent);
        } else {
            Serial.println("[radio] sem memoria");
            estado(Estado::Erro, Falha::SemMemoria);
            g_quer = false;
        }
        // O alto-falante ainda pode estar lendo o último pedaço.
        M5Cardputer.Speaker.stop(CANAL);
        for (int i = 0; i < 20 && M5Cardputer.Speaker.isPlaying(CANAL); i++) delay(5);
        delay(15);
        free(ent);
        delete m;
        portENTER_CRITICAL(&g_trava);
        const bool acabou = !g_quer;  // pediram outra rádio bem agora: recomeça
        if (acabou) g_viva = false;
        portEXIT_CRITICAL(&g_trava);
        if (acabou) break;
    }
    vTaskDelete(nullptr);
}

bool cabe() {
    const memoria::Estado e = memoria::ler();
    return e.livre >= KB * 1024 + SOBRAR && e.maiorBloco >= sizeof(Memoria) + 4096;
}

bool comecar() {
    if (!g_viva && !cabe()) m5remote::soltarParada();
    if (!g_viva && !cabe()) {
        memoria::imprimir("radio nao cabe");
        estado(Estado::Erro, Falha::SemMemoria);
        return false;
    }
    if (wifi::estado() != wifi::Estado::Conectado) {
        estado(Estado::Erro, Falha::SemWifi);
        return false;
    }
    portENTER_CRITICAL(&g_trava);
    g_pedido++;
    g_quer = true;
    const bool criar = !g_viva;
    if (criar) g_viva = true;
    portEXIT_CRITICAL(&g_trava);
    estado(Estado::Conectando);
    // No núcleo do Wi-Fi: o das telas fica livre. Acima do loop, para o som não falhar.
    if (criar && xTaskCreatePinnedToCore(tarefa, "radio", 5632, nullptr, 3, nullptr, 0) != pdPASS) {
        g_viva = g_quer = false;
        estado(Estado::Erro, Falha::SemMemoria);
        return false;
    }
    return true;
}

void soltar(Estado e) {
    portENTER_CRITICAL(&g_trava);
    g_quer = false;
    g_pedido++;
    portEXIT_CRITICAL(&g_trava);
    estado(e);
}

// Espera a tarefa devolver a RAM. Presa numa busca de DNS, ela pode levar alguns segundos.
void esperar(uint32_t ms) {
    for (const uint32_t t0 = millis(); g_viva && millis() - t0 < ms;) delay(5);
}

}  // namespace

bool tocar(const char* url, const char* nome, const char* app) {
    const size_t n = strlen(url);
    if (strncmp(url, "http://", 7) || n < 10 || n > MAX_URL) return false;
    for (const char* p = url; *p; p++) if (*p <= 32 || *p >= 127) return false;  // nada de linhas a mais no pedido
    portENTER_CRITICAL(&g_trava);
    strlcpy(g_url, url, sizeof(g_url));
    strlcpy(g_nome, nome, sizeof(g_nome));
    strlcpy(g_app, app, sizeof(g_app));
    g_info.titulo[0] = 0;
    portEXIT_CRITICAL(&g_trava);
    g_ligada = true;
    g_cedeu = false;
    if (g_pausas) { estado(Estado::Pausada); return true; }
    registro::evento("Rádio: %s", nome);
    return g_ligada = comecar();
}

void parar() {
    if (!g_ligada && !g_quer) { if (g_info.estado == Estado::Erro) estado(Estado::Parada); return; }
    g_ligada = false;
    g_cedeu = false;
    soltar(Estado::Parada);
    titulo("");
}

Info info() {
    portENTER_CRITICAL(&g_trava);
    Info i = g_info;
    portEXIT_CRITICAL(&g_trava);
    return i;
}

bool ativa() { return g_ligada; }
const char* nome() { return g_nome; }
const char* url() { return g_url; }
const char* app() { return g_app; }

void pausar(bool sim) {
    g_pausas = max(0, g_pausas + (sim ? 1 : -1));
    if (!g_ligada) return;
    if (sim && g_pausas == 1) {
        soltar(Estado::Pausada);
        esperar(3000);
        Serial.println("[radio] pausada: a memoria e do app");
    } else if (!sim && !g_pausas && !g_cedeu) {
        if (!comecar()) g_ligada = false;
    }
}

void ceder(uint32_t ms) {
    if (!g_ligada) return;
    g_cedeAte = millis() + ms;
    if (g_cedeu) return;
    g_cedeu = true;
    soltar(Estado::Pausada);
    esperar(3000);
    Serial.println("[radio] pausada: a memoria e da Loja");
}

void atualizar() {
    if (!g_ligada) return;
    if (g_cedeu && !g_pausas && (int32_t)(millis() - g_cedeAte) > 0 && cabe()) {
        g_cedeu = false;
        if (!comecar()) g_ligada = false;
        return;
    }
    if (g_info.estado == Estado::Erro && !g_quer) g_ligada = false;  // desistiu
}

}  // namespace radio
