#include "gadgetbridge.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace gadgetbridge {

namespace {

int hex(const char* p, int n) {
    int v = 0;
    for (int i = 0; i < n; i++) {
        const char c = p[i];
        if (!isxdigit((uint8_t)c)) return -1;
        v = v * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
    }
    return v;
}

struct Saida {
    Saida(char* saida, size_t t) : b(saida), tam(t) {}
    char* b;
    size_t tam, n = 0;
    void por(uint8_t c) { if (n + 1 < tam) b[n++] = (char)c; }
    void codigo(uint32_t u) {
        if (u < 0x80) { por(u); return; }
        const int k = u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
        if (n + k >= tam) return;
        static const uint8_t INI[] = {0, 0, 0xC0, 0xE0, 0xF0};
        por(INI[k] | (u >> (6 * (k - 1))));
        for (int i = k - 2; i >= 0; i--) por(0x80 | ((u >> (6 * i)) & 0x3F));
    }
};

// Tamanho de uma sequência UTF-8 válida em p, ou 0.
int utf8(const uint8_t* p, const uint8_t* fim, uint32_t& u) {
    const uint8_t c = *p;
    const int k = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
    if (!k || p + k > fim) return 0;
    u = k == 1 ? c : c & (0xFF >> (k + 1));
    for (int i = 1; i < k; i++) {
        if ((p[i] & 0xC0) != 0x80) return 0;
        u = (u << 6) | (p[i] & 0x3F);
    }
    return k;
}

// O celular manda acentos em Latin-1 ou em UTF-8, conforme a versão. Aqui tudo vira UTF-8 com
// as letras que a Roboto do aparelho tem: ASCII, Latin-1 e • … −.
void limpar(const char* in, size_t n, char* out, size_t tam) {
    Saida s{out, tam};
    const uint8_t* p = (const uint8_t*)in;
    const uint8_t* fim = p + n;
    bool tirou = false;
    while (p < fim) {
        uint32_t u;
        int k = utf8(p, fim, u);
        if (!k) { u = *p; k = 1; }
        p += k;
        if (u == '\r') continue;
        if (u == '\t') u = ' ';
        else if (u >= 0x2018 && u <= 0x201B) u = '\'';
        else if (u >= 0x201C && u <= 0x201F) u = '"';
        else if (u == 0x2013 || u == 0x2014) u = '-';
        else if (u == 0x202F || u == 0x2009 || u == 0xA0) u = ' ';
        const bool tem = u == '\n' || (u >= 0x20 && u < 0x7F) || (u > 0xA0 && u <= 0xFF && u != 0xAD) || u == 0x2022 ||
                         u == 0x2026 || u == 0x2212;
        if (tem) s.codigo(u);
        else if (u > 0xFF) tirou = true;
    }
    while (s.n && isspace((uint8_t)out[s.n - 1])) s.n--;
    out[s.n] = 0;
    if (!s.n && tirou) strlcpy(out, "(emoji)", tam);
}

const char* espacos(const char* p) { while (*p && isspace((uint8_t)*p)) p++; return p; }

// Pula uma string entre aspas (p na aspa de abertura). Devolve depois da de fecho, ou o fim.
const char* pularTexto(const char* p) {
    const char q = *p++;
    while (*p && *p != q) { if (*p == '\\' && p[1]) p++; p++; }
    return *p ? p + 1 : p;
}

// Pula um valor inteiro: texto, número, atob("..."), objeto ou lista.
const char* pularValor(const char* p) {
    int nivel = 0;
    while (*p) {
        if (*p == '"' || *p == '\'') { p = pularTexto(p); continue; }
        if (*p == '{' || *p == '[' || *p == '(') nivel++;
        else if (*p == '}' || *p == ']' || *p == ')') { if (!nivel) return p; nivel--; }
        else if (*p == ',' && !nivel) return p;
        p++;
    }
    return p;
}

// O começo do valor de uma chave de primeiro nível, ou nullptr.
const char* achar(const char* obj, const char* chave) {
    if (!obj || *obj != '{') return nullptr;
    const char* p = obj + 1;
    const size_t nc = strlen(chave);
    for (;;) {
        p = espacos(p);
        if (*p == ',') { p++; continue; }
        if (!*p || *p == '}') return nullptr;
        const char* k;
        size_t n;
        if (*p == '"' || *p == '\'') { k = p + 1; p = pularTexto(p); n = p - k - 1; }
        else { k = p; while (*p && *p != ':' && !isspace((uint8_t)*p)) p++; n = p - k; }
        p = espacos(p);
        if (*p != ':') return nullptr;
        p = espacos(p + 1);
        if (n == nc && !strncmp(k, chave, n)) return p;
        p = pularValor(p);
    }
}

}  // namespace

