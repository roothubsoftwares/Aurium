#include "ota.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <string.h>

#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "arquivos.h"
#include "assinatura.h"
#include "idioma.h"
#include "esp_image_format.h"
#include "esp_ota_ops.h"
#include "esp_task_wdt.h"
#include "mbedtls/sha256.h"
#include "ota_comum.h"

// O Arduino confirmaria a imagem nova sozinho antes do setup(). Quem confirma é o aoIniciar():
// se ela travar antes dele, o bootloader abre a recuperação no boot seguinte.
extern "C" bool verifyRollbackLater() { return true; }

namespace ota {

using namespace ota_comum;

namespace {
constexpr uint8_t MAX_TENTATIVAS = 3, MAX_QUEDAS = 3;
constexpr uint32_t CALMA_MS = 20000;       // sem teclas antes de começar a reserva
constexpr uint32_t RAM_MIN = 60 * 1024;    // livre, para a cópia não atrapalhar um app
bool g_emTeste = false;
bool g_quedas = false;                     // há travamentos contados
uint32_t g_confirmou = 0;                  // millis() do login; 0 = a reserva já foi resolvida
volatile bool g_copiando = false, g_parar = false;
bool g_temReserva = false;

bool tamanhoDaImagem(uint32_t& tam) {
    const esp_partition_t* p = esp_ota_get_running_partition();
    const esp_partition_pos_t pos = {p->address, p->size};
    esp_image_metadata_t meta;
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) != ESP_OK) return false;
    tam = meta.image_len;
    return tam > 32;
}

void apagarCopia(const char* bin) {
    if (SD.exists(bin)) SD.remove(bin);
    if (SD.exists(nomeMac(bin))) SD.remove(nomeMac(bin));
}

// O .mac sai primeiro e chega por último: uma queda no meio deixa uma cópia que ninguém usa.
bool renomear(const char* de, const char* para) {
    apagarCopia(para);
    return SD.rename(de, para) && SD.rename(nomeMac(de), nomeMac(para));
}

bool copiar() {
    const esp_partition_t* p = esp_ota_get_running_partition();
    uint32_t tam = 0;
    if (!tamanhoDaImagem(tam)) return false;
    Copia nova = {}, c;
    uint8_t h[32];
    if (esp_partition_read(p, tam - 32, h, 32) != ESP_OK) return false;
    hex(h, nova.fim);
    if (lerMac(RESERVA, c) && !strcmp(c.fim, nova.fim)) return true;  // já é a que está rodando
    if (lerMac(ANTERIOR, c) && !strcmp(c.fim, nova.fim)) {            // voltou de versão: só trocam de lugar
        const char* TROCA = "/sistema/troca.bin";
        const bool havia = SD.exists(RESERVA);
        if (havia && !renomear(RESERVA, TROCA)) return false;
        return renomear(ANTERIOR, RESERVA) && (!havia || renomear(TROCA, ANTERIOR));
    }
    const char* PARTE = "/sistema/copia.part";
    arquivos::criarPastas(PASTA);
    if (SD.exists(PARTE)) SD.remove(PARTE);
    if (SD.totalBytes() - SD.usedBytes() < tam + 1024 * 1024) { Serial.println("[ota] reserva: sem espaco no cartao"); return false; }
    File f = SD.open(PARTE, FILE_WRITE);
    constexpr size_t BLOCO = 4096;
    uint8_t* b = (uint8_t*)malloc(BLOCO);
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    bool ok = f && b;
    const uint32_t t0 = millis();
    for (uint32_t i = 0; ok && i < tam; i += BLOCO) {
        const size_t n = min((uint32_t)BLOCO, tam - i);
        ok = !g_parar && esp_partition_read(p, i, b, n) == ESP_OK && f.write(b, n) == n;
        mbedtls_sha256_update(&sha, b, n);
        vTaskDelay(1);  // as telas e o cartão continuam atendendo
    }
    mbedtls_sha256_finish(&sha, h);
    mbedtls_sha256_free(&sha);
    free(b);
    if (f) f.close();
    if (!ok) {
        if (!g_parar && SD.exists(PARTE)) SD.remove(PARTE);
        return false;
    }
    strlcpy(nova.versao, AURIUM_VERSAO, sizeof(nova.versao));
    nova.tamanho = tam;
    hex(h, nova.sha);
    if (lerMac(RESERVA, c)) renomear(RESERVA, ANTERIOR);
    apagarCopia(RESERVA);
    ok = SD.rename(PARTE, RESERVA) && gravarMac(RESERVA, nova);
    Serial.printf("[ota] reserva da %s no cartao: %s (%lu KB em %lu ms)\n", AURIUM_VERSAO, ok ? "ok" : "FALHOU",
                  (unsigned long)(tam / 1024), millis() - t0);
    return ok;
}

