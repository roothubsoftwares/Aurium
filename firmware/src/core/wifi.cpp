#include "wifi.h"
#include "rede.h"

#include <esp_wifi.h>
#include <esp_netif_net_stack.h>
#include <lwip/netif.h>
#include <lwip/pbuf.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include "config.h"
#include "memoria.h"
#include "relogio.h"

namespace wifi {

namespace {

constexpr uint32_t TEMPO_CONEXAO_MS = 15000;
constexpr int MAX_SALVAS = 8;

Rede g_redes[MAX_REDES];
int g_nRedes = 0;
bool g_buscando = false;
bool g_autoConectar = false;  // a busca atual é para achar uma rede salva
int g_tentativasBusca = 0;

Estado g_estado = Estado::Desligado;
uint32_t g_inicioConexao = 0;
bool g_ntpPedido = false;
bool g_horaAvisada = false;

// Sem rede (caiu, não respondeu ou não havia nenhuma salva por perto): procura de novo sozinho,
// de 30 s a 5 min, enquanto o Wi-Fi estiver ligado nas Configurações.
constexpr uint32_t VOLTA_MIN_MS = 30000, VOLTA_MAX_MS = 5 * 60000;
constexpr size_t VOLTA_RAM = 40 * 1024;  // com menos que isso livre, espera
bool g_voltar = false;
uint32_t g_voltarEm = 0, g_voltarPasso = VOLTA_MIN_MS;

void agendarVolta() {
    g_voltar = true;
    g_voltarEm = millis() + g_voltarPasso;
    g_voltarPasso = min(g_voltarPasso * 2, VOLTA_MAX_MS);
}

Preferences g_nvs;

void coletarBusca(int n) {
    g_nRedes = 0;
    for (int i = 0; i < n && g_nRedes < MAX_REDES; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.isEmpty()) continue;  // rede oculta
        bool repetida = false;
        for (int j = 0; j < g_nRedes; j++) repetida |= ssid == g_redes[j].ssid;
        if (repetida) continue;
        Rede& r = g_redes[g_nRedes++];
        strlcpy(r.ssid, ssid.c_str(), sizeof(r.ssid));
        r.rssi = WiFi.RSSI(i);
        r.aberta = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    }
    // Da mais forte para a mais fraca.
    for (int i = 1; i < g_nRedes; i++) {
        Rede v = g_redes[i];
        int j = i - 1;
        while (j >= 0 && g_redes[j].rssi < v.rssi) { g_redes[j + 1] = g_redes[j]; j--; }
        g_redes[j + 1] = v;
    }
    WiFi.scanDelete();
}

bool lerSalva(int i, char* ssid, char* senha) {
    char k[8];
    snprintf(k, sizeof(k), "s%d", i);
    if (!g_nvs.isKey(k)) return false;
    g_nvs.getString(k, ssid, 33);
    snprintf(k, sizeof(k), "p%d", i);
    g_nvs.getString(k, senha, 65);
    return true;
}

// Procura, na ordem de prioridade das salvas, a primeira que apareceu na busca.
void conectarNaMelhorSalva() {
    char ssid[33], senha[65];
    g_nvs.begin("wifi", true);
    int n = g_nvs.getUChar("n", 0);
    for (int i = 0; i < n; i++) {
        if (!lerSalva(i, ssid, senha)) continue;
        for (int j = 0; j < g_nRedes; j++) {
            if (!strcmp(g_redes[j].ssid, ssid)) {
                g_nvs.end();
                Serial.printf("[wifi] conectando na rede salva \"%s\"\n", ssid);
                conectar(ssid, senha);
                memset(senha, 0, sizeof(senha));
                return;
            }
        }
    }
    g_nvs.end();
    Serial.println("[wifi] nenhuma rede salva ao alcance");
    if (n) agendarVolta();
}

}  // namespace

