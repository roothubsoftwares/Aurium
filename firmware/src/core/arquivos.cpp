#include "arquivos.h"

#include <Arduino.h>
#include <SD.h>
#include "../hal/hal.h"
#include "drives.h"

namespace arquivos {

namespace {

const char* const PASTAS[] = {
    "/system", "/system/lang", "/system/wallpapers",
    "/config", "/apps", "/usuarios", "/instalar", "/cache", "/logs",
};

}  // namespace

bool prepararEstrutura() {
    int criadas = 0;
    for (const char* p : PASTAS) {
        if (!drives::montado(p)) continue;
        if (!drives::existe(p)) {
            if (criarPastas(p)) {
                criadas++;
            } else {
                Serial.printf("[arquivos] falha ao criar %s\n", p);
            }
        }
    }
    if (criadas) Serial.printf("[arquivos] %d pastas criadas\n", criadas);
    return hal::sdMontado();
}

bool trocar(fs::FS& fs, const char* novo, const char* destino, size_t bytes) {
    File f = fs.open(novo, FILE_READ);
    const bool inteiro = f && f.size() == bytes;
    if (f) f.close();
    if (!inteiro) { fs.remove(novo); return false; }
    // No LittleFS o rename troca os dois de uma vez, e uma queda de energia deixa o antigo ou o
    // novo, nunca nenhum. A FAT não substitui: precisa apagar antes.
    if (&fs == &SD && SD.exists(destino)) SD.remove(destino);
    if (fs.rename(novo, destino)) return true;
    fs.remove(novo);
    return false;
}

bool apagarRecursivo(const char* caminho) {
    if (!drives::montado(caminho)) return false;
    fs::FS& fs = drives::de(caminho);
    File d = fs.open(caminho);
    if (!d) return false;
    if (!d.isDirectory()) {
        d.close();
        return fs.remove(caminho);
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
    return fs.rmdir(caminho) && ok;
}

bool criarPastas(const char* caminho) {
    if (!caminho || caminho[0] != '/' || !drives::montado(caminho)) return false;
    fs::FS& fs = drives::de(caminho);
    char p[160];
    strlcpy(p, caminho, sizeof(p));
    for (char* b = p + 1; *b; b++) {
        if (*b != '/') continue;
        *b = 0;
        if (!drives::existeEm(fs, p)) fs.mkdir(p);  // no disco do destino: /system fica no cartão e /system/lang, no C:
        *b = '/';
    }
    return drives::existeEm(fs, p) || fs.mkdir(p);
}

void limparTmp() {
    // As tmp/ das contas ficam no C: (core/drives.h).
    if (!drives::cMontado()) return;
    fs::FS& fs = drives::c();
    File usuarios = fs.open("/usuarios");
    if (!usuarios || !usuarios.isDirectory()) return;
    for (File u = usuarios.openNextFile(); u; u = usuarios.openNextFile()) {
        if (u.isDirectory()) {
            String tmp = String("/usuarios/") + u.name() + "/tmp";
            if (drives::existe(tmp)) {
                apagarRecursivo(tmp.c_str());
                Serial.printf("[arquivos] %s limpa\n", tmp.c_str());
            }
        }
        u.close();
    }
    usuarios.close();
}

namespace {
// Apaga os arquivos da pasta (sem entrar nas de dentro) que são sobras de algo interrompido.
int sobras(fs::FS& fs, const char* pasta) {
    File d = fs.open(pasta);
    if (!d || !d.isDirectory()) return 0;
    String apagar[8];
    int n = 0;
    for (File f = d.openNextFile(); f && n < 8; f = d.openNextFile()) {
        String nome = f.name();
        nome = nome.substring(nome.lastIndexOf('/') + 1);
        if (!f.isDirectory() && (nome.startsWith(".tela") || nome.endsWith(".part")))
            apagar[n++] = String(pasta) + (strcmp(pasta, "/") ? "/" : "") + nome;
        f.close();
    }
    d.close();
    for (int i = 0; i < n; i++) fs.remove(apagar[i]);
    return n;
}
}  // namespace

void limparSobras() {
    int n = drives::cMontado() ? sobras(drives::c(), "/") : 0;
    if (hal::sdMontado())
        for (const char* p : {"/tmp", "/cache", "/cache/loja"})
            if (SD.exists(p)) n += sobras(SD, p);
    if (n) Serial.printf("[arquivos] %d sobra(s) apagada(s)\n", n);
}

}  // namespace arquivos
