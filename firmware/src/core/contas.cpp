#include "contas.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include "esp_random.h"
#include "mbedtls/md.h"
#include "mbedtls/pkcs5.h"
#include "../hal/hal.h"
#include "arquivos.h"

namespace contas {

namespace {

constexpr int TAM_SALT = 16, TAM_HASH = 32;
constexpr int ITERACOES = 4096;

struct Registro {
    Conta c;
    uint8_t salt[TAM_SALT];
    uint8_t hash[TAM_HASH];
    // Espera crescente (só na RAM por enquanto: reiniciar zera a contagem).
    int falhas;
    uint32_t liberaEm;
};

Registro g_reg[MAXIMO];
int g_n = 0;
Preferences g_nvs;

void chave(char* out, int i, const char* campo) { snprintf(out, 16, "c%d%s", i, campo); }

void salvar() {
    g_nvs.begin("contas", false);
    g_nvs.clear();
    g_nvs.putUChar("n", g_n);
    char k[16];
    for (int i = 0; i < g_n; i++) {
        const Registro& r = g_reg[i];
        chave(k, i, "id"); g_nvs.putString(k, r.c.id);
        chave(k, i, "nm"); g_nvs.putString(k, r.c.nome);
        chave(k, i, "ad"); g_nvs.putBool(k, r.c.admin);
        chave(k, i, "av"); g_nvs.putUChar(k, r.c.avatar);
        if (r.c.temSenha) {
            chave(k, i, "sl"); g_nvs.putBytes(k, r.salt, TAM_SALT);
            chave(k, i, "hs"); g_nvs.putBytes(k, r.hash, TAM_HASH);
        }
    }
    g_nvs.end();
}

bool calcularHash(const char* senha, const uint8_t* salt, uint8_t* saida) {
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    bool ok = mbedtls_md_setup(&ctx, info, 1) == 0 &&
              mbedtls_pkcs5_pbkdf2_hmac(&ctx, (const uint8_t*)senha, strlen(senha), salt, TAM_SALT,
                                        ITERACOES, TAM_HASH, saida) == 0;
    mbedtls_md_free(&ctx);
    return ok;
}

// Comparação em tempo constante.
bool iguais(const uint8_t* a, const uint8_t* b, size_t n) {
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i];
    return d == 0;
}

// Converte um caractere UTF-8 do Latin-1 (acentos) para a letra sem acento.
char semAcento(uint32_t cp) {
    if (cp < 0x80) return (char)cp;
    static const char* const MAPA =  // 0xC0 a 0xFF
        "aaaaaaaceeeeiiiidnooooo_ouuuuyts"
        "aaaaaaaceeeeiiiidnooooo_ouuuuyty";
    if (cp >= 0xC0 && cp <= 0xFF) return MAPA[cp - 0xC0];
    return '_';
}

// Gera o identificador interno a partir do nome: minúsculas, sem acento, espaço vira "_".
void gerarId(const char* nome, char* id, size_t tam) {
    size_t n = 0;
    const uint8_t* p = (const uint8_t*)nome;
    while (*p && n + 1 < tam - 3) {
        uint32_t cp = *p++;
        if (cp >= 0xC0 && (*p & 0xC0) == 0x80) {  // sequência de 2 bytes
            cp = ((cp & 0x1F) << 6) | (*p++ & 0x3F);
        } else if (cp >= 0x80) {
            while ((*p & 0xC0) == 0x80) p++;  // pula sequências maiores
            cp = '_';
        }
        char c = semAcento(cp);
        if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) c = '_';
        if (c == '_' && (n == 0 || id[n - 1] == '_')) continue;
        id[n++] = c;
    }
    while (n > 0 && id[n - 1] == '_') n--;
    if (n == 0) id[n++] = 'u';
    id[n] = 0;
    // Evita repetir o id de outra conta: acrescenta 2, 3...
    char base[24];
    strlcpy(base, id, sizeof(base));
    for (int sufixo = 2;; sufixo++) {
        bool repetido = false;
        for (int i = 0; i < g_n; i++) repetido |= !strcmp(g_reg[i].c.id, id);
        if (!repetido) break;
        snprintf(id, tam, "%s%d", base, sufixo);
    }
}