// Cada pacote recebido segurava um bloco de 1,7 KB até o programa ler, mesmo com 400 bytes dentro. Uma rádio
// manda muitos pequenos de uma vez, e isso tomava 20 KB (2026-12-25). Aqui o pacote é copiado para um bloco do
// tamanho dele, e o do Wi-Fi volta na hora. Sem RAM para a cópia, ele é descartado, e quem mandou manda de novo.
extern "C" void __wrap_wlanif_input(void* h, void* dados, size_t n, void* bloco) {
    netif* rede = (netif*)h;
    esp_netif_t* dono = esp_netif_get_handle_from_netif_impl(rede);
    pbuf* p = dados && netif_is_up(rede) ? pbuf_alloc(PBUF_RAW, n, PBUF_RAM) : nullptr;
    if (p) memcpy(p->payload, dados, n);
    if (bloco) esp_netif_free_rx_buffer(dono, bloco);
    if (p && rede->input(p, rede) != ERR_OK) pbuf_free(p);
}

// Com a cópia, os blocos ficam pouco tempo ocupados: 10 bastam (a biblioteca deixa até 32). Sem ela, um teto
// baixo travava o Wi-Fi: os pacotes à espera de um perdido ocupavam todos, e ele não tinha onde chegar.
extern "C" esp_err_t __real_esp_wifi_init(const wifi_init_config_t* c);
extern "C" esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* c) {
    wifi_init_config_t x = *c;
    x.dynamic_rx_buf_num = 10;
    x.rx_ba_win = 6;
    return __real_esp_wifi_init(&x);
}

// Liga o rádio em modo estação. A biblioteca guarda sozinha a última rede e já tenta
// conectar ao ligar, e aí a busca falha (-2). As redes salvas são do Aurium (NVS, 9.2):
// desliga esse armazenamento da biblioteca e apaga o que ela guardou.
void ligarRadio() {
    if (WiFi.getMode() == WIFI_STA) return;
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, true);
}

// O tempo em cada canal. A biblioteca desiste da busca em 20 vezes isso: com os 300 dela, uma busca com o
// Wi-Fi conectado e em uso não terminava a tempo e voltava vazia (2026-12-25).
constexpr uint32_t CANAL_MS = 500;

void iniciarBusca() {
    ligarRadio();
    WiFi.scanNetworks(true, false, false, CANAL_MS);
    g_buscando = true;
    g_nRedes = 0;
    Serial.println("[wifi] buscando redes...");
}

bool buscando() {
    if (!g_buscando) return false;
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return true;
    g_buscando = false;
    if (n >= 0) coletarBusca(n);
    else Serial.printf("[wifi] busca falhou (%d)\n", n);
    // Logo depois de ligar o rádio a busca às vezes falha ou volta vazia: tenta de novo.
    if (g_autoConectar && g_nRedes == 0 && g_tentativasBusca < 3) {
        g_tentativasBusca++;
        Serial.printf("[wifi] tentando a busca de novo (%d)\n", g_tentativasBusca);
        delay(300);
        WiFi.scanNetworks(true, false, false, CANAL_MS);
        g_buscando = true;
        return true;
    }
    g_tentativasBusca = 0;
    Serial.printf("[wifi] %d rede(s) encontrada(s)\n", g_nRedes);
    memoria::imprimir("wifi busca");
    if (g_autoConectar) {
        g_autoConectar = false;
        conectarNaMelhorSalva();
    }
    return false;
}

int quantidadeRedes() { return g_nRedes; }
const Rede& rede(int i) { return g_redes[i]; }

void conectar(const char* ssid, const char* senha) {
    g_voltar = false;
    g_autoConectar = false;  // uma busca em andamento não troca a rede que a pessoa escolheu
    ligarRadio();
    WiFi.setAutoReconnect(true);
    WiFi.disconnect(false);
    WiFi.begin(ssid, senha && *senha ? senha : nullptr);
    g_estado = Estado::Conectando;
    g_inicioConexao = millis();
    g_ntpPedido = false;
}

Estado estado() { return g_estado; }

// Desligado mesmo: sem a busca pendente, que conectaria sozinha numa rede salva, e sem a
// reconexão automática da biblioteca.
void desligar() {
    g_estado = Estado::Desligado;
    g_voltar = false;
    g_voltarPasso = VOLTA_MIN_MS;
    g_buscando = false;
    g_autoConectar = false;
    g_tentativasBusca = 0;
    g_nRedes = 0;
    g_ntpPedido = false;
    if (WiFi.getMode() != WIFI_OFF) {
        const size_t antes = memoria::ler().livre;
        WiFi.scanDelete();
        WiFi.setAutoReconnect(false);
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        Serial.printf("[wifi] devolveu %d KB\n", ((int)memoria::ler().livre - (int)antes) / 1024);
    }
    Serial.println("[wifi] desligado");
}

