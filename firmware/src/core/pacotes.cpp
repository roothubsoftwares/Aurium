#include "pacotes.h"

#include <Arduino.h>
#include <SD.h>
#include "arquivos.h"
#include "drives.h"
#include "cliente_tls.h"
#include "rede.h"
#include <mbedtls/sha256.h>
#include "../hal/hal.h"
#include "memoria.h"
#include "raiz_isrg.h"
#include "esp_task_wdt.h"
#include "../app/lua_app.h"
#include "../hal/teclado.h"
#include "atualizacao.h"
#include "config.h"
#include "idioma.h"
#include "m5remote.h"
#include "ota.h"
#include "wifi.h"

namespace pacotes {

namespace {

const Item ITENS[] = {
    {"Français", "raw.githubusercontent.com", "/roothubsoftwares/Aurium/main/pacotes/lang/fr.json",
     "955b8635b4ea91a57fc744736501a487c6a47d51387f7fd6a8db7f98ead16fdc", "/system/lang/fr.json", 64 * 1024},
    // Os papéis de parede que não ficam no firmware (CLAUDE.md 13.1), no cartão.
    {"Aurium Mountain 1", "raw.githubusercontent.com", "/roothubsoftwares/Aurium/main/pacotes/wallpapers/noite.raw",
     "78bbc475c40507272a0a02c261002ecb00cd3cabf386b9b893fc3c4423ee3ae0", "/system/wallpapers/noite.raw", 64800},
    {"Aurium Mountain 2", "raw.githubusercontent.com", "/roothubsoftwares/Aurium/main/pacotes/wallpapers/dia.raw",
     "c59130bd5bb3072f3a8548e8f8f159eb3d49c3b40749db44a9daa7ef0fe02c18", "/system/wallpapers/dia.raw", 64800},
    {"Aurium Mountain 3", "raw.githubusercontent.com", "/roothubsoftwares/Aurium/main/pacotes/wallpapers/dourado.raw",
     "686f173d5bf698a5ddafb36febd208e29b03a7a5df101a3bd21cbddef878ed48", "/system/wallpapers/dourado.raw", 64800},
    {"Aurium Mountain 4", "raw.githubusercontent.com", "/roothubsoftwares/Aurium/main/pacotes/wallpapers/nevoa.raw",
     "1275cc76186f90d0e01c53f51b1eb3072c6a3d91aeb3ed8d16a0c4ab444b36f5", "/system/wallpapers/nevoa.raw", 64800},
    {"Aurium Mountain 5", "raw.githubusercontent.com", "/roothubsoftwares/Aurium/main/pacotes/wallpapers/aurora.raw",
     "d7c9c27c810ba747a21c7ac10dc49f3d6a20b9e253d6096e9cb0b71f44eb44d0", "/system/wallpapers/aurora.raw", 64800},
};
constexpr int N = sizeof(ITENS) / sizeof(ITENS[0]);

// Em segundo plano (tick): uma tarefa por vez, que para se a pessoa apertar uma tecla.
constexpr uint32_t CALMA_MS = 20000;   // sem teclas antes de começar
constexpr uint32_t DE_NOVO_MS = 60000; // depois de uma falha
constexpr int MAX_FALHAS = 2;          // de cada item, por boot: um com problema não segura os outros
volatile bool g_baixando = false, g_parar = false, g_idiomaNovo = false;
volatile uint8_t g_falhas[N] = {};
int g_semRam = 0;                      // vezes sem RAM para o TLS
volatile uint32_t g_ultimaFalha = 0;   // millis(); 0 = nenhuma
uint32_t g_teclaNoInicio = 0;
bool g_completo = false;

bool interrompido() { return g_parar || teclado::ultimaAtividade() != g_teclaNoInicio; }

}  // namespace

int quantidade() { return N; }
const Item& item(int i) { return ITENS[i]; }
// Tudo o que é baixado pede o cartão, também os idiomas (que ficam no C:): sem ele, só o básico.
bool cabe(const Item& it) { return hal::sdMontado() && drives::montado(it.destino); }

// Um arquivo vazio ao lado do lugar dele, no próprio cartão: noite.raw.apagado.
bool apagado(const Item& it) {
    char m[64];
    snprintf(m, sizeof(m), "%s.apagado", it.destino);
    return drives::existe(m);
}

void marcarApagado(const char* destino, bool sim) {
    bool nosso = false;
    for (const Item& it : ITENS) nosso |= !strcmp(it.destino, destino);
    if (!nosso || !drives::montado(destino)) return;
    char m[64];
    snprintf(m, sizeof(m), "%s.apagado", destino);
    if (sim) { File f = drives::de(m).open(m, FILE_WRITE); if (f) f.close(); }
    else if (drives::existe(m)) drives::de(m).remove(m);
}

bool instalar(const Item& it, void (*aviso)(void*, Etapa, size_t, size_t), void* ctx, bool (*parar)()) {
    // O destino decide o drive (core/drives.h): os idiomas ficam no C:. O arquivo baixa ao lado
    // dele, como .part, e só troca de nome depois de conferido.
    if (!drives::montado(it.destino)) return false;
    fs::FS& fs = drives::de(it.destino);
    aviso(ctx, Etapa::Conectando, 0, 0);
    ClienteTls cli;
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
    {
        String pasta = it.destino;
        arquivos::criarPastas(pasta.substring(0, pasta.lastIndexOf('/')).c_str());
    }
    char parte[96];
    snprintf(parte, sizeof(parte), "%s.part", it.destino);
    File f = fs.open(parte, FILE_WRITE);
    if (!f) { cli.stop(); return false; }
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    uint8_t buf[512];
    size_t lido = 0;
    bool estourou = false, gravou = true;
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
        if (f.write(buf, n) != (size_t)n) { gravou = false; break; }  // o disco encheu
        if (parar && parar()) break;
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
    const bool completo = gravou && !estourou && lido > 0 && (total == 0 || lido == total);
    if (!completo || strcmp(hex, it.sha256)) {
        Serial.printf("[pacotes] %s: %s (%u bytes)\n", it.nome, completo ? "hash diferente, recusado" : "incompleto",
                      (unsigned)lido);
        fs.remove(parte);
        return false;
    }
    aviso(ctx, Etapa::Instalando, lido, total);
    if (drives::existe(it.destino)) fs.remove(it.destino);
    const bool ok = fs.rename(parte, it.destino);
    Serial.printf("[pacotes] %s: %s (%u bytes, sha256 ok)\n", it.nome, ok ? "instalado" : "ERRO ao gravar",
                  (unsigned)lido);
    return ok;
}

void tick() {
    if (g_idiomaNovo) {  // na tarefa principal, que é quem usa os textos
        g_idiomaNovo = false;
        idioma::carregarInstalados();
    }
    if (g_completo || g_baixando || g_semRam >= 3 || !config::idConta()[0]) return;
    const uint32_t agora = millis();
    if (agora - teclado::ultimaAtividade() < CALMA_MS || (g_ultimaFalha && agora - g_ultimaFalha < DE_NOVO_MS)) return;
    if (!hal::sdMontado() || wifi::estado() != wifi::Estado::Conectado || atualizacao::procurando() ||
        ota::copiando() || lua_app::aberto()[0]) return;
    static int k;
    k = -1;
    for (int i = 0; i < N; i++)  // o que falhou menos vai primeiro
        if (g_falhas[i] < MAX_FALHAS && !drives::existe(ITENS[i].destino) && !apagado(ITENS[i]) && (k < 0 || g_falhas[i] < g_falhas[k])) k = i;
    if (k < 0) { g_completo = true; return; }
    if (!m5remote::liberarMemoria()) { g_semRam++; g_ultimaFalha = agora; return; }
    g_teclaNoInicio = teclado::ultimaAtividade();
    g_parar = false;
    g_baixando = true;
    const auto corpo = [](void*) {
        const bool ok = instalar(ITENS[k], [](void*, Etapa, size_t, size_t) {}, nullptr, interrompido);
        if (!ok && !interrompido()) { g_falhas[k] = g_falhas[k] + 1; g_ultimaFalha = millis(); }
        if (ok && !strncmp(ITENS[k].destino, "/system/lang/", 13)) g_idiomaNovo = true;
        g_baixando = false;
        vTaskDelete(nullptr);
    };
    // Pilha de 12 KB: o handshake do mbedTLS usa ~7 KB dela.
    if (xTaskCreatePinnedToCore(corpo, "pacotes", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        g_semRam++;
        g_ultimaFalha = agora;
        g_baixando = false;
    }
}

void pararDownload() {
    g_parar = true;
    for (int i = 0; g_baixando && i < 1200; i++) { esp_task_wdt_reset(); delay(10); }
}

}  // namespace pacotes