// Fotos padrão (ui/avatar.h): 10 desenhos, um para cada conta possível (2026-12-20).
constexpr int NUM_AVATARES = 10;

uint8_t sortearAvatar() {
    bool usado[NUM_AVATARES] = {false};
    int livres = NUM_AVATARES;
    for (int i = 0; i < g_n; i++) {
        if (g_reg[i].c.avatar < NUM_AVATARES && !usado[g_reg[i].c.avatar]) {
            usado[g_reg[i].c.avatar] = true;
            livres--;
        }
    }
    if (livres == 0) return esp_random() % NUM_AVATARES;  // não acontece: 10 desenhos, 10 contas
    int escolha = esp_random() % livres;
    for (int a = 0; a < NUM_AVATARES; a++) {
        if (!usado[a] && escolha-- == 0) return a;
    }
    return 0;
}

void criarPastas(const char* id) {
    if (!hal::sdMontado()) return;
    static const char* const SUB[] = {"", "/config", "/data", "/documentos", "/documentos/textos",
                                      "/documentos/gravacoes", "/tmp", "/sessao"};
    char caminho[64];
    for (const char* s : SUB) {
        snprintf(caminho, sizeof(caminho), "/usuarios/%s%s", id, s);
        if (!SD.exists(caminho)) SD.mkdir(caminho);
    }
}

// Espera depois de cada erro: até 2 erros, nada; depois 5 s, 15 s, 30 s, 1 min, 2 min...
// até no máximo 5 min. (Proposta: o CLAUDE.md só diz "espera crescente".)
uint32_t esperaPara(int falhas) {
    if (falhas < 3) return 0;
    static const uint32_t TABELA[] = {5000, 15000, 30000, 60000, 120000};
    int i = falhas - 3;
    if (i < 5) return TABELA[i];
    return 300000;
}

}  // namespace

void carregar() {
    // Leitura e escrita: só leitura falha (e gera um aviso) quando a área ainda não existe.
    g_nvs.begin("contas", false);
    g_n = g_nvs.getUChar("n", 0);
    if (g_n > MAXIMO) g_n = MAXIMO;
    char k[16];
    for (int i = 0; i < g_n; i++) {
        Registro& r = g_reg[i];
        memset(&r, 0, sizeof(r));
        chave(k, i, "id"); g_nvs.getString(k, r.c.id, sizeof(r.c.id));
        chave(k, i, "nm"); g_nvs.getString(k, r.c.nome, sizeof(r.c.nome));
        chave(k, i, "ad"); r.c.admin = g_nvs.getBool(k, false);
        chave(k, i, "av"); r.c.avatar = g_nvs.getUChar(k, 0);
        chave(k, i, "hs");
        r.c.temSenha = g_nvs.isKey(k) && g_nvs.getBytes(k, r.hash, TAM_HASH) == TAM_HASH;
        if (r.c.temSenha) { chave(k, i, "sl"); g_nvs.getBytes(k, r.salt, TAM_SALT); }
    }
    g_nvs.end();
    Serial.printf("[contas] %d conta(s)\n", g_n);
}

int quantidade() { return g_n; }

const Conta& conta(int i) { return g_reg[i].c; }