void salvarRede(const char* ssid, const char* senha) {
    char s[33], p[65], k[8];
    g_nvs.begin("wifi", false);
    int n = g_nvs.getUChar("n", 0);
    int i = 0;
    for (; i < n; i++) {
        if (lerSalva(i, s, p) && !strcmp(s, ssid)) break;  // já existe: atualiza a senha
    }
    if (i == n) {
        if (n >= MAX_SALVAS) i = n - 1;  // cheia: troca a de menor prioridade
        else g_nvs.putUChar("n", ++n);
    }
    snprintf(k, sizeof(k), "s%d", i);
    g_nvs.putString(k, ssid);
    snprintf(k, sizeof(k), "p%d", i);
    g_nvs.putString(k, senha ? senha : "");
    g_nvs.end();
    memset(p, 0, sizeof(p));
    Serial.printf("[wifi] rede \"%s\" salva\n", ssid);
}

int redesSalvas() {
    g_nvs.begin("wifi", false);
    int n = g_nvs.getUChar("n", 0);
    g_nvs.end();
    return n;
}

bool redeSalva(int i, char* ssid) {
    char senha[65];
    g_nvs.begin("wifi", true);
    bool ok = i < g_nvs.getUChar("n", 0) && lerSalva(i, ssid, senha);
    g_nvs.end();
    memset(senha, 0, sizeof(senha));
    return ok;
}

namespace {
struct Salva { char s[33]; char p[65]; };
// Lê todas, aplica a mudança e grava de novo (são no máximo 8).
template <typename F>
void reescrever(F mudar) {
    static Salva lista[MAX_SALVAS];
    g_nvs.begin("wifi", false);
    int n = g_nvs.getUChar("n", 0);
    for (int i = 0; i < n; i++) lerSalva(i, lista[i].s, lista[i].p);
    mudar(lista, n);
    g_nvs.clear();
    g_nvs.putUChar("n", n);
    char k[8];
    for (int i = 0; i < n; i++) {
        snprintf(k, sizeof(k), "s%d", i); g_nvs.putString(k, lista[i].s);
        snprintf(k, sizeof(k), "p%d", i); g_nvs.putString(k, lista[i].p);
    }
    g_nvs.end();
    memset(lista, 0, sizeof(lista));
}
}  // namespace

void esquecerRede(int i) {
    reescrever([i](Salva* l, int& n) {
        if (i < 0 || i >= n) return;
        Serial.printf("[wifi] rede \"%s\" esquecida\n", l[i].s);
        for (int j = i; j < n - 1; j++) l[j] = l[j + 1];
        n--;
    });
}

void moverRede(int i, int delta) {
    reescrever([i, delta](Salva* l, int& n) {
        int j = i + delta;
        if (i < 0 || i >= n || j < 0 || j >= n) return;
        Salva t = l[i]; l[i] = l[j]; l[j] = t;
    });
}

const char* conectadaEm() {
    static char ssid[33];
    if (g_estado != Estado::Conectado) return nullptr;
    strlcpy(ssid, WiFi.SSID().c_str(), sizeof(ssid));
    return ssid;
}

void pedirHora() {
    g_ntpPedido = false;
    g_horaAvisada = false;
}

void conectarSalvas() {
    if (redesSalvas() == 0) return;
    g_autoConectar = true;
    iniciarBusca();
}

