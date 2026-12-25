#include "loja.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include <esp_task_wdt.h>
#include <mbedtls/sha256.h>
#include "../hal/hal.h"
#include "assinatura.h"
#include "aup.h"
#include "cliente_tls.h"
#include "drives.h"
#include "idioma.h"
#include "memoria.h"
#include "radio.h"
#include "m5remote.h"
#include "raizes_github.h"
#include "rede.h"
#include "wifi.h"

namespace loja {

volatile uint32_t feito = 0, total = 0;

namespace {

constexpr const char* CATALOGO = "https://raw.githubusercontent.com/roothubsoftwares/AuriumStore/main/catalogo";
constexpr const char* PASTA = "/cache/loja";
constexpr const char* ARQ_CATALOGO = "/cache/loja/catalogo.json";
constexpr const char* ARQ_NOVO = "/cache/loja-novo.json";
constexpr const char* ARQ_SIG = "/cache/loja/catalogo.sig";
constexpr const char* ARQ_PARTE = "/cache/loja/baixando.part";
constexpr const char* ARQ_PACOTE = "/cache/loja/pacote.aup";
constexpr const char* ARQ_SERIE = "/config/loja.json";  // no C:, fora do cartão
constexpr size_t MAX_SIG = 640, MAX_CATALOGO = 256 * 1024, MAX_IMAGEM = 48 * 1024, TAM_PAPEL = 240 * 135 * 2;
constexpr size_t MAX_PACOTE = 8 * 1024 * 1024;
constexpr uint32_t PARADO_MS = 12000;
constexpr uint32_t PILHA = 12288;  // o mbedTLS usa ~7 KB e o Ed25519 com a FAT, ~6 KB

TaskHandle_t g_tarefa = nullptr;
std::function<void()> g_trabalho;
volatile bool g_ocupada = false, g_cancelar = false, g_encerrar = false;
ClienteTls* g_cli = nullptr;
char g_host[64] = "";  // com quem g_cli está ligado
char g_midia[160] = "";

void corpoTarefa(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (g_encerrar) break;
        if (g_trabalho) g_trabalho();
        g_trabalho = nullptr;
        const uint32_t sobrou = uxTaskGetStackHighWaterMark(nullptr);
        if (sobrou < 1536) Serial.printf("[loja] pilha da tarefa quase no fim: sobraram %u bytes\n", (unsigned)sobrou);
        g_ocupada = false;
    }
    g_tarefa = nullptr;
    vTaskDelete(nullptr);
}

void paraHex(const uint8_t* b, char* out) {
    for (int i = 0; i < 32; i++) sprintf(out + 2 * i, "%02x", b[i]);
}

bool ehHex64(const char* s) {
    for (int i = 0; i < 64; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return true;
}

// Só nomes no formato <sha256>.bin, .jpg ou .raw: eles viram caminho no disco e na internet.
bool imagemValida(const char* s) {
    return strlen(s) == 68 && ehHex64(s) && (!strcmp(s + 64, ".bin") || !strcmp(s + 64, ".jpg") || !strcmp(s + 64, ".raw"));
}

// --- HTTPS --------------------------------------------------------------------------------

// Só o GitHub: o redirecionamento do Release não pode levar para outro lugar.
bool hostPermitido(const char* h) {
    static const char FIM[] = ".githubusercontent.com";
    const size_t n = strlen(h), m = sizeof(FIM) - 1;
    return !strcmp(h, "github.com") || (n > m && !strcmp(h + n - m, FIM));
}

void desligar() {
    if (g_cli) { g_cli->stop(); delete g_cli; g_cli = nullptr; }
    g_host[0] = 0;
}

Erro ligar(const char* host) {
    if (g_cli && !strcmp(g_host, host) && g_cli->connected()) return Erro::Ok;
    desligar();
    if (wifi::estado() != wifi::Estado::Conectado) return Erro::SemWifi;
    if (!m5remote::liberarMemoria() && radio::ativa()) radio::ceder(60000);  // a música para e volta sozinha
    if (!m5remote::liberarMemoria()) {
        Serial.printf("[loja] sem RAM para o TLS (maior bloco %u)\n", (unsigned)memoria::ler().maiorBloco);
        return Erro::SemMemoria;
    }
    g_cli = new (std::nothrow) ClienteTls;
    if (!g_cli) return Erro::SemMemoria;
    g_cli->setCACert(RAIZES_GITHUB);
    g_cli->setTimeout(10);
    const uint32_t t0 = millis();
    if (!g_cli->connect(host, 443, 10000)) {
        char e[80] = "";
        g_cli->lastError(e, sizeof(e));
        Serial.printf("[loja] sem conexao com %s: %s\n", host, e);
        desligar();
        return Erro::SemConexao;
    }
    if (!rede::conferirDestino(*g_cli, "loja")) { desligar(); return Erro::SemConexao; }
    strlcpy(g_host, host, sizeof(g_host));
    Serial.printf("[loja] conectado a %s em %lu ms\n", host, millis() - t0);
    return Erro::Ok;
}

// Uma linha do cabeçalho. A que não cabe é cortada, não recusada: o github.com manda uma
// Content-Security-Policy de uns 4 KB. O cabeçalho inteiro tem limite ('resta').
bool lerCabecalho(char* buf, size_t max, size_t& resta) {
    size_t n = 0;
    uint32_t ultimo = millis();
    while (resta) {
        const int c = g_cli->available() ? g_cli->read() : -1;
        if (c < 0) {
            if (g_cancelar || !g_cli->connected() || millis() - ultimo > PARADO_MS) return false;
            delay(2);
            continue;
        }
        ultimo = millis();
        resta--;
        if (c == '\n') { buf[n] = 0; return true; }
        if (c != '\r' && n + 1 < max) buf[n++] = (char)c;
    }
    return false;
}

using Destino = std::function<bool(const uint8_t*, size_t)>;

// GET com até 3 redirecionamentos. O corpo vai para 'destino' aos poucos. A conexão fica
// aberta para o próximo pedido ao mesmo servidor.
Erro obter(const char* endereco, size_t maximo, const Destino& destino) {
    std::unique_ptr<char[]> url(new (std::nothrow) char[1536]), linha(new (std::nothrow) char[1536]);
    if (!url || !linha) return Erro::SemMemoria;
    constexpr size_t TAM = 1536;
    strlcpy(url.get(), endereco, TAM);
    bool reusada = false;
    for (int salto = 0; salto < 5; salto++) {
        if (strncmp(url.get(), "https://", 8)) return Erro::Resposta;
        char host[64];
        const char* h = url.get() + 8;
        const char* caminho = strchr(h, '/');
        if (!caminho || (size_t)(caminho - h) >= sizeof(host)) return Erro::Resposta;
        memcpy(host, h, caminho - h);
        host[caminho - h] = 0;
        if (!hostPermitido(host)) {
            Serial.printf("[loja] endereco recusado: %s\n", host);
            return Erro::Resposta;
        }
        reusada = g_cli && !strcmp(g_host, host) && g_cli->connected();
        const Erro e = ligar(host);
        if (e != Erro::Ok) return e;
        String pedido;  // num pedaço só: cada write vira um registro TLS
        pedido.reserve(strlen(caminho) + 160);
        pedido = "GET ";
        pedido += caminho;
        pedido += " HTTP/1.1\r\nHost: ";
        pedido += host;
        pedido += "\r\nUser-Agent: AuriumOS/" AURIUM_VERSAO "\r\nAccept-Encoding: identity\r\n\r\n";
        g_cli->write((const uint8_t*)pedido.c_str(), pedido.length());

        size_t resta = 16 * 1024;
        if (!lerCabecalho(linha.get(), TAM, resta) || strncmp(linha.get(), "HTTP/1.", 7)) {
            desligar();
            if (reusada) continue;  // o servidor tinha fechado a conexão guardada: liga de novo
            return g_cancelar ? Erro::Cancelado : Erro::SemConexao;
        }
        const int codigo = atoi(linha.get() + 9);
        long corpo = -1;
        bool fechar = false, ok = false, temDestino = false;
        for (int k = 0; k < 64; k++) {
            if (!lerCabecalho(linha.get(), TAM, resta)) break;
            if (!linha[0]) { ok = true; break; }
            if (!strncasecmp(linha.get(), "Content-Length:", 15)) corpo = atol(linha.get() + 15);
            else if (!strncasecmp(linha.get(), "Connection:", 11)) fechar = strcasestr(linha.get(), "close");
            else if (!strncasecmp(linha.get(), "Location:", 9)) {
                const char* v = linha.get() + 9;
                while (*v == ' ') v++;
                strlcpy(url.get(), v, TAM);
                temDestino = true;
            }
        }
        if (!ok) { desligar(); return Erro::SemConexao; }
        if (codigo >= 301 && codigo <= 308 && temDestino) { desligar(); continue; }
        if (codigo != 200 || corpo < 0 || (size_t)corpo > maximo) {
            Serial.printf("[loja] resposta recusada: %d, %ld bytes\n", codigo, corpo);
            desligar();
            return Erro::Resposta;
        }
        feito = 0;
        total = corpo;
        std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[2048]);
        if (!buf) { desligar(); return Erro::SemMemoria; }
        uint32_t ultimo = millis();
        size_t falta = corpo;
        while (falta) {
            if (g_cancelar) { desligar(); return Erro::Cancelado; }
            const int n = g_cli->read(buf.get(), falta < 2048 ? falta : 2048);
            if (n <= 0) {
                if ((!g_cli->connected() && !g_cli->available()) || millis() - ultimo > PARADO_MS) {
                    desligar();
                    return Erro::SemConexao;
                }
                delay(5);
                continue;
            }
            ultimo = millis();
            falta -= n;
            feito = corpo - falta;
            if (!destino(buf.get(), n)) { desligar(); return Erro::Disco; }
        }
        if (fechar) desligar();
        return Erro::Ok;
    }
    return Erro::Resposta;
}

bool criarPasta() {
    if (drives::existeEm(disco(), PASTA)) return true;
    if (!drives::existeEm(disco(), "/cache")) disco().mkdir("/cache");
    return disco().mkdir(PASTA);
}

// Baixa para um arquivo, conferindo o SHA-256 (em hexadecimal). Só troca de nome no fim.
Erro baixarArquivo(const char* url, const char* destino, size_t maximo, const char* sha) {
    if (!criarPasta()) return Erro::Disco;
    File f = disco().open(ARQ_PARTE, FILE_WRITE);
    if (!f) return Erro::Disco;
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    Erro e = obter(url, maximo, [&](const uint8_t* b, size_t n) {
        mbedtls_sha256_update(&ctx, b, n);
        const size_t g = f.write(b, n);
        if (g != n) Serial.printf("[loja] gravou %u de %u bytes em %s (no byte %u): erro %d %s\n", (unsigned)g, (unsigned)n, ARQ_PARTE, (unsigned)feito, errno, strerror(errno));
        return g == n;
    });
    uint8_t dig[32];
    char hex[65];
    mbedtls_sha256_finish(&ctx, dig);
    mbedtls_sha256_free(&ctx);
    paraHex(dig, hex);
    f.close();
    if (e == Erro::Ok && strcmp(hex, sha)) {
        Serial.println("[loja] hash diferente, recusado");
        e = Erro::Assinatura;
    }
    if (e == Erro::Ok) {
        if (drives::existeEm(disco(), destino)) disco().remove(destino);
        if (!disco().rename(ARQ_PARTE, destino)) {
            Serial.printf("[loja] nao renomeou para %s\n", destino);
            e = Erro::Disco;
        }
    }
    if (e != Erro::Ok) disco().remove(ARQ_PARTE);
    return e;
}

// --- Catálogo ----------------------------------------------------------------------------

uint32_t serieVista() {
    if (!drives::cMontado() || !drives::existe(ARQ_SERIE)) return 0;
    File f = drives::c().open(ARQ_SERIE, FILE_READ);
    JsonDocument doc;
    const uint32_t s = f && !deserializeJson(doc, f) ? doc["serie"] | 0u : 0;
    if (f) f.close();
    return s;
}

void guardarSerie(uint32_t s) {
    if (!drives::cMontado() || s <= serieVista()) return;
    File f = drives::c().open(ARQ_SERIE, FILE_WRITE);
    if (!f) return;
    f.printf("{\"serie\":%u}", (unsigned)s);
    f.close();
}

// Confere um .sig de catálogo. A série fica em 'versao'.
bool conferirSig(const char* sig, assinatura::Manifesto& m) {
    const assinatura::Resultado r = assinatura::conferirTexto(sig, &m);
    if (r != assinatura::Resultado::Ok || strcmp(m.tipo, "catalogo") || m.tamanho == 0 || m.tamanho > MAX_CATALOGO) {
        Serial.printf("[loja] assinatura do catalogo recusada: %s\n", assinatura::texto(r));
        return false;
    }
    if (strtoul(m.versao, nullptr, 10) < serieVista()) {
        Serial.printf("[loja] catalogo velho (serie %s), recusado\n", m.versao);
        return false;
    }
    return true;
}

bool lerSigGuardada(char* sig) {
    if (!drives::existeEm(disco(), ARQ_SIG)) return false;
    File f = disco().open(ARQ_SIG, FILE_READ);
    if (!f || f.size() > MAX_SIG) { if (f) f.close(); return false; }
    const size_t n = f.read((uint8_t*)sig, MAX_SIG);
    f.close();
    sig[n] = 0;
    return n > 0;
}

// Texto no idioma atual, ou em inglês.
const char* noIdioma(JsonVariantConst v) {
    static const char* const COD[] = {"pt", "en", "es"};
    const char* s = v[COD[idioma::indice()]] | (const char*)nullptr;
    return s ? s : v["en"] | "";
}

bool idValido(const char* id) {
    const size_t n = strlen(id);
    if (!n || n > 23) return false;
    for (; *id; id++)
        if (!((*id >= 'a' && *id <= 'z') || (*id >= '0' && *id <= '9') || *id == '_')) return false;
    return true;
}

uint16_t cor565(const char* s) {
    if (s[0] != '#' || strlen(s) != 7) return 0x528A;
    const long v = strtol(s + 1, nullptr, 16);
    return ((v >> 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 3) & 0x001F);
}

}  // namespace

