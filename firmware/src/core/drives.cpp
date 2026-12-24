#include "drives.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>
#include "esp_task_wdt.h"
#include <sys/stat.h>
#include "../hal/hal.h"
#include "arquivos.h"

namespace drives {

namespace {

bool g_c = false;

// /usuarios/<conta>/<sub>...: config, tmp e sessao ficam no C:.
bool subDeContaNoC(const char* resto) {
    const char* barra = strchr(resto, '/');
    if (!barra) return false;  // a pasta da conta em si: existe nos dois
    const char* sub = barra + 1;
    static const char* const SUBS[] = {"config", "tmp", "sessao"};
    for (const char* s : SUBS) {
        const size_t n = strlen(s);
        if (!strncmp(sub, s, n) && (sub[n] == 0 || sub[n] == '/')) return true;
    }
    return false;
}

bool comeca(const char* c, const char* prefixo) {
    const size_t n = strlen(prefixo);
    return !strncmp(c, prefixo, n) && (c[n] == 0 || c[n] == '/');
}

bool copiarEntre(fs::FS& fo, const char* origem, fs::FS& fd, const char* destino) {
    File o = fo.open(origem, FILE_READ);
    if (!o || o.isDirectory()) {
        if (o) o.close();
        return false;
    }
    char parte[128];
    snprintf(parte, sizeof(parte), "%s.part", destino);
    File d = fd.open(parte, FILE_WRITE);
    if (!d) {
        o.close();
        return false;
    }
    uint8_t buf[512];
    const size_t total = o.size();
    size_t feito = 0;
    while (feito < total) {  // read() devolve 0 tanto no fim quanto num erro: quem diz o fim é o tamanho
        const size_t n = o.read(buf, sizeof(buf));
        if (!n || d.write(buf, n) != n) break;
        feito += n;
    }
    o.close();
    d.close();
    if (feito != total) {
        fd.remove(parte);
        return false;
    }
    return arquivos::trocar(fd, parte, destino, total);
}

// Copia uma pasta do cartão para o C:, só os arquivos que ainda não existem no C:.
int migrarPasta(const String& pasta) {
    File d = SD.open(pasta);
    if (!d || !d.isDirectory()) return 0;
    int n = 0;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        const String c = pasta + "/" + f.name();
        const bool dir = f.isDirectory();
        f.close();
        if (dir) {
            n += migrarPasta(c);
        } else if (!existe(c)) {
            arquivos::criarPastas(pasta.c_str());
            if (copiarEntre(SD, c.c_str(), LittleFS, c.c_str())) {
                n++;
            } else {
                Serial.printf("[drives] nao copiou %s\n", c.c_str());
            }
        }
    }
    d.close();
    return n;
}

}  // namespace

bool iniciar() {
    // Rótulo "spiffs" de particoes.csv: 2,6 MB em 0x550000.
    g_c = LittleFS.begin(false, "/littlefs", 10, "spiffs");
    if (!g_c) {
        Serial.println("[drives] C: sem formato: formatando (primeira vez)");
        g_c = LittleFS.begin(true, "/littlefs", 10, "spiffs");
    }
    if (g_c) {
        Serial.printf("[drives] C: montado: %u KB usados de %u KB\n", (unsigned)(LittleFS.usedBytes() / 1024),
                      (unsigned)(LittleFS.totalBytes() / 1024));
    } else {
        Serial.println("[drives] ERRO: C: nao montou");
    }
    return g_c;
}

bool remontarC() {
    LittleFS.end();
    g_c = false;
    for (int i = 0; i < 3 && !g_c; i++) {
        if (i) delay(100);
        g_c = LittleFS.begin(false, "/littlefs", 10, "spiffs");
    }
    return g_c;
}

bool cMontado() { return g_c; }
fs::FS& c() { return LittleFS; }

bool noC(const char* caminho) {
    if (!caminho) return false;
    if (comeca(caminho, "/config") || comeca(caminho, "/system/lang")) return true;
    if (!strncmp(caminho, "/usuarios/", 10)) return subDeContaNoC(caminho + 10);
    return false;
}

fs::FS& de(const char* caminho) {
    if (noC(caminho)) return LittleFS;
    return SD;
}

bool montado(const char* caminho) { return noC(caminho) ? g_c : hal::sdMontado(); }

bool existe(const char* caminho) {
    if (!caminho || !montado(caminho)) return false;
    if (!noC(caminho)) return SD.exists(caminho);
    char real[160];
    snprintf(real, sizeof(real), "/littlefs%s", caminho);
    struct stat st;
    return stat(real, &st) == 0;
}

