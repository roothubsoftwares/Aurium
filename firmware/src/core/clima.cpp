#include "clima.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include "cliente_tls.h"
#include <math.h>
#include "config.h"
#include "fusos.h"
#include "memoria.h"
#include "m5remote.h"
#include "raiz_isrg.h"
#include "rede.h"
#include "wifi.h"

namespace clima {

namespace {

constexpr const char* HOST = "api.open-meteo.com";  // Let's Encrypt: a raiz ISRG Root X1
constexpr uint32_t INTERVALO_MS = 30UL * 60 * 1000;
constexpr uint32_t NOVA_TENTATIVA_MS = 2UL * 60 * 1000;
constexpr size_t MAX_CORPO = 768;

portMUX_TYPE g_trava = portMUX_INITIALIZER_UNLOCKED;
Leitura g_leitura;
bool g_temLeitura = false;
uint32_t g_ultimaMs = 0, g_tentouMs = 0;
volatile bool g_rodando = false;

// Códigos WMO do Open-Meteo.
Tipo tipoDe(int c) {
    if (c == 0) return Tipo::Limpo;
    if (c == 1 || c == 2) return Tipo::PoucasNuvens;
    if (c == 3) return Tipo::Nublado;
    if (c == 45 || c == 48) return Tipo::Neblina;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return Tipo::Neve;
    if (c >= 95) return Tipo::Tempestade;
    return Tipo::Chuva;  // 51 a 67 e 80 a 82
}

bool pedir() {
    const int i = fusos::procurar(config::aparelho().fuso);
    if (i < 0) { Serial.println("[clima] fuso sem cidade"); return false; }
    if (!m5remote::liberarMemoria()) {
        Serial.println("[clima] sem RAM para o TLS; fica para depois");
        return false;
    }
    const fusos::Fuso& f = fusos::fuso(i);
    ClienteTls cli;
    cli.setCACert(RAIZ_ISRG_X1);
    cli.setTimeout(10);
    if (!cli.connect(HOST, 443, 10000)) { Serial.println("[clima] sem conexao"); return false; }
    if (!rede::conferirDestino(cli, "clima")) return false;
    cli.printf("GET /v1/forecast?latitude=%.2f&longitude=%.2f&current=temperature_2m,weather_code,is_day HTTP/1.0\r\n"
               "Host: %s\r\nUser-Agent: AuriumOS/" AURIUM_VERSAO "\r\nConnection: close\r\n\r\n",
               f.lat, f.lon, HOST);
    char linha[256];
    bool ok = rede::lerLinha(cli, linha, sizeof(linha)) && strstr(linha, " 200");
    if (!ok) Serial.printf("[clima] resposta: %.40s\n", linha);
    for (int k = 0; ok && k < 48; k++) {
        if (!rede::lerLinha(cli, linha, sizeof(linha))) { ok = false; break; }
        if (!linha[0]) break;
    }
    char corpo[MAX_CORPO];
    size_t n = 0;
    const uint32_t t0 = millis();
    while (ok && n < MAX_CORPO - 1 && (cli.connected() || cli.available()) && millis() - t0 < 10000) {
        const int c = cli.read();
        if (c < 0) { delay(5); continue; }
        corpo[n++] = (char)c;
    }
    corpo[n] = 0;
    cli.stop();
    if (!ok) return false;
    JsonDocument doc;
    if (deserializeJson(doc, corpo)) { Serial.println("[clima] resposta invalida"); return false; }
    JsonVariant cur = doc["current"];
    if (!cur["temperature_2m"].is<float>() || !cur["weather_code"].is<int>()) return false;
    const float t = cur["temperature_2m"];
    if (t < -90 || t > 70) return false;
    Leitura l;
    l.valida = true;
    l.temperatura = (int)lroundf(t);
    l.tipo = tipoDe(cur["weather_code"].as<int>());
    l.dia = (cur["is_day"] | 1) != 0;
    portENTER_CRITICAL(&g_trava);
    l.versao = g_leitura.versao + 1;
    g_leitura = l;
    g_temLeitura = true;
    g_ultimaMs = millis();
    portEXIT_CRITICAL(&g_trava);
    Serial.printf("[clima] %d C, tipo %d, %s\n", l.temperatura, (int)l.tipo, l.dia ? "dia" : "noite");
    return true;
}

void tarefa(void*) {
    pedir();
    memoria::imprimir("clima");
    g_rodando = false;
    vTaskDelete(nullptr);
}

}  // namespace

void verificar() {
    if (g_rodando || wifi::estado() != wifi::Estado::Conectado) return;
    const uint32_t agora = millis();
    if (g_temLeitura && agora - g_ultimaMs < INTERVALO_MS) return;
    if (g_tentouMs && agora - g_tentouMs < NOVA_TENTATIVA_MS) return;
    g_tentouMs = agora;
    g_rodando = true;
    // Pilha de 12 KB (o handshake do mbedTLS usa ~7 KB); liberada no fim.
    if (xTaskCreatePinnedToCore(tarefa, "clima", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        g_rodando = false;
        Serial.println("[clima] nao consegui criar a tarefa");
    }
}

Leitura atual() {
    portENTER_CRITICAL(&g_trava);
    Leitura l = g_leitura;
    portEXIT_CRITICAL(&g_trava);
    if (wifi::estado() != wifi::Estado::Conectado) l.valida = false;  // sem Wi-Fi: "--°C"
    return l;
}

}  // namespace clima
