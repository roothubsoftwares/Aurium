#include "ota.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <Update.h>
#include <string.h>

#include "assinatura.h"
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include "esp_task_wdt.h"
#include "mbedtls/sha256.h"

namespace ota {

namespace {
// NVS "ota": pend = versão em teste (1) ou confirmada (0); tent = boots sem confirmar;
// v_app0 / v_app1 = a versão do Aurium em cada parte (gravada quando ela roda).
constexpr const char* NS = "ota";
constexpr uint8_t MAX_TENTATIVAS = 3;
bool g_emTeste = false;
// A imagem inteira da outra parte é conferida uma vez por boot (~1 s; uma gravação
// interrompida deixa o começo certo e o resto estragado).
int8_t g_outraValida = -1;

const esp_partition_t* outra() { return esp_ota_get_next_update_partition(nullptr); }

void chaveVersao(const esp_partition_t* p, char* out, size_t tam) { snprintf(out, tam, "v_%s", p ? p->label : "?"); }
}  // namespace

const char* parteAtual() {
    const esp_partition_t* p = esp_ota_get_running_partition();
    return p ? p->label : "?";
}

void aoIniciar() {
    Preferences n;
    n.begin(NS, false);
    char k[16];
    chaveVersao(esp_ota_get_running_partition(), k, sizeof(k));
    if (n.getString(k, "") != AURIUM_VERSAO) n.putString(k, AURIUM_VERSAO);
    // Só conta se a versão em teste é esta parte (uma gravação pelo cabo USB volta para a app0).
    g_emTeste = n.getUChar("pend", 0) == 1 && n.getString("parte", "") == parteAtual();
    if (n.getUChar("pend", 0) == 1 && !g_emTeste) {
        Serial.println("[ota] a versao em teste era outra parte: cancelado");
        n.putUChar("pend", 0);
        n.putUChar("tent", 0);
    }
    if (g_emTeste) {
        const uint8_t t = n.getUChar("tent", 0) + 1;
        n.putUChar("tent", t);
        Serial.printf("[ota] versao %s em teste em %s: boot %u de %u\n", AURIUM_VERSAO, parteAtual(), t, MAX_TENTATIVAS);
        if (t > MAX_TENTATIVAS) {
            const esp_partition_t* ant = outra();
            esp_app_desc_t d;
            if (ant && esp_ota_get_partition_description(ant, &d) == ESP_OK && esp_ota_set_boot_partition(ant) == ESP_OK) {
                n.putUChar("pend", 0);
                n.putUChar("tent", 0);
                n.end();
                Serial.printf("[ota] a versao nova nao subiu: voltando para %s\n", ant->label);
                Serial.flush();
                delay(100);
                esp_restart();
            }
            Serial.println("[ota] sem versao anterior valida: fica nesta");
            n.putUChar("pend", 0);
            g_emTeste = false;
        }
    }
    n.end();
}

void confirmar() {
    if (!g_emTeste) return;
    Preferences n;
    n.begin(NS, false);
    n.putUChar("pend", 0);
    n.putUChar("tent", 0);
    n.end();
    g_emTeste = false;
    Serial.printf("[ota] versao %s confirmada em %s\n", AURIUM_VERSAO, parteAtual());
}

bool emTeste() { return g_emTeste; }

const char* texto(Resultado r) {
    switch (r) {
        case Resultado::Ok: return "ok";
        case Resultado::SemArquivo: return "arquivo ou assinatura nao encontrados";
        case Resultado::AssinaturaInvalida: return "assinatura invalida";
        case Resultado::TipoErrado: return "o pacote nao e do sistema";
        case Resultado::Grande: return "maior que a parte da flash";
        case Resultado::ErroGravacao: return "erro ao gravar na flash";
        case Resultado::ErroLeitura: return "erro ao ler ou hash diferente";
    }
    return "?";
}

// --- A gravação, aos pedaços ----------------------------------------------------------------
namespace {
struct Fluxo {
    mbedtls_sha256_context sha;
    assinatura::Manifesto m;
    const esp_partition_t* destino;
    uint32_t feito;
    uint32_t t0;
};
Fluxo* g_fluxo = nullptr;
}  // namespace

void fluxoCancelar() {
    if (!g_fluxo) return;
    Update.abort();
    mbedtls_sha256_free(&g_fluxo->sha);
    delete g_fluxo;
    g_fluxo = nullptr;
}

Resultado fluxoComecar(const assinatura::Manifesto& m) {
    fluxoCancelar();
    if (strcmp(m.tipo, "sistema")) return Resultado::TipoErrado;
    const esp_partition_t* destino = outra();
    if (!destino || !m.tamanho || m.tamanho > destino->size) return Resultado::Grande;
    Serial.printf("[ota] gravando %s %s (%u bytes, chave %s) em %s\n", m.nome, m.versao, (unsigned)m.tamanho,
                  m.chaveTeste ? "de TESTE" : "oficial", destino->label);
    g_outraValida = -1;
    // A gravação apaga a versão que estava nesta parte (a "anterior"): o registro dela sai
    // já, para "Voltar para a versão anterior" não oferecer uma imagem pela metade.
    {
        Preferences n;
        n.begin(NS, false);
        char k[16];
        chaveVersao(destino, k, sizeof(k));
        n.remove(k);
        n.end();
    }
    if (!Update.begin(m.tamanho, U_FLASH)) return Resultado::ErroGravacao;
    g_fluxo = new Fluxo{{}, m, destino, 0, millis()};
    mbedtls_sha256_init(&g_fluxo->sha);
    mbedtls_sha256_starts(&g_fluxo->sha, 0);
    return Resultado::Ok;
}

bool fluxoEscrever(const uint8_t* p, size_t n) {
    if (!g_fluxo || n > g_fluxo->m.tamanho - g_fluxo->feito) return false;
    mbedtls_sha256_update(&g_fluxo->sha, p, n);
    if (Update.write((uint8_t*)p, n) != n) return false;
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
    const esp_partition_t* destino = g_fluxo->destino;
    const uint32_t t0 = g_fluxo->t0;
    mbedtls_sha256_free(&g_fluxo->sha);
    delete g_fluxo;
    g_fluxo = nullptr;
    if (!Update.end(true)) {
        Serial.printf("[ota] fim da gravacao falhou: %s\n", Update.errorString());
        return Resultado::ErroGravacao;
    }
    Preferences n;
    n.begin(NS, false);
    n.putUChar("pend", 1);
    n.putUChar("tent", 0);
    n.putString("parte", destino->label);
    n.end();
    Serial.printf("[ota] gravado e conferido em %lu ms; proximo boot em %s (em teste)\n", millis() - t0, destino->label);
    return Resultado::Ok;
}

Resultado instalar(const char* arquivo, Progresso prog) {
    char sig[128];
    snprintf(sig, sizeof(sig), "%s.sig", arquivo);
    if (!SD.exists(arquivo) || !SD.exists(sig)) return Resultado::SemArquivo;
    assinatura::Manifesto m;
    const assinatura::Resultado ra = assinatura::conferirManifesto(sig, &m);
    if (ra != assinatura::Resultado::Ok) {
        Serial.printf("[ota] manifesto: %s\n", assinatura::texto(ra));
        return Resultado::AssinaturaInvalida;
    }
    if (strcmp(m.tipo, "sistema")) return Resultado::TipoErrado;
    File f = SD.open(arquivo, FILE_READ);
    if (!f) return Resultado::ErroLeitura;
    if (f.size() != m.tamanho) { f.close(); return Resultado::ErroLeitura; }
    const Resultado rc = fluxoComecar(m);
    if (rc != Resultado::Ok) { f.close(); return rc; }
    // Uma passada só: o SHA-256 é calculado sobre os mesmos bytes que vão para a flash, e
    // a parte nova só vira a de boot se ele bater com o assinado. Trocar o arquivo no meio
    // do caminho não adianta.
    constexpr size_t BLOCO = 4096;
    uint8_t* buf = (uint8_t*)malloc(BLOCO);
    bool ok = buf != nullptr;
    uint32_t feito = 0;
    while (ok && feito < m.tamanho) {
        const size_t q = m.tamanho - feito < BLOCO ? m.tamanho - feito : BLOCO;
        if (f.read(buf, q) != (int)q || !fluxoEscrever(buf, q)) { ok = false; break; }
        feito += q;
        esp_task_wdt_reset();
        if (prog && (feito & 0xFFFF) < BLOCO) prog(1, feito, m.tamanho);
    }
    free(buf);
    f.close();
    if (!ok) {
        fluxoCancelar();
        Serial.println("[ota] erro de leitura ou gravacao");
        return Resultado::ErroGravacao;
    }
    return fluxoTerminar();
}

bool imagemIntegra() {
    const esp_partition_t* p = esp_ota_get_running_partition();
    const esp_partition_pos_t pos = {p->address, p->size};
    esp_image_metadata_t meta;
    esp_task_wdt_reset();
    return esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) == ESP_OK;
}