void pedir(const char* arquivo, uint8_t motivo) {
    Preferences n;
    n.begin(NS, false);
    n.putString("pedido", arquivo ? arquivo : "");
    n.putUChar("motivo", motivo);
    n.putUChar("tent", 0);
    n.putUChar("quedas", 0);
    n.end();
}

bool bootNaRecuperacao() {
    const esp_partition_t* r = parteRecuperacao();
    return r && esp_ota_set_boot_partition(r) == ESP_OK;
}
}  // namespace

const char* parteAtual() {
    const esp_partition_t* p = esp_ota_get_running_partition();
    return p ? p->label : "?";
}

void aoIniciar() {
    esp_ota_mark_app_valid_cancel_rollback();  // chegou ao setup(): daqui em diante quem conta somos nós
    const int m = esp_reset_reason();
    const bool caiu = m == ESP_RST_PANIC || m == ESP_RST_INT_WDT || m == ESP_RST_TASK_WDT;
    Preferences n;
    n.begin(NS, false);
    if (n.getString("versao", "") != AURIUM_VERSAO) {
        n.putString("versao", AURIUM_VERSAO);
        n.putUChar("quedas", 0);
    }
    uint8_t quedas = n.getUChar("quedas", 0), tent = 0;
    if (caiu) n.putUChar("quedas", ++quedas);
    g_quedas = quedas > 0;
    g_emTeste = n.getUChar("pend", 0) == 1;
    if (g_emTeste) {
        n.putUChar("tent", tent = n.getUChar("tent", 0) + 1);
        Serial.printf("[ota] versao %s em teste: boot %u de %u\n", AURIUM_VERSAO, tent, MAX_TENTATIVAS);
    }
    n.end();
    if (quedas >= MAX_QUEDAS || tent > MAX_TENTATIVAS) abrirRecuperacao(g_emTeste ? NAO_SUBIU : TRAVOU);
}

void confirmar() {
    {   // a recuperação fala o idioma da última conta
        Preferences n;
        n.begin(NS, false);
        const uint8_t i = idioma::atual() == idioma::Lingua::Pt ? 0 : idioma::atual() == idioma::Lingua::Es ? 2 : 1;
        if (n.getUChar("idioma", 255) != i) n.putUChar("idioma", i);
        n.end();
    }
    if (g_emTeste || g_quedas) {
        Preferences n;
        n.begin(NS, false);
        n.putUChar("pend", 0);
        n.putUChar("tent", 0);
        n.putUChar("quedas", 0);
        n.end();
        if (g_emTeste) Serial.printf("[ota] versao %s confirmada\n", AURIUM_VERSAO);
        g_emTeste = g_quedas = false;
        if (hal::sdMontado())
            for (const char* a : {NOVO, "/sistema/novo.bin.sig"})
                if (SD.exists(a)) SD.remove(a);
    }
    if (!g_temReserva) g_confirmou = millis() | 1;
}

void tick() {
    if (!g_confirmou || g_copiando || millis() - g_confirmou < CALMA_MS) return;
    if (millis() - teclado::ultimaAtividade() < CALMA_MS || !hal::sdMontado() || ESP.getFreeHeap() < RAM_MIN) return;
    g_confirmou = 0;
    g_copiando = true;
    g_parar = false;
    const auto corpo = [](void*) {
        g_temReserva = copiar();
        if (g_parar) g_confirmou = millis() | 1;  // interrompida: tenta de novo mais tarde
        g_copiando = false;
        vTaskDelete(nullptr);
    };
    if (xTaskCreatePinnedToCore(corpo, "reserva", 8192, nullptr, 1, nullptr, 0) != pdPASS) g_copiando = false;
}

void pararCopia() {
    g_parar = true;
    for (int i = 0; g_copiando && i < 400; i++) { esp_task_wdt_reset(); delay(10); }
}

bool copiando() { return g_copiando; }
bool emTeste() { return g_emTeste; }
bool temReserva() { return g_temReserva && hal::sdMontado(); }

const char* texto(Resultado r) {
    switch (r) {
        case Resultado::Ok: return "ok";
        case Resultado::SemArquivo: return "arquivo ou assinatura nao encontrados";
        case Resultado::AssinaturaInvalida: return "assinatura invalida";
        case Resultado::TipoErrado: return "o pacote nao e do sistema";
        case Resultado::Grande: return "maior que a parte da flash";
        case Resultado::ErroGravacao: return "erro ao gravar";
        case Resultado::ErroLeitura: return "erro ao ler ou hash diferente";
        case Resultado::SemCartao: return "sem o cartao SD";
    }
    return "?";
}

// --- Do PC para o cartão, aos pedaços -------------------------------------------------------
namespace {
struct Fluxo {
    mbedtls_sha256_context sha;
    assinatura::Manifesto m;
    File f;
    uint32_t feito = 0;
};
Fluxo* g_fluxo = nullptr;

void soltarFluxo() {
    if (!g_fluxo) return;
    if (g_fluxo->f) g_fluxo->f.close();
    mbedtls_sha256_free(&g_fluxo->sha);
    delete g_fluxo;
    g_fluxo = nullptr;
}

Resultado serve(const assinatura::Manifesto& m) {
    if (strcmp(m.tipo, "sistema")) return Resultado::TipoErrado;
    const esp_partition_t* p = parteSistema();
    return !p || !m.tamanho || m.tamanho > p->size ? Resultado::Grande : Resultado::Ok;
}
}  // namespace