int criar(const char* nome, const char* senha, bool admin) {
    if (g_n >= MAXIMO || !nome || !*nome) return -1;
    Registro& r = g_reg[g_n];
    memset(&r, 0, sizeof(r));
    strlcpy(r.c.nome, nome, sizeof(r.c.nome));
    gerarId(nome, r.c.id, sizeof(r.c.id));
    r.c.admin = admin || g_n == 0;  // a primeira conta é administrador
    r.c.avatar = sortearAvatar();
    r.c.temSenha = senha && *senha;
    if (r.c.temSenha) {
        esp_fill_random(r.salt, TAM_SALT);
        if (!calcularHash(senha, r.salt, r.hash)) return -1;
    }
    g_n++;
    salvar();
    criarPastas(r.c.id);
    Serial.printf("[contas] criada '%s' (%s, avatar %d, %s)\n", r.c.id, r.c.admin ? "admin" : "usuario",
                  r.c.avatar, r.c.temSenha ? "com senha" : "sem senha");
    return g_n - 1;
}

bool definirSenha(int i, const char* senha) {
    if (i < 0 || i >= g_n) return false;
    Registro& r = g_reg[i];
    r.c.temSenha = senha && *senha;
    if (r.c.temSenha) {
        esp_fill_random(r.salt, TAM_SALT);  // salt novo a cada senha nova
        if (!calcularHash(senha, r.salt, r.hash)) return false;
    } else {
        memset(r.salt, 0, TAM_SALT);
        memset(r.hash, 0, TAM_HASH);
    }
    r.falhas = 0;
    r.liberaEm = 0;
    salvar();
    Serial.printf("[contas] '%s': senha %s\n", r.c.id, r.c.temSenha ? "definida" : "removida");
    return true;
}

bool renomear(int i, const char* nome) {
    if (i < 0 || i >= g_n || !nome || !*nome) return false;
    strlcpy(g_reg[i].c.nome, nome, sizeof(g_reg[i].c.nome));
    salvar();
    return true;
}

int administradores() {
    int n = 0;
    for (int j = 0; j < g_n; j++) n += g_reg[j].c.admin;
    return n;
}

bool definirAdmin(int i, bool admin) {
    if (i < 0 || i >= g_n) return false;
    if (!admin && g_reg[i].c.admin && administradores() <= 1) return false;
    g_reg[i].c.admin = admin;
    salvar();
    return true;
}

bool apagar(int i) {
    if (i < 0 || i >= g_n) return false;
    // Sempre sobra pelo menos um administrador.
    if (g_reg[i].c.admin) {
        int admins = 0;
        for (int j = 0; j < g_n; j++) admins += g_reg[j].c.admin;
        if (admins <= 1) return false;
    }
    char caminho[48];
    snprintf(caminho, sizeof(caminho), "/usuarios/%s", g_reg[i].c.id);
    if (hal::sdMontado() && SD.exists(caminho)) arquivos::apagarRecursivo(caminho);
    for (int j = i; j < g_n - 1; j++) g_reg[j] = g_reg[j + 1];
    g_n--;
    salvar();
    return true;
}

uint32_t esperaRestanteMs(int i) {
    if (i < 0 || i >= g_n) return 0;
    int32_t falta = (int32_t)(g_reg[i].liberaEm - millis());
    return falta > 0 ? (uint32_t)falta : 0;
}

int falhas(int i) { return (i >= 0 && i < g_n) ? g_reg[i].falhas : 0; }

bool conferirSenha(int i, const char* senha) {
    if (i < 0 || i >= g_n) return false;
    Registro& r = g_reg[i];
    if (!r.c.temSenha) return true;
    if (esperaRestanteMs(i) > 0) return false;
    uint8_t h[TAM_HASH];
    uint32_t t0 = millis();
    bool ok = calcularHash(senha ? senha : "", r.salt, h) && iguais(h, r.hash, TAM_HASH);
    Serial.printf("[contas] senha conferida em %lu ms: %s\n", millis() - t0, ok ? "certa" : "errada");
    memset(h, 0, sizeof(h));
    if (ok) {
        r.falhas = 0;
        r.liberaEm = 0;
    } else {
        r.falhas++;
        r.liberaEm = millis() + esperaPara(r.falhas);
    }
    return ok;
}

}  // namespace contas
