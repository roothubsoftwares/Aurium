#include "notificacoes.h"

#include <stdlib.h>
#include <string.h>
#include "../ui/barra.h"
#include "relogio.h"

namespace notificacoes {

namespace {
Nota* g_l[MAX];  // 0 = a mais nova; cada uma é alocada quando chega
int g_n = 0;
uint32_t g_mudancas = 0;

// Corta no fim de um caractere UTF-8, nunca no meio.
void copiar(char* out, const char* in, size_t tam) {
    size_t n = strlen(in);
    if (n >= tam) {
        n = tam - 4;
        while (n && ((uint8_t)in[n] & 0xC0) == 0x80) n--;
        memcpy(out, in, n);
        strcpy(out + n, "…");
        return;
    }
    memcpy(out, in, n + 1);
}
}  // namespace

void adicionar(uint32_t id, const char* app, const char* titulo, const char* texto) {
    if (id) removerId(id);
    Nota* n = g_n == MAX ? g_l[--g_n] : (Nota*)malloc(sizeof(Nota));
    if (!n) return;
    n->id = id;
    n->quando = relogio::acertado() ? time(nullptr) : 0;
    copiar(n->app, app, sizeof(n->app));
    copiar(n->titulo, titulo, sizeof(n->titulo));
    copiar(n->texto, texto, sizeof(n->texto));
    memmove(g_l + 1, g_l, g_n * sizeof(g_l[0]));
    g_l[0] = n;
    g_n++;
    g_mudancas++;
    barra::definirNotificacao(true);
}

void apagar(int i) {
    if (i < 0 || i >= g_n) return;
    memset(g_l[i], 0, sizeof(Nota));
    free(g_l[i]);
    g_n--;
    memmove(g_l + i, g_l + i + 1, (g_n - i) * sizeof(g_l[0]));
    g_mudancas++;
    if (!g_n) barra::definirNotificacao(false);
}

void removerId(uint32_t id) {
    for (int i = 0; i < g_n; i++)
        if (g_l[i]->id == id) { apagar(i); return; }
}

void limpar() { while (g_n) apagar(g_n - 1); }
void lidas() { barra::definirNotificacao(false); }

int quantidade() { return g_n; }
const Nota& nota(int i) { return *g_l[i]; }
uint32_t mudancas() { return g_mudancas; }

}  // namespace notificacoes