const char* objeto(const char* linha) {
    const char* p = strstr(linha, "GB({");
    return p ? p + 3 : nullptr;
}

uint32_t hora(const char* linha) {
    const char* p = strstr(linha, "setTime(");
    return p ? strtoul(p + 8, nullptr, 10) : 0;
}

bool numero(const char* obj, const char* chave, uint32_t& out) {
    const char* p = achar(obj, chave);
    if (!p) return false;
    if (*p == '"') p++;
    if (!isdigit((uint8_t)*p) && *p != '-') return false;
    out = (uint32_t)strtoll(p, nullptr, 10);
    return true;
}

bool verdadeiro(const char* obj, const char* chave) {
    const char* p = achar(obj, chave);
    return p && !strncmp(p, "true", 4);
}

bool texto(const char* obj, const char* chave, char* out, size_t tam) {
    out[0] = 0;
    const char* p = achar(obj, chave);
    if (!p) return false;
    const bool b64 = !strncmp(p, "atob(", 5);
    if (b64) p = espacos(p + 5);
    else if (!strncmp(p, "E.decodeUTF8(", 13)) p = espacos(p + 13);
    if (*p != '"' && *p != '\'') return false;  // número, true, null...
    // Uma linha comprida demais chega cortada, sem a aspa de fecho: vale até onde veio.
    const char* fim = pularTexto(p);
    const char q = *p++;
    if (fim > p && fim[-1] == q) fim--;
    // Decodifica com folga: um emoji ocupa bytes que saem depois.
    const size_t max = tam * 2;
    char* tmp = (char*)malloc(max);
    if (!tmp) return false;
    Saida s{tmp, max};
    if (b64) {
        uint32_t v = 0;
        int bits = 0;
        for (; p < fim; p++) {
            const char c = *p;
            const int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26
                        : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
            if (d < 0) continue;
            v = (v << 6) | d;
            bits += 6;
            if (bits >= 8) { bits -= 8; s.por((v >> bits) & 0xFF); }
        }
    } else {
        while (p < fim) {
            if (*p != '\\' || p + 1 >= fim) { s.por(*p++); continue; }
            const char c = p[1];
            p += 2;
            if (c == 'n') s.por('\n');
            else if (c == 't') s.por(' ');
            else if (c == 'x' && p + 2 <= fim && hex(p, 2) >= 0) { s.por(hex(p, 2)); p += 2; }
            else if (c == 'u' && p + 4 <= fim && hex(p, 4) >= 0) {
                uint32_t u = hex(p, 4);
                p += 4;
                if (u >= 0xD800 && u < 0xDC00 && p + 6 <= fim && p[0] == '\\' && p[1] == 'u') {
                    u = 0x10000 + ((u - 0xD800) << 10) + ((hex(p + 2, 4) - 0xDC00) & 0x3FF);
                    p += 6;
                }
                s.codigo(u);
            } else if (c >= '0' && c <= '7') {
                while (p < fim && *p >= '0' && *p <= '7') p++;  // um caractere de controle
            } else if (!strchr("rbfv", c)) s.por(c);
        }
    }
    limpar(tmp, s.n, out, tam);
    free(tmp);
    return true;
}

}  // namespace gadgetbridge
