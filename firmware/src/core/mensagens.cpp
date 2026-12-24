#include "mensagens.h"

#include <Arduino.h>
#include "bluetooth.h"
#include "notificacoes.h"
#include "relogio.h"

namespace mensagens {

namespace {

constexpr uint32_t REPETIDA_MS = 60000;

Conversa g_c[MAX_CONVERSAS];  // a mais recente primeiro
Msg g_m[MAX_MSGS];            // a mais antiga primeiro
int g_n = 0, g_nm = 0;
uint16_t g_chave = 0, g_aviso = 0, g_abrir = 0, g_rascunhoDe = 0;
uint32_t g_mudancas = 0, g_ultimaEm = 0;
char g_rascunho[MAX_RESPOSTA + 1] = "";

void tirarMsg(int i) {
    memset(g_m[i].texto, 0, strlen(g_m[i].texto));
    free(g_m[i].texto);
    memmove(g_m + i, g_m + i + 1, (--g_nm - i) * sizeof(Msg));
}

void porMsg(uint16_t chave, bool minha, const char* texto) {
    if (g_nm == MAX_MSGS) tirarMsg(0);
    char* t = strdup(texto);
    if (!t) return;
    g_m[g_nm++] = {chave, minha, t};
}

// O WhatsApp põe a contagem no nome: "Família (3 mensagens)" é a mesma conversa de "Família".
void semContagem(const char* in, char* out, size_t tam) {
    strlcpy(out, in, tam);
    char* p = strrchr(out, '(');
    if (!p || p == out || p[-1] != ' ' || !isdigit((uint8_t)p[1]) || out[strlen(out) - 1] != ')') return;
    const char* q = p + 1;
    while (isdigit((uint8_t)*q)) q++;
    if (*q == ' ' && isalpha((uint8_t)q[1])) p[-1] = 0;
}

void paraOComeco(int i) {
    const Conversa c = g_c[i];
    for (; i > 0; i--) g_c[i] = g_c[i - 1];
    g_c[0] = c;
}

}  // namespace

int quantidade() { return g_n; }
const Conversa& conversa(int i) { return g_c[i]; }
uint32_t mudancas() { return g_mudancas; }

int indice(uint16_t chave) {
    for (int i = 0; chave && i < g_n; i++)
        if (g_c[i].chave == chave) return i;
    return -1;
}

uint16_t procurar(const char* app, const char* nome) {
    char b[sizeof(Conversa::nome)];
    semContagem(nome, b, sizeof(b));
    for (int i = 0; i < g_n; i++)
        if (!strcmp(g_c[i].nome, b) && !strcmp(g_c[i].app, app)) return g_c[i].chave;
    return 0;
}

int quantas(uint16_t chave) {
    int n = 0;
    for (int i = 0; i < g_nm; i++) n += g_m[i].chave == chave;
    return n;
}

const Msg& mensagem(uint16_t chave, int i) {
    for (int k = 0; k < g_nm; k++)
        if (g_m[k].chave == chave && !i--) return g_m[k];
    static const Msg nada = {0, false, (char*)""};
    return nada;
}

bool chegou(uint32_t id, const char* app, const char* nome, const char* texto) {
    if (!id || !texto[0]) return true;  // sem o número não há como responder
    uint16_t chave = procurar(app, nome);
    if (chave) {
        g_c[indice(chave)].id = id;
        // Ao mudar algo na notificação, o aplicativo a manda de novo com a última mensagem, que
        // pode ser a resposta que saiu daqui.
        const int n = quantas(chave);
        if (n && millis() - g_ultimaEm < REPETIDA_MS)
            for (int i = max(0, n - 2); i < n; i++)
                if (!strcmp(mensagem(chave, i).texto, texto)) return false;
    } else {
        if (g_n == MAX_CONVERSAS) apagar(g_c[g_n - 1].chave);
        if (!++g_chave) g_chave = 1;
        chave = g_chave;
        Conversa& c = g_c[g_n++];
        c = Conversa();
        c.chave = chave;
        c.id = id;
        strlcpy(c.app, app, sizeof(c.app));
        semContagem(nome, c.nome, sizeof(c.nome));
    }
    paraOComeco(indice(chave));
    g_c[0].quando = relogio::acertado() ? time(nullptr) : 0;
    g_c[0].nova = true;
    porMsg(chave, false, texto);
    g_ultimaEm = millis();
    g_aviso = chave;
    g_mudancas++;
    return true;
}

bool responder(uint16_t chave, const char* texto) {
    const int i = indice(chave);
    if (i < 0 || !bluetooth::responderMensagem(g_c[i].id, texto)) return false;
    paraOComeco(i);
    g_c[0].quando = relogio::acertado() ? time(nullptr) : 0;
    porMsg(chave, true, texto);
    g_ultimaEm = millis();
    notificacoes::removerId(g_c[0].id);  // já foi respondida
    g_mudancas++;
    return true;
}

void lida(uint16_t chave) {
    const int i = indice(chave);
    if (i >= 0) g_c[i].nova = false;
    if (g_aviso == chave) g_aviso = 0;
}

void apagar(uint16_t chave) {
    const int i = indice(chave);
    if (i < 0) return;
    for (int k = g_nm - 1; k >= 0; k--)
        if (g_m[k].chave == chave) tirarMsg(k);
    memmove(g_c + i, g_c + i + 1, (--g_n - i) * sizeof(Conversa));
    memset((void*)&g_c[g_n], 0, sizeof(Conversa));
    if (g_aviso == chave) g_aviso = 0;
    if (g_rascunhoDe == chave) guardarRascunho(0, "");
    g_mudancas++;
}

void limpar() {
    while (g_n) apagar(g_c[g_n - 1].chave);
    guardarRascunho(0, "");
    g_abrir = 0;
}

uint16_t paraAvisar() { return g_aviso; }
void avisada() { g_aviso = 0; }

void pedirAbrir(uint16_t chave) { g_abrir = chave; }
uint16_t tomarPedido() {
    const uint16_t c = g_abrir;
    g_abrir = 0;
    return c;
}

void guardarRascunho(uint16_t chave, const char* texto) {
    memset(g_rascunho, 0, sizeof(g_rascunho));
    strlcpy(g_rascunho, texto, sizeof(g_rascunho));
    g_rascunhoDe = chave;
}
const char* rascunho(uint16_t chave) { return chave && chave == g_rascunhoDe ? g_rascunho : ""; }

}  // namespace mensagens
