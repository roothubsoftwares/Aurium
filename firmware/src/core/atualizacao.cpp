#include "atualizacao.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include "cliente_tls.h"
#include "../ui/barra.h"
#include "memoria.h"
#include "m5remote.h"
#include "raiz_isrg.h"
#include "rede.h"
#include "wifi.h"

namespace atualizacao {

namespace {

// PROVISÓRIO: enquanto não existe o índice assinado do aurium.roothub.com.br (12.1), a
// versão mais nova vem de pacotes/versao.json do repositório. Com o repositório privado o
// pedido falha (404) e nada aparece.
constexpr const char* HOST = "raw.githubusercontent.com";
constexpr const char* CAMINHO = "/roothubsoftwares/Aurium/main/pacotes/versao.json";
constexpr uint32_t ESPERA_WIFI_MS = 120000;
constexpr size_t MAX_CORPO = 1024;

volatile bool g_disponivel = false, g_conferida = false;
char g_versao[16] = "";

// "1.2.3" > "1.2.0"? Partes que faltam valem 0.
int comparar(const char* a, const char* b) {
    for (int i = 0; i < 3; i++) {
        const long x = strtol(a, (char**)&a, 10), y = strtol(b, (char**)&b, 10);
        if (x != y) return x < y ? -1 : 1;
        if (*a == '.') a++;
        if (*b == '.') b++;
    }
    return 0;
}

volatile bool g_procurando = false;

bool procurar() {
    if (!m5remote::liberarMemoria()) {  // TLS custa ~45 KB (seção 6)
        Serial.println("[update] sem RAM para o TLS; fica para o proximo boot");
        return false;
    }
    ClienteTls cli;
    cli.setCACert(RAIZ_ISRG_X1);
    cli.setTimeout(10);
    if (!cli.connect(HOST, 443, 10000)) { Serial.println("[update] sem conexao"); return false; }
    if (!rede::conferirDestino(cli, "update")) return false;
    cli.printf("GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: AuriumOS/" AURIUM_VERSAO "\r\nConnection: close\r\n\r\n",
               CAMINHO, HOST);
    char linha[256];
    bool ok = rede::lerLinha(cli, linha, sizeof(linha)) && strstr(linha, " 200");
    if (!ok) Serial.printf("[update] resposta: %.40s\n", linha);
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
    if (deserializeJson(doc, corpo)) { Serial.println("[update] versao.json invalido"); return false; }
    const char* v = doc["versao"] | "";
    if (!*v || strlen(v) >= sizeof(g_versao)) return false;
    for (const char* p = v; *p; p++)
        if (!isdigit((unsigned char)*p) && *p != '.') return false;
    g_conferida = true;
    if (comparar(v, AURIUM_VERSAO) > 0) {
        strlcpy(g_versao, v, sizeof(g_versao));
        g_disponivel = true;
        barra::definirAtualizacao(true);
        Serial.printf("[update] versao nova: %s (esta e a %s)\n", v, AURIUM_VERSAO);
    } else {
        Serial.printf("[update] sistema em dia (%s)\n", AURIUM_VERSAO);
    }
    return true;
}

void tarefa(void*) {
    const uint32_t t0 = millis();
    while (wifi::estado() != wifi::Estado::Conectado && millis() - t0 < ESPERA_WIFI_MS) delay(250);
    if (wifi::estado() == wifi::Estado::Conectado) {
        procurar();
        memoria::imprimir("update");
    } else {
        Serial.println("[update] sem Wi-Fi; nao procurou");
    }
    g_procurando = false;
    vTaskDelete(nullptr);
}

}  // namespace

void iniciar() {
    // Pilha de 12 KB: o handshake do mbedTLS usa ~7 KB dela.
    g_procurando = true;
    if (xTaskCreatePinnedToCore(tarefa, "update", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        g_procurando = false;
        Serial.println("[update] nao consegui criar a tarefa");
    }
}

bool procurando() { return g_procurando; }
bool disponivel() { return g_disponivel; }
bool conferida() { return g_conferida; }
const char* versaoNova() { return g_versao; }

}  // namespace atualizacao
