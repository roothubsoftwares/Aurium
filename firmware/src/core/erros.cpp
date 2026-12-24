#include "erros.h"

#include <Arduino.h>
#include <esp_task_wdt.h>
#include <memory>
#include <new>
#include "drives.h"
#include "registro.h"

namespace erros {

namespace {

const char* depoisDe(const char* s, const char* inicio) {
    const size_t n = strlen(inicio);
    return strncmp(s, inicio, n) ? nullptr : s + n;
}

// Copia sem partir um caractere acentuado no fim.
void copiar(char* out, size_t tam, const char* s, size_t n) {
    if (n >= tam) {
        n = tam - 1;
        while (n && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
    }
    memcpy(out, s, n);
    out[n] = 0;
}
void copiar(char* out, size_t tam, const char* s) { copiar(out, tam, s, strlen(s)); }

struct Leitor {
    Erro* l;
    int max, total = 0;      // total: quantos já entraram; o último fica em (total - 1) % max
    bool boot = false;       // as linhas de agora ainda explicam o travamento
    char versao[12] = "";
    char teclas[120] = "";
    char linha[280];
    size_t n = 0;

    Erro* ultimo() { return total ? &l[(total - 1) % max] : nullptr; }

    void comTeclas(Erro& e) {
        // As últimas que couberem, começando numa tecla inteira (elas são separadas por 2 espaços).
        const char* s = teclas;
        while (strlen(s) >= sizeof(e.teclas)) {
            const char* p = strstr(s, "  ");
            if (!p) { s = ""; break; }
            s = p + 2;
        }
        strlcpy(e.teclas, s, sizeof(e.teclas));
    }

    Erro& novo(Tipo t, char** c) {
        Erro& e = l[total++ % max];
        memset(&e, 0, sizeof(e));
        e.tipo = t;
        e.peca = -1;
        e.vezes = 1;
        e.livre = (uint16_t)atoi(c[5]);
        copiar(e.data, sizeof(e.data), c[0]);
        copiar(e.hora, sizeof(e.hora), c[1]);
        copiar(e.versao, sizeof(e.versao), versao);
        copiar(e.lugar, sizeof(e.lugar), c[3]);
        comTeclas(e);
        return e;
    }

    // Um aviso igual ao anterior, no mesmo lugar: conta mais um, com a hora do mais novo.
    Erro& aviso(Tipo t, char** c) {
        Erro* u = ultimo();
        const uint8_t antes = u && u->tipo == t && !strncmp(u->lugar, c[3], sizeof(u->lugar) - 1) ? u->vezes : 0;
        if (antes) total--;
        Erro& e = novo(t, c);
        e.vezes = antes < 255 ? antes + 1 : 255;
        return e;
    }

    // "<nome>, <detalhe>"
    void nomeDetalhe(Erro& e, const char* s) {
        const char* v = strstr(s, ", ");
        copiar(e.quem, sizeof(e.quem), s, v ? v - s : strlen(s));
        copiar(e.detalhe, sizeof(e.detalhe), v ? v + 2 : "");
    }

    void tratar() {
        char* c[7];
        int k = 0;
        c[k++] = linha;
        for (char* p = linha; *p && k < 7; p++) if (*p == '\t') { *p = 0; c[k++] = p + 1; }
        if (k < 7) return;  // cortada no meio
        const char* t = c[4];
        if (const char* s = depoisDe(t, "Teclas: ")) { copiar(teclas, sizeof(teclas), s); return; }
        if (const char* s = depoisDe(t, "Aurium OS ")) {
            const char* v = strchr(s, ' ');
            if (!v || !depoisDe(v, " ligou: ")) return;
            copiar(versao, sizeof(versao), s, v - s);
            boot = true;
            if (strstr(v, "TRAVOU: 5 s")) novo(Tipo::Preso, c);
            else if (strstr(v, "TRAVOU")) novo(Tipo::Travou, c);
            else if (strstr(v, "queda de tensão")) novo(Tipo::Energia, c);
            else boot = false;
            if (boot) ultimo()->lugar[0] = 0;  // o de agora é o do boot
            teclas[0] = 0;
            return;
        }
        if (boot) {
            Erro& e = *ultimo();
            if (const char* s = depoisDe(t, "Antes de parar: em ")) {
                const char* v = strstr(s, ", ligado h");
                copiar(e.lugar, sizeof(e.lugar), s, v ? v - s : strlen(s));
                if (const char* r = strstr(s, "RAM livre ")) e.livre = (uint16_t)atoi(r + 10);
                return;
            }
            if (depoisDe(t, "Travamento na tarefa ")) return;  // o mesmo, resumido, vem na tela azul
            if (depoisDe(t, "Backtrace:") || depoisDe(t, "O travamento n")) return;
            if (const char* s = depoisDe(t, "Tela azul: o sistema, ")) { copiar(e.detalhe, sizeof(e.detalhe), s); boot = false; return; }
            if (depoisDe(t, "Entrou na conta")) boot = false;
        }
        if (const char* s = depoisDe(t, "Memória cheia: ")) { nomeDetalhe(novo(Tipo::Memoria, c), s); return; }
        if (const char* s = depoisDe(t, "Tela azul: ")) {
            // A linha de antes já é a deste erro, com a RAM livre na hora em que ele aconteceu.
            Erro* u = ultimo();
            const char* v = strstr(s, ", ");
            if (u && u->tipo == Tipo::Memoria && v && !strncmp(s, u->quem, strlen(u->quem)) && !strcmp(u->data, c[0])
                && strlen(u->quem) == (size_t)(v - s) && atoi(c[6]) - segundos <= 10) {
                copiar(u->detalhe, sizeof(u->detalhe), v + 2);
                return;
            }
            Erro& e = novo(Tipo::Memoria, c);
            nomeDetalhe(e, s);
            if (!strcmp(e.quem, "o sistema")) e.quem[0] = 0;
            return;
        }
        if (const char* s = depoisDe(t, "Sem memória para abrir: ")) { nomeDetalhe(novo(Tipo::NaoAbriu, c), s); return; }
        if (const char* s = depoisDe(t, "Erro no app: ")) { nomeDetalhe(novo(Tipo::App, c), s); return; }
        if (const char* s = depoisDe(t, "Dispositivo ")) {
            if (strstr(s, " com erro")) novo(Tipo::Peca, c).peca = (int8_t)atoi(s);
            return;
        }
        if (depoisDe(t, "A RAM falhou")) { novo(Tipo::Ram, c); return; }
        if (const char* s = depoisDe(t, "Lento: ")) {
            const uint32_t ms = strtoul(s, nullptr, 10);
            Erro* u = ultimo();
            const uint32_t antes = u && u->tipo == Tipo::Lento ? u->lentoMs : 0;
            Erro& e = aviso(Tipo::Lento, c);
            e.lentoMs = e.vezes > 1 ? std::max(ms, antes) : ms;  // o pior dos repetidos
            return;
        }
        if (const char* s = depoisDe(t, "Pouca memória: ")) copiar(aviso(Tipo::Pouca, c).detalhe, sizeof(l->detalhe), s);
    }

    int segundos = 0;  // "ligado há" da linha anterior

    void byte(char ch) {
        if (ch != '\n') { if (n + 1 < sizeof(linha)) linha[n++] = ch; return; }
        linha[n] = 0;
        n = 0;
        const char* u = strrchr(linha, '\t');
        const int s = u ? atoi(u + 1) : 0;
        tratar();
        segundos = s;
    }
};

}  // namespace

int ler(Erro* out, int max) {
    if (!drives::cMontado()) return -1;
    struct Trabalho { Leitor l; uint8_t b[1024]; };
    std::unique_ptr<Trabalho> w(new (std::nothrow) Trabalho);
    if (!w) return -1;
    w->l.l = out;
    w->l.max = max;
    registro::Parte p[registro::MAX_PARTES];
    const int k = registro::listarPartes(p, registro::MAX_PARTES);
    for (int i = 0; i < k; i++) {
        for (uint32_t pos = 0; pos < p[i].tam;) {
            const size_t n = registro::ler(p[i].n, pos, w->b, sizeof(w->b));
            if (!n) break;
            for (size_t j = 0; j < n; j++) w->l.byte((char)w->b[j]);
            pos += n;
            esp_task_wdt_reset();
        }
        w->l.n = 0;
    }
    // Do anel para a ordem da tela: o mais novo primeiro.
    const int total = w->l.total, q = min(total, max);
    const int ini = total > max ? total % max : 0;  // o mais antigo
    auto trocar = [&](int a, int b) { while (a < b) std::swap(out[a++], out[b--]); };
    trocar(0, ini - 1);
    trocar(ini, q - 1);
    return q;
}

}  // namespace erros