void atualizar() {
    if (g_buscando) buscando();  // termina a busca automática mesmo sem ninguém olhando

    if (g_estado == Estado::Conectando) {
        wl_status_t st = WiFi.status();
        if (st == WL_CONNECTED) {
            g_estado = Estado::Conectado;
            g_voltar = false;
            g_voltarPasso = VOLTA_MIN_MS;
            Serial.printf("[wifi] conectado em \"%s\" (%s)\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
            memoria::imprimir("wifi ok");
        } else if (millis() - g_inicioConexao > TEMPO_CONEXAO_MS || st == WL_CONNECT_FAILED ||
                   st == WL_NO_SSID_AVAIL) {
            g_estado = Estado::Falhou;
            WiFi.disconnect(false);
            Serial.printf("[wifi] falhou (status %d)\n", (int)st);
            agendarVolta();
        }
    } else if (g_estado == Estado::Conectado && WiFi.status() != WL_CONNECTED) {
        Serial.println("[wifi] conexao caiu; tentando de novo");
        g_estado = Estado::Conectando;
        g_inicioConexao = millis();
        WiFi.reconnect();
    } else if (g_voltar && !g_buscando && g_estado != Estado::Conectado && (int32_t)(millis() - g_voltarEm) >= 0) {
        if (!config::aparelho().wifiLigado) g_voltar = false;
        else if (memoria::ler().livre < VOLTA_RAM) g_voltarEm = millis() + VOLTA_MIN_MS;
        else { g_voltar = false; conectarSalvas(); }
    }

    // Hora pela internet (9.5), assim que conecta. Mantém o fuso (TZ) já aplicado.
    if (g_estado == Estado::Conectado && !g_ntpPedido && config::aparelho().horaAutomatica) {
        g_ntpPedido = true;
        const char* tz = getenv("TZ");
        configTzTime(tz ? tz : "GMT0", "pool.ntp.org", "time.google.com");
        Serial.println("[wifi] pedindo a hora (NTP)");
    }
    if (g_ntpPedido && !g_horaAvisada && relogio::acertado()) {
        g_horaAvisada = true;
        int h, m;
        relogio::horaMinuto(h, m);
        Serial.printf("[wifi] hora acertada pela internet: %02d:%02d\n", h, m);
    }
}

// Fuso da rede pelo IP (setup, decidido em 2026-12-19): ip-api.com, grátis e sem chave, por
// HTTP simples (é só uma sugestão, não precisa de TLS). O serviço vê o IP da rede; o
// aparelho não manda mais nada. No log vai só o fuso.
bool fusoPorIp(char* zona, unsigned tam, int& minutosUtc) {
    if (g_estado != Estado::Conectado) return false;
    // Um GET simples com o WiFiClient (o HTTPClient traz o TLS junto e custa ~170 KB de flash).
    WiFiClient cli;
    cli.setTimeout(3);
    bool ok = false;
    // Sem TLS, qualquer um no caminho pode trocar a resposta: ela é só uma sugestão, lida
    // com tamanho limitado e conferida (o fuso precisa estar na tabela do firmware).
    if (cli.connect("ip-api.com", 80, 3000) && rede::conferirDestino(cli, "ip-api")) {
        cli.print("GET /json/?fields=status,timezone,offset HTTP/1.0\r\nHost: ip-api.com\r\n"
                  "Connection: close\r\n\r\n");
        char linha[200];
        bool cab = rede::lerLinha(cli, linha, sizeof(linha)) && strstr(linha, " 200");
        for (int k = 0; cab && k < 32; k++) {
            if (!rede::lerLinha(cli, linha, sizeof(linha))) { cab = false; break; }
            if (!linha[0]) break;
        }
        char corpo[256];
        size_t n = 0;
        const uint32_t t0 = millis();
        while (cab && n < sizeof(corpo) - 1 && (cli.connected() || cli.available()) && millis() - t0 < 3000) {
            const int c = cli.read();
            if (c < 0) { delay(2); continue; }
            corpo[n++] = (char)c;
        }
        corpo[n] = 0;
        JsonDocument doc;
        if (cab && !deserializeJson(doc, corpo) && doc["status"] == "success") {
            strlcpy(zona, doc["timezone"] | "", tam);
            minutosUtc = (doc["offset"] | 0) / 60;
            ok = zona[0] != 0 && minutosUtc >= -12 * 60 && minutosUtc <= 14 * 60;
            for (const char* p = zona; ok && *p; p++)
                ok = isalnum((unsigned char)*p) || *p == '/' || *p == '_' || *p == '-' || *p == '+';
            if (!ok) zona[0] = 0;
        }
    }
    cli.stop();
    Serial.printf("[wifi] fuso pelo IP: %s\n", ok ? zona : "sem resposta");
    return ok;
}

}  // namespace wifi
