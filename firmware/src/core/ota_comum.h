#pragma once
// O que o sistema (core/ota.cpp) e o programa de recuperação (recuperacao/) combinam: os
// arquivos do cartão, as chaves da NVS e o .mac da reserva. Os dois compilam este arquivo:
// mudar um nome aqui exige gravar os dois.

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_random.h>
#include <mbedtls/md.h>

namespace ota_comum {

constexpr const char* PASTA = "/sistema";
constexpr const char* RESERVA = "/sistema/reserva.bin";
constexpr const char* ANTERIOR = "/sistema/anterior.bin";
constexpr const char* NOVO = "/sistema/novo.bin";
constexpr const char* INSTALAR = "/instalar/aurium.bin";

// NVS "ota": pend = a versão está em teste; tent = boots dela sem confirmar; quedas = travamentos
// sem chegar a uma conta; pedido = o arquivo que a recuperação deve gravar; motivo = por que ela
// abriu; seg = o segredo do .mac; versao = a que rodou por último.
constexpr const char* NS = "ota";
enum Motivo : uint8_t { BOOTLOADER = 0, PEDIDO = 1, NAO_SUBIU = 2, TRAVOU = 3, A_PESSOA = 4 };

inline const esp_partition_t* parteRecuperacao() {
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
}
inline const esp_partition_t* parteSistema() {
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
}

inline bool segredo(uint8_t* s) {
    Preferences n;
    if (!n.begin(NS, false)) return false;
    bool ok = n.getBytes("seg", s, 32) == 32;
    if (!ok) {
        esp_fill_random(s, 32);
        ok = n.putBytes("seg", s, 32) == 32;
    }
    n.end();
    return ok;
}

// A primeira linha do .mac: "aurium1 <versao> <tamanho> <sha256> <fim>". 'fim' são os últimos 32
// bytes da imagem (o hash que a Espressif põe nela), para saber de que sistema ela é sem ler tudo.
struct Copia {
    char versao[16];
    uint32_t tamanho;
    char sha[65];
    char fim[65];
};

inline void hex(const uint8_t* b, char* out) {
    for (int i = 0; i < 32; i++) sprintf(out + 2 * i, "%02x", b[i]);
}

inline bool hmac(const char* linha, char* out) {
    uint8_t s[32], h[32];
    if (!segredo(s)) return false;
    const bool ok = mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), s, 32, (const uint8_t*)linha,
                                    strlen(linha), h) == 0;
    if (ok) hex(h, out);
    return ok;
}

inline String nomeMac(const char* bin) { return String(bin) + ".mac"; }

inline bool gravarMac(const char* bin, const Copia& c) {
    char linha[180], mac[65];
    snprintf(linha, sizeof(linha), "aurium1 %s %lu %s %s", c.versao, (unsigned long)c.tamanho, c.sha, c.fim);
    if (!hmac(linha, mac)) return false;
    File f = SD.open(nomeMac(bin), FILE_WRITE);
    if (!f) return false;
    const bool ok = f.printf("%s\n%s\n", linha, mac) == strlen(linha) + 66;
    f.close();
    return ok;
}

// Só o .mac e o tamanho do arquivo; o conteúdo é conferido por quem grava.
inline bool lerMac(const char* bin, Copia& c) {
    if (!SD.exists(bin) || !SD.exists(nomeMac(bin))) return false;
    File f = SD.open(nomeMac(bin), FILE_READ);
    if (!f) return false;
    char b[260];
    const size_t n = f.read((uint8_t*)b, sizeof(b) - 1);
    f.close();
    if (n >= sizeof(b)) return false;
    b[n] = 0;
    char* q = strchr(b, '\n');
    if (!q || strlen(q + 1) < 64) return false;
    *q = 0;
    char mac[65];
    if (!hmac(b, mac)) return false;
    uint8_t d = 0;
    for (int i = 0; i < 64; i++) d |= mac[i] ^ q[1 + i];
    if (d) return false;
    unsigned long tam = 0;
    if (sscanf(b, "aurium1 %15s %lu %64s %64s", c.versao, &tam, c.sha, c.fim) != 4) return false;
    c.tamanho = tam;
    f = SD.open(bin, FILE_READ);
    const bool ok = f && f.size() == tam;
    if (f) f.close();
    return ok;
}

}  // namespace ota_comum
