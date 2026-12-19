#include "pacotes.h"

#include <Arduino.h>
#include <SD.h>
#include <WiFiClientSecure.h>
#include "rede.h"
#include <mbedtls/sha256.h>
#include "../hal/hal.h"
#include "memoria.h"
#include "raiz_isrg.h"

namespace pacotes {

namespace {

const Item ITENS[] = {
    {"Français", "raw.githubusercontent.com", "/roothubsoftwares/Aurium/main/pacotes/lang/fr.json",
     "955b8635b4ea91a57fc744736501a487c6a47d51387f7fd6a8db7f98ead16fdc", "/system/lang/fr.json", 64 * 1024},
};
constexpr int N = sizeof(ITENS) / sizeof(ITENS[0]);

void criarPastas(const char* arquivo) {  // "/system/lang/fr.json" -> /system e /system/lang
    char p[64];
    strlcpy(p, arquivo, sizeof(p));
    for (char* s = p + 1; *s; s++) {
        if (*s != '/') continue;
        *s = 0;
        if (!SD.exists(p)) SD.mkdir(p);
        *s = '/';
    }
}

}  // namespace

int quantidade() { return N; }
const Item& item(int i) { return ITENS[i]; }

bool instalar(const Item& it, void (*aviso)(void*, Etapa, size_t, size_t), void* ctx) {
    if (!hal::sdMontado()) return false;
    aviso(ctx, Etapa::Conectando, 0, 0);
    WiFiClientSecure cli;
    cli.setCACert(RAIZ_ISRG_X1);
    cli.setTimeout(10);
    if (!cli.connect(it.host, 443, 10000)) {
        Serial.printf("[pacotes] %s: sem conexao com %s\n", it.nome, it.host);
        return false;
    }
    if (!rede::conferirDestino(cli, it.nome)) return false;  // DNS apontando para a rede local
    memoria::imprimir("tls");
    cli.printf("GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: AuriumOS/" AURIUM_VERSAO "\r\nConnection: close\r\n\r\n",
               it.caminho, it.host);
    // Cabeçalho: a primeira linha diz o código; Content-Length dá o total.
    // Linhas e quantidade de linhas limitadas: o servidor não enche a RAM.
    char linha[256];
    bool cabecalhoOk = rede::lerLinha(cli, linha, sizeof(linha));
    const bool ok200 = cabecalhoOk && !strncmp(linha, "HTTP/1.", 7) && strstr(linha, " 200") != nullptr;
    size_t total = 0;
    for (int k = 0; cabecalhoOk; k++) {
        if (k >= 48 || !rede::lerLinha(cli, linha, sizeof(linha))) { cabecalhoOk = false; break; }
        if (!linha[0]) break;
        if (!strncasecmp(linha, "Content-Length:", 15)) total = strtoul(linha + 15, nullptr, 10);
    }
    if (!cabecalhoOk || !ok200 || total > it.maximo) {
        Serial.printf("[pacotes] %s: resposta recusada (%s, %u bytes)\n", it.nome, ok200 ? "200" : "erro",
                      (unsigned)total);
        cli.stop();
        return false;
    }
    if (!SD.exists("/cache")) SD.mkdir("/cache");
    const char* parte = "/cache/pacote.part";
    File f = SD.open(parte, FILE_WRITE);
    if (!f) { cli.stop(); return false; }
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    uint8_t buf[512];
    size_t lido = 0;
    bool estourou = false;
    uint32_t ultimo = millis();
    aviso(ctx, Etapa::Baixando, 0, total);
    while (cli.connected() || cli.available()) {
        const int n = cli.read(buf, sizeof(buf));
        if (n <= 0) {
            if (millis() - ultimo > 10000) break;  // parado há 10 s
            delay(5);
            continue;
        }
        ultimo = millis();
        lido += n;
        if (lido > it.maximo) { estourou = true; break; }
        mbedtls_sha256_update(&sha, buf, n);
        f.write(buf, n);
        aviso(ctx, Etapa::Baixando, lido, total);
    }
    cli.stop();
    f.close();
    uint8_t dig[32];
    mbedtls_sha256_finish(&sha, dig);
    mbedtls_sha256_free(&sha);
    aviso(ctx, Etapa::Conferindo, lido, total);
    char hex[65];
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", dig[i]);
    const bool completo = !estourou && lido > 0 && (total == 0 || lido == total);
    if (!completo || strcmp(hex, it.sha256)) {
        Serial.printf("[pacotes] %s: %s (%u bytes)\n", it.nome, completo ? "hash diferente, recusado" : "incompleto",
                      (unsigned)lido);
        SD.remove(parte);
        return false;
    }
    aviso(ctx, Etapa::Instalando, lido, total);
    criarPastas(it.destino);
    if (SD.exists(it.destino)) SD.remove(it.destino);
    const bool ok = SD.rename(parte, it.destino);
    Serial.printf("[pacotes] %s: %s (%u bytes, sha256 ok)\n", it.nome, ok ? "instalado" : "ERRO ao gravar",
                  (unsigned)lido);
    return ok;
}

}  // namespace pacotes
