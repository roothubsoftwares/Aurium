#include "inicio.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include "../app/lua_app.h"
#include "apps.h"
#include "arquivos.h"
#include "bluetooth.h"
#include "config.h"
#include "contas.h"
#include "drives.h"
#include "m5remote.h"
#include "memoria.h"
#include "registro.h"
#include "tarefas.h"
#include "wifi.h"

namespace inicio {

namespace {

// Existe enquanto não se sabe se o que abriu sozinho travou o aparelho.
const char* const MARCA = "/config/inicio.abrindo";
constexpr uint32_t PROVA_MS = 30000;
uint32_t g_marcado = 0;

void caminho(char* out, size_t tam) { snprintf(out, tam, "/usuarios/%s/config/inicio.json", config::idConta()); }

int8_t& escolha(Servico s) {
    config::Aparelho& a = config::aparelho();
    return s == Servico::Wifi ? a.inicioWifi : s == Servico::Bluetooth ? a.inicioBluetooth : a.inicioRemote;
}

void tirarMarca() {
    if (!g_marcado) return;
    g_marcado = 0;
    if (drives::existe(MARCA)) drives::c().remove(MARCA);
}

}  // namespace

bool vale() {
    if (!config::aparelho().modoDesenvolvedor) return false;
    for (int i = 0; i < contas::quantidade(); i++)
        if (!strcmp(contas::conta(i).id, config::idConta())) return contas::conta(i).admin;
    return false;
}

int Lista::casa(const char* app) const {
    for (int i = 0; i < n; i++) if (!strcmp(id[i], app)) return i;
    return -1;
}

void ler(Lista& l) {
    l.n = 0;
    char c[80];
    caminho(c, sizeof(c));
    if (!drives::montado(c) || !drives::existe(c)) return;
    File f = drives::de(c).open(c, FILE_READ);
    JsonDocument doc;
    if (f && !deserializeJson(doc, f))
        for (JsonVariantConst v : doc.as<JsonArrayConst>()) {
            const char* id = v | "";
            if (l.n < MAX && apps::procurar(id) >= 0 && l.casa(id) < 0) strlcpy(l.id[l.n++], id, sizeof(l.id[0]));
        }
    if (f) f.close();
}

void gravar(const Lista& l) {
    char c[80];
    caminho(c, sizeof(c));
    if (!drives::montado(c)) return;
    JsonDocument doc;
    JsonArray a = doc.to<JsonArray>();
    for (int i = 0; i < l.n; i++) a.add(l.id[i]);
    File f = drives::de(c).open(c, FILE_WRITE);
    if (!f) { Serial.println("[inicio] nao gravou a lista"); return; }
    serializeJson(doc, f);
    f.close();
}

int kb(Servico s) { return s == Servico::Wifi ? KB_WIFI : s == Servico::Bluetooth ? KB_BLUETOOTH : KB_REMOTE; }

// Sem uma escolha aqui, vale o de sempre: volta como estava.
bool liga(Servico s) {
    const int8_t e = escolha(s);
    if (e >= 0) return e;
    if (s == Servico::Wifi) return config::aparelho().wifiLigado;
    if (s == Servico::Bluetooth) return config::aparelho().bluetoothLigado && config::conta().mensagens;
    return true;
}

void definir(Servico s, bool sim) {
    escolha(s) = sim;
    config::salvar();
}

int kbApp(const char* id) {
    const int i = apps::procurar(id);
    return i >= 0 && apps::app(i).lua ? lua_app::memoriaDoApp(id) : 12;
}

int livreAoLigar(const Lista& l) {
    int livre = memoria::ler().livre / 1024;
    if (config::aparelho().wifiLigado) livre += KB_WIFI;
    if (bluetooth::ligado()) livre += KB_BLUETOOTH;
    if (m5remote::disponivel()) livre += KB_REMOTE;
    const bool wifi = liga(Servico::Wifi);
    if (wifi) livre -= KB_WIFI;
    if (liga(Servico::Bluetooth)) livre -= KB_BLUETOOTH;
    if (wifi && m5remote::temSeguro() && liga(Servico::Remote)) livre -= KB_REMOTE;
    if (l.n) livre -= kbApp(l.id[l.n - 1]);
    return livre;
}

void noBoot() {
    config::Aparelho& a = config::aparelho();
    if (!a.modoDesenvolvedor) return;
    if (a.inicioWifi >= 0) a.wifiLigado = a.inicioWifi;
    if (a.inicioBluetooth >= 0) a.bluetoothLigado = a.inicioBluetooth;
    if (a.inicioRemote == 0) m5remote::pararAteAbrir();
}

bool aoEntrar(int conta, char* app, size_t tam, bool& pulou) {
    static uint32_t feitas = 0;
    pulou = false;
    if (feitas >> conta & 1 || !vale()) return false;
    feitas |= 1u << conta;
    Lista l;
    ler(l);
    if (!l.n || !drives::cMontado()) return false;
    if (drives::existe(MARCA)) {
        drives::c().remove(MARCA);
        registro::evento("Apps ao ligar: pulados, porque o aparelho desligou logo depois de abri-los");
        pulou = true;
        return false;
    }
    // Um estado vazio: o app conta como aberto e, ao ser chamado, começa do zero.
    for (int i = 0; i + 1 < l.n; i++) {
        char p[96];
        snprintf(p, sizeof(p), "/usuarios/%s/tmp/%s", config::idConta(), l.id[i]);
        arquivos::criarPastas(p);
        strlcat(p, "/state.json", sizeof(p));
        if (drives::existe(p)) continue;
        File f = drives::de(p).open(p, FILE_WRITE);
        if (!f) continue;
        f.close();
        tarefas::registrar(config::idConta(), l.id[i], "");
    }
    strlcpy(app, l.id[l.n - 1], tam);
    File f = drives::c().open(MARCA, FILE_WRITE);
    if (f) f.close();
    g_marcado = millis() | 1;
    registro::evento("Ao ligar: %d app(s), %s na tela", l.n, app);
    return true;
}

void abriu() { tirarMarca(); }
void atualizar() { if (g_marcado && millis() - g_marcado > PROVA_MS) tirarMarca(); }

}  // namespace inicio
