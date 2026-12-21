#include "bateria.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HWCDC.h>
#include <M5Unified.h>
#include <string.h>
#include <time.h>
#include "drives.h"
#include "relogio.h"
#include "sistema.h"
#include "wifi.h"
#include "../hal/hal.h"

namespace bateria {

namespace {

constexpr const char* ARQ_ESTADO = "/config/bateria.json";
constexpr const char* ARQ_HIST = "/config/bateria.bin";
constexpr uint32_t MAGICO = 0x42415431;  // "BAT1"
constexpr uint32_t AMOSTRA_SEG = 120;     // uma amostra a cada 2 min ligados
constexpr int TENSOES = 24;               // 2 min de leituras, uma a cada 5 s
constexpr int LIMIAR_MV = 50;             // subida ou queda que muda o "carregando"

// Gasto típico de cada parte, em mW (Cardputer clássico: bateria de 3,7 V).
// Tela: o controlador ST7789 + a luz de fundo, que vai com o brilho (PWM).
constexpr float P_TELA_BASE = 8.0f, P_TELA_LUZ = 95.0f;
constexpr float P_WIFI_CONECTADO = 80.0f;   // modem sleep, com tráfego leve
constexpr float P_WIFI_PROCURANDO = 230.0f; // rádio ligado procurando ou conectando
constexpr float P_BLUETOOTH = 35.0f;
constexpr float P_PROCESSADOR = 110.0f;     // ESP32-S3 a 240 MHz, quase sempre esperando

constexpr int MAX_APPS = 16;

struct UsoApp {
    char id[24];
    float j;
};

struct Cabecalho {
    uint32_t magico;
    uint16_t inicio, n;
};

uint32_t g_ligado = 0;      // segundos ligados (todos os boots)
uint32_t g_naBateria = 0;   // segundos sem carregar desde a última carga acima de 90%
float g_parte[N_PARTES] = {};
UsoApp g_apps[MAX_APPS];
int g_nApps = 0;
bool g_carregando = false;
bool g_zerouNestaCarga = false;
int g_pct = -1;
char g_app[24] = "";

bool g_iniciado = false;
uint32_t g_ultimoMs = 0, g_restoMs = 0;
uint32_t g_ultimaAmostra = 0;  // g_ligado da última amostra gravada
uint32_t g_ultimaTensaoMs = 0;
int16_t g_tensao[TENSOES];
int g_nTensao = 0, g_posTensao = 0;
bool g_porTensao = false;  // carregando concluído pela tensão subindo
Cabecalho g_cab = {MAGICO, 0, 0};

int lerTensao() {
    int soma = 0;
    for (int i = 0; i < 4; i++) soma += M5.Power.getBatteryVoltage();
    return soma / 4;
}

void guardarTensao(int mv) {
    g_tensao[g_posTensao] = (int16_t)mv;
    g_posTensao = (g_posTensao + 1) % TENSOES;
    if (g_nTensao < TENSOES) g_nTensao++;
}

void faixaTensao(int& vmin, int& vmax) {
    vmin = 99999;
    vmax = -1;
    for (int i = 0; i < g_nTensao; i++) {
        vmin = min(vmin, (int)g_tensao[i]);
        vmax = max(vmax, (int)g_tensao[i]);
    }
}

// --- Histórico: um arquivo de tamanho fixo, usado em roda --------------------------------

bool abrirHist(File& f) {
    if (!drives::cMontado()) return false;
    fs::FS& fs = drives::c();
    if (!fs.exists(ARQ_HIST)) {
        File n = fs.open(ARQ_HIST, FILE_WRITE);
        if (!n) return false;
        Cabecalho c = {MAGICO, 0, 0};
        n.write((const uint8_t*)&c, sizeof(c));
        static const Amostra zero = {};
        for (int i = 0; i < MAX_AMOSTRAS; i++) n.write((const uint8_t*)&zero, sizeof(zero));
        n.close();
    }
    f = fs.open(ARQ_HIST, "r+");
    return (bool)f;
}

void lerCabecalho() {
    File f;
    if (!abrirHist(f)) return;
    Cabecalho c;
    if (f.read((uint8_t*)&c, sizeof(c)) == sizeof(c) && c.magico == MAGICO && c.inicio < MAX_AMOSTRAS &&
        c.n <= MAX_AMOSTRAS)
        g_cab = c;
    f.close();
}

Amostra agora() {
    Amostra a = {};
    a.ligado = g_ligado;
    a.epoca = relogio::acertado() ? (uint32_t)time(nullptr) : 0;
    a.pct = g_pct < 0 ? 0 : (uint8_t)g_pct;
    a.flags = g_carregando ? AM_CARREGANDO : 0;
    return a;
}

void gravarAmostra() {
    if (g_pct < 0) return;
    File f;
    if (!abrirHist(f)) return;
    const Amostra a = agora();
    const int pos = (g_cab.inicio + g_cab.n) % MAX_AMOSTRAS;
    f.seek(sizeof(Cabecalho) + pos * sizeof(Amostra));
    f.write((const uint8_t*)&a, sizeof(a));
    if (g_cab.n < MAX_AMOSTRAS) g_cab.n++;
    else g_cab.inicio = (g_cab.inicio + 1) % MAX_AMOSTRAS;
    f.seek(0);
    f.write((const uint8_t*)&g_cab, sizeof(g_cab));
    f.close();
    g_ultimaAmostra = g_ligado;
}

// --- Estado ------------------------------------------------------------------------------

void carregarEstado() {
    if (!drives::cMontado() || !drives::c().exists(ARQ_ESTADO)) return;
    File f = drives::c().open(ARQ_ESTADO, FILE_READ);
    if (!f) return;
    JsonDocument doc;
    const bool ok = !deserializeJson(doc, f);
    f.close();
    if (!ok) return;
    g_ligado = doc["ligado"] | 0u;
    g_naBateria = doc["na_bateria"] | 0u;
    g_carregando = doc["carregando"] | false;
    g_zerouNestaCarga = doc["zerou"] | false;
    JsonArrayConst p = doc["partes"];
    for (int i = 0; i < N_PARTES && i < (int)p.size(); i++) g_parte[i] = p[i] | 0.0f;
    g_nApps = 0;
    for (JsonPairConst kv : doc["apps"].as<JsonObjectConst>()) {
        if (g_nApps >= MAX_APPS) break;
        strlcpy(g_apps[g_nApps].id, kv.key().c_str(), sizeof(g_apps[0].id));
        g_apps[g_nApps].j = kv.value() | 0.0f;
        g_nApps++;
    }
}

void zerarConsumo() {
    for (float& p : g_parte) p = 0;
    g_nApps = 0;
    Serial.println("[bateria] carga completa: consumo zerado");
}

void somarApp(const char* id, float j) {
    if (!id || !id[0]) return;
    for (int i = 0; i < g_nApps; i++)
        if (!strcmp(g_apps[i].id, id)) { g_apps[i].j += j; return; }
    if (g_nApps >= MAX_APPS) return;
    strlcpy(g_apps[g_nApps].id, id, sizeof(g_apps[0].id));
    g_apps[g_nApps].j = j;
    g_nApps++;
}

void mudarCarregando(bool sim) {
    if (sim == g_carregando) return;
    g_carregando = sim;
    if (sim) g_zerouNestaCarga = false;
    else if (g_pct > 90) g_naBateria = 0;  // saiu da carga acima de 90%: o "Ativo" recomeça
    Serial.printf("[bateria] %s (%d%%)\n", sim ? "carregando" : "na bateria", g_pct);
    gravarAmostra();  // marca o momento no gráfico
    salvar();
}

void decidirCarregando(int mv) {
    int vmin, vmax;
    faixaTensao(vmin, vmax);
    if (!g_porTensao && g_nTensao >= 3 && mv - vmin >= LIMIAR_MV) g_porTensao = true;
    else if (g_porTensao && vmax - mv >= LIMIAR_MV) g_porTensao = false;
    const bool usb = HWCDC::isPlugged();  // o cabo num computador: está carregando
    mudarCarregando(usb || g_porTensao || hal::carregando());
}

}  // namespace

void iniciar() {
    carregarEstado();
    lerCabecalho();
    g_pct = hal::bateriaPorcento();
    const int mv = lerTensao();
    guardarTensao(mv);
    g_porTensao = false;
    const bool antes = g_carregando;
    g_carregando = HWCDC::isPlugged() || hal::carregando();
    if (antes && !g_carregando && g_pct > 90) g_naBateria = 0;
    g_ultimoMs = g_ultimaTensaoMs = millis();
    g_iniciado = true;
    gravarAmostra();
    Serial.printf("[bateria] %d%% %d mV, %s, ligado %lu s, na bateria %lu s\n", g_pct, mv,
                  g_carregando ? "carregando" : "na bateria", (unsigned long)g_ligado,
                  (unsigned long)g_naBateria);
}

void atualizar() {
    if (!g_iniciado) return;
    const uint32_t ms = millis();
    const uint32_t passou = ms - g_ultimoMs;
    if (passou < 1000) return;
    g_ultimoMs = ms;
    g_restoMs += passou;
    const uint32_t seg = g_restoMs / 1000;
    g_restoMs %= 1000;
    const float dt = passou / 1000.0f;

    if (ms - g_ultimaTensaoMs >= 5000) {
        g_ultimaTensaoMs = ms;
        const int pct = hal::bateriaPorcento();
        if (pct >= 0) g_pct = pct;
        const int mv = lerTensao();
        decidirCarregando(mv);
        guardarTensao(mv);
    }

    g_ligado += seg;
    if (!g_carregando) {
        g_naBateria += seg;
        // Energia de cada parte neste intervalo, em joules (mW × s / 1000).
        const float tela = sistema::telaApagada() ? 0.0f
                                                  : (P_TELA_BASE + P_TELA_LUZ * sistema::brilho() / 255.0f) * dt / 1000.0f;
        float wifi = 0;
        switch (wifi::estado()) {
            case wifi::Estado::Conectado: wifi = P_WIFI_CONECTADO; break;
            case wifi::Estado::Conectando: wifi = P_WIFI_PROCURANDO; break;
            default: wifi = wifi::buscando() ? P_WIFI_PROCURANDO : 0; break;
        }
        wifi = wifi * dt / 1000.0f;
        const float cpu = P_PROCESSADOR * dt / 1000.0f;
        const bool bt = false;  // a pilha Bluetooth ainda não existe no firmware (9.1)
        g_parte[Tela] += tela;
        g_parte[WiFi] += wifi;
        g_parte[Bluetooth] += bt ? P_BLUETOOTH * dt / 1000.0f : 0;
        g_parte[Processador] += cpu;
        somarApp(g_app, tela + cpu);
    } else if (!g_zerouNestaCarga && g_pct >= 100) {
        g_zerouNestaCarga = true;
        zerarConsumo();
        gravarAmostra();
        salvar();
    }

    if (g_ligado - g_ultimaAmostra >= AMOSTRA_SEG) {
        gravarAmostra();
        salvar();
    }
}

void salvar() {
    if (!g_iniciado || !drives::cMontado()) return;
    JsonDocument doc;
    doc["ligado"] = g_ligado;
    doc["na_bateria"] = g_naBateria;
    doc["carregando"] = g_carregando;
    doc["zerou"] = g_zerouNestaCarga;
    JsonArray p = doc["partes"].to<JsonArray>();
    for (float v : g_parte) p.add(v);
    JsonObject a = doc["apps"].to<JsonObject>();
    for (int i = 0; i < g_nApps; i++) a[g_apps[i].id] = g_apps[i].j;
    File f = drives::c().open(ARQ_ESTADO, FILE_WRITE);
    if (!f) return;
    serializeJson(doc, f);
    f.close();
}

void definirApp(const char* id) { strlcpy(g_app, id ? id : "", sizeof(g_app)); }

bool carregando() { return g_carregando; }
int porcento() { return g_pct; }
uint32_t segundosNaBateria() { return g_naBateria; }

int amostras(Amostra* buf, int max) {
    int n = 0;
    File f;
    if (abrirHist(f)) {
        for (int i = 0; i < g_cab.n && n < max - 1; i++) {
            const int pos = (g_cab.inicio + i) % MAX_AMOSTRAS;
            f.seek(sizeof(Cabecalho) + pos * sizeof(Amostra));
            if (f.read((uint8_t*)&buf[n], sizeof(Amostra)) != sizeof(Amostra)) break;
            // O relógio pode ter voltado (outro registro): só vale o que vem em ordem.
            if (n && buf[n].ligado < buf[n - 1].ligado) { buf[0] = buf[n]; n = 0; }
            n++;
        }
        f.close();
    }
    if (n < max && g_pct >= 0) buf[n++] = agora();
    return n;
}

float consumoParte(Parte p) { return p < N_PARTES ? g_parte[p] : 0; }
float consumoTotal() {
    float s = 0;
    for (float v : g_parte) s += v;
    return s;
}
int appsComConsumo() { return g_nApps; }
const char* appId(int i) { return i >= 0 && i < g_nApps ? g_apps[i].id : ""; }
float consumoApp(int i) { return i >= 0 && i < g_nApps ? g_apps[i].j : 0; }

}  // namespace bateria