bool versaoAnterior(char* out, size_t tam) {
    out[0] = 0;
    const esp_partition_t* p = outra();
    esp_app_desc_t d;
    if (!p || esp_ota_get_partition_description(p, &d) != ESP_OK) return false;
    if (g_outraValida < 0) {
        const esp_partition_pos_t pos = {p->address, p->size};
        esp_image_metadata_t meta;
        const uint32_t t0 = millis();
        esp_task_wdt_reset();
        g_outraValida = esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) == ESP_OK;
        Serial.printf("[ota] imagem de %s: %s (%lu ms)\n", p->label, g_outraValida ? "valida" : "estragada", millis() - t0);
    }
    if (!g_outraValida) return false;
    Preferences n;
    n.begin(NS, true);
    char k[16];
    chaveVersao(p, k, sizeof(k));
    const String v = n.getString(k, "");
    n.end();
    if (!v.length()) return false;  // nunca rodou ali, ou a gravação não terminou
    strlcpy(out, v.c_str(), tam);
    return true;
}

bool voltarAnterior() {
    char v[16];
    if (!versaoAnterior(v, sizeof(v))) return false;
    const esp_partition_t* p = outra();
    if (esp_ota_set_boot_partition(p) != ESP_OK) return false;
    Preferences n;
    n.begin(NS, false);
    n.putUChar("pend", 0);  // a anterior já rodou e foi confirmada antes
    n.putUChar("tent", 0);
    n.end();
    Serial.printf("[ota] proximo boot na versao anterior (%s, %s)\n", v, p->label);
    return true;
}

void reiniciar() {
    SD.end();
    Serial.flush();
    delay(200);
    esp_restart();
}

}  // namespace ota
