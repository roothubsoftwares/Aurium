#include "tarefas.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include "../hal/hal.h"
#include "arquivos.h"
#include "drives.h"

namespace tarefas {

namespace {

void caminhoIndice(const char* conta, char* out, size_t tam) {
    snprintf(out, tam, "/usuarios/%s/tmp/tarefas.json", conta);
}

bool temEstado(const char* conta, const char* app) {
    char c[96];
    snprintf(c, sizeof(c), "/usuarios/%s/tmp/%s/state.json", conta, app);
    return drives::existe(c);
}

// Lê o índice como está no SD (sem conferir o estado de cada um).
int ler(const char* conta, Tarefa* out, int max) {
    char c[64];
    caminhoIndice(conta, c, sizeof(c));
    if (!drives::existe(c)) return 0;
    File f = drives::c().open(c, FILE_READ);
    if (!f) return 0;
    JsonDocument doc;
    bool ok = !deserializeJson(doc, f);
    f.close();
    if (!ok) return 0;
    int n = 0;
    for (JsonObjectConst t : doc.as<JsonArrayConst>()) {
        if (n >= max) break;
        const char* id = t["id"] | "";
        if (!*id) continue;
        strlcpy(out[n].id, id, sizeof(out[n].id));
        strlcpy(out[n].resumo, t["resumo"] | "", sizeof(out[n].resumo));
        n++;
    }
    return n;
}

void gravar(const char* conta, const Tarefa* lista, int n) {
    char c[64];
    caminhoIndice(conta, c, sizeof(c));
    JsonDocument doc;
    JsonArray a = doc.to<JsonArray>();
    for (int i = 0; i < n; i++) {
        JsonObject t = a.add<JsonObject>();
        t["id"] = lista[i].id;
        t["resumo"] = lista[i].resumo;
    }
    char pasta[64];
    snprintf(pasta, sizeof(pasta), "/usuarios/%s/tmp", conta);
    arquivos::criarPastas(pasta);
    char novo[72];
    snprintf(novo, sizeof(novo), "%s.novo", c);
    File f = drives::c().open(novo, FILE_WRITE);
    if (!f) return;
    serializeJson(doc, f);
    f.close();
    if (!arquivos::trocar(drives::c(), novo, c, measureJson(doc))) Serial.println("[tarefas] nao gravou a lista");
}

}  // namespace

void registrar(const char* conta, const char* app, const char* resumo) {
    if (!drives::cMontado()) return;
    Tarefa lista[MAX];
    int n = ler(conta, lista, MAX);
    Tarefa nova;
    strlcpy(nova.id, app, sizeof(nova.id));
    strlcpy(nova.resumo, resumo ? resumo : "", sizeof(nova.resumo));
    Tarefa saida[MAX];
    int m = 0;
    saida[m++] = nova;
    for (int i = 0; i < n && m < MAX; i++)
        if (strcmp(lista[i].id, app)) saida[m++] = lista[i];
    gravar(conta, saida, m);
}

void remover(const char* conta, const char* app) {
    if (!drives::cMontado()) return;
    Tarefa lista[MAX];
    int n = ler(conta, lista, MAX), m = 0;
    for (int i = 0; i < n; i++)
        if (strcmp(lista[i].id, app)) lista[m++] = lista[i];
    if (m != n) gravar(conta, lista, m);
}

int listar(const char* conta, Tarefa* out, int max) {
    if (!drives::cMontado()) return 0;
    Tarefa lista[MAX];
    int n = ler(conta, lista, MAX), m = 0;
    for (int i = 0; i < n && m < max; i++)
        if (temEstado(conta, lista[i].id)) out[m++] = lista[i];
    return m;
}

}  // namespace tarefas