// --- Tarefa --------------------------------------------------------------------------------

bool abrir() {
    if (g_tarefa) return true;
    g_ocupada = g_cancelar = g_encerrar = false;
    return xTaskCreatePinnedToCore(corpoTarefa, "loja", PILHA, nullptr, 1, &g_tarefa, 0) == pdPASS;
}

void fechar() {
    if (!g_tarefa) return;
    parar();
    g_encerrar = true;
    xTaskNotifyGive(g_tarefa);
    while (g_tarefa) delay(5);
    desligar();
    delay(20);  // a tarefa ociosa devolve a pilha
}

void rodar(std::function<void()> t) {
    if (!g_tarefa || g_ocupada) return;
    g_cancelar = false;
    feito = total = 0;
    g_trabalho = std::move(t);
    g_ocupada = true;
    xTaskNotifyGive(g_tarefa);
}

bool ocupada() { return g_ocupada; }
void cancelar() { g_cancelar = true; }
void parar() {
    g_cancelar = true;
    while (g_ocupada) { delay(10); esp_task_wdt_reset(); }
}
void soltarConexao() { if (!g_ocupada) desligar(); }

// --- Rede ----------------------------------------------------------------------------------

Erro sincronizar() {
    char sig[MAX_SIG + 1], url[200];
    size_t n = 0;
    snprintf(url, sizeof(url), "%s/catalogo.json.sig", CATALOGO);
    Erro e = obter(url, MAX_SIG, [&](const uint8_t* b, size_t k) {
        memcpy(sig + n, b, k);  // cabe: obter() já recusou mais que MAX_SIG
        n += k;
        return true;
    });
    if (e != Erro::Ok) return e;
    sig[n] = 0;
    {
        char velha[MAX_SIG + 1];
        if (lerSigGuardada(velha) && !strcmp(velha, sig) && catalogoValido()) {
            Serial.println("[loja] catalogo em dia");
            return Erro::Ok;
        }
    }
    assinatura::Manifesto m;
    if (!conferirSig(sig, m)) return Erro::Assinatura;
    char hex[65];
    paraHex(m.sha256, hex);
    snprintf(url, sizeof(url), "%s/catalogo.json", CATALOGO);
    e = baixarArquivo(url, ARQ_NOVO, m.tamanho, hex);
    if (e != Erro::Ok) return e;
    // Só agora sai o antigo, com as imagens dele: a pasta recomeça só com o catálogo novo.
    drives::apagarPasta(disco(), PASTA);
    if (!criarPasta() || !disco().rename(ARQ_NOVO, ARQ_CATALOGO)) return Erro::Disco;
    File f = disco().open(ARQ_SIG, FILE_WRITE);
    if (!f || f.write((const uint8_t*)sig, n) != n) { if (f) f.close(); return Erro::Disco; }
    f.close();
    guardarSerie(strtoul(m.versao, nullptr, 10));
    Serial.printf("[loja] catalogo novo: serie %s, %u bytes\n", m.versao, (unsigned)m.tamanho);
    return Erro::Ok;
}

