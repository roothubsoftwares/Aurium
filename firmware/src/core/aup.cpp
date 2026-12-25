#include "aup.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include <memory>
#include "esp_task_wdt.h"
#include "mbedtls/sha256.h"
#include "../hal/hal.h"
#include "apps.h"
#include "assinatura.h"
#include "config.h"
#include "drives.h"

namespace aup {

namespace {

constexpr size_t MAX_SIG = 640;
constexpr size_t MAX_LISTA = 30 * 1024;  // 200 arquivos com caminhos de 64 caracteres
constexpr size_t MAX_MANIFESTO = 4096;
constexpr uint32_t MAX_ARQUIVO = 4u * 1024 * 1024;
constexpr int MAX_ARQUIVOS = 200;
constexpr size_t MAX_CAMINHO = 64;
constexpr size_t BLOCO = 2048;
constexpr uint32_t FOLGA_C = 64 * 1024;  // o C: também guarda as configurações: nunca encher

using Mem = std::unique_ptr<char, decltype(&free)>;
Mem alocar(size_t n) { return Mem((char*)malloc(n), &free); }

// Conferir um pacote (Ed25519 + FAT + JSON) gasta uns 6 KB de pilha, e a tarefa principal só tem
// 8 KB, que as telas já usam: estourava (2026-12-21). fn roda numa tarefa própria, que some no
// fim; enquanto isso a principal só espera, cuida do watchdog e desenha o progresso.
constexpr uint32_t PILHA = 12 * 1024;
volatile uint32_t g_feito = 0, g_total = 0;

template <typename F>
bool emTarefa(F fn, Progresso prog = nullptr) {
    struct Ctx {
        F* fn;
        SemaphoreHandle_t fim;
        uint32_t sobrou;
    } ctx = {&fn, xSemaphoreCreateBinary(), 0};
    if (!ctx.fim) return false;
    g_feito = g_total = 0;
    const auto corpo = [](void* p) {
        Ctx* c = (Ctx*)p;
        (*c->fn)();
        c->sobrou = uxTaskGetStackHighWaterMark(nullptr);
        xSemaphoreGive(c->fim);
        vTaskDelete(nullptr);
    };
    const bool criada = xTaskCreatePinnedToCore(corpo, "aup", PILHA, &ctx, 1, nullptr, 1) == pdPASS;
    if (criada) {
        while (xSemaphoreTake(ctx.fim, pdMS_TO_TICKS(30)) != pdTRUE) {
            esp_task_wdt_reset();
            if (prog && g_total) prog(g_feito, g_total);
        }
        if (prog && g_total) prog(g_feito, g_total);
        if (ctx.sobrou < 2048) Serial.printf("[aup] pilha da tarefa quase no fim: sobraram %u bytes\n", (unsigned)ctx.sobrou);
    } else {
        Serial.println("[aup] sem memoria para a tarefa");
    }
    vSemaphoreDelete(ctx.fim);
    return criada;
}

fs::FS& discoDe(bool noC) { return noC ? drives::c() : (fs::FS&)SD; }

void sha256(const void* dados, size_t n, uint8_t* out) { mbedtls_sha256_ret((const uint8_t*)dados, n, out, 0); }

int hexDigito(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// Partes com letras sem acento, números, _, - e .; nenhuma vazia nem começando com "."
// (o que também barra "..", o "/" no começo e o "\").
bool caminhoSeguro(const char* c, size_t n) {
    if (!n || n > MAX_CAMINHO) return false;
    bool inicio = true;
    for (size_t i = 0; i < n; i++) {
        const char k = c[i];
        if (k == '/') {
            if (inicio) return false;
            inicio = true;
            continue;
        }
        const bool ok = isalnum((uint8_t)k) || k == '_' || k == '-' || (k == '.' && !inicio);
        if (!ok || (uint8_t)k >= 0x80) return false;
        inicio = false;
    }
    return !inicio;
}

bool idSeguro(const char* id) {
    const size_t n = strlen(id);
    if (!n || n > 23) return false;
    for (const char* p = id; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_')) return false;
    return true;
}

bool versaoSegura(const char* v) {
    int partes = 0, digitos = 0;
    for (const char* p = v;; p++) {
        if (*p >= '0' && *p <= '9') { if (++digitos > 4) return false; continue; }
        if (!digitos || (*p && *p != '.')) return false;
        partes++;
        digitos = 0;
        if (!*p) return partes == 3;
    }
}

// Uma linha do ARQUIVOS: "<sha256> <tamanho> <caminho>\n".
struct Linha {
    uint8_t sha[32];
    uint32_t tam;
    const char* caminho;
    size_t nCaminho;
};

// Lê a linha em p e avança. Falso no fim ou fora do formato (aí p não chega ao fim).
bool proximaLinha(const char*& p, const char* fim, Linha& l) {
    const char* q = (const char*)memchr(p, '\n', fim - p);
    if (!q || q - p < 68) return false;
    for (int i = 0; i < 32; i++) {
        const int a = hexDigito(p[2 * i]), b = hexDigito(p[2 * i + 1]);
        if (a < 0 || b < 0) return false;
        l.sha[i] = a << 4 | b;
    }
    if (p[64] != ' ') return false;
    const char* s = p + 65;
    uint32_t t = 0;
    int dig = 0;
    while (s < q && *s >= '0' && *s <= '9' && dig < 8) { t = t * 10 + (*s++ - '0'); dig++; }
    if (!dig || s >= q || *s != ' ' || t > MAX_ARQUIVO) return false;
    l.tam = t;
    l.caminho = s + 1;
    l.nCaminho = q - l.caminho;
    if (!caminhoSeguro(l.caminho, l.nCaminho)) return false;
    p = q + 1;
    return true;
}

// O índice de um caminho na lista, ou -1.
int procurarLinha(const char* lista, size_t n, const char* caminho, Linha& l) {
    const char *p = lista, *fim = lista + n;
    const size_t tam = strlen(caminho);
    for (int i = 0; proximaLinha(p, fim, l); i++)
        if (l.nCaminho == tam && !memcmp(l.caminho, caminho, tam)) return i;
    return -1;
}

bool ehControle(const char* n) { return !strcasecmp(n, "SIGNATURE") || !strcasecmp(n, "ARQUIVOS"); }

// A assinatura vale para esta lista? Preenche o manifesto da assinatura.
bool assinaturaConfere(const char* sig, const char* lista, size_t nLista, assinatura::Manifesto& m) {
    if (assinatura::conferirTexto(sig, &m) != assinatura::Resultado::Ok) return false;
    if (strcmp(m.tipo, "app") || m.tamanho != nLista) return false;
    uint8_t h[32];
    sha256(lista, nLista, h);
    return !memcmp(h, m.sha256, 32);
}

// O cabeçalho de uma entrada do zip.
struct Entrada {
    char nome[MAX_CAMINHO + 1];
    uint32_t tam;
};
enum class Leitura { Entrada, Fim, Erro };

uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
uint16_t le16(const uint8_t* p) { return p[0] | p[1] << 8; }

Leitura lerEntrada(File& f, Entrada& e) {
    uint8_t h[30];
    if (f.read(h, 4) != 4) return Leitura::Erro;
    if (le32(h) == 0x02014b50) return Leitura::Fim;  // o índice do zip: acabaram os arquivos
    if (le32(h) != 0x04034b50 || f.read(h + 4, 26) != 26) return Leitura::Erro;
    const uint16_t flags = le16(h + 6), metodo = le16(h + 8), nNome = le16(h + 26), nExtra = le16(h + 28);
    e.tam = le32(h + 22);
    // Sem compressão, sem criptografia e com o tamanho no próprio cabeçalho.
    if (metodo != 0 || (flags & 0x0009) || le32(h + 18) != e.tam || e.tam > MAX_ARQUIVO) return Leitura::Erro;
    if (!nNome || nNome > MAX_CAMINHO || nExtra) return Leitura::Erro;
    if (f.read((uint8_t*)e.nome, nNome) != nNome) return Leitura::Erro;
    e.nome[nNome] = 0;
    return caminhoSeguro(e.nome, nNome) ? Leitura::Entrada : Leitura::Erro;
}

bool lerInteiro(File& f, char* buf, size_t n) {
    if (f.read((uint8_t*)buf, n) != n) return false;
    buf[n] = 0;
    return true;
}

Resultado lerManifesto(const char* txt, size_t n, Info& info) {
    JsonDocument doc;
    if (deserializeJson(doc, txt, n)) return Resultado::Danificado;
    const char* id = doc["id"] | "";
    const char* versao = doc["versao"] | "";
    const char* minima = doc["aurium_min"] | "0.0.0";
    const char* en = doc["nome"]["en"] | "";
    if (!idSeguro(id) || !versaoSegura(versao) || !versaoSegura(minima) || !*en) return Resultado::Danificado;
    strlcpy(info.id, id, sizeof(info.id));
    strlcpy(info.versao, versao, sizeof(info.versao));
    strlcpy(info.auriumMin, minima, sizeof(info.auriumMin));
    static const char* const COD[3] = {"pt", "en", "es"};
    for (int l = 0; l < 3; l++) strlcpy(info.nome[l], doc["nome"][COD[l]] | en, sizeof(info.nome[l]));
    strlcpy(info.autor, doc["autor"] | "?", sizeof(info.autor));
    strlcpy(info.cor, doc["cor"] | "", sizeof(info.cor));
    info.memoriaKb = doc["memoria_kb"] | 0;
    if (!doc["permissoes"].is<JsonArrayConst>()) return Resultado::Danificado;
    for (JsonVariantConst v : doc["permissoes"].as<JsonArrayConst>()) {
        const char* p = v | "";
        int i = 0;
        while (i < N_PERMISSOES && strcmp(p, PERMISSOES[i])) i++;
        // Uma permissão que o sistema não conhece não teria como aparecer na confirmação.
        if (i == N_PERMISSOES) return Resultado::Danificado;
        info.permissoes |= 1 << i;
    }
    if (apps::nativo(info.id)) return Resultado::IdReservado;
    if (compararVersoes(info.auriumMin, AURIUM_VERSAO) > 0) return Resultado::SistemaAntigo;
    return Resultado::Ok;
}

// Cria as pastas que faltam até o arquivo (o destino já existe).
void criarPastasAte(fs::FS& fs, char* caminho, size_t aPartir) {
    for (char* s = caminho + aPartir; *s; s++) {
        if (*s != '/') continue;
        *s = 0;
        if (!drives::existeEm(fs, caminho)) fs.mkdir(caminho);
        *s = '/';
    }
}

bool gravarArquivo(fs::FS& fs, const char* pasta, const char* nome, const char* dados, size_t n) {
    char c[128];
    snprintf(c, sizeof(c), "%s/%s", pasta, nome);
    File d = fs.open(c, FILE_WRITE);
    if (!d) return false;
    const bool ok = d.write((const uint8_t*)dados, n) == n;
    d.close();
    return ok;
}

// --- Projeto do UIFlow2 solto (.py) -----------------------------------------------------
constexpr uint32_t MAX_PY = 48 * 1024;

bool terminaCom(const char* s, const char* fim) {
    const size_t n = strlen(s), f = strlen(fim);
    return n > f && !strcasecmp(s + n - f, fim);
}

// O tamanho da terminação de um projeto Python, ou 0.
size_t fimPy(const char* nome) {
    return terminaCom(nome, ".py.txt") ? 7 : terminaCom(nome, ".py") ? 3 : 0;
}

// Os módulos do motor (lib/mpy/genhdr/moduledefs.h; conferir ao mudar a lista de lá).
bool moduloExiste(const char* m) {
    static const char* const TEM[] = {"M5", "array", "builtins", "cmath", "collections", "errno", "gc",
                                      "hardware", "io", "json", "math", "micropython", "os", "random", "struct",
                                      "sys", "time", "utility"};
    for (const char* t : TEM) if (!strcmp(m, t)) return true;
    return false;
}

void anotarFalta(const char* m, Info& info) {
    for (char* p = info.faltam; (p = strstr(p, m)); p++) {  // já está na lista?
        const char d = p[strlen(m)];
        if ((p == info.faltam || p[-1] == ' ') && (!d || d == ',')) return;
    }
    if (strlen(info.faltam) + strlen(m) + 3 > sizeof(info.faltam)) return;
    if (info.faltam[0]) strlcat(info.faltam, ", ", sizeof(info.faltam));
    strlcat(info.faltam, m, sizeof(info.faltam));
}

// "import a, b.c as d" e "from a import b": anota os que o Aurium não tem.
void olharImport(const char* p, Info& info) {
    while (*p == ' ' || *p == '\t') p++;
    const bool from = !strncmp(p, "from ", 5);
    if (!from && strncmp(p, "import ", 7)) return;
    p += from ? 5 : 7;
    for (;;) {
        while (*p == ' ') p++;
        char m[24];
        size_t n = 0;
        while (isalnum((uint8_t)*p) || *p == '_') { if (n < sizeof(m) - 1) m[n++] = *p; p++; }
        m[n] = 0;
        if (n && !moduloExiste(m)) anotarFalta(m, info);
        while (*p && *p != ',' && *p != '#' && *p != ';') p++;
        if (from || *p != ',') return;
        p++;
    }
}

// Lê o .py inteiro, aos poucos. Com "destino", grava o main.py e o manifest.json.
Resultado percorrerPy(fs::FS& fs, const char* arquivo, size_t nFim, Info& info, fs::FS* destino, const char* pasta) {
    File f = fs.open(arquivo, FILE_READ);
    if (!f || f.isDirectory()) return Resultado::SemArquivo;
    const uint32_t tam = f.size();
    if (!tam || tam > MAX_PY) return Resultado::Danificado;
    if (!config::aparelho().modoDesenvolvedor) return Resultado::NaoAssinado;

    // O nome vem do arquivo; o id, das letras dele mais 4 dígitos do nome inteiro, para
    // "Olá" e "Ola" (ou dois nomes só com acentos) não serem o mesmo app.
    const char* b = strrchr(arquivo, '/');
    b = b ? b + 1 : arquivo;
    const size_t nNome = strlen(b) - nFim;
    uint32_t h = 2166136261u;
    size_t k = 3;
    strlcpy(info.id, "py_", sizeof(info.id));
    for (size_t i = 0; i < nNome; i++) {
        const char c = tolower((uint8_t)b[i]);
        h = (h ^ (uint8_t)c) * 16777619u;
        if (((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) && k < 17) info.id[k++] = c;
    }
    snprintf(info.id + k, sizeof(info.id) - k, "_%04x", (unsigned)(h & 0xFFFF));
    size_t n = nNome < sizeof(info.nome[0]) - 1 ? nNome : sizeof(info.nome[0]) - 1;
    while (n && n < nNome && ((uint8_t)b[n] & 0xC0) == 0x80) n--;  // não corta um acento no meio
    for (auto& nome : info.nome) { memcpy(nome, b, n); nome[n] = 0; }
    strlcpy(info.autor, "UIFlow2", sizeof(info.autor));
    strlcpy(info.versao, "1.0.0", sizeof(info.versao));
    strlcpy(info.cor, "#7B52F4", sizeof(info.cor));
    info.projeto = true;
    info.arquivos = 2;
    info.tamanho = tam;
    info.noDisco = (tam + 4095) / 4096 * 4096 + 4 * 4096;

    char c[128];
    File d;
    if (destino) {
        snprintf(c, sizeof(c), "%s/main.py", pasta);
        d = destino->open(c, FILE_WRITE);
        if (!d) return Resultado::ErroGravacao;
    }
    Mem buf = alocar(BLOCO);
    if (!buf) return Resultado::SemMemoria;
    char linha[96];
    size_t nl = 0;
    bool longa = false, temTexto = false;
    for (uint32_t lido = 0; lido < tam;) {
        const size_t q = tam - lido < BLOCO ? tam - lido : BLOCO;
        if (f.read((uint8_t*)buf.get(), q) != q) return Resultado::Danificado;
        const char* p = buf.get();
        size_t m = q;
        if (!lido && q >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3)) { p += 3; m -= 3; }  // a marca do Bloco de Notas
        if (memchr(p, 0, m)) return Resultado::Danificado;  // não é texto (ou é UTF-16)
        for (size_t i = 0; i < m; i++) {
            if (p[i] == '\n' || p[i] == '\r') {
                linha[nl] = 0;
                olharImport(linha, info);
                nl = 0;
                longa = false;
                continue;
            }
            temTexto |= p[i] != ' ' && p[i] != '\t';
            if (nl < sizeof(linha) - 1 && !longa) linha[nl++] = p[i];
            else longa = true;
        }
        if (d && d.write((const uint8_t*)p, m) != m) return Resultado::ErroGravacao;
        lido += q;
        g_feito = lido;
        g_total = tam;
    }
    linha[nl] = 0;
    olharImport(linha, info);
    if (!temTexto) return Resultado::Danificado;
    if (!destino) return Resultado::Ok;
    d.close();
    JsonDocument doc;
    doc["id"] = info.id;
    doc["nome"]["en"] = info.nome[1];
    doc["versao"] = info.versao;
    doc["autor"] = info.autor;
    doc["cor"] = info.cor;
    doc["permissoes"].to<JsonArray>();
    String s;
    serializeJson(doc, s);
    return gravarArquivo(*destino, pasta, "manifest.json", s.c_str(), s.length()) ? Resultado::Ok : Resultado::ErroGravacao;
}

// Lê o pacote do começo ao fim, conferindo tudo. Com "destino", grava os arquivos em
// <pasta> do disco ao mesmo tempo (o que é gravado é o que foi conferido).
Resultado percorrer(fs::FS& fs, const char* arquivo, Info& info, fs::FS* destino, const char* pasta) {
    memset(&info, 0, sizeof(info));
    if (!drives::existeEm(fs, arquivo)) return Resultado::SemArquivo;
    if (terminaCom(arquivo, ".m5f2")) return Resultado::SoBlocos;
    if (const size_t n = fimPy(arquivo)) return percorrerPy(fs, arquivo, n, info, destino, pasta);
    File f = fs.open(arquivo, FILE_READ);
    if (!f || f.isDirectory()) return Resultado::SemArquivo;

    // 1. SIGNATURE (se houver) e ARQUIVOS
    Entrada e;
    if (lerEntrada(f, e) != Leitura::Entrada) return Resultado::Danificado;
    Mem sig(nullptr, &free);
    size_t nSig = 0;
    if (!strcmp(e.nome, "SIGNATURE")) {
        nSig = e.tam;
        if (!nSig || nSig > MAX_SIG) return Resultado::AssinaturaInvalida;
        sig = alocar(nSig + 1);
        if (!sig) return Resultado::SemMemoria;
        if (!lerInteiro(f, sig.get(), nSig) || lerEntrada(f, e) != Leitura::Entrada) return Resultado::Danificado;
    }
    if (strcmp(e.nome, "ARQUIVOS") || !e.tam || e.tam > MAX_LISTA) return Resultado::Danificado;
    const size_t nLista = e.tam;
    Mem lista = alocar(nLista + 1);
    if (!lista) return Resultado::SemMemoria;
    if (!lerInteiro(f, lista.get(), nLista)) return Resultado::Danificado;

    // 2. A assinatura, antes de olhar o conteúdo
    assinatura::Manifesto m;
    if (sig) {
        if (!assinaturaConfere(sig.get(), lista.get(), nLista, m)) return Resultado::AssinaturaInvalida;
        info.assinado = true;
        info.chaveTeste = m.chaveTeste;
    } else if (!config::aparelho().modoDesenvolvedor) {
        return Resultado::NaoAssinado;
    }

    // 3. A lista inteira tem de estar no formato
    const char* p = lista.get();
    const char* fim = p + nLista;
    Linha l;
    bool temMain = false;
    while (p < fim) {
        if (!proximaLinha(p, fim, l) || ++info.arquivos > MAX_ARQUIVOS) return Resultado::Danificado;
        char nome[MAX_CAMINHO + 1];
        memcpy(nome, l.caminho, l.nCaminho);
        nome[l.nCaminho] = 0;
        if (ehControle(nome)) return Resultado::Danificado;
        temMain |= !strcmp(nome, "main.lua") || !strcmp(nome, "main.py");
        info.tamanho += l.tam;
        info.noDisco += (l.tam + 4095) / 4096 * 4096;
    }
    if (!temMain) return Resultado::Danificado;
    info.noDisco += 16 * 4096;  // as pastas, a lista e a assinatura

    // 4. Cada arquivo, na ordem do pacote: o manifesto vem primeiro
    uint8_t visto[MAX_ARQUIVOS / 8 + 1] = {0};
    int lidos = 0;
    uint32_t feito = 0;
    Mem buf = alocar(BLOCO);
    Mem man = alocar(MAX_MANIFESTO + 1);
    if (!buf || !man) return Resultado::SemMemoria;
    for (;;) {
        const Leitura r = lerEntrada(f, e);
        if (r == Leitura::Fim) break;
        if (r == Leitura::Erro) return Resultado::Danificado;
        const int i = procurarLinha(lista.get(), nLista, e.nome, l);
        if (i < 0 || (visto[i / 8] & (1 << (i % 8))) || l.tam != e.tam) return Resultado::Alterado;
        visto[i / 8] |= 1 << (i % 8);
        const bool manifesto = lidos == 0;
        if (manifesto && (strcmp(e.nome, "manifest.json") || e.tam > MAX_MANIFESTO)) return Resultado::Danificado;
        lidos++;
        if (!strcmp(e.nome, "icon.png")) { info.iconePos = f.position(); info.iconeTam = e.tam; }

        File d;
        if (destino) {
            char c[128];
            snprintf(c, sizeof(c), "%s/%s", pasta, e.nome);
            criarPastasAte(*destino, c, strlen(pasta) + 1);
            // Já existe: dois nomes que só mudam a maiúscula, iguais no cartão.
            if (drives::existeEm(*destino, c)) return Resultado::Danificado;
            d = destino->open(c, FILE_WRITE);
            if (!d) return Resultado::ErroGravacao;
        }
        mbedtls_sha256_context ctx;
        mbedtls_sha256_init(&ctx);
        mbedtls_sha256_starts_ret(&ctx, 0);
        uint32_t falta = e.tam;
        Resultado erro = Resultado::Ok;
        while (falta) {
            const size_t n = falta < BLOCO ? falta : BLOCO;
            if (f.read((uint8_t*)buf.get(), n) != n) { erro = Resultado::Danificado; break; }
            mbedtls_sha256_update_ret(&ctx, (const uint8_t*)buf.get(), n);
            if (manifesto) memcpy(man.get() + (e.tam - falta), buf.get(), n);
            if (d && d.write((const uint8_t*)buf.get(), n) != n) { erro = Resultado::ErroGravacao; break; }
            falta -= n;
            feito += n;
            g_feito = feito;
            g_total = info.tamanho;
        }
        uint8_t h[32];
        mbedtls_sha256_finish_ret(&ctx, h);
        mbedtls_sha256_free(&ctx);
        if (d) d.close();
        if (erro != Resultado::Ok) return erro;
        if (memcmp(h, l.sha, 32)) return Resultado::Alterado;
        if (manifesto) {
            const Resultado rm = lerManifesto(man.get(), e.tam, info);
            if (rm != Resultado::Ok) return rm;
            // A assinatura é deste app e desta versão, não de outro pacote.
            if (info.assinado && (strcmp(m.nome, info.id) || strcmp(m.versao, info.versao))) return Resultado::AssinaturaInvalida;
        }
    }
    if (lidos != info.arquivos) return Resultado::Alterado;  // falta arquivo da lista
    if (destino) {
        if (!gravarArquivo(*destino, pasta, "ARQUIVOS", lista.get(), nLista)) return Resultado::ErroGravacao;
        if (sig && !gravarArquivo(*destino, pasta, "SIGNATURE", sig.get(), nSig)) return Resultado::ErroGravacao;
    }
    return Resultado::Ok;
}

// A versão do app que está num disco. Falso se ele não está lá.
bool versaoEm(fs::FS& fs, const char* id, char* out, size_t tam) {
    char c[64];
    snprintf(c, sizeof(c), "/apps/%s/manifest.json", id);
    if (!drives::existeEm(fs, c)) return false;
    strlcpy(out, "?", tam);
    File f = fs.open(c, FILE_READ);
    if (!f) return true;
    JsonDocument doc;
    if (!deserializeJson(doc, f)) strlcpy(out, doc["versao"] | "?", tam);
    f.close();
    return true;
}

// Lê um arquivo pequeno inteiro. n recebe o tamanho.
Mem lerPequeno(fs::FS& fs, const char* caminho, size_t max, size_t& n) {
    n = 0;
    if (!drives::existeEm(fs, caminho)) return Mem(nullptr, &free);
    File f = fs.open(caminho, FILE_READ);
    if (!f || f.isDirectory() || f.size() == 0 || f.size() > max) return Mem(nullptr, &free);
    Mem b = alocar(f.size() + 1);
    if (b && lerInteiro(f, b.get(), f.size())) n = f.size();
    else b.reset();
    return b;
}

void recuperarDisco(fs::FS& fs) {
    File raiz = fs.open("/apps");
    if (!raiz || !raiz.isDirectory()) return;
    // Junta os nomes antes de mexer: mudar a pasta enquanto se lê confunde a FAT.
    String sobras[8];
    int n = 0;
    for (File d = raiz.openNextFile(); d && n < 8; d = raiz.openNextFile()) {
        const String nome = d.name();
        d.close();
        if (nome[0] == '.' && (nome.endsWith(".novo") || nome.endsWith(".velho"))) sobras[n++] = nome;
    }
    raiz.close();
    for (int i = 0; i < n; i++) {
        const String de = "/apps/" + sobras[i];
        if (sobras[i].endsWith(".velho")) {
            const String app = "/apps/" + sobras[i].substring(1, sobras[i].length() - 6);
            if (!drives::existeEm(fs, app.c_str())) {  // caiu entre tirar o antigo e pôr o novo
                Serial.printf("[aup] %s: volta a versao antiga\n", app.c_str());
                fs.rename(de.c_str(), app.c_str());
                continue;
            }
        }
        Serial.printf("[aup] apaga a sobra %s\n", de.c_str());
        drives::apagarPasta(fs, de.c_str());
    }
}

}  // namespace

bool abrivel(const char* nome) { return terminaCom(nome, ".aup") || fimPy(nome) || terminaCom(nome, ".m5f2"); }

int compararVersoes(const char* a, const char* b) {
    int va[3] = {0}, vb[3] = {0};
    sscanf(a, "%d.%d.%d", &va[0], &va[1], &va[2]);
    sscanf(b, "%d.%d.%d", &vb[0], &vb[1], &vb[2]);
    for (int i = 0; i < 3; i++)
        if (va[i] != vb[i]) return va[i] < vb[i] ? -1 : 1;
    return 0;
}

Resultado conferir(fs::FS& fs, const char* arquivo, Info& info, Progresso p) {
    const uint32_t t0 = millis();
    Resultado r = Resultado::SemMemoria;
    emTarefa([&] {
        r = percorrer(fs, arquivo, info, nullptr, nullptr);
        if (r != Resultado::Ok) return;
        // O C: vem primeiro: com o app nos dois discos, é o de lá que vale (core/apps.cpp).
        for (bool noC : {true, false}) {
            if (!versaoEm(discoDe(noC), info.id, info.versaoInstalada, sizeof(info.versaoInstalada))) continue;
            info.instalado = true;
            info.instaladoNoC = noC;
            break;
        }
    }, p);
    Serial.printf("[aup] conferir %s: %s (%lu ms)\n", arquivo, texto(r), millis() - t0);
    return r;
}

static Resultado instalarNaTarefa(fs::FS& fs, const char* arquivo, const Info& mostrado, bool noC) {
    if (noC ? !drives::cMontado() : !hal::sdMontado()) return Resultado::ErroGravacao;
    fs::FS& disco = discoDe(noC);
    if (noC && drives::cTotal() - drives::cUsado() < (uint64_t)mostrado.noDisco + FOLGA_C) return Resultado::SemEspaco;

    char app[40], novo[48], velho[48];
    snprintf(app, sizeof(app), "/apps/%s", mostrado.id);
    snprintf(novo, sizeof(novo), "/apps/.%s.novo", mostrado.id);
    snprintf(velho, sizeof(velho), "/apps/.%s.velho", mostrado.id);
    const uint32_t t0 = millis();
    if (!drives::existeEm(disco, "/apps")) disco.mkdir("/apps");
    if (drives::existeEm(disco, novo)) drives::apagarPasta(disco, novo);
    if (!disco.mkdir(novo)) return Resultado::ErroGravacao;

    Info lido;
    Resultado r = percorrer(fs, arquivo, lido, &disco, novo);
    // O arquivo foi trocado entre a confirmação e agora?
    if (r == Resultado::Ok && (strcmp(lido.id, mostrado.id) || strcmp(lido.versao, mostrado.versao) ||
                               lido.permissoes != mostrado.permissoes || lido.assinado != mostrado.assinado))
        r = Resultado::Alterado;
    if (r == Resultado::Ok) {
        const bool havia = drives::existeEm(disco, app);
        if (havia && drives::existeEm(disco, velho)) drives::apagarPasta(disco, velho);
        if (havia && !disco.rename(app, velho)) r = Resultado::ErroGravacao;
        else if (!disco.rename(novo, app)) {
            if (havia) disco.rename(velho, app);
            r = Resultado::ErroGravacao;
        } else if (havia) drives::apagarPasta(disco, velho);
    }
    if (r != Resultado::Ok) drives::apagarPasta(disco, novo);
    Serial.printf("[aup] instalar %s %s no %s: %s (%lu ms)\n", mostrado.id, mostrado.versao, noC ? "C:" : "cartao",
                  texto(r), millis() - t0);
    return r;
}

Resultado instalar(fs::FS& fs, const char* arquivo, const Info& mostrado, bool noC, Progresso p) {
    Resultado r = Resultado::SemMemoria;
    emTarefa([&] { r = instalarNaTarefa(fs, arquivo, mostrado, noC); }, p);
    apps::recarregar();
    return r;
}

bool versaoInstalada(const char* id, char* out, size_t tam) {
    for (bool noC : {true, false})
        if ((noC ? drives::cMontado() : hal::sdMontado()) && versaoEm(discoDe(noC), id, out, tam)) return true;
    return false;
}

void recuperar() {
    if (drives::cMontado()) recuperarDisco(drives::c());
    if (hal::sdMontado()) recuperarDisco(SD);
}

static bool appAssinadoNaTarefa(fs::FS& fs, const char* id) {
    char c[64];
    size_t nSig, nLista, nMan;
    snprintf(c, sizeof(c), "/apps/%s/SIGNATURE", id);
    Mem sig = lerPequeno(fs, c, MAX_SIG, nSig);
    if (!sig) return false;
    snprintf(c, sizeof(c), "/apps/%s/ARQUIVOS", id);
    Mem lista = lerPequeno(fs, c, MAX_LISTA, nLista);
    if (!lista) return false;
    assinatura::Manifesto m;
    // Assinado para este id: copiar a pasta com outro nome não vale.
    if (!assinaturaConfere(sig.get(), lista.get(), nLista, m) || strcmp(m.nome, id)) return false;
    snprintf(c, sizeof(c), "/apps/%s/manifest.json", id);
    Mem man = lerPequeno(fs, c, MAX_MANIFESTO, nMan);
    Linha l;
    uint8_t h[32];
    if (!man || procurarLinha(lista.get(), nLista, "manifest.json", l) < 0 || l.tam != nMan) return false;
    sha256(man.get(), nMan, h);
    return !memcmp(h, l.sha, 32);
}

bool appAssinado(fs::FS& fs, const char* id) {
    char c[64];
    snprintf(c, sizeof(c), "/apps/%s/SIGNATURE", id);
    if (!drives::existeEm(fs, c)) return false;  // o comum: nem cria a tarefa
    // Sem RAM para conferir agora, na lista de apps vale o resultado da última vez neste boot. O código é
    // conferido de novo ao abrir.
    static uint32_t certos[32];
    uint32_t quem = 2166136261u;
    for (const char* p = id; *p; p++) quem = (quem ^ (uint8_t)*p) * 16777619u;
    uint32_t* lugar = nullptr;
    for (uint32_t& v : certos) {
        if (v == quem) { lugar = &v; break; }
        if (!v && !lugar) lugar = &v;
    }
    bool ok = false;
    if (!emTarefa([&] { ok = appAssinadoNaTarefa(fs, id); })) return lugar && *lugar == quem;
    if (lugar) *lugar = ok ? quem : 0;
    return ok;
}

static bool conteudoConfereNaTarefa(fs::FS& fs, const char* id, const char* rel, const uint8_t* dados, size_t n) {
    char c[64];
    size_t nSig, nLista;
    // A lista é relida e conferida de novo: o cartão pode ter mudado desde que o app apareceu.
    snprintf(c, sizeof(c), "/apps/%s/SIGNATURE", id);
    Mem sig = lerPequeno(fs, c, MAX_SIG, nSig);
    snprintf(c, sizeof(c), "/apps/%s/ARQUIVOS", id);
    Mem lista = lerPequeno(fs, c, MAX_LISTA, nLista);
    assinatura::Manifesto m;
    if (!sig || !lista || !assinaturaConfere(sig.get(), lista.get(), nLista, m) || strcmp(m.nome, id)) return false;
    Linha l;
    if (procurarLinha(lista.get(), nLista, rel, l) < 0 || l.tam != n) return false;
    uint8_t h[32];
    sha256(dados, n, h);
    return !memcmp(h, l.sha, 32);
}

static int codigosNaTarefa(fs::FS& fs, const char* id, Codigo* out, int max) {
    char c[64];
    size_t nSig, nLista;
    snprintf(c, sizeof(c), "/apps/%s/SIGNATURE", id);
    Mem sig = lerPequeno(fs, c, MAX_SIG, nSig);
    snprintf(c, sizeof(c), "/apps/%s/ARQUIVOS", id);
    Mem lista = lerPequeno(fs, c, MAX_LISTA, nLista);
    assinatura::Manifesto m;
    if (!sig || !lista || !assinaturaConfere(sig.get(), lista.get(), nLista, m) || strcmp(m.nome, id)) return -1;
    const char *p = lista.get(), *fim = p + nLista;
    Linha l;
    int n = 0;
    while (n < max && proximaLinha(p, fim, l)) {
        if (l.nCaminho < 5 || l.nCaminho >= sizeof(out->nome) || memcmp(l.caminho + l.nCaminho - 4, ".lua", 4)) continue;
        memcpy(out[n].nome, l.caminho, l.nCaminho);
        out[n].nome[l.nCaminho] = 0;
        out[n].tam = l.tam;
        memcpy(out[n].sha, l.sha, 32);
        n++;
    }
    return n;
}

int codigosAssinados(fs::FS& fs, const char* id, Codigo* out, int max) {
    int n = -1;
    emTarefa([&] { n = codigosNaTarefa(fs, id, out, max); });
    return n;
}

bool conteudoConfere(fs::FS& fs, const char* id, const char* rel, const uint8_t* dados, size_t n) {
    bool ok = false;
    emTarefa([&] { ok = conteudoConfereNaTarefa(fs, id, rel, dados, n); });
    return ok;
}

const char* texto(Resultado r) {
    switch (r) {
        case Resultado::Ok: return "ok";
        case Resultado::SemArquivo: return "arquivo nao existe";
        case Resultado::Danificado: return "PACOTE DANIFICADO";
        case Resultado::AssinaturaInvalida: return "ASSINATURA INVALIDA";
        case Resultado::Alterado: return "CONTEUDO ALTERADO";
        case Resultado::NaoAssinado: return "nao assinado (ligue o modo desenvolvedor)";
        case Resultado::IdReservado: return "id de um app do sistema";
        case Resultado::SistemaAntigo: return "precisa de um Aurium OS mais novo";
        case Resultado::SemEspaco: return "sem espaco";
        case Resultado::ErroGravacao: return "erro de gravacao";
        case Resultado::SemMemoria: return "sem memoria";
        case Resultado::SoBlocos: return "so tem os blocos, sem o codigo Python";
    }
    return "?";
}

}  // namespace aup
