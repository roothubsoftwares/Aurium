#include "contas.h"
#include "bluetooth.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include "esp_random.h"
#include "mbedtls/sha256.h"
#include "../hal/hal.h"
#include "arquivos.h"
#include "drives.h"

namespace contas {

namespace {

constexpr int TAM_SALT = 16, TAM_HASH = 32;
// PBKDF2-HMAC-SHA256. 20.000 repetições levam ~0,95 s no Cardputer clássico (medido em 2026-12-20:
// ~47 µs cada), para deixar lenta a quebra no PC de quem copiar a NVS. Hashes antigos, de 4.096
// repetições (sem a chave "it" na NVS), são refeitos com o número novo no próximo login certo.
constexpr uint32_t ITERACOES = 20000;
constexpr uint32_t ITERACOES_ANTIGAS = 4096;

struct Registro {
    Conta c;
    uint8_t salt[TAM_SALT];
    uint8_t hash[TAM_HASH];
    uint32_t iter;  // repetições do PBKDF2 deste hash
    // Espera crescente (só na RAM por enquanto: reiniciar zera a contagem).
    int falhas;
    uint32_t liberaEm;
};

Registro g_reg[MAXIMO];
int g_n = 0;
Preferences g_nvs;

void chave(char* out, int i, const char* campo) { snprintf(out, 16, "c%d%s", i, campo); }

// Na NVS (20 KB, divididos com as redes Wi-Fi), cada conta é um registro só, "a<n>", de até
// 6 das ~500 entradas (2026-12-23). Antes eram 8 chaves por conta (~14 entradas): 30 não cabiam.
//   versão, admin, avatar, tem senha, repetições (4), sal (16), hash (32), id\0, nome\0
constexpr uint8_t VERSAO_REG = 1;
constexpr size_t CABECALHO = 8 + TAM_SALT + TAM_HASH;
constexpr size_t TAM_MAX_REG = CABECALHO + sizeof(Conta::id) + sizeof(Conta::nome);

size_t empacotar(const Registro& r, uint8_t* b) {
    memset(b, 0, TAM_MAX_REG);
    b[0] = VERSAO_REG;
    b[1] = r.c.admin;
    b[2] = r.c.avatar;
    b[3] = r.c.temSenha;
    memcpy(b + 4, &r.iter, 4);
    memcpy(b + 8, r.salt, TAM_SALT);
    memcpy(b + 8 + TAM_SALT, r.hash, TAM_HASH);
    const size_t id = strlen(r.c.id) + 1, nome = strlen(r.c.nome) + 1;
    memcpy(b + CABECALHO, r.c.id, id);
    memcpy(b + CABECALHO + id, r.c.nome, nome);
    return CABECALHO + id + nome;
}

bool desempacotar(uint8_t* b, size_t n, Registro& r) {
    if (n <= CABECALHO || n > TAM_MAX_REG || b[0] != VERSAO_REG) return false;
    b[n - 1] = 0;
    memset(&r, 0, sizeof(r));
    r.c.admin = b[1];
    r.c.avatar = b[2];
    r.c.temSenha = b[3];
    memcpy(&r.iter, b + 4, 4);
    memcpy(r.salt, b + 8, TAM_SALT);
    memcpy(r.hash, b + 8 + TAM_SALT, TAM_HASH);
    const char* id = (const char*)b + CABECALHO;
    const size_t tamId = strlen(id) + 1;
    strlcpy(r.c.id, id, sizeof(r.c.id));
    if (CABECALHO + tamId < n) strlcpy(r.c.nome, id + tamId, sizeof(r.c.nome));
    return r.c.id[0] != 0;
}

// Grava as contas e só depois o número delas: sem espaço, devolve false e as que já estavam
// gravadas continuam valendo. A NVS não regrava um registro igual.
bool salvar() {
    if (!g_nvs.begin("contas", false)) return false;
    char k[16];
    uint8_t b[TAM_MAX_REG];
    bool ok = true;
    for (int i = 0; i < g_n && ok; i++) {
        const size_t n = empacotar(g_reg[i], b);
        snprintf(k, sizeof(k), "a%d", i);
        ok = g_nvs.putBytes(k, b, n) == n;
    }
    memset(b, 0, sizeof(b));
    if (ok && g_nvs.getUChar("n", 0) != g_n) ok = g_nvs.putUChar("n", g_n) == 1;
    if (ok) {
        for (int i = g_n; i < MAXIMO; i++) {
            snprintf(k, sizeof(k), "a%d", i);
            if (!g_nvs.isKey(k)) break;
            g_nvs.remove(k);
        }
    } else {
        Serial.println("[contas] ERRO: a NVS nao gravou (sem espaco?)");
    }
    g_nvs.end();
    return ok;
}

// O formato antigo, de uma chave por campo (até 2026-12-22). Lê uma conta.
void lerAntiga(int i, Registro& r) {
    char k[16];
    memset(&r, 0, sizeof(r));
    chave(k, i, "id"); g_nvs.getString(k, r.c.id, sizeof(r.c.id));
    chave(k, i, "nm"); g_nvs.getString(k, r.c.nome, sizeof(r.c.nome));
    chave(k, i, "ad"); r.c.admin = g_nvs.getBool(k, false);
    chave(k, i, "av"); r.c.avatar = g_nvs.getUChar(k, 0);
    chave(k, i, "hs");
    r.c.temSenha = g_nvs.isKey(k) && g_nvs.getBytes(k, r.hash, TAM_HASH) == TAM_HASH;
    if (r.c.temSenha) {
        chave(k, i, "sl"); g_nvs.getBytes(k, r.salt, TAM_SALT);
        chave(k, i, "it"); r.iter = g_nvs.getUInt(k, ITERACOES_ANTIGAS);
    }
}

// PBKDF2-HMAC-SHA256 com 32 bytes de saída (um bloco). Os estados do HMAC (chave XOR ipad/opad)
// são calculados uma vez e copiados a cada repetição: cada repetição custa só 4 compressões do SHA-256.
bool pbkdf2Rapido(const char* senha, const uint8_t* salt, uint32_t repeticoes, uint8_t* saida) {
    uint8_t k[64] = {0};
    size_t n = strlen(senha);
    mbedtls_sha256_context ipad, opad, c;
    mbedtls_sha256_init(&ipad);
    mbedtls_sha256_init(&opad);
    mbedtls_sha256_init(&c);
    if (n > 64) {
        mbedtls_sha256((const uint8_t*)senha, n, k, 0);
    } else {
        memcpy(k, senha, n);
    }
    uint8_t bloco[64];
    for (int i = 0; i < 64; i++) bloco[i] = k[i] ^ 0x36;
    mbedtls_sha256_starts(&ipad, 0);
    mbedtls_sha256_update(&ipad, bloco, 64);
    for (int i = 0; i < 64; i++) bloco[i] = k[i] ^ 0x5c;
    mbedtls_sha256_starts(&opad, 0);
    mbedtls_sha256_update(&opad, bloco, 64);
    memset(k, 0, sizeof(k));
    memset(bloco, 0, sizeof(bloco));

    uint8_t u[TAM_HASH], t[TAM_HASH];
    static const uint8_t UM[4] = {0, 0, 0, 1};
    // U1 = HMAC(senha, salt || 1)
    mbedtls_sha256_clone(&c, &ipad);
    mbedtls_sha256_update(&c, salt, TAM_SALT);
    mbedtls_sha256_update(&c, UM, 4);
    mbedtls_sha256_finish(&c, u);
    mbedtls_sha256_clone(&c, &opad);
    mbedtls_sha256_update(&c, u, TAM_HASH);
    mbedtls_sha256_finish(&c, u);
    memcpy(t, u, TAM_HASH);
    for (uint32_t j = 1; j < repeticoes; j++) {
        mbedtls_sha256_clone(&c, &ipad);
        mbedtls_sha256_update(&c, u, TAM_HASH);
        mbedtls_sha256_finish(&c, u);
        mbedtls_sha256_clone(&c, &opad);
        mbedtls_sha256_update(&c, u, TAM_HASH);
        mbedtls_sha256_finish(&c, u);
        for (int i = 0; i < TAM_HASH; i++) t[i] ^= u[i];
        if ((j & 1023) == 0) yield();
    }
    memcpy(saida, t, TAM_HASH);
    memset(u, 0, sizeof(u));
    memset(t, 0, sizeof(t));
    mbedtls_sha256_free(&ipad);
    mbedtls_sha256_free(&opad);
    mbedtls_sha256_free(&c);
    return true;
}

bool calcularHash(const char* senha, const uint8_t* salt, uint32_t iter, uint8_t* saida) {
    return pbkdf2Rapido(senha, salt, iter, saida);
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

// Fotos padrão (ui/avatar.h): 5 animais em 2 fundos. Sorteia entre as menos usadas: primeiro um
// animal que ninguém tem, depois os mesmos no outro fundo.
constexpr int NUM_AVATARES = 10, NUM_ANIMAIS = 5;

uint8_t sortearAvatar() {
    int menor = 1000, n = 0;
    uint8_t opcoes[NUM_AVATARES];
    for (int a = 0; a < NUM_AVATARES; a++) {
        int peso = 0;
        for (int i = 0; i < g_n; i++) {
            const int v = g_reg[i].c.avatar;
            peso += v == a ? 20 : v % NUM_ANIMAIS == a % NUM_ANIMAIS ? 1 : 0;
        }
        if (peso < menor) { menor = peso; n = 0; }
        if (peso == menor) opcoes[n++] = a;
    }
    return opcoes[esp_random() % n];
}

// As pastas da conta. No C: (core/drives.h) cada pasta ocupa 8 KB, então lá só a conta em uso
// tem todas; no cartão, todas as contas têm as suas.
void criarPastasConta(const char* id, bool noC) {
    char c[64];
    if (hal::sdMontado())
        for (const char* s : {"/data", "/documentos/textos", "/documentos/gravacoes"}) {
            snprintf(c, sizeof(c), "/usuarios/%s%s", id, s);
            arquivos::criarPastas(c);
        }
    if (!noC || !drives::cMontado()) return;
    for (const char* s : {"/config", "/tmp", "/sessao"}) {
        snprintf(c, sizeof(c), "/usuarios/%s%s", id, s);
        arquivos::criarPastas(c);
    }
    // Os Documentos também no C: (2026-12-21), para a pessoa gravar na memória interna.
    snprintf(c, sizeof(c), "/usuarios/%s/documentos", id);
    if (!drives::existeEm(drives::c(), c)) drives::c().mkdir(c);
}

// Tira do C: as pastas vazias da conta (o rmdir recusa as que têm algo dentro).
void enxugarPastas(const char* id) {
    if (!drives::cMontado()) return;
    char c[64];
    snprintf(c, sizeof(c), "/usuarios/%s", id);
    if (!drives::existeEm(drives::c(), c)) return;  // já não tem nada: o normal com muitas contas
    for (const char* s : {"/tmp", "/sessao", "/documentos", "/config", ""}) {
        snprintf(c, sizeof(c), "/usuarios/%s%s", id, s);
        if (drives::existeEm(drives::c(), c)) drives::c().rmdir(c);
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
    const int gravadas = min((int)g_nvs.getUChar("n", 0), MAXIMO);
    const bool antigo = gravadas && g_nvs.isKey("c0id");  // só some depois de tudo passado
    g_n = 0;
    char k[16];
    uint8_t b[TAM_MAX_REG];
    for (int i = 0; i < gravadas; i++) {
        if (antigo) { lerAntiga(i, g_reg[g_n++]); continue; }
        snprintf(k, sizeof(k), "a%d", i);
        const size_t n = g_nvs.isKey(k) ? g_nvs.getBytes(k, b, sizeof(b)) : 0;
        if (desempacotar(b, n, g_reg[g_n])) g_n++;
        else Serial.printf("[contas] ERRO: a conta %d nao foi lida\n", i);
    }
    memset(b, 0, sizeof(b));
    g_nvs.end();
    if (antigo && salvar()) {  // passa para o formato novo e só então apaga o antigo
        g_nvs.begin("contas", false);
        for (int i = 0; i < gravadas; i++)
            for (const char* campo : {"id", "nm", "ad", "av", "sl", "hs", "it"}) {
                chave(k, i, campo);
                if (g_nvs.isKey(k)) g_nvs.remove(k);
            }
        g_nvs.end();
        Serial.println("[contas] passadas para o formato novo");
    }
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
        r.iter = ITERACOES;
        if (!calcularHash(senha, r.salt, r.iter, r.hash)) return -1;
    }
    g_n++;
    if (!salvar()) { g_n--; return -1; }
    criarPastasConta(r.c.id, false);  // as do C: quando ela entrar
    Serial.printf("[contas] criada '%s' (%s, avatar %d, %s)\n", r.c.id, r.c.admin ? "admin" : "usuario",
                  r.c.avatar, r.c.temSenha ? "com senha" : "sem senha");
    return g_n - 1;
}

bool definirSenha(int i, const char* senha) {
    if (i < 0 || i >= g_n) return false;
    Registro& r = g_reg[i];
    const Registro antes = r;
    r.c.temSenha = senha && *senha;
    if (r.c.temSenha) {
        esp_fill_random(r.salt, TAM_SALT);  // salt novo a cada senha nova
        r.iter = ITERACOES;
        if (!calcularHash(senha, r.salt, r.iter, r.hash)) { r = antes; return false; }
    } else {
        memset(r.salt, 0, TAM_SALT);
        memset(r.hash, 0, TAM_HASH);
        r.iter = 0;
    }
    r.falhas = 0;
    r.liberaEm = 0;
    if (!salvar()) { r = antes; return false; }  // senão a senha de antes voltaria no próximo boot
    Serial.printf("[contas] '%s': senha %s\n", r.c.id, r.c.temSenha ? "definida" : "removida");
    return true;
}

bool renomear(int i, const char* nome) {
    if (i < 0 || i >= g_n || !nome || !*nome) return false;
    const Conta antes = g_reg[i].c;
    strlcpy(g_reg[i].c.nome, nome, sizeof(g_reg[i].c.nome));
    if (salvar()) return true;
    g_reg[i].c = antes;
    return false;
}

int administradores() {
    int n = 0;
    for (int j = 0; j < g_n; j++) n += g_reg[j].c.admin;
    return n;
}

bool definirAdmin(int i, bool admin) {
    if (i < 0 || i >= g_n) return false;
    if (!admin && g_reg[i].c.admin && administradores() <= 1) return false;
    const bool antes = g_reg[i].c.admin;
    g_reg[i].c.admin = admin;
    if (salvar()) return true;
    g_reg[i].c.admin = antes;
    return false;
}

bool apagar(int i) {
    if (i < 0 || i >= g_n) return false;
    // Sempre sobra pelo menos um administrador.
    if (g_reg[i].c.admin) {
        int admins = 0;
        for (int j = 0; j < g_n; j++) admins += g_reg[j].c.admin;
        if (admins <= 1) return false;
    }
    bluetooth::esquecerConta(g_reg[i].c.id);
    char caminho[48];
    snprintf(caminho, sizeof(caminho), "/usuarios/%s", g_reg[i].c.id);
    // Nos dois discos, inclusive os Documentos do C:.
    if (hal::sdMontado() && SD.exists(caminho)) drives::apagarPasta(SD, caminho);
    if (drives::cMontado() && drives::existeEm(drives::c(), caminho)) drives::apagarPasta(drives::c(), caminho);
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
    bool ok = calcularHash(senha ? senha : "", r.salt, r.iter, h) && iguais(h, r.hash, TAM_HASH);
    Serial.printf("[contas] senha conferida em %lu ms: %s\n", millis() - t0, ok ? "certa" : "errada");
    memset(h, 0, sizeof(h));
    if (ok) {
        r.falhas = 0;
        r.liberaEm = 0;
        // Hash de uma versão antiga: refaz com o número de repetições de agora (e um salt novo).
        if (r.iter < ITERACOES) {
            uint8_t sal[TAM_SALT];
            esp_fill_random(sal, TAM_SALT);
            if (calcularHash(senha ? senha : "", sal, ITERACOES, h)) {
                memcpy(r.salt, sal, TAM_SALT);
                memcpy(r.hash, h, TAM_HASH);
                r.iter = ITERACOES;
                salvar();
                Serial.printf("[contas] '%s': hash refeito com %lu repeticoes\n", r.c.id, (unsigned long)ITERACOES);
            }
            memset(h, 0, sizeof(h));
        }
    } else {
        r.falhas++;
        r.liberaEm = millis() + esperaPara(r.falhas);
    }
    return ok;
}

void criarPastas(const char* id) { criarPastasConta(id, true); }

void enxugar(const char* menos) {
    const uint32_t t0 = millis();
    for (int i = 0; i < g_n; i++)
        if (!menos || strcmp(g_reg[i].c.id, menos)) enxugarPastas(g_reg[i].c.id);
    Serial.printf("[contas] pastas vazias conferidas em %lu ms\n", millis() - t0);
}

}  // namespace contas
