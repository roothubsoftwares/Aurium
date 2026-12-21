#include "assinatura.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include <sodium.h>
#include "esp_task_wdt.h"
#include "mbedtls/sha256.h"
#include "../hal/hal.h"
#include "chaves_publicas.h"

namespace assinatura {

namespace {

constexpr size_t MAX_MANIFESTO = 480;
constexpr size_t TAM_SIG_HEX = 128;
constexpr size_t BLOCO = 4096;

int hexDigito(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool deHex(const char* s, size_t nHex, uint8_t* saida) {
    for (size_t i = 0; i < nHex / 2; i++) {
        const int a = hexDigito(s[2 * i]), b = hexDigito(s[2 * i + 1]);
        if (a < 0 || b < 0) return false;
        saida[i] = (uint8_t)(a << 4 | b);
    }
    return true;
}

constexpr size_t MAX_SIG = MAX_MANIFESTO + TAM_SIG_HEX + 7;

// Separa o .sig: manifesto (linha 1) e assinatura (linha 2). O manifesto fica em "linha".
Resultado separarSig(const char* buf, char* linha, size_t* nLinha, uint8_t* sig) {
    const char* quebra = strchr(buf, '\n');
    if (!quebra) return Resultado::FormatoInvalido;
    const size_t tam = quebra - buf;
    if (tam == 0 || tam > MAX_MANIFESTO) return Resultado::FormatoInvalido;
    const char* hex = quebra + 1;
    size_t nHex = 0;
    while (hex[nHex] && hex[nHex] != '\n' && hex[nHex] != '\r') nHex++;
    if (nHex != TAM_SIG_HEX || !deHex(hex, nHex, sig)) return Resultado::FormatoInvalido;
    memcpy(linha, buf, tam);
    linha[tam] = 0;
    *nLinha = tam;
    return Resultado::Ok;
}

}  // namespace

Resultado conferirManifesto(const char* arqSig, Manifesto* m) {
    if (!hal::sdMontado()) return Resultado::ErroLeitura;
    File f = SD.open(arqSig, FILE_READ);
    if (!f) return Resultado::SemAssinatura;
    char buf[MAX_SIG + 1];
    const size_t n = f.read((uint8_t*)buf, MAX_SIG);
    const bool sobrou = f.available() > 2;  // além de um "\n" ou "\r\n" final
    f.close();
    if (sobrou) return Resultado::FormatoInvalido;
    buf[n] = 0;
    return conferirTexto(buf, m);
}

Resultado conferirTexto(const char* buf, Manifesto* m) {
    static bool iniciado = false;
    if (!iniciado) iniciado = sodium_init() >= 0;
    if (!iniciado) return Resultado::ErroLeitura;

    char linha[MAX_MANIFESTO + 1];
    size_t nLinha = 0;
    uint8_t sig[64];
    const Resultado r = separarSig(buf, linha, &nLinha, sig);
    if (r != Resultado::Ok) return r;

    // A assinatura vem antes de qualquer leitura do conteúdo do manifesto.
    int chave = -1;
    for (int i = 0; i < N_CHAVES && chave < 0; i++) {
        if (crypto_sign_ed25519_verify_detached(sig, (const uint8_t*)linha, nLinha, CHAVES[i].bytes) == 0) chave = i;
    }
    if (chave < 0) return Resultado::AssinaturaInvalida;

    JsonDocument doc;
    if (deserializeJson(doc, linha, nLinha)) return Resultado::FormatoInvalido;
    const char* hash = doc["sha256"] | "";
    if ((doc["formato"] | 0) != 1 || strlen(hash) != 64 || !doc["tamanho"].is<uint32_t>()) {
        return Resultado::FormatoInvalido;
    }
    Manifesto local;
    Manifesto& out = m ? *m : local;
    memset(&out, 0, sizeof(out));
    strlcpy(out.tipo, doc["tipo"] | "", sizeof(out.tipo));
    strlcpy(out.nome, doc["nome"] | "", sizeof(out.nome));
    strlcpy(out.versao, doc["versao"] | "", sizeof(out.versao));
    out.tamanho = doc["tamanho"].as<uint32_t>();
    if (!deHex(hash, 64, out.sha256)) return Resultado::FormatoInvalido;
    out.chave = chave;
    out.chaveTeste = CHAVES[chave].teste;
    return Resultado::Ok;
}

Resultado conferir(const char* arquivo, const char* arqSig, Manifesto* m) {
    char caminhoSig[96];
    if (!arqSig) {
        snprintf(caminhoSig, sizeof(caminhoSig), "%s.sig", arquivo);
        arqSig = caminhoSig;
    }
    if (!hal::sdMontado()) return Resultado::ErroLeitura;
    if (!SD.exists(arquivo)) return Resultado::SemArquivo;

    Manifesto local;
    Manifesto& man = m ? *m : local;
    Resultado r = conferirManifesto(arqSig, &man);
    if (r != Resultado::Ok) return r;

    File f = SD.open(arquivo, FILE_READ);
    if (!f) return Resultado::SemArquivo;
    if (f.size() != man.tamanho) {
        f.close();
        return Resultado::TamanhoDiferente;
    }
    uint8_t* buf = (uint8_t*)malloc(BLOCO);
    if (!buf) {
        f.close();
        return Resultado::ErroLeitura;
    }
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    uint32_t lidos = 0;
    bool ok = true;
    while (lidos < man.tamanho) {
        const int n = f.read(buf, BLOCO);
        if (n <= 0) { ok = false; break; }
        mbedtls_sha256_update(&ctx, buf, n);
        lidos += n;
        if ((lidos & 0xFFFF) < BLOCO) esp_task_wdt_reset();  // ~1 vez a cada 64 KB
    }
    uint8_t hash[32];
    mbedtls_sha256_finish(&ctx, hash);
    mbedtls_sha256_free(&ctx);
    free(buf);
    f.close();
    if (!ok || lidos != man.tamanho) return Resultado::ErroLeitura;
    uint8_t d = 0;
    for (int i = 0; i < 32; i++) d |= hash[i] ^ man.sha256[i];
    return d == 0 ? Resultado::Ok : Resultado::HashDiferente;
}

const char* texto(Resultado r) {
    switch (r) {
        case Resultado::Ok: return "ok";
        case Resultado::SemArquivo: return "arquivo nao existe";
        case Resultado::SemAssinatura: return "sem assinatura";
        case Resultado::FormatoInvalido: return "assinatura em formato invalido";
        case Resultado::AssinaturaInvalida: return "ASSINATURA INVALIDA";
        case Resultado::TamanhoDiferente: return "tamanho diferente do assinado";
        case Resultado::HashDiferente: return "CONTEUDO ALTERADO (hash diferente)";
        case Resultado::ErroLeitura: return "erro de leitura";
    }
    return "?";
}

}  // namespace assinatura
