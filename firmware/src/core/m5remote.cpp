#include "m5remote.h"
#include "bluetooth.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include "atualizacao.h"
#include "central.h"
#include "cliente_tls.h"
#include <WiFiUDP.h>
#include "mbedtls/base64.h"
#include "mbedtls/md.h"
#include "rom/crc.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../ui/ponteiro.h"
#include "config.h"
#include "memoria.h"
#include "rede.h"
#include "wifi.h"

namespace m5remote {

namespace {

// --- Servidor --------------------------------------------------------------------------
// Cloudflare Workers (servidor/ no repositório do Aurium Remote (roothubsoftwares/AuriumRemote)).
constexpr const char* SERVIDOR_PADRAO = "aurium-remote.roothubsoftwares.workers.dev";
// Outro servidor (teste com o "wrangler dev" no PC, ou o domínio próprio no futuro):
// "remote servidor <host[:porta]> [ws]" na serial, guardado na NVS ("ws" = sem TLS).
char g_host[64] = "";
uint16_t g_porta = 443;
bool g_semTls = false;

void carregarServidor() {
    if (g_host[0]) return;
    Preferences p;
    p.begin("remote", true);
    String h = p.isKey("srv") ? p.getString("srv") : String();
    g_porta = p.getUShort("porta", 443);
    g_semTls = p.getBool("ws", false);
    p.end();
    strlcpy(g_host, h.length() ? h.c_str() : SERVIDOR_PADRAO, sizeof(g_host));
    if (!h.length()) { g_porta = 443; g_semTls = false; }
}
constexpr const char* CAMINHO = "/ws";

// --- PCs recentes (NVS "remote", chave "pcs": "id\tnome\n", o mais novo primeiro) ---------
int g_temChave = -1;  // algum PC tem a chave? -1 = não sabe ainda

void lembrarPc(const char* id, const char* nome) {
    if (strlen(id) != 9) return;
    Preferences p;
    p.begin("remote", false);
    String antes = p.isKey("pcs") ? p.getString("pcs") : String();
    String limpo = String(nome).substring(0, 32);
    for (char& c : limpo) if (c == '\t' || c == '\n' || c == '\r') c = ' ';  // separam a lista
    String novo = String(id) + "\t" + limpo + "\n";
    int n = 1, i = 0;
    while (i < (int)antes.length() && n < MAX_RECENTES) {
        int fim = antes.indexOf('\n', i);
        if (fim < 0) break;
        String linha = antes.substring(i, fim + 1);
        if (!linha.startsWith(String(id) + "\t")) { novo += linha; n++; }
        i = fim + 1;
    }
    // Quem saiu da lista (passou de MAX_RECENTES) perde a autorização.
    bool tirou = false;
    while (i < (int)antes.length()) {
        int fim = antes.indexOf('\n', i);
        if (fim < 0) break;
        String velho = "k" + antes.substring(i, i + 9);
        // Com a lista cheia, a linha antiga deste mesmo PC cai aqui: ele não saiu.
        if (velho.substring(1) != id && p.isKey(velho.c_str())) { p.remove(velho.c_str()); tirou = true; }
        i = fim + 1;
    }
    p.putString("pcs", novo);
    p.end();
    if (tirou) g_temChave = -1;
}

// --- PCs autorizados ----------------------------------------------------------------------
// O PC que a pessoa aceitou e marcou como computador seguro recebe uma chave de 32 bytes
// ('P' + chave, pela sessão). Com ela, ele entra depois pela rede local, pelo cabo USB ou pela
// internet sem o pop-up, mesmo com o app fechado. NVS "remote", chave "k<id do PC>". Esquecer o PC
// na lista do app apaga a chave.

bool chaveDe(const char* id, uint8_t k[32]) {
    if (strlen(id) != 9) return false;
    char nome[12];
    snprintf(nome, sizeof(nome), "k%s", id);
    Preferences p;
    p.begin("remote", true);
    const bool ok = p.isKey(nome) && p.getBytesLength(nome) == 32 && p.getBytes(nome, k, 32) == 32;
    p.end();
    return ok;
}

bool autorizarPc(const char* id, uint8_t k[32]) {
    if (chaveDe(id, k)) return true;
    if (strlen(id) != 9) return false;
    for (int i = 0; i < 32; i++) k[i] = (uint8_t)esp_random();
    char nome[12];
    snprintf(nome, sizeof(nome), "k%s", id);
    Preferences p;
    p.begin("remote", false);
    const bool ok = p.putBytes(nome, k, 32) == 32;
    p.end();
    g_temChave = -1;
    return ok;
}

void tirarChave(const char* id) {
    char nome[12];
    snprintf(nome, sizeof(nome), "k%s", id);
    Preferences p;
    p.begin("remote", false);
    if (p.isKey(nome)) p.remove(nome);
    p.end();
    g_temChave = -1;
}

// --- Aviso na rede local ----------------------------------------------------------------
// Com o app aberto e conectado ao servidor, o aparelho manda a cada 2 s, por broadcast UDP na
// rede do Wi-Fi, o ID e o nome dele, para o PC da mesma rede oferecer a conexão. É só envio:
// o aparelho não abre porta nenhuma (6.1), e o acesso continua passando pelo servidor e pelo
// pop-up de Decisão.
constexpr uint16_t PORTA_AVISO = 41930;
constexpr uint32_t AVISO_MS = 2000;
WiFiUDP g_udp;
uint32_t g_avisoEm = 0;

// Raízes em que o aparelho confia para o servidor (a Cloudflare usa a Google Trust
// Services e a Let's Encrypt). Só estas: um servidor com outro certificado é recusado.
// Tiradas do certifi (pacote Python com as raízes da Mozilla), não digitadas à mão.
const char RAIZES[] PROGMEM =
    // GTS Root R1
    "-----BEGIN CERTIFICATE-----\n"
    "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\n"
    "bP6MvPJwNQzcmRk13NfIRmPVNnGuV/u3gm3c\n"
    "-----END CERTIFICATE-----\n"
    // GTS Root R4
    "-----BEGIN CERTIFICATE-----\n"
    "MIICCTCCAY6gAwIBAgINAgPlwGjvYxqccpBQUjAKBggqhkjOPQQDAzBHMQswCQYD\n"
    "VQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEUMBIG\n"
    "A1UEAxMLR1RTIFJvb3QgUjQwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAwMDAw\n"
    "WjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2Vz\n"
    "IExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjQwdjAQBgcqhkjOPQIBBgUrgQQAIgNi\n"
    "AATzdHOnaItgrkO4NcWBMHtLSZ37wWHO5t5GvWvVYRg1rkDdc/eJkTBa6zzuhXyi\n"
    "QHY7qca4R9gq55KRanPpsXI5nymfopjTX15YhmUPoYRlBtHci8nHc8iMai/lxKvR\n"
    "HYqjQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQW\n"
    "BBSATNbrdP9JNqPV2Py1PsVq8JQdjDAKBggqhkjOPQQDAwNpADBmAjEA6ED/g94D\n"
    "9J+uHXqnLrmvT/aDHQ4thQEd0dlq7A/Cr8deVl5c1RxYIigL9zC2L7F8AjEA8GE8\n"
    "p/SgguMh1YQdc4acLa/KNJvxn7kjNuK8YAOdgLOaVsjh4rsUecrNIdSUtUlD\n"
    "-----END CERTIFICATE-----\n"
    // ISRG Root X1
    "-----BEGIN CERTIFICATE-----\n"
    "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\n"
    "-----END CERTIFICATE-----\n"
    // ISRG Root X2
    "-----BEGIN CERTIFICATE-----\n"
    "MIICGzCCAaGgAwIBAgIQQdKd0XLq7qeAwSxs6S+HUjAKBggqhkjOPQQDAzBPMQsw\n"
    "CQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJuZXQgU2VjdXJpdHkgUmVzZWFyY2gg\n"
    "R3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBYMjAeFw0yMDA5MDQwMDAwMDBaFw00\n"
    "MDA5MTcxNjAwMDBaME8xCzAJBgNVBAYTAlVTMSkwJwYDVQQKEyBJbnRlcm5ldCBT\n"
    "ZWN1cml0eSBSZXNlYXJjaCBHcm91cDEVMBMGA1UEAxMMSVNSRyBSb290IFgyMHYw\n"
    "EAYHKoZIzj0CAQYFK4EEACIDYgAEzZvVn4CDCuwJSvMWSj5cz3es3mcFDR0HttwW\n"
    "+1qLFNvicWDEukWVEYmO6gbf9yoWHKS5xcUy4APgHoIYOIvXRdgKam7mAHf7AlF9\n"
    "ItgKbppbd9/w+kHsOdx1ymgHDB/qo0IwQDAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0T\n"
    "AQH/BAUwAwEB/zAdBgNVHQ4EFgQUfEKWrt5LSDv6kviejM9ti6lyN5UwCgYIKoZI\n"
    "zj0EAwMDaAAwZQIwe3lORlCEwkSHRhtFcP9Ymd70/aTSVaYgLXTWNLxBo1BfASdW\n"
    "tL4ndQavEi51mI38AjEAi/V3bNTIZargCyzuFJ0nN6T5U6VR5CmD1/iQMVtCnwr1\n"
    "/q4AaOeMSQ+2b1tbFfLn\n"
    "-----END CERTIFICATE-----\n";

constexpr int FAIXA = 8;
constexpr int MAX_FAIXAS = 32;
constexpr int FAIXAS_POR_TICK = 2;
constexpr uint32_t VOLTA_MIN_MS = 150;      // pela internet, ~6 voltas por segundo no máximo
constexpr uint32_t PING_MS = 25000;         // mantém a conexão viva atrás do roteador
constexpr uint32_t RECONECTAR_MS = 8000;    // com o app aberto
constexpr uint32_t FUNDO_MS = 15000, FUNDO_MAX_MS = 300000;  // só pelos PCs seguros: dobra a cada falha
constexpr uint32_t CONFERIR_MS = 6000;
constexpr size_t MAX_RECEBIDA = 768;

// --- Ligação local (rede local ou cabo USB) -----------------------------------------------
// Só para PCs autorizados (acima). Os dois caminhos usam pacotes: 0x00, COBS(cabeçalho +
// dados + CRC32), 0x00. O cabeçalho é o opcode do WebSocket (1 texto, 2 binário, 0
// continuação) com o bit 0x80 no último pedaço. Na serial, os logs do sistema caem entre
// os 0x00 e o PC descarta (o CRC não confere). O resto é o mesmo protocolo da sessão pelo
// servidor ('I', 'S', 'F' daqui; 'K', 'R' do PC; "fim" em JSON).
//   aparelho -> PC  {"t":"aurium","v":2,"id":..,"nome":..,"n":"<16 bytes hex>"}
//   PC -> aparelho  {"t":"auth","id":"<PC>","nome":..,"n":"<16 hex>","h":hmac(K,"pc"+nA+nP)}
//   aparelho -> PC  {"t":"ok","h":hmac(K,"m5"+nP+nA)}, e a sessão começa
// Com "modo":"central" no auth (e hmac(K,"pc-central"+nA+nP)), em vez da sessão com a tela
// começa o modo central: informações, apps e atualização do sistema (core/central.h).
enum class Link : uint8_t { Servidor, Lan, Usb };
enum class Fase : uint8_t { Nada, Autenticando, Sessao };
constexpr uint16_t PORTA_LAN = 41931;
constexpr uint32_t PRAZO_AUTH_MS = 5000;
constexpr uint32_t LOCAL_PING_MS = 2000, LOCAL_ESPERA_MS = 8000;
Link g_link = Link::Servidor;
Fase g_fase = Fase::Nada;
Stream* g_local = nullptr;
WiFiServer g_lanSrv(PORTA_LAN);
WiFiClient g_lanCli;
bool g_lanOuvindo = false;
char g_nonce[33] = "";
uint32_t g_prazo = 0, g_ultimoRecebido = 0, g_bloqueioAte = 0;
uint8_t g_raw[640];      // pacote recebido, ainda em COBS
size_t g_rawTam = 0;
bool g_rawGrande = false;
// PC sem a chave pedindo pelo cabo, esperando o pop-up (tratarAuth).
char g_pendId[10] = "", g_pendNome[33] = "", g_pendN[33] = "";
bool g_pendente = false;
bool g_central = false;   // a ligação local é do modo central (core/central.h)

// --- Estado ------------------------------------------------------------------------------
bool g_ligado = false;
Estado g_estado = Estado::Desligado;
char g_id[10] = "";
char g_segredo[33] = "";
char g_pedidoDe[10] = "", g_pedidoNome[33] = "";
char g_comId[10] = "", g_comNome[33] = "";
char g_erro[48] = "";
uint32_t g_proximaTentativa = 0;
uint32_t g_ultimoEnvio = 0;

WiFiClient* g_tls = nullptr;  // ClienteTls, ou WiFiClient no teste sem TLS

// A conexão (o TLS leva de 1 a 3 s) é feita numa tarefa à parte, para não travar o sistema.
enum class Tarefa : uint8_t { Nenhuma, Rodando, Ok, Falhou };
volatile Tarefa g_tarefa = Tarefa::Nenhuma;
WiFiClient* g_novo = nullptr;       // da tarefa, até ela acabar
const char* g_novoErro = "";
int g_falhas = 0;
uint32_t g_pausaAte = 0;            // liberarMemoria()
bool g_parado = false;              // pararAteAbrir()
volatile uint32_t g_pedidoPausa = 0;
bool g_pausado = false;
int g_segurando = 0;                // quantos Segurar existem

// Computador seguro entrando pela internet.
char g_autoDe[10] = "";             // aceito sem o pop-up: falta provar a chave
char g_desafio[33] = "";
uint32_t g_conferirAte = 0;
bool g_naSessao = false;            // Estado::Pedido com a sessão já aberta no servidor
bool g_guardar = false;             // a pessoa disse que é um computador seguro

// Recepção de quadros WebSocket (o servidor não mascara).
uint8_t g_cab[14];
int g_cabTam = 0, g_cabPreciso = 2;
uint8_t g_opcode = 0;
uint64_t g_falta = 0;
uint8_t g_rec[MAX_RECEBIDA];
size_t g_recTam = 0;
bool g_recGrande = false;   // passou do buffer: descarta até o fim
uint8_t g_recOpcode = 0;    // opcode da mensagem (para continuações)
bool g_fin = false;         // FIN do quadro atual

// Vendo um PC: o JPEG recebido.
constexpr size_t QUADRO_MAX = 32 * 1024;
// Sessão só de teclado e mouse: ida e volta do 'P' (qualidade da conexão).
constexpr uint32_t ECO_MS = 2000;
bool g_soEntrada = false;
bool g_ecoPendente = false;
uint32_t g_ecoEm = 0;
int g_ping = -1;

uint8_t* g_jpg = nullptr;
size_t g_jpgTam = 0;
bool g_jpgPronto = false;   // chegou inteiro e falta desenhar
bool g_jpgDestino = false;  // a mensagem binária atual vai para o g_jpg
char g_resultado[16] = "";

// Captura da tela.
uint16_t* g_buf = nullptr;
uint32_t g_crc[MAX_FAIXAS];
bool g_crcValido[MAX_FAIXAS];
int g_proxima = 0;
uint32_t g_inicioVolta = 0;
bool g_mensagemAberta = false;  // já mandou o primeiro fragmento desta volta
bool g_mandarInfo = false;

// --- ID ----------------------------------------------------------------------------------
void carregarId() {
    if (g_id[0]) return;
    Preferences p;
    p.begin("remote", false);
    if (p.isKey("id") && p.isKey("seg")) {
        p.getString("id", g_id, sizeof(g_id));
        p.getString("seg", g_segredo, sizeof(g_segredo));
    }
    if (strlen(g_id) != 9 || strlen(g_segredo) != 32) {
        // 9 dígitos, sem começar por 0 (fica mais fácil de ler e ditar).
        snprintf(g_id, sizeof(g_id), "%09lu", (unsigned long)(100000000UL + esp_random() % 900000000UL));
        for (int i = 0; i < 16; i++) snprintf(g_segredo + i * 2, 3, "%02x", (unsigned)(esp_random() & 0xFF));
        p.putString("id", g_id);
        p.putString("seg", g_segredo);
        Serial.printf("[remote] novo ID: %s\n", g_id);
    }
    p.end();
}

void novoId() {  // o servidor disse que o ID é de outro aparelho
    Preferences p;
    p.begin("remote", false);
    p.clear();
    p.end();
    g_temChave = -1;
    g_id[0] = 0;
    carregarId();
}

// --- WebSocket: envio --------------------------------------------------------------------
bool escreverTudo(const uint8_t* p, size_t n, WiFiClient* cli = nullptr) {
    if (!cli) cli = g_tls;
    const uint32_t t0 = millis();
    while (n) {
        int k = cli->write(p, n);
        if (k <= 0) {
            if (!cli->connected() || millis() - t0 > 3000) return false;
            delay(1);
            continue;
        }
        p += k;
        n -= k;
    }
    return true;
}

// Um quadro (ou fragmento) mascarado. 'partes' são pedaços do payload, escritos em sequência.
struct Parte { const uint8_t* p; size_t n; };

bool mandarLocal(uint8_t opcode, bool fin, const Parte* partes, int nPartes);

bool mandarQuadro(uint8_t opcode, bool fin, const Parte* partes, int nPartes) {
    if (g_link != Link::Servidor) return mandarLocal(opcode, fin, partes, nPartes);
    if (!g_tls) return false;
    size_t total = 0;
    for (int i = 0; i < nPartes; i++) total += partes[i].n;
    uint8_t cab[14];
    int c = 0;
    cab[c++] = (fin ? 0x80 : 0) | opcode;
    if (total < 126) cab[c++] = 0x80 | total;
    else if (total < 65536) { cab[c++] = 0x80 | 126; cab[c++] = total >> 8; cab[c++] = total & 0xFF; }
    else {
        cab[c++] = 0x80 | 127;
        for (int i = 7; i >= 0; i--) cab[c++] = (uint64_t)total >> (8 * i) & 0xFF;
    }
    uint32_t m = esp_random();
    uint8_t mascara[4] = {(uint8_t)m, (uint8_t)(m >> 8), (uint8_t)(m >> 16), (uint8_t)(m >> 24)};
    memcpy(cab + c, mascara, 4);
    c += 4;
    if (!escreverTudo(cab, c)) return false;
    uint8_t tmp[256];
    size_t pos = 0;
    for (int i = 0; i < nPartes; i++) {
        const uint8_t* p = partes[i].p;
        size_t n = partes[i].n;
        while (n) {
            size_t k = n < sizeof(tmp) ? n : sizeof(tmp);
            for (size_t j = 0; j < k; j++) tmp[j] = p[j] ^ mascara[(pos + j) & 3];
            if (!escreverTudo(tmp, k)) return false;
            p += k; n -= k; pos += k;
        }
    }
    g_ultimoEnvio = millis();
    return true;
}

bool mandarTexto(const char* s) {
    Parte p{(const uint8_t*)s, strlen(s)};
    return mandarQuadro(0x1, true, &p, 1);
}

bool mandarJson(JsonDocument& d) {
    char buf[200];
    serializeJson(d, buf, sizeof(buf));
    return mandarTexto(buf);
}

// --- Conexão -----------------------------------------------------------------------------
bool g_mouse = false;  // o mouse do PC está por cima da tela

// O PC saiu: solta as teclas e o mouse dele.
void soltarControle() {
    teclado::soltarRemotas();
    if (g_mouse) ponteiro::largar();
    g_mouse = false;
}

void soltarCaptura() {
    if (g_buf) { free(g_buf); g_buf = nullptr; }
    g_mensagemAberta = false;
    if (g_jpg) { free(g_jpg); g_jpg = nullptr; }
    g_jpgPronto = g_jpgDestino = false;
}

void fecharConexao(const char* motivo) {
    soltarControle();
    soltarCaptura();
    if (g_tls) {
        g_tls->stop();
        delete g_tls;
        g_tls = nullptr;
        Serial.printf("[remote] desconectado (%s)\n", motivo);
        memoria::imprimir("remote fim");
    }
    g_comId[0] = g_pedidoDe[0] = g_autoDe[0] = 0;
    g_naSessao = false;
}

void encerrarLocal(const char* motivo);
bool temChave();

void falhar(const char* motivo) {
    if (g_link != Link::Servidor) { encerrarLocal(motivo); return; }
    strlcpy(g_erro, motivo, sizeof(g_erro));
    fecharConexao(motivo);
    g_estado = Estado::Erro;
    const uint32_t fundo = min(FUNDO_MS << min(g_falhas, 5), FUNDO_MAX_MS);
    g_falhas++;
    g_proximaTentativa = millis() + (g_ligado ? RECONECTAR_MS : fundo);
}

// Na tarefa: o TLS e o pedido de WebSocket. Mexe só no 'cli'. Devolve o erro, ou nullptr.
const char* abrirCanal(WiFiClient* cli) {
    cli->setTimeout(6);
    if (!cli->connect(g_host, g_porta)) return "servidor inacessivel";
    cli->setNoDelay(true);  // as entradas são pacotes pequenos: não espera juntar

    uint8_t chave[16];
    for (int i = 0; i < 16; i++) chave[i] = esp_random();
    unsigned char chave64[32];
    size_t n = 0;
    mbedtls_base64_encode(chave64, sizeof(chave64), &n, chave, 16);
    chave64[n] = 0;
    char req[300];
    int k = snprintf(req, sizeof(req),
                     "GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                     "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nUser-Agent: Aurium/%s\r\n\r\n",
                     CAMINHO, g_host, chave64, AURIUM_VERSAO);
    if (!escreverTudo((const uint8_t*)req, k, cli)) return "falha no envio";

    // Resposta: "HTTP/1.1 101 ..." até a linha em branco.
    char linha[128];
    size_t ln = 0;
    bool primeira = true, ok = false;
    const uint32_t t0 = millis();
    for (;;) {
        if (millis() - t0 > 6000) return "servidor nao respondeu";
        if (!cli->available()) { delay(2); continue; }
        int c = cli->read();
        if (c < 0) continue;
        if (c == '\n') {
            linha[ln] = 0;
            if (ln && linha[ln - 1] == '\r') linha[--ln] = 0;
            if (primeira) { ok = strstr(linha, " 101") != nullptr; primeira = false; }
            else if (ln == 0) break;
            ln = 0;
        } else if (ln < sizeof(linha) - 1) linha[ln++] = (char)c;
    }
    return ok ? nullptr : "servidor recusou";
}

void tarefaConectar(void*) {
    const char* e = abrirCanal(g_novo);
    if (e) { g_novo->stop(); delete g_novo; g_novo = nullptr; g_novoErro = e; }
    g_tarefa = e ? Tarefa::Falhou : Tarefa::Ok;
    vTaskDelete(nullptr);
}

void conectar() {
    carregarId();
    carregarServidor();
    g_estado = Estado::Conectando;
    memoria::imprimir("remote antes");
    if (g_semTls) {
        g_novo = new WiFiClient();
    } else {
        ClienteTls* s = new ClienteTls();
        if (s) s->setCACert(RAIZES);
        g_novo = s;
    }
    if (!g_novo) { falhar("sem RAM"); return; }
    Serial.printf("[remote] conectando em %s:%u%s...\n", g_host, g_porta, g_semTls ? " (SEM TLS: teste)" : "");
    g_tarefa = Tarefa::Rodando;
    if (xTaskCreatePinnedToCore(tarefaConectar, "remote", 10240, nullptr, 1, nullptr, 0) != pdPASS) {
        g_tarefa = Tarefa::Nenhuma;
        delete g_novo;
        g_novo = nullptr;
        falhar("sem RAM");
    }
}

// A tarefa acabou: fica com a conexão (e se apresenta ao servidor) ou, se ninguém a quer mais,
// fecha. Chamado sempre, também durante uma sessão local.
void recolherTarefa(bool querida) {
    if (g_tarefa != Tarefa::Ok && g_tarefa != Tarefa::Falhou) return;
    const bool ok = g_tarefa == Tarefa::Ok;
    g_tarefa = Tarefa::Nenhuma;
    if (!ok) { if (querida) falhar(g_novoErro); return; }
    if (!querida || g_tls) { g_novo->stop(); delete g_novo; g_novo = nullptr; return; }
    g_tls = g_novo;
    g_novo = nullptr;
    g_cabTam = 0; g_cabPreciso = 2; g_falta = 0; g_recTam = 0; g_recGrande = false;
    JsonDocument d;
    d["t"] = "ola";
    d["id"] = g_id;
    d["segredo"] = g_segredo;
    d["tipo"] = "m5";
    d["nome"] = config::aparelho().nome;
    if (!mandarJson(d)) { falhar("falha no envio"); return; }
    memoria::imprimir("remote tls");
}

// --- Sessão: captura da tela -------------------------------------------------------------
void iniciarSessao() {
    if (!g_buf) g_buf = (uint16_t*)malloc(240 * FAIXA * 2);
    if (!g_buf) {
        Serial.println("[remote] sem RAM para a faixa; encerrando a sessao");
        mandarTexto("{\"t\":\"fim\"}");
        return;
    }
    for (int i = 0; i < MAX_FAIXAS; i++) g_crcValido[i] = false;
    g_proxima = 0;
    g_inicioVolta = 0;
    g_mensagemAberta = false;
    g_mandarInfo = true;
    g_estado = Estado::EmSessao;
    Serial.printf("[remote] sessao com %s (%s)\n", g_comId, g_comNome);
    memoria::imprimir("remote sessao");
}

// Tamanho do RLE de n pixels (3 bytes por sequência de até 255 iguais).
size_t tamanhoRle(const uint16_t* px, size_t n) {
    size_t t = 0;
    for (size_t i = 0; i < n;) {
        size_t j = i + 1;
        while (j < n && j - i < 255 && px[j] == px[i]) j++;
        t += 3;
        i = j;
    }
    return t;
}

// Manda uma faixa como fragmento da mensagem desta volta. O RLE é montado em pedaços,
// num buffer pequeno, porque o fragmento precisa do tamanho antes dos dados.
bool mandarFaixa(int y, int h, const uint16_t* px, size_t n) {
    const size_t cru = n * 2;
    const size_t rle = tamanhoRle(px, n);
    const bool usarRle = rle < cru;
    const size_t dados = usarRle ? rle : cru;
    const uint8_t opcode = g_mensagemAberta ? 0x0 : 0x2;
    uint8_t cab[16];  // 'I' (5 bytes, só na primeira) + 'S' (6)
    int c = 0;
    if (g_mandarInfo) {
        auto& t = hal::tela();
        const uint16_t w = t.width(), hh = t.height();
        cab[c++] = 'I';
        memcpy(cab + c, &w, 2); c += 2;
        memcpy(cab + c, &hh, 2); c += 2;
    }
    cab[c++] = 'S';
    cab[c++] = (uint8_t)y;
    cab[c++] = (uint8_t)h;
    cab[c++] = usarRle ? 1 : 0;
    const uint16_t nn = (uint16_t)dados;
    memcpy(cab + c, &nn, 2); c += 2;
    if (!usarRle) {
        Parte p[2] = {{cab, (size_t)c}, {(const uint8_t*)px, cru}};
        if (!mandarQuadro(opcode, false, p, 2)) return false;
    } else {
        // O RLE vai num buffer à parte, menor que a faixa crua (rle < cru).
        uint8_t* out = (uint8_t*)malloc(dados);
        if (!out) return false;
        size_t o = 0;
        for (size_t i = 0; i < n;) {
            size_t j = i + 1;
            while (j < n && j - i < 255 && px[j] == px[i]) j++;
            out[o++] = (uint8_t)(j - i);
            memcpy(out + o, &px[i], 2);  // já em big-endian (swap565)
            o += 2;
            i = j;
        }
        Parte p[2] = {{cab, (size_t)c}, {out, o}};
        const bool ok = mandarQuadro(opcode, false, p, 2);
        free(out);
        if (!ok) return false;
    }
    g_mandarInfo = false;
    g_mensagemAberta = true;
    return true;
}

void transmitir() {
    auto& t = hal::tela();
    const int W = t.width(), H = t.height();
    const int nFaixas = (H + FAIXA - 1) / FAIXA;
    if (g_proxima == 0) {
        if (millis() - g_inicioVolta < VOLTA_MIN_MS) return;
        g_inicioVolta = millis();
    }
    for (int k = 0; k < FAIXAS_POR_TICK && g_proxima < nFaixas && g_proxima < MAX_FAIXAS; k++) {
        const int i = g_proxima++;
        const int y = i * FAIXA;
        const int h = (H - y) < FAIXA ? (H - y) : FAIXA;
        const size_t n = (size_t)W * h;
        t.readRect(0, y, W, h, g_buf);  // swap565 = RGB565 big-endian
        const uint32_t crc = crc32_le(0, (const uint8_t*)g_buf, n * 2);
        if (g_crcValido[i] && g_crc[i] == crc) continue;
        if (!mandarFaixa(y, h, g_buf, n)) { falhar("falha no envio"); return; }
        g_crc[i] = crc;
        g_crcValido[i] = true;
    }
    if (g_proxima >= nFaixas) {
        g_proxima = 0;
        if (g_mensagemAberta) {
            const uint8_t fim = 'F';
            Parte p{&fim, 1};
            if (!mandarQuadro(0x0, true, &p, 1)) { falhar("falha no envio"); return; }
            g_mensagemAberta = false;
        }
    }
}

// --- Recepção ----------------------------------------------------------------------------
void hmacHex(const uint8_t k[32], const char* a, const char* b, const char* c, char out[65]);
bool iguais(const char* a, const char* b, size_t n);
void entregarChave(const uint8_t k[32]);

void responderServidor(const char* de, bool aceitar) {
    JsonDocument d;
    d["t"] = "resposta";
    d["de"] = de;
    d["aceito"] = aceitar;
    g_estado = Estado::Pronto;  // se aceito, o servidor manda "sessao"
    if (!mandarJson(d)) falhar("falha no envio");
}

// A pessoa aceitou o PC (e disse se ele é seguro): começa a sessão.
void comecarAceita() {
    iniciarSessao();
    if (g_estado != Estado::EmSessao) return;
    uint8_t k[32];
    if (!g_guardar) tirarChave(g_comId);
    else if (autorizarPc(g_comId, k)) entregarChave(k);
    g_guardar = false;
}

// O PC diz ser um computador seguro: desafia antes de mostrar qualquer coisa.
void desafiar() {
    uint8_t m[17] = {'N'};
    for (int i = 0; i < 16; i++) {
        m[i + 1] = (uint8_t)esp_random();
        snprintf(g_desafio + i * 2, 3, "%02x", m[i + 1]);
    }
    g_estado = Estado::Conferindo;
    g_conferirAte = millis() + CONFERIR_MS;
    Parte p{m, sizeof(m)};
    if (!mandarQuadro(0x2, true, &p, 1)) falhar("falha no envio");
}

// Não provou a chave: com o app aberto, a pessoa decide; senão, a sessão acaba aqui.
void naoProvou(const char* motivo) {
    Serial.printf("[remote] %s nao provou a chave (%s)\n", g_comId, motivo);
    if (g_ligado) {
        strlcpy(g_pedidoDe, g_comId, sizeof(g_pedidoDe));
        strlcpy(g_pedidoNome, g_comNome, sizeof(g_pedidoNome));
        g_naSessao = true;
        g_estado = Estado::Pedido;
        return;
    }
    g_comId[0] = 0;
    g_estado = Estado::Pronto;
    mandarTexto("{\"t\":\"fim\"}");
}

void tratarTexto(const char* s) {
    JsonDocument d;
    if (deserializeJson(d, s)) return;
    const char* t = d["t"] | "";
    if (!strcmp(t, "registrado")) {
        g_estado = Estado::Pronto;
        g_erro[0] = 0;
        g_falhas = 0;
        Serial.printf("[remote] pronto: ID %s\n", g_id);
    } else if (!strcmp(t, "pedido")) {
        uint8_t k[32];
        const char* de = d["de"] | "";
        if (!strcmp(d["tipo"] | "", "pc") && chaveDe(de, k)) {
            Serial.printf("[remote] computador seguro %s entrando\n", de);
            strlcpy(g_autoDe, de, sizeof(g_autoDe));
            responderServidor(de, true);
            return;
        }
        if (!g_ligado) {  // no ar só pelos seguros: para os outros, é como antes, só com o app aberto
            Serial.printf("[remote] pedido de %s recusado: nao e um computador seguro e o app esta fechado\n", de);
            responderServidor(de, false);
            return;
        }
        strlcpy(g_pedidoDe, d["de"] | "", sizeof(g_pedidoDe));
        strlcpy(g_pedidoNome, d["nome"] | "", sizeof(g_pedidoNome));
        g_estado = Estado::Pedido;
        Serial.printf("[remote] pedido de acesso de %s (%s)\n", g_pedidoDe, g_pedidoNome);
    } else if (!strcmp(t, "sessao")) {
        strlcpy(g_comId, d["com"] | "", sizeof(g_comId));
        strlcpy(g_comNome, d["nome"] | "", sizeof(g_comNome));
        g_pedidoDe[0] = 0;
        // PC que se conectou (nos dois sentidos) entra na lista de recentes do app.
        if (!strcmp(d["tipo"] | "", "pc")) lembrarPc(g_comId, g_comNome);
        if (!strcmp(d["papel"] | "", "controla")) {
            // Este aparelho vai ver o PC.
            if (g_estado != Estado::Pedindo) { mandarTexto("{\"t\":\"fim\"}"); return; }
            g_jpg = g_soEntrada ? nullptr : (uint8_t*)malloc(QUADRO_MAX);
            if (!g_jpg && !g_soEntrada) {
                Serial.println("[remote] sem RAM para o quadro; encerrando");
                strlcpy(g_resultado, "sem_ram", sizeof(g_resultado));
                g_estado = Estado::Pronto;
                mandarTexto("{\"t\":\"fim\"}");
                return;
            }
            g_jpgTam = 0;
            g_jpgPronto = false;
            g_resultado[0] = 0;
            g_estado = Estado::Vendo;
            g_ping = -1;
            g_ecoPendente = false;
            g_ecoEm = millis() - ECO_MS;
            const uint8_t modo[2] = {'E', (uint8_t)g_soEntrada};
            Parte pm{modo, 2};
            if (!mandarQuadro(0x2, true, &pm, 1)) { falhar("falha no envio"); return; }
            Serial.printf("[remote] %s o PC %s (%s)\n", g_soEntrada ? "teclado e mouse para" : "vendo", g_comId, g_comNome);
            memoria::imprimir("remote vendo");
            return;
        }
        const bool seguro = !strcmp(g_autoDe, g_comId);
        g_autoDe[0] = 0;
        if (seguro) desafiar();
        else comecarAceita();
    } else if (!strcmp(t, "fim")) {
        Serial.printf("[remote] sessao encerrada (%s)\n", (const char*)(d["motivo"] | ""));
        soltarControle();
        if (g_estado == Estado::Pedindo) strlcpy(g_resultado, "recusado", sizeof(g_resultado));
        soltarCaptura();
        g_comId[0] = 0;
        g_naSessao = false;
        g_estado = Estado::Pronto;
        if (g_link != Link::Servidor) { g_fase = Fase::Nada; encerrarLocal("o PC encerrou"); }
    } else if (!strcmp(t, "recusado")) {
        Serial.println("[remote] o PC recusou o acesso");
        strlcpy(g_resultado, "recusado", sizeof(g_resultado));
        if (g_estado == Estado::Pedindo) g_estado = Estado::Pronto;
    } else if (!strcmp(t, "erro")) {
        const char* m = d["motivo"] | "";
        Serial.printf("[remote] erro do servidor: %s\n", m);
        if (g_estado == Estado::Pedindo) { strlcpy(g_resultado, m, sizeof(g_resultado)); g_estado = Estado::Pronto; }
        if (!strcmp(m, "id_em_uso")) { novoId(); falhar("ID trocado"); g_proximaTentativa = millis() + 500; }
    }
}

void tratarBinario(const uint8_t* p, size_t n) {
    if (g_estado == Estado::Vendo && g_soEntrada && n == 5 && p[0] == 'P') {
        uint32_t quando;
        memcpy(&quando, p + 1, 4);
        if (!g_ecoPendente || quando != g_ecoEm) return;  // resposta velha
        g_ecoPendente = false;
        const int ms = (int)(millis() - quando);
        g_ping = g_ping < 0 ? ms : (g_ping * 2 + ms) / 3;
        return;
    }
    if (g_estado == Estado::Conferindo) {
        if (p[0] != 'H' || n != 33) return;
        uint8_t k[32];
        char esperado[65], veio[65];
        for (int i = 0; i < 32; i++) snprintf(veio + i * 2, 3, "%02x", p[i + 1]);
        if (!chaveDe(g_comId, k)) { naoProvou("sem chave"); return; }
        hmacHex(k, "pc-net", g_desafio, g_id, esperado);
        if (!iguais(esperado, veio, 64)) { naoProvou("chave errada"); return; }
        iniciarSessao();
        return;
    }
    if (g_estado != Estado::EmSessao) return;
    for (size_t i = 0; i < n;) {
        if (p[i] == 'K' && i + 4 <= n) { teclado::remota(p[i + 1], p[i + 2], p[i + 3] != 0); i += 4; }
        else if (p[i] == 'R') { teclado::soltarRemotas(); i++; }
        else if (p[i] == 'U' && i + 5 <= n) {  // o mouse do PC por cima da tela
            if (p[i + 1] > 239 || p[i + 2] > 134) { if (g_mouse) ponteiro::largar(); g_mouse = false; }
            else { g_mouse = true; ponteiro::apontar(p[i + 1], p[i + 2], (int8_t)p[i + 4], p[i + 3]); }
            i += 5;
        }
        else if (p[i] == 'X') {  // o PC perdeu um pedaço: manda a tela inteira de novo
            for (int j = 0; j < MAX_FAIXAS; j++) g_crcValido[j] = false;
            g_mandarInfo = true;
            i++;
        }
        else break;
    }
}

void fimDaMensagem() {
    if (g_central && g_link != Link::Servidor) {
        const bool grande = g_recGrande;
        const size_t n = g_recTam;
        g_recTam = 0;
        g_recGrande = false;
        if (grande) return;
        if (g_recOpcode == 0x2) { central::binario(g_rec, n); return; }
        g_rec[n] = 0;
        const char* s = (const char*)g_rec;
        if (!strcmp(s, "ping") || !strcmp(s, "pong")) return;
        if (strstr(s, "\"t\":\"fim\"") || strstr(s, "\"t\": \"fim\"")) { encerrarLocal("o PC saiu"); return; }
        central::texto(s);
        return;
    }
    if (g_jpgDestino) {
        // 'J' + JPEG inteiro: fica para o app desenhar. Grande demais: descarta e pede outro.
        g_jpgDestino = false;
        if (!g_recGrande && g_jpgTam > 1 && g_jpg[0] == 'J') g_jpgPronto = true;
        else { const uint8_t a = 'A'; Parte p{&a, 1}; mandarQuadro(0x2, true, &p, 1); }
        g_recTam = 0;
        g_recGrande = false;
        return;
    }
    if (!g_recGrande) {
        if (g_recOpcode == 0x1) {
            g_rec[g_recTam < MAX_RECEBIDA ? g_recTam : MAX_RECEBIDA - 1] = 0;
            if (strcmp((const char*)g_rec, "pong") && strcmp((const char*)g_rec, "ping")) tratarTexto((const char*)g_rec);
        } else if (g_recOpcode == 0x2) {
            tratarBinario(g_rec, g_recTam);
        }
    }
    g_recTam = 0;
    g_recGrande = false;
}

void receber() {
    uint8_t buf[128];
    while (g_tls && g_tls->available()) {
        int n = g_tls->read(buf, sizeof(buf));
        if (n <= 0) break;
        for (int i = 0; i < n; i++) {
            const uint8_t b = buf[i];
            if (g_falta == 0 && g_cabTam < g_cabPreciso) {
                g_cab[g_cabTam++] = b;
                if (g_cabTam == 2) {
                    const uint8_t len = g_cab[1] & 0x7F;
                    g_cabPreciso = 2 + (len == 126 ? 2 : len == 127 ? 8 : 0) + ((g_cab[1] & 0x80) ? 4 : 0);
                }
                if (g_cabTam < g_cabPreciso) continue;
                // Cabeçalho completo.
                g_opcode = g_cab[0] & 0x0F;
                uint64_t len = g_cab[1] & 0x7F;
                if (len == 126) len = (g_cab[2] << 8) | g_cab[3];
                else if (len == 127) { len = 0; for (int j = 0; j < 8; j++) len = (len << 8) | g_cab[2 + j]; }
                g_falta = len;
                g_cabTam = 0;
                g_cabPreciso = 2;
                if (g_opcode == 0x1 || g_opcode == 0x2) {
                    g_recOpcode = g_opcode; g_recTam = 0; g_recGrande = false;
                    // Quadro do PC: direto para o buffer do JPEG (se o anterior já foi desenhado).
                    g_jpgDestino = g_opcode == 0x2 && g_estado == Estado::Vendo && g_jpg && !g_jpgPronto;
                    if (g_jpgDestino) g_jpgTam = 0;
                }
                if (g_opcode == 0x8) { falhar("servidor fechou"); return; }
                if (len == 0) {
                    if (g_opcode == 0x9) { Parte p{nullptr, 0}; mandarQuadro(0xA, true, &p, 0); }
                    if ((g_cab[0] & 0x80) && g_opcode != 0x9 && g_opcode != 0xA) fimDaMensagem();
                }
                g_fin = (g_cab[0] & 0x80) != 0;  // para quando o payload acabar
                continue;
            }
            // Payload.
            if (g_opcode <= 0x2) {
                if (g_jpgDestino && g_recOpcode == 0x2) {
                    if (g_jpgTam < QUADRO_MAX) g_jpg[g_jpgTam++] = b;
                    else g_recGrande = true;
                } else if (g_recTam < MAX_RECEBIDA - 1) g_rec[g_recTam++] = b;
                else g_recGrande = true;
            }
            if (--g_falta == 0) {
                if (g_opcode == 0x9) { Parte p{nullptr, 0}; mandarQuadro(0xA, true, &p, 0); }
                else if (g_opcode <= 0x2 && g_fin) fimDaMensagem();
            }
        }
    }
}


// --- Ligação local: envio ----------------------------------------------------------------
bool escreverLocal(const uint8_t* p, size_t n) {
    if (!g_local) return false;
    const uint32_t t0 = millis();
    while (n) {
        size_t k = g_local->write(p, n);
        if (!k) {
            if ((g_link == Link::Lan && !g_lanCli.connected()) || millis() - t0 > 2000) return false;
            delay(1);
            continue;
        }
        p += k;
        n -= k;
    }
    return true;
}

struct Cobs {  // codificador COBS em blocos de até 254 bytes
    uint8_t blk[256];
    int n = 1;
    bool ok = true;
    void fechar() { blk[0] = (uint8_t)n; ok = ok && escreverLocal(blk, n); n = 1; }
    void por(uint8_t b) {
        if (b == 0) { fechar(); return; }
        blk[n++] = b;
        if (n == 255) fechar();
    }
};

bool mandarLocal(uint8_t opcode, bool fin, const Parte* partes, int nPartes) {
    if (!g_local) return false;
    const uint8_t zero = 0;
    // Um pacote pequeno vai numa escrita só (na rede, cada escrita é um pacote TCP).
    size_t total = 0;
    for (int i = 0; i < nPartes; i++) total += partes[i].n;
    if (total <= 200) {
        uint8_t cru[205], cod[212];
        size_t n = 0;
        cru[n++] = (fin ? 0x80 : 0) | opcode;
        for (int i = 0; i < nPartes; i++) { memcpy(cru + n, partes[i].p, partes[i].n); n += partes[i].n; }
        const uint32_t crc = crc32_le(0, cru, n);
        memcpy(cru + n, &crc, 4);
        n += 4;
        size_t o = 0, marca;
        cod[o++] = 0;
        marca = o++;
        for (size_t i = 0; i < n; i++) {
            if (cru[i]) { cod[o++] = cru[i]; continue; }
            cod[marca] = (uint8_t)(o - marca);
            marca = o++;
        }
        cod[marca] = (uint8_t)(o - marca);
        cod[o++] = 0;
        g_ultimoEnvio = millis();
        return escreverLocal(cod, o);
    }
    if (!escreverLocal(&zero, 1)) return false;
    Cobs c;
    const uint8_t cab = (fin ? 0x80 : 0) | opcode;
    uint32_t crc = crc32_le(0, &cab, 1);
    c.por(cab);
    for (int i = 0; i < nPartes; i++) {
        crc = crc32_le(crc, partes[i].p, partes[i].n);
        for (size_t j = 0; j < partes[i].n; j++) c.por(partes[i].p[j]);
    }
    for (int i = 0; i < 4; i++) c.por((uint8_t)(crc >> (8 * i)));
    c.fechar();
    const bool ok = c.ok && escreverLocal(&zero, 1);
    g_ultimoEnvio = millis();
    return ok;
}

// --- Ligação local: autenticação ---------------------------------------------------------
void hmacHex(const uint8_t k[32], const char* a, const char* b, const char* c, char out[65]) {
    uint8_t h[32];
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
    mbedtls_md_hmac_starts(&ctx, k, 32);
    mbedtls_md_hmac_update(&ctx, (const uint8_t*)a, strlen(a));
    mbedtls_md_hmac_update(&ctx, (const uint8_t*)b, strlen(b));
    mbedtls_md_hmac_update(&ctx, (const uint8_t*)c, strlen(c));
    mbedtls_md_hmac_finish(&ctx, h);
    mbedtls_md_free(&ctx);
    for (int i = 0; i < 32; i++) snprintf(out + i * 2, 3, "%02x", h[i]);
}

bool iguais(const char* a, const char* b, size_t n) {  // sem atalho no tempo
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= (uint8_t)(a[i] ^ b[i]);
    return d == 0;
}

void abrirLocal() {
    carregarId();
    for (int i = 0; i < 16; i++) snprintf(g_nonce + i * 2, 3, "%02x", (unsigned)(esp_random() & 0xFF));
    g_fase = Fase::Autenticando;
    g_prazo = millis() + PRAZO_AUTH_MS;
    g_ultimoRecebido = millis();
    g_rawTam = 0;
    g_rawGrande = false;
    g_recTam = 0;
    g_recGrande = false;
    g_central = false;
    JsonDocument d;
    d["t"] = "aurium";
    d["v"] = 2;
    d["id"] = g_id;
    d["nome"] = config::aparelho().nome;
    d["n"] = g_nonce;
    mandarJson(d);
}

void encerrarLocal(const char* motivo) {
    if (g_link == Link::Servidor) return;
    if (g_fase == Fase::Sessao) mandarTexto("{\"t\":\"fim\"}");
    soltarControle();
    soltarCaptura();
    const bool eraCentral = g_central;
    g_central = false;
    if (g_link == Link::Lan) g_lanCli.stop();
    Serial.printf("[remote] sessao local (%s) encerrada: %s\n", g_link == Link::Lan ? "rede" : "usb", motivo);
    g_local = nullptr;
    g_link = Link::Servidor;
    g_fase = Fase::Nada;
    g_pendente = false;
    g_comId[0] = 0;
    if (g_estado == Estado::EmSessao) g_estado = Estado::Desligado;  // o servidor volta sozinho
    g_proximaTentativa = 0;
    if (eraCentral) central::fim();
    memoria::imprimir("remote local fim");
}

void entregarChave(const uint8_t k[32]) {  // aceito agora: a chave para entrar depois sem o pop-up
    uint8_t m[33];
    m[0] = 'P';
    memcpy(m + 1, k, 32);
    Parte p{m, sizeof(m)};
    mandarQuadro(0x2, true, &p, 1);
}

// Pela chave ou, no cabo, pelo Sim da pessoa no pop-up de Decisão (ui/pedido_remoto, em qualquer tela).
void aceitarLocal(const char* id, const char* nome, const char* nP, const uint8_t k[32], bool mandarChave) {
    char resp[65];
    hmacHex(k, "m5", nP, g_nonce, resp);
    JsonDocument r;
    r["t"] = "ok";
    r["h"] = resp;
    if (!mandarJson(r)) { encerrarLocal("falha no envio"); return; }
    if (g_central) {  // sem tela nem teclas; a ligação com o servidor, se houver, só espera
        strlcpy(g_comNome, nome && *nome ? nome : "PC", sizeof(g_comNome));
        lembrarPc(id, g_comNome);
        g_fase = Fase::Sessao;
        Serial.printf("[remote] central: PC %s (%s) pela %s\n", id, g_comNome, g_link == Link::Usb ? "USB" : "rede local");
        central::comecar(g_comNome);
        if (mandarChave) entregarChave(k);
        return;
    }
    // Com o app aberto, a ligação com o servidor sai durante a sessão local e volta depois.
    if (g_tls) {
        WiFiClient* c = g_tls;
        g_tls = nullptr;
        c->stop();
        delete c;
    }
    strlcpy(g_comId, id, sizeof(g_comId));
    strlcpy(g_comNome, nome && *nome ? nome : "PC", sizeof(g_comNome));
    lembrarPc(g_comId, g_comNome);
    g_fase = Fase::Sessao;
    Serial.printf("[remote] PC %s (%s) pela %s\n", g_comId, g_comNome, g_link == Link::Usb ? "USB" : "rede local");
    iniciarSessao();
    if (g_estado != Estado::EmSessao) { encerrarLocal("sem RAM"); return; }
    if (mandarChave) entregarChave(k);
}

void tratarAuth(const char* s) {
    if (g_pendente) return;  // já está esperando a resposta da pessoa
    JsonDocument d;
    uint8_t k[32];
    char esperado[65];
    const char* id = "";
    const char* nP = "";
    const char* h = "";
    if (!deserializeJson(d, s) && !strcmp(d["t"] | "", "auth")) {
        id = d["id"] | "";
        nP = d["n"] | "";
        h = d["h"] | "";
        g_central = !strcmp(d["modo"] | "", "central");
    }
    const bool formato = strlen(id) == 9 && strlen(nP) == 32;
    bool valido = false;
    if (formato && strlen(h) == 64 && chaveDe(id, k)) {
        hmacHex(k, g_central ? "pc-central" : "pc", g_nonce, nP, esperado);
        valido = iguais(esperado, h, 64);
    }
    if (valido) { aceitarLocal(id, d["nome"] | "PC", nP, k, false); return; }
    if (formato && g_link == Link::Usb) {
        // Sem a chave, pelo cabo: pergunta no aparelho.
        strlcpy(g_pendId, id, sizeof(g_pendId));
        strlcpy(g_pendNome, d["nome"] | "PC", sizeof(g_pendNome));
        strlcpy(g_pendN, nP, sizeof(g_pendN));
        g_pendente = true;
        g_prazo = millis() + 60000;
        mandarTexto("{\"t\":\"esperando\"}");
        Serial.printf("[remote] pedido pelo cabo de %s (%s): esperando a pessoa aceitar\n", g_pendId, g_pendNome);
        return;
    }
    mandarTexto("{\"t\":\"erro\",\"motivo\":\"nao_autorizado\"}");
    g_bloqueioAte = millis() + 3000;
    encerrarLocal(formato ? "chave errada" : "PC nao autorizado");
}

// --- Ligação local: recepção -------------------------------------------------------------
void pacoteLocal(uint8_t* p, size_t n) {
    // Decodifica o COBS no lugar.
    size_t o = 0;
    for (size_t i = 0; i < n;) {
        const uint8_t code = p[i++];
        if (!code || i + code - 1 > n) return;
        for (uint8_t j = 1; j < code; j++) p[o++] = p[i++];
        if (code < 0xFF && i < n) p[o++] = 0;
    }
    if (o < 5) return;
    uint32_t crc;
    memcpy(&crc, p + o - 4, 4);
    if (crc32_le(0, p, o - 4) != crc) return;
    g_ultimoRecebido = millis();
    const uint8_t op = p[0] & 0x0F;
    const bool fin = p[0] & 0x80;
    const uint8_t* dados = p + 1;
    const size_t tam = o - 5;
    if (g_fase == Fase::Autenticando) {
        if (op != 0x1 || !fin || tam >= MAX_RECEBIDA) return;
        memcpy(g_rec, dados, tam);
        g_rec[tam] = 0;
        tratarAuth((const char*)g_rec);
        return;
    }
    if (op == 0x1 || op == 0x2) { g_recOpcode = op; g_recTam = 0; g_recGrande = false; }
    else if (op != 0x0) return;
    if (g_recTam + tam < MAX_RECEBIDA - 1) { memcpy(g_rec + g_recTam, dados, tam); g_recTam += tam; }
    else g_recGrande = true;
    if (fin) fimDaMensagem();
}

void receberLocal() {
    int limite = 2048;  // não segura o sistema numa enxurrada
    while (g_local && g_local->available() && limite-- > 0) {
        const int c = g_local->read();
        if (c < 0) break;
        if (c == 0) {
            if (g_rawTam && !g_rawGrande) pacoteLocal(g_raw, g_rawTam);
            g_rawTam = 0;
            g_rawGrande = false;
            if (g_link == Link::Servidor) return;  // encerrou no meio
        } else if (g_rawTam < sizeof(g_raw)) g_raw[g_rawTam++] = (uint8_t)c;
        else g_rawGrande = true;
    }
}

bool temChave() {
    if (g_temChave < 0) {
        Preferences p;
        p.begin("remote", true);
        String s = p.isKey("pcs") ? p.getString("pcs") : String();
        g_temChave = 0;
        for (int i = 0; i + 9 <= (int)s.length(); ) {
            String nome = "k" + s.substring(i, i + 9);
            if (p.isKey(nome.c_str())) { g_temChave = 1; break; }
            int fim = s.indexOf('\n', i);
            if (fim < 0) break;
            i = fim + 1;
        }
        p.end();
    }
    return g_temChave == 1;
}
}  // namespace

bool temSeguro() { return temChave(); }

namespace {

void atualizarLocal() {
    const bool wifiOk = wifi::estado() == wifi::Estado::Conectado;
    const bool ouvir = wifiOk && temChave() && !g_parado;
    if (ouvir && !g_lanOuvindo) {
        g_lanSrv.begin();
        g_lanSrv.setNoDelay(true);
        g_lanOuvindo = true;
        Serial.printf("[remote] rede local: atendendo PCs autorizados na porta %u\n", PORTA_LAN);
    } else if (!ouvir && g_lanOuvindo) {
        if (g_link == Link::Lan) encerrarLocal("sem Wi-Fi");
        g_lanSrv.end();
        g_lanOuvindo = false;
    }
    if (g_lanOuvindo) {
        WiFiClient c = g_lanSrv.accept();
        if (c) {
            if (g_link != Link::Servidor || ocupado() || (int32_t)(millis() - g_bloqueioAte) < 0 ||
                !rede::mesmaSubrede(c.remoteIP())) {
                c.stop();
            } else {
                g_lanCli = c;
                g_lanCli.setNoDelay(true);
                g_local = &g_lanCli;
                g_link = Link::Lan;
                abrirLocal();
            }
        }
    }
    if (g_link == Link::Servidor) return;
    if (g_link == Link::Lan && !g_lanCli.connected()) { encerrarLocal("o PC saiu"); return; }
    receberLocal();
    // Chegando um app ou o sistema: até 120 ms por volta só para os pedaços que vêm em seguida.
    for (const uint32_t t0 = millis(); g_central && g_link != Link::Servidor && central::transferindo() && millis() - t0 < 120;) {
        if (!g_local->available()) delay(1);
        receberLocal();
    }
    if (g_link == Link::Servidor) return;
    if (g_fase == Fase::Autenticando) {
        if ((int32_t)(millis() - g_prazo) > 0) { g_bloqueioAte = millis() + 3000; encerrarLocal("sem autenticacao"); }
        return;
    }
    if (millis() - g_ultimoRecebido > LOCAL_ESPERA_MS) { encerrarLocal("o PC parou de responder"); return; }
    if (g_estado == Estado::EmSessao && g_buf) transmitir();
    if (g_link != Link::Servidor && !g_mensagemAberta && millis() - g_ultimoEnvio > LOCAL_PING_MS) mandarTexto("ping");
}

}  // namespace

// ==========================================================================================

bool ocupado() {
    return g_estado == Estado::Pedido || g_estado == Estado::EmSessao || g_estado == Estado::Pedindo ||
           g_estado == Estado::Vendo || g_estado == Estado::Conferindo;
}

void ligar(bool sim) {
    if (sim) g_parado = false;
    if (sim == g_ligado) return;
    g_ligado = sim;
    Serial.printf("[remote] %s\n", sim ? "ligado" : "desligado");
    if (sim) { g_proximaTentativa = millis(); carregarId(); }
}

bool ligado() { return g_ligado; }

void pararAteAbrir() {
    encerrarSessao();
    if (g_link == Link::Lan) encerrarLocal("desligado no Gerenciador");
    ligar(false);
    g_parado = true;
    if (g_tls) fecharConexao("desligado no Gerenciador");
    if (g_link == Link::Servidor) g_estado = Estado::Desligado;
}

bool disponivel() {
    return g_tls && (g_estado == Estado::Pronto || ocupado()) && (g_ligado || temChave());
}

void soltarParada(uint32_t ms) {
    if (!g_tls && g_tarefa == Tarefa::Nenhuma) return;
    if (g_ligado || ocupado()) return;
    g_pedidoPausa = ms;
    // Na tarefa principal quem solta é o atualizar(); nas outras, espera ele rodar.
    // Uma conexão pela metade só pode ser solta quando a tarefa dela acabar: as outras têm tempo.
    const bool principal = !strcmp(pcTaskGetName(nullptr), "loopTask");
    for (const uint32_t t0 = millis(), max = principal ? 4000 : 15000; millis() - t0 < max;) {
        if (principal) atualizar();
        if (!g_pedidoPausa && !g_tls && g_tarefa == Tarefa::Nenhuma) break;
        delay(10);
    }
}

Segurar::Segurar(bool sim) { if (sim) ligar(); }
void Segurar::ligar() {
    if (!m_sim) { m_sim = true; g_segurando++; }
    soltarParada();  // de novo, mesmo já segurando: antes podia haver uma sessão, que não é solta
}
Segurar::~Segurar() { if (m_sim) g_segurando--; }

bool liberarMemoria(uint32_t ms) {
    if (!memoria::cabeTls()) soltarParada(ms);
    return memoria::cabeTls();
}

Estado estado() { return g_estado; }

const char* id() { carregarId(); return g_id; }

void idFormatado(char* out) {
    carregarId();
    snprintf(out, 12, "%.3s %.3s %.3s", g_id, g_id + 3, g_id + 6);
}

const char* pedidoDe() { return g_pedidoDe; }
const char* pedidoNome() { return g_pedidoNome; }
const char* sessaoCom() { return g_comId; }
const char* sessaoNome() { return g_comNome; }
const char* ultimoErro() { return g_erro; }

void responder(bool aceitar, bool seguro) {
    if (g_estado != Estado::Pedido || !g_tls) return;
    Serial.printf("[remote] pedido de %s %s%s\n", g_pedidoDe, aceitar ? "ACEITO" : "recusado",
                  aceitar && seguro ? " (computador seguro)" : "");
    char de[10];
    strlcpy(de, g_pedidoDe, sizeof(de));
    g_pedidoDe[0] = 0;
    g_guardar = aceitar && seguro;
    if (!g_naSessao) { responderServidor(de, aceitar); return; }
    // O servidor já abriu a sessão (o PC dizia ser seguro e não provou).
    g_naSessao = false;
    if (aceitar) { comecarAceita(); return; }
    g_comId[0] = 0;
    g_estado = Estado::Pronto;
    mandarTexto("{\"t\":\"fim\"}");
}

void encerrarSessao() {
    if (g_estado == Estado::Pedindo) {  // desistiu de esperar o PC
        g_estado = Estado::Pronto;
        mandarTexto("{\"t\":\"fim\"}");
        return;
    }
    if (g_estado != Estado::EmSessao && g_estado != Estado::Vendo) return;
    mandarTexto("{\"t\":\"fim\"}");
}

void encerrarEsperando() {
    encerrarSessao();
    for (const uint32_t t0 = millis(); ocupado() && millis() - t0 < 1500;) { atualizar(); delay(10); }
    if (ocupado()) falhar("encerrado no aparelho");  // o servidor não respondeu
}

bool pedir(const char* id9, bool soEntrada) {
    if (g_estado != Estado::Pronto || !g_tls || strlen(id9) != 9) return false;
    JsonDocument d;
    d["t"] = "pedir";
    d["para"] = id9;
    g_resultado[0] = 0;
    strlcpy(g_comId, id9, sizeof(g_comId));
    g_comNome[0] = 0;
    if (!mandarJson(d)) { falhar("falha no envio"); return false; }
    g_soEntrada = soEntrada;
    g_estado = Estado::Pedindo;
    Serial.printf("[remote] pedindo acesso a %s\n", id9);
    return true;
}

const char* resultadoPedido() { return g_resultado; }

bool soEntrada() { return g_soEntrada; }
int pingMs() { return g_ping; }

Conexao conexao() {
    const int espera = g_ecoPendente ? (int)(millis() - g_ecoEm) : 0;
    if (espera > 5000) return Conexao::SemResposta;
    if (g_ping < 0) return Conexao::Medindo;
    const int v = espera > g_ping ? espera : g_ping;  // o que ainda não voltou também conta
    // Pelo servidor, numa rede boa, já são ~300 ms (medido em 2026-12-21: ele fica longe).
    return v < 500 ? Conexao::Estavel : v < 1000 ? Conexao::Instavel : Conexao::Ruim;
}

// Também roda com o app minimizado: o PC sabe que o aparelho continua ali.
static void ecoar() {
    if (g_estado != Estado::Vendo || !g_soEntrada || millis() - g_ecoEm < ECO_MS) return;
    if (g_ecoPendente) {
        if (millis() - g_ecoEm < 10000) return;  // ainda espera a resposta
        g_ping = 5000;                           // perdida: "ruim" até voltar uma boa
    }
    g_ecoEm = millis();
    g_ecoPendente = true;
    uint8_t m[5] = {'P'};
    memcpy(m + 1, &g_ecoEm, 4);
    mandarEntrada(m, 5);
}

bool quadro(const uint8_t*& jpg, size_t& n) {
    if (g_estado != Estado::Vendo || !g_jpgPronto) return false;
    jpg = g_jpg + 1;
    n = g_jpgTam - 1;
    return true;
}

void quadroDesenhado() {
    if (!g_jpgPronto) return;
    g_jpgPronto = false;
    const uint8_t a = 'A';
    Parte p{&a, 1};
    if (!mandarQuadro(0x2, true, &p, 1)) falhar("falha no envio");
}

void mandarEntrada(const uint8_t* dados, size_t n) {
    if (g_estado != Estado::Vendo || !n) return;
    Parte p{dados, n};
    if (!mandarQuadro(0x2, true, &p, 1)) falhar("falha no envio");
}

static void avisarNaRede() {
    // Com o app aberto e pronto, ou (para os PCs autorizados) atendendo na rede local.
    const bool app = g_ligado && g_estado == Estado::Pronto;
    const bool lan = g_lanOuvindo && g_link == Link::Servidor && !ocupado();
    if ((!app && !lan) || millis() - g_avisoEm < AVISO_MS) return;
    g_avisoEm = millis();
    const IPAddress ip = WiFi.localIP(), mask = WiFi.subnetMask();
    IPAddress bc;
    for (int i = 0; i < 4; i++) bc[i] = ip[i] | (uint8_t)~mask[i];
    JsonDocument d;
    d["aurium_remote"] = 1;
    d["id"] = g_id;
    d["nome"] = config::aparelho().nome;
    if (g_lanOuvindo) d["lan"] = PORTA_LAN;
    char buf[112];
    const size_t n = serializeJson(d, buf, sizeof(buf));
    if (g_udp.beginPacket(bc, PORTA_AVISO)) {
        g_udp.write((const uint8_t*)buf, n);
        g_udp.endPacket();
    }
}

int recentes(Recente* out, int max) {
    Preferences p;
    p.begin("remote", true);
    String s = p.isKey("pcs") ? p.getString("pcs") : String();
    p.end();
    int n = 0, i = 0;
    while (n < max && i < (int)s.length()) {
        int tab = s.indexOf('\t', i), fim = s.indexOf('\n', i);
        if (tab < 0 || fim < 0 || tab > fim) break;
        strlcpy(out[n].id, s.substring(i, tab).c_str(), sizeof(out[n].id));
        strlcpy(out[n].nome, s.substring(tab + 1, fim).c_str(), sizeof(out[n].nome));
        uint8_t k[32];
        out[n].seguro = chaveDe(out[n].id, k);
        if (strlen(out[n].id) == 9) n++;
        i = fim + 1;
    }
    return n;
}

void esquecerPc(const char* id) {
    Recente r[MAX_RECENTES];
    const int n = recentes(r, MAX_RECENTES);
    String novo;
    for (int i = 0; i < n; i++)
        if (strcmp(r[i].id, id)) novo += String(r[i].id) + "\t" + r[i].nome + "\n";
    Preferences p;
    p.begin("remote", false);
    p.putString("pcs", novo);
    char k[12];
    snprintf(k, sizeof(k), "k%s", id);
    if (p.isKey(k)) p.remove(k);
    p.end();
    g_temChave = -1;
    if (strcmp(g_comId, id)) return;
    if (g_link != Link::Servidor) encerrarLocal("PC esquecido");
    else encerrarSessao();
}

void mandarCentral(const char* json) {
    if (g_central && g_fase == Fase::Sessao) mandarTexto(json);
}

void mandarCentral(const uint8_t* dados, size_t n) {
    if (!g_central || g_fase != Fase::Sessao) return;
    Parte p{dados, n};
    mandarQuadro(0x2, true, &p, 1);
}

bool usbAtivo() { return g_link == Link::Usb; }

bool pedidoLocal(const char*& id, const char*& nome) {
    if (!g_pendente || g_link == Link::Servidor) return false;
    id = g_pendId;
    nome = g_pendNome;
    return true;
}

void responderLocal(bool aceitar, bool seguro) {
    if (!g_pendente || g_link == Link::Servidor) return;
    g_pendente = false;
    Serial.printf("[remote] pedido pelo cabo de %s %s\n", g_pendId, aceitar ? "ACEITO" : "recusado");
    uint8_t k[32];
    if (!aceitar) {
        mandarTexto("{\"t\":\"erro\",\"motivo\":\"recusado\"}");
        g_bloqueioAte = millis() + 3000;
        encerrarLocal("recusado no aparelho");
        return;
    }
    // Seguro: a chave fica guardada nos dois lados. Só desta vez: uma chave qualquer, para a resposta.
    if (!seguro) { tirarChave(g_pendId); for (uint8_t& b : k) b = (uint8_t)esp_random(); }
    else if (!autorizarPc(g_pendId, k)) { encerrarLocal("sem NVS"); return; }
    aceitarLocal(g_pendId, g_pendNome, g_pendN, k, seguro);
}

bool iniciarUsb() {
    if (g_link != Link::Servidor || ocupado() || (int32_t)(millis() - g_bloqueioAte) < 0) {
        Serial.println("remote usb: ocupado");
        return false;
    }
    g_local = &Serial;
    g_link = Link::Usb;
    abrirLocal();
    return true;
}

void quem() {
    carregarId();
    Serial.printf("aurium-remote %s %s\n", g_id, config::aparelho().nome);
}

void atualizar() {
    atualizarLocal();
    // Como teclado e mouse, ou recebendo um arquivo, o rádio não cochila entre os pacotes (atrasaria o ponteiro).
    static bool acordado = false;
    const bool pede = (g_estado == Estado::Vendo && g_soEntrada) || (g_central && central::transferindo());
    // Com o Bluetooth ligado, o Wi-Fi tem de cochilar: os dois dividem o mesmo rádio.
    const bool quer = pede && !bluetooth::ligado();
    if (quer != acordado) { acordado = quer; WiFi.setSleep(!quer); }
    if (wifi::estado() == wifi::Estado::Conectado) avisarNaRede();
    if (g_pedidoPausa) {
        g_pausaAte = millis() + g_pedidoPausa;
        g_pausado = true;
        g_pedidoPausa = 0;
    }
    if (g_pausado && (int32_t)(millis() - g_pausaAte) > 0) g_pausado = false;
    const bool fundo = temChave() && !g_pausado && !g_segurando && !g_parado;  // no ar pelos computadores seguros
    const bool querConectado = g_ligado || fundo || (g_tls && ocupado());
    recolherTarefa(g_link == Link::Servidor && querConectado && wifi::estado() == wifi::Estado::Conectado);
    if (g_link != Link::Servidor) return;  // durante a sessão local, o servidor espera
    if (!querConectado) {
        if (g_tls) fecharConexao(g_pausado || g_segurando ? "memoria para outro" : "ninguem precisa");
        g_estado = Estado::Desligado;
        return;
    }
    if (wifi::estado() != wifi::Estado::Conectado) {
        if (g_tls) fecharConexao("sem Wi-Fi");
        g_estado = Estado::SemWifi;
        return;
    }
    if (!g_tls) {
        if (g_tarefa != Tarefa::Nenhuma) { g_estado = Estado::Conectando; return; }
        if (g_estado == Estado::Erro && (int32_t)(millis() - g_proximaTentativa) < 0) return;
        // No boot, a procura de atualização vai primeiro: as duas juntas deixavam só ~40 KB.
        if (!g_ligado && atualizacao::procurando()) { g_estado = Estado::Conectando; return; }
        if (!g_ligado && !memoria::cabeTls()) {  // um app grande aberto: tenta depois
            g_estado = Estado::Erro;
            strlcpy(g_erro, "sem RAM", sizeof(g_erro));
            g_proximaTentativa = millis() + 30000;
            return;
        }
        conectar();
        return;
    }
    if (!g_tls->connected()) { falhar("conexao caiu"); return; }
    receber();
    if (!g_tls) return;
    if (g_estado == Estado::Pedido && !g_ligado) responder(false);  // o app fechou sem ninguém responder
    if (g_estado == Estado::Conferindo && (int32_t)(millis() - g_conferirAte) > 0) naoProvou("sem resposta");
    if (g_estado == Estado::EmSessao && g_buf) transmitir();
    if (g_tls) ecoar();
    if (!g_tls) return;
    if (!g_mensagemAberta && millis() - g_ultimoEnvio > PING_MS) mandarTexto("ping");
}

void definirServidor(const char* hostPorta, bool semTls) {
    Preferences p;
    p.begin("remote", false);
    if (!hostPorta || !*hostPorta || !strcmp(hostPorta, "padrao")) {
        p.remove("srv"); p.remove("porta"); p.remove("ws");
    } else {
        char h[64];
        strlcpy(h, hostPorta, sizeof(h));
        uint16_t porta = semTls ? 80 : 443;
        if (char* c = strchr(h, ':')) { *c = 0; porta = (uint16_t)atoi(c + 1); }
        p.putString("srv", h);
        p.putUShort("porta", porta);
        p.putBool("ws", semTls);
    }
    p.end();
    g_host[0] = 0;
    if (g_tls) fecharConexao("servidor trocado");
    g_estado = g_ligado ? Estado::Erro : Estado::Desligado;
    g_proximaTentativa = 0;
}

void imprimirEstado() {
    static const char* const NOMES[] = {"desligado", "sem wi-fi", "conectando", "pronto", "pedido pendente",
                                        "em sessao", "pedindo acesso", "vendo um PC", "erro", "conferindo"};
    char f[12];
    idFormatado(f);
    carregarServidor();
    Serial.printf("remote: %s, ID %s, servidor %s:%u%s", NOMES[(int)g_estado], f, g_host, g_porta, g_semTls ? " sem TLS" : "");
    if (g_estado == Estado::Pedido) Serial.printf(", pedido de %s (%s)", g_pedidoDe, g_pedidoNome);
    if (g_estado == Estado::EmSessao) Serial.printf(", com %s (%s)", g_comId, g_comNome);
    if (g_estado == Estado::Vendo) Serial.printf(", %s %s, ida e volta %d ms", g_soEntrada ? "teclado e mouse para" : "vendo", g_comId, g_ping);
    if (g_erro[0]) Serial.printf(", ultimo erro: %s", g_erro);
    Serial.println();
}

}  // namespace m5remote