static Erro baixarMidia(const Imagem& im, size_t maximo) {
    if (!imagemValida(im.nome) || !g_midia[0]) return Erro::Resposta;
    char url[240], destino[96], sha[65];
    snprintf(url, sizeof(url), "%s/%s", g_midia, im.nome);
    snprintf(destino, sizeof(destino), "%s/%s", PASTA, im.nome);
    memcpy(sha, im.nome, 64);
    sha[64] = 0;
    return baixarArquivo(url, destino, maximo, sha);
}
Erro baixarImagem(const Imagem& im) { return baixarMidia(im, MAX_IMAGEM); }
Erro baixarPapel(const Papel& p) { return baixarMidia(p.arquivo, TAM_PAPEL); }

Erro baixarPacote(const char* url, uint32_t tamanho, const char* sha256) {
    return baixarArquivo(url, ARQ_PACOTE, tamanho < MAX_PACOTE ? tamanho : MAX_PACOTE, sha256);
}

// --- Guardado ------------------------------------------------------------------------------

fs::FS& disco() { return hal::sdMontado() ? (fs::FS&)SD : drives::c(); }
const char* arquivoPacote() { return ARQ_PACOTE; }
void apagarPacote() { if (drives::existeEm(disco(), ARQ_PACOTE)) disco().remove(ARQ_PACOTE); }

