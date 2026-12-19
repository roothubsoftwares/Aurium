#include "arquivos.h"

#include <Arduino.h>
#include <SD.h>
#include "../hal/hal.h"

namespace arquivos {

namespace {

const char* const PASTAS[] = {
    "/system", "/system/lang", "/system/wallpapers",
    "/config", "/apps", "/usuarios", "/instalar", "/cache", "/logs",
};

}  // namespace

bool prepararEstrutura() {
    if (!hal::sdMontado()) return false;
    int criadas = 0;
    for (const char* p : PASTAS) {
        if (!SD.exists(p)) {
            if (SD.mkdir(p)) {
                criadas++;
            } else {
                Serial.printf("[sd] falha ao criar %s\n", p);
            }
        }
    }
    if (criadas) Serial.printf("[sd] %d pastas criadas\n", criadas);
    return true;
}

bool apagarRecursivo(const char* caminho) {
    File d = SD.open(caminho);
    if (!d) return false;
    if (!d.isDirectory()) {
        d.close();
        return SD.remove(caminho);
    }
    // Junta os nomes antes de apagar: apagar enquanto lê a pasta confunde a FAT.
    String filhos[16];
    bool ok = true;
    for (;;) {
        int n = 0;
        d.rewindDirectory();
        for (File f = d.openNextFile(); f && n < 16; f = d.openNextFile()) {
            filhos[n++] = String(caminho) + "/" + f.name();
            f.close();
        }
        if (n == 0) break;
        for (int i = 0; i < n; i++) ok &= apagarRecursivo(filhos[i].c_str());
        if (!ok) break;
    }
    d.close();
    return SD.rmdir(caminho) && ok;
}

void limparTmp() {
    if (!hal::sdMontado()) return;
    File usuarios = SD.open("/usuarios");
    if (!usuarios || !usuarios.isDirectory()) return;
    for (File u = usuarios.openNextFile(); u; u = usuarios.openNextFile()) {
        if (u.isDirectory()) {
            String tmp = String("/usuarios/") + u.name() + "/tmp";
            if (SD.exists(tmp)) {
                apagarRecursivo(tmp.c_str());
                SD.mkdir(tmp);
                Serial.printf("[sd] %s limpa\n", tmp.c_str());
            }
        }
        u.close();
    }
    usuarios.close();
}

}  // namespace arquivos