void fluxoCancelar() {
    if (!g_fluxo) return;
    soltarFluxo();
    for (const char* a : {NOVO, "/sistema/novo.bin.sig"})
        if (hal::sdMontado() && SD.exists(a)) SD.remove(a);
}

Resultado fluxoComecar(const assinatura::Manifesto& m, const char* sig) {
    fluxoCancelar();
    if (!hal::sdMontado()) return Resultado::SemCartao;
    const Resultado r = serve(m);
    if (r != Resultado::Ok) return r;
    pararCopia();
    arquivos::criarPastas(PASTA);
    File s = SD.open("/sistema/novo.bin.sig", FILE_WRITE);
    const bool ok = s && s.print(sig) == strlen(sig);
    if (s) s.close();
    if (!ok) return Resultado::ErroGravacao;
    g_fluxo = new Fluxo;
    g_fluxo->m = m;
    mbedtls_sha256_init(&g_fluxo->sha);
    mbedtls_sha256_starts(&g_fluxo->sha, 0);
    g_fluxo->f = SD.open(NOVO, FILE_WRITE);
    if (!g_fluxo->f) { fluxoCancelar(); return Resultado::ErroGravacao; }
    return Resultado::Ok;
}

bool fluxoEscrever(const uint8_t* p, size_t n) {
    if (!g_fluxo || n > g_fluxo->m.tamanho - g_fluxo->feito) return false;
    mbedtls_sha256_update(&g_fluxo->sha, p, n);
    if (g_fluxo->f.write(p, n) != n) return false;
    g_fluxo->feito += n;
    return true;
}

Resultado fluxoTerminar() {
    if (!g_fluxo) return Resultado::ErroGravacao;
    uint8_t hash[32];
    mbedtls_sha256_finish(&g_fluxo->sha, hash);
    if (g_fluxo->feito != g_fluxo->m.tamanho || memcmp(hash, g_fluxo->m.sha256, 32)) {
        fluxoCancelar();
        Serial.println("[ota] hash diferente do assinado: nada muda");
        return Resultado::ErroLeitura;
    }
    soltarFluxo();
    pedir(NOVO, PEDIDO);
    return bootNaRecuperacao() ? Resultado::Ok : Resultado::ErroGravacao;
}

Resultado instalar(const char* arquivo, Progresso) {
    if (!hal::sdMontado()) return Resultado::SemCartao;
    char sig[128];
    snprintf(sig, sizeof(sig), "%s.sig", arquivo);
    if (!SD.exists(arquivo) || !SD.exists(sig)) return Resultado::SemArquivo;
    pararCopia();
    assinatura::Manifesto m;
    const assinatura::Resultado ra = assinatura::conferir(arquivo, sig, &m);
    if (ra != assinatura::Resultado::Ok) {
        Serial.printf("[ota] %s: %s\n", arquivo, assinatura::texto(ra));
        return ra == assinatura::Resultado::ErroLeitura || ra == assinatura::Resultado::HashDiferente ||
                       ra == assinatura::Resultado::TamanhoDiferente ? Resultado::ErroLeitura : Resultado::AssinaturaInvalida;
    }
    const Resultado r = serve(m);
    if (r != Resultado::Ok) return r;
    pedir(arquivo, PEDIDO);
    return bootNaRecuperacao() ? Resultado::Ok : Resultado::ErroGravacao;
}

bool imagemIntegra() {
    uint32_t tam;
    esp_task_wdt_reset();
    return tamanhoDaImagem(tam);
}

bool versaoAnterior(char* out, size_t tam) {
    out[0] = 0;
    Copia c;
    if (!hal::sdMontado() || g_copiando || !lerMac(ANTERIOR, c)) return false;
    strlcpy(out, c.versao, tam);
    return true;
}

bool voltarAnterior() {
    char v[16];
    if (!versaoAnterior(v, sizeof(v))) return false;
    pedir(ANTERIOR, PEDIDO);
    return bootNaRecuperacao();
}

void reiniciar() {
    pararCopia();
    SD.end();
    Serial.flush();
    delay(200);
    esp_restart();
}

void abrirRecuperacao(uint8_t motivo) {
    pedir(nullptr, motivo);
    if (!bootNaRecuperacao()) {
        Serial.println("[ota] sem o programa de recuperacao: segue neste sistema");
        return;
    }
    Serial.printf("[ota] abrindo a recuperacao (motivo %u)\n", motivo);
    Serial.flush();
    delay(100);
    esp_restart();
}

}  // namespace ota