bool catalogoValido() {
    char sig[MAX_SIG + 1];
    if (!lerSigGuardada(sig) || !drives::existeEm(disco(), ARQ_CATALOGO)) return false;
    assinatura::Manifesto m;
    if (!conferirSig(sig, m)) return false;
    File f = disco().open(ARQ_CATALOGO, FILE_READ);
    if (!f) return false;
    bool ok = f.size() == m.tamanho;
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    uint8_t buf[512];
    for (int n; ok && (n = f.read(buf, sizeof(buf))) > 0;) mbedtls_sha256_update(&ctx, buf, n);
    f.close();
    uint8_t dig[32];
    mbedtls_sha256_finish(&ctx, dig);
    mbedtls_sha256_free(&ctx);
    return ok && !memcmp(dig, m.sha256, 32);
}

// O que vem depois da lista de apps. Um catálogo antigo não tem; a Loja abre sem banners.
static void lerVitrine(File& f, Vitrine& v) {
    f.setTimeout(0);  // no fim do arquivo não há o que esperar
    if (!f.find("\"destaques\":")) return;
    JsonDocument doc;
    if (deserializeJson(doc, f)) { Serial.println("[loja] banners ilegiveis"); return; }
    for (JsonVariantConst d : doc.as<JsonArrayConst>()) {
        const char *app = d["app"] | "", *im = d["imagem"] | "";
        if (v.nBanners == MAX_BANNERS || !idValido(app) || !imagemValida(im)) continue;
        Banner& x = v.banners[v.nBanners++];
        strlcpy(x.app, app, sizeof(x.app));
        strlcpy(x.imagem.nome, im, sizeof(x.imagem.nome));
    }
    if (!f.find("\"temas\":[")) return;
    JsonDocument nada;  // aqui só interessa onde cada tema começa
    nada["x"] = true;
    while (v.nTemas < MAX_TEMAS && f.peek() == '{') {
        v.temas[v.nTemas] = f.position();
        if (deserializeJson(doc, f, DeserializationOption::Filter(nada))) return;
        v.nTemas++;
        if (f.read() != ',') return;
    }
}