bool existeEm(fs::FS& fs, const char* caminho) {
    if (&fs == &SD) return hal::sdMontado() && SD.exists(caminho);
    if (!g_c) return false;
    char real[160];
    snprintf(real, sizeof(real), "/littlefs%s", caminho);
    struct stat st;
    return stat(real, &st) == 0;
}

bool copiarPasta(fs::FS& fo, const char* origem, fs::FS& fd, const char* destino) {
    File d = fo.open(origem);
    if (!d) return false;
    if (!d.isDirectory()) { d.close(); return copiarEntre(fo, origem, fd, destino); }
    fd.mkdir(destino);
    bool ok = true;
    for (File f = d.openNextFile(); f && ok; f = d.openNextFile()) {
        const char* n = f.name();
        const char* b = strrchr(n, '/');
        String o = String(origem) + "/" + (b ? b + 1 : n);
        String t = String(destino) + "/" + (b ? b + 1 : n);
        f.close();
        esp_task_wdt_reset();
        ok = copiarPasta(fo, o.c_str(), fd, t.c_str());
    }
    d.close();
    return ok;
}

bool apagarPasta(fs::FS& fs, const char* caminho) {
    esp_task_wdt_reset();  // uma pasta grande passa dos 5 s do vigia
    File d = fs.open(caminho);
    if (!d) return false;
    if (!d.isDirectory()) { d.close(); return fs.remove(caminho); }
    bool ok = true;
    for (;;) {  // junta os nomes antes de apagar: apagar enquanto lê a pasta confunde a FAT
        String filhos[16];
        int n = 0;
        for (File f = d.openNextFile(); f && n < 16; f = d.openNextFile()) {
            const char* nm = f.name();
            const char* b = strrchr(nm, '/');
            filhos[n++] = String(caminho) + "/" + (b ? b + 1 : nm);
            f.close();
        }
        d.close();
        if (!n) break;
        for (int i = 0; i < n; i++) ok &= apagarPasta(fs, filhos[i].c_str());
        if (!ok) return false;
        d = fs.open(caminho);
        if (!d) return false;
    }
    return fs.rmdir(caminho) && ok;
}

bool copiar(const char* origem, const char* destino) {
    if (!montado(origem) || !montado(destino)) return false;
    return copiarEntre(de(origem), origem, de(destino), destino);
}

bool mover(const char* origem, const char* destino) {
    if (!montado(origem) || !montado(destino)) return false;
    fs::FS& fo = de(origem);
    fs::FS& fd = de(destino);
    if (&fo == &fd) {
        if (existe(destino)) fd.remove(destino);
        return fd.rename(origem, destino);
    }
    if (!copiarEntre(fo, origem, fd, destino)) return false;
    fo.remove(origem);
    return true;
}

void migrarDoCartao() {
    if (!g_c || !hal::sdMontado()) return;
    static const char* const MARCA = "/config/.migrado";
    if (existe(MARCA)) return;
    const uint32_t t0 = millis();
    int n = 0;
    if (SD.exists("/config")) n += migrarPasta("/config");
    if (SD.exists("/system/lang")) n += migrarPasta("/system/lang");
    File u = SD.open("/usuarios");
    if (u && u.isDirectory()) {
        for (File conta = u.openNextFile(); conta; conta = u.openNextFile()) {
            if (conta.isDirectory()) {
                const String base = String("/usuarios/") + conta.name();
                n += migrarPasta(base + "/config");
                n += migrarPasta(base + "/sessao");
            }
            conta.close();
        }
    }
    if (u) u.close();
    arquivos::criarPastas("/config");
    File m = LittleFS.open(MARCA, FILE_WRITE);
    if (m) {
        m.print("1");
        m.close();
    }
    Serial.printf("[drives] %d arquivo(s) copiados do cartao para o C: (%lu ms)\n", n, millis() - t0);
}

bool formatarC() {
    if (!g_c) return false;
    // Apagar a parte inteira leva mais que os 5 s do vigia, e não há como avisá-lo no meio.
    const bool vigiado = esp_task_wdt_delete(nullptr) == ESP_OK;
    const uint32_t t0 = millis();
    const bool ok = LittleFS.format();
    if (vigiado) esp_task_wdt_add(nullptr);
    Serial.printf("[drives] C: formatado: %s (%lu ms)\n", ok ? "ok" : "FALHOU", millis() - t0);
    return ok;
}

uint64_t cTotal() { return g_c ? LittleFS.totalBytes() : 0; }
uint64_t cUsado() { return g_c ? LittleFS.usedBytes() : 0; }

}  // namespace drives
