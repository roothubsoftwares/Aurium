#include "recuperacao.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include "../hal/hal.h"
#include "arquivos.h"
#include "config.h"
#include "contas.h"
#include "drives.h"
#include "idioma.h"
#include "ota.h"
#include "pacotes.h"
#include "wifi.h"

namespace recuperacao {

namespace {

const char* L(const char* pt, const char* en, const char* es) {
    return idioma::atual() == idioma::Lingua::Pt ? pt : idioma::atual() == idioma::Lingua::Es ? es : en;
}

// Direto no disco dito, sem a rota por caminho de drives::de(): "/usuarios" existe nos dois.
void apagar(fs::FS& fs, const char* caminho) {
    if (!drives::existeEm(fs, caminho)) return;
    if (!drives::apagarPasta(fs, caminho)) Serial.printf("[recuperacao] ficou algo em %s\n", caminho);
}

void apagarDoCartao(Passo p, float de, float ate) {
    static const char* const PASTAS[] = {"/usuarios", "/apps", "/config", "/cache", "/logs", "/instalar", "/system", "/tmp"};
    constexpr int N = sizeof(PASTAS) / sizeof(PASTAS[0]);
    for (int i = 0; i < N; i++) {
        apagar(SD, PASTAS[i]);
        p(de + (ate - de) * (i + 1) / N, nullptr);
    }
}

// Uma pasta com pelo menos uma subpasta? A primeira vai para 'nome'; devolve quantas há.
int subpastas(fs::FS& fs, const char* pasta, char* nome, unsigned tam) {
    if (!drives::existeEm(fs, pasta)) return 0;
    File d = fs.open(pasta);
    int n = 0;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        const char* c = strrchr(f.name(), '/');
        c = c ? c + 1 : f.name();
        if (f.isDirectory() && c[0] != '.') {
            if (!n++ && nome) strlcpy(nome, c, tam);
        }
        f.close();
    }
    d.close();
    return n;
}

struct Baixa { Passo p; float de, ate; };
void aoBaixar(void* ctx, pacotes::Etapa, size_t lido, size_t total) {
    const Baixa& b = *(const Baixa*)ctx;
    if (total) b.p(b.de + (b.ate - b.de) * lido / total, nullptr);
}

}  // namespace

bool restaurarSistema(Passo p) {
    p(0.05f, L("Conferindo o sistema", "Checking the system", "Comprobando el sistema"));
    if (!ota::imagemIntegra()) return false;
    p(0.35f, L("Voltando as configurações", "Resetting the settings", "Restableciendo los ajustes"));
    config::Aparelho novo;
    const config::Aparelho& a = config::aparelho();
    novo.idioma = a.idioma;
    novo.horaAutomatica = a.horaAutomatica;
    strlcpy(novo.fuso, a.fuso, sizeof(novo.fuso));
    strlcpy(novo.nome, a.nome, sizeof(novo.nome));
    config::aparelho() = novo;
    config::salvar();
    for (int i = 0; i < contas::quantidade(); i++) {
        const char* id = contas::conta(i).id;
        config::Conta c;
        c.idioma = config::lerConta(id).idioma;
        char caminho[64];
        for (const char* s : {"config", "tmp", "sessao"}) {
            snprintf(caminho, sizeof(caminho), "/usuarios/%s/%s", id, s);
            apagar(drives::c(), caminho);
        }
        contas::criarPastas(id);
        config::gravarConta(id, c);
    }
    p(0.6f, L("Limpando", "Cleaning up", "Limpiando"));
    manterArquivos();
    if (wifi::estado() == wifi::Estado::Conectado) {
        p(0.7f, L("Baixando os pacotes", "Downloading packages", "Descargando los paquetes"));
        const int n = pacotes::quantidade();
        for (int i = 0; i < n; i++) {
            if (!pacotes::cabe(pacotes::item(i))) continue;  // sem o cartão, só o que vem no firmware
            Baixa b{p, 0.7f + 0.3f * i / n, 0.7f + 0.3f * (i + 1) / n};
            if (!pacotes::instalar(pacotes::item(i), aoBaixar, &b))  // o que já estava instalado continua
                Serial.printf("[recuperacao] %s nao baixou\n", pacotes::item(i).nome);
        }
    }
    p(1, nullptr);
    Serial.println("[recuperacao] sistema restaurado; contas e arquivos ficaram");
    return true;
}

void apagarTudo(Passo p) {
    Serial.println("[recuperacao] apagando tudo");
    p(0.05f, L("Apagando contas e redes", "Erasing accounts and networks", "Borrando cuentas y redes"));
    wifi::desligar();
    Preferences n;
    for (const char* ns : {"contas", "wifi", "remote", "boot", "bt", "nimble_bond"}) { n.begin(ns, false); n.clear(); n.end(); }
    p(0.15f, L("Apagando os arquivos", "Erasing the files", "Borrando los archivos"));
    if (hal::sdMontado()) apagarDoCartao(p, 0.15f, 0.8f);
    drives::formatarC();
    p(1, nullptr);
    Serial.println("[recuperacao] pronto: o proximo boot abre a instalacao");
}

bool dadosAnteriores(char* nome, unsigned tam) {
    nome[0] = 0;
    char noSd[32] = "", noC[32] = "";
    const int sd = hal::sdMontado() ? subpastas(SD, "/usuarios", noSd, sizeof(noSd)) : 0;
    const int c = subpastas(drives::c(), "/usuarios", noC, sizeof(noC));
    if (sd <= 1 && c <= 1 && (!sd || !c || !strcmp(noSd, noC))) strlcpy(nome, sd ? noSd : noC, tam);
    return sd || c || (hal::sdMontado() && subpastas(SD, "/apps", nullptr, 0)) ||
           subpastas(drives::c(), "/apps", nullptr, 0);
}

void manterArquivos() {
    if (!hal::sdMontado()) return;
    for (const char* d : {"/cache", "/system", "/tmp"}) apagar(SD, d);
    arquivos::prepararEstrutura();
}

void apagarArquivos(Passo p) {
    p(0.1f, L("Apagando os arquivos", "Erasing the files", "Borrando los archivos"));
    if (hal::sdMontado()) apagarDoCartao(p, 0.1f, 0.8f);
    for (const char* d : {"/usuarios", "/apps", "/config"}) apagar(drives::c(), d);
    arquivos::prepararEstrutura();
    p(1, nullptr);
}

}  // namespace recuperacao