bool lerTema(const Vitrine& v, int i, Tema& t) {
    t = Tema{};
    if (i < 0 || i >= v.nTemas) return false;
    File f = disco().open(ARQ_CATALOGO, FILE_READ);
    if (!f || !f.seek(v.temas[i])) return false;
    JsonDocument doc;
    const bool ok = !deserializeJson(doc, f);
    f.close();
    if (!ok) return false;
    strlcpy(t.nome, noIdioma(doc["nome"]), sizeof(t.nome));
    for (JsonVariantConst d : doc["papeis"].as<JsonArrayConst>()) {
        const char *id = d["id"] | "", *im = d["imagem"] | "", *arq = d["arquivo"] | "";
        if (t.n == PAPEIS_TEMA || !idValido(id) || !imagemValida(im) || !imagemValida(arq)) continue;
        Papel& x = t.papeis[t.n++];
        strlcpy(x.id, id, sizeof(x.id));
        strlcpy(x.nome, noIdioma(d["nome"]), sizeof(x.nome));
        strlcpy(x.imagem.nome, im, sizeof(x.imagem.nome));
        strlcpy(x.arquivo.nome, arq, sizeof(x.arquivo.nome));
    }
    return t.n > 0;
}

// Lê 'f' até o fim, com o SHA-256 dele; com 'g', copia também.
static bool passar(File& f, File* g, char hex[65]) {
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    uint8_t buf[512], dig[32];
    bool ok = true;
    for (int n; ok && (n = f.read(buf, sizeof(buf))) > 0;) {
        mbedtls_sha256_update(&ctx, buf, n);
        if (g) ok = g->write(buf, n) == (size_t)n;
    }
    mbedtls_sha256_finish(&ctx, dig);
    mbedtls_sha256_free(&ctx);
    paraHex(dig, hex);
    return ok;
}

bool copiarPapel(const Papel& p, const char* destino) {
    char origem[96], parte[96], hex[65];
    snprintf(origem, sizeof(origem), "%s/%s", PASTA, p.arquivo.nome);
    snprintf(parte, sizeof(parte), "%s.part", destino);
    File f = disco().open(origem, FILE_READ);
    if (!f) return false;
    fs::FS& fd = drives::de(destino);
    File g = fd.open(parte, FILE_WRITE);
    bool ok = g && f.size() == TAM_PAPEL && passar(f, &g, hex) && !strncmp(hex, p.arquivo.nome, 64);
    f.close();
    if (g) g.close();
    disco().remove(origem);  // já está no lugar dele, ou veio estragado
    // A imagem de antes só sai depois que a nova está inteira.
    if (ok) ok = (!drives::existeEm(fd, destino) || fd.remove(destino)) && fd.rename(parte, destino);
    if (!ok) fd.remove(parte);
    return ok;
}

bool hashDoC(const char* caminho, char hex[65]) {
    if (!drives::cMontado() || !drives::existeEm(drives::c(), caminho)) return false;
    File f = drives::c().open(caminho, FILE_READ);
    if (!f) return false;
    const bool ok = passar(f, nullptr, hex);
    f.close();
    return ok;
}

int listar(App* out, int max, Vitrine& v) {
    v = Vitrine{};
    File f = disco().open(ARQ_CATALOGO, FILE_READ);
    if (!f) return -1;
    {   // o cabeçalho: tudo até "apps" (o endereço das imagens)
        char ini[400];
        const size_t k = f.read((uint8_t*)ini, sizeof(ini) - 1);
        ini[k] = 0;
        char* apps = strstr(ini, "\"apps\":[");
        if (!apps) { f.close(); return -1; }
        const uint32_t pos = apps - ini + 8;
        strcpy(apps, "\"x\":0}");
        JsonDocument cab;
        if (deserializeJson(cab, ini) || (cab["formato"] | 0) != 1) { f.close(); return -1; }
        strlcpy(g_midia, cab["midia"] | "", sizeof(g_midia));
        f.seek(pos);
    }
    JsonDocument filtro;
    for (const char* c : {"id", "nome", "versao", "cor", "icone", "categoria"}) filtro[c] = true;
    int n = 0;
    while (n < max && f.peek() == '{') {
        App& a = out[n];
        a = App{};
        a.posicao = f.position();
        JsonDocument doc;
        if (deserializeJson(doc, f, DeserializationOption::Filter(filtro))) { f.close(); return -1; }
        strlcpy(a.id, doc["id"] | "", sizeof(a.id));
        strlcpy(a.nome, noIdioma(doc["nome"]), sizeof(a.nome));
        strlcpy(a.versao, doc["versao"] | "", sizeof(a.versao));
        a.cor = cor565(doc["cor"] | "");
        a.jogo = !strcmp(doc["categoria"] | "", "jogos");
        const char* ic = doc["icone"] | "";
        if (imagemValida(ic)) strlcpy(a.icone.nome, ic, sizeof(a.icone.nome));
        if (idValido(a.id)) n++;
        else Serial.println("[loja] app com id invalido, pulado");
        const int sep = f.read();
        if (sep == ']') lerVitrine(f, v);
        if (sep != ',') break;
        esp_task_wdt_reset();
    }
    f.close();
    return n;
}

bool lerFicha(const App& a, Ficha& x) {
    x = Ficha{};
    File f = disco().open(ARQ_CATALOGO, FILE_READ);
    if (!f || !f.seek(a.posicao)) return false;
    JsonDocument doc;
    const bool ok = !deserializeJson(doc, f) && !strcmp(doc["id"] | "", a.id);
    f.close();
    if (!ok) return false;
    strlcpy(x.autor, doc["autor"] | "", sizeof(x.autor));
    strlcpy(x.sobre, noIdioma(doc["sobre"]), sizeof(x.sobre));
    strlcpy(x.atualizado, doc["atualizado"] | "", sizeof(x.atualizado));
    strlcpy(x.categoria, doc["categoria"] | "", sizeof(x.categoria));
    strlcpy(x.auriumMin, doc["aurium_min"] | "", sizeof(x.auriumMin));
    for (JsonVariantConst v : doc["aparelhos"].as<JsonArrayConst>()) {
        const char* s = v | "";
        if (!strcmp(s, "cardputer")) x.classico = true;
        if (!strcmp(s, "cardputer_adv")) x.adv = true;
    }
    for (JsonVariantConst v : doc["permissoes"].as<JsonArrayConst>())
        for (int i = 0; i < aup::N_PERMISSOES; i++)
            if (!strcmp(v | "", aup::PERMISSOES[i])) x.permissoes |= 1 << i;
    x.tamanho = doc["tamanho"] | 0u;
    strlcpy(x.sha256, doc["sha256"] | "", sizeof(x.sha256));
    strlcpy(x.url, doc["url"] | "", sizeof(x.url));
    for (JsonVariantConst v : doc["prints"].as<JsonArrayConst>()) {
        const char* s = v | "";
        if (x.nPrints < MAX_PRINTS && imagemValida(s)) strlcpy(x.prints[x.nPrints++].nome, s, sizeof(Imagem::nome));
    }
    return x.tamanho > 0 && strlen(x.sha256) == 64;
}

bool temImagem(const Imagem& im) {
    char c[96];
    snprintf(c, sizeof(c), "%s/%s", PASTA, im.nome);
    return im.nome[0] && drives::existeEm(disco(), c);
}

uint8_t* lerImagem(const Imagem& im, size_t& n) {
    n = 0;
    if (!temImagem(im)) return nullptr;
    char c[96];
    snprintf(c, sizeof(c), "%s/%s", PASTA, im.nome);
    File f = disco().open(c, FILE_READ);
    if (!f) return nullptr;
    const size_t t = f.size();
    uint8_t* b = t && t <= MAX_IMAGEM ? (uint8_t*)malloc(t) : nullptr;
    const bool lido = b && f.read(b, t) == t;
    f.close();
    char hex[65] = "";
    if (lido) {
        uint8_t dig[32];
        mbedtls_sha256(b, t, dig, 0);
        paraHex(dig, hex);
    }
    if (!lido || strncmp(hex, im.nome, 64)) {  // mudado no cartão: baixa de novo
        if (lido) disco().remove(c);
        free(b);
        return nullptr;
    }
    n = t;
    return b;
}

}  // namespace loja
