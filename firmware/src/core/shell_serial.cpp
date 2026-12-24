#include "shell_serial.h"
#include "bluetooth.h"
#include "shell.h"

#include <Arduino.h>
#include <SD.h>
#include "drives.h"
#include "ota.h"
#include "esp_task_wdt.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../ui/ponteiro.h"
#include "hid_mouse.h"
#include "receptor.h"
#include <Preferences.h>
#include "arquivos.h"
#include "config.h"
#include "contas.h"
#include "mbedtls/base64.h"
#include "relogio.h"
#include "memoria.h"
#include "m5remote.h"
#include "../ui/tela_setup.h"
#include "../ui/popup.h"
#include "../ui/barra.h"

namespace shell_serial {

namespace {

char g_linha[128];
size_t g_tam = 0;

// Envio de arquivos pela serial (base do "aurium push", 12.5). Só no modo desenvolvedor
// e só dentro de /apps/: é por aqui que um app não assinado chega ao aparelho.
File g_envio;
size_t g_enviados = 0;

bool caminhoPermitido(const char* c) {
    // /instalar/ também (2026-12-21): o pacote do sistema para o Aurium Update (core/ota.h).
    return c && (!strncmp(c, "/apps/", 6) || !strncmp(c, "/instalar/", 10)) && !strstr(c, "..") && strlen(c) < 96;
}

void criarPastas(const char* caminho) {
    char p[96];
    strlcpy(p, caminho, sizeof(p));
    for (char* s = p + 1; *s; s++) {
        if (*s != '/') continue;
        *s = 0;
        if (!SD.exists(p)) SD.mkdir(p);
        *s = '/';
    }
}

void cmdArquivo(const char* cmd, const char* arg) {
    if (!shell::liberado()) { Serial.println("erro: ligue o modo desenvolvedor"); return; }
    if (!hal::sdMontado()) { Serial.println("erro: sd nao montado"); return; }
    if (!strcmp(cmd, "arq-abrir")) {
        if (!caminhoPermitido(arg)) { Serial.println("erro: caminho fora de /apps/"); return; }
        if (g_envio) g_envio.close();
        criarPastas(arg);
        g_envio = SD.open(arg, FILE_WRITE);
        g_enviados = 0;
        Serial.println(g_envio ? "ok" : "erro: nao abriu");
    } else if (!strcmp(cmd, "arq-b64")) {
        if (!g_envio) { Serial.println("erro: nenhum arquivo aberto"); return; }
        // "arq-b64 @<posição> <dados>": o PC pode repetir um pedaço sem resposta; um que já
        // foi gravado só responde "ok" de novo.
        long pos = -1;
        if (arg && arg[0] == '@') {
            pos = atol(arg + 1);
            arg = strchr(arg, ' ');
            if (!arg) { Serial.println("erro: formato"); return; }
            arg++;
        }
        uint8_t buf[96];
        size_t n = 0;
        if (mbedtls_base64_decode(buf, sizeof(buf), &n, (const uint8_t*)arg, strlen(arg)) != 0) {
            Serial.println("erro: base64");
            return;
        }
        if (pos >= 0 && (size_t)pos != g_enviados) {
            if ((size_t)pos + n <= g_enviados) { Serial.println("ok"); return; }  // repetido
            Serial.printf("erro: posicao %ld, esperada %u\n", pos, (unsigned)g_enviados);
            return;
        }
        if (g_envio.write(buf, n) != n) { Serial.println("erro: gravacao"); return; }
        g_enviados += n;
        Serial.println("ok");
    } else if (!strcmp(cmd, "arq-bin")) {
        // Modo binário (2026-12-21): "arq-bin <bytes>", e o PC manda blocos de até 4 KB, cada
        // um seguido do CRC-32 dele (4 bytes, little-endian). Cada bloco certo responde
        // "ok <total>"; um com CRC errado, "erro crc" (o PC manda de novo). 3 s sem dados encerra.
        if (!g_envio) { Serial.println("erro: nenhum arquivo aberto"); return; }
        // "arq-bin <bytes> [bloco]": a USB do aparelho descarta o que passa do buffer de
        // recepção, então o bloco é pequeno (padrão 192: com a posição e o CRC, cabe no buffer de 256 bytes do HWCDC).
        const long total = arg ? atol(arg) : 0;
        if (total <= 0) { Serial.println("erro: tamanho"); return; }
        const char* sb = strchr(arg, ' ');
        size_t BLOCO = sb ? (size_t)atol(sb + 1) : 192;
        if (BLOCO < 64 || BLOCO > 4096) BLOCO = 192;
        uint8_t* buf = (uint8_t*)malloc(BLOCO + 8);
        if (!buf) { Serial.println("erro: memoria"); return; }
        Serial.println("ok");
        const uint32_t t0 = millis();
        // Cada bloco: a posição (4 bytes), os dados e o CRC-32 dos dois (4 bytes). Um bloco
        // repetido (a resposta se perdeu) só é confirmado de novo; um pedaço que parou no meio
        // (1 s sem bytes) é descartado com "erro crc". 20 s sem nada encerra.
        long feito = 0;
        uint32_t vivo = millis();
        while (feito < total && millis() - vivo < 20000) {
            size_t n = 0, precisa = 4;
            uint32_t ultimo = millis();
            while (n < precisa && millis() - ultimo < 1000) {
                const int c = Serial.available();
                if (c > 0) {
                    const size_t falta = precisa - n;
                    n += Serial.readBytes(buf + n, (size_t)c < falta ? (size_t)c : falta);
                    ultimo = millis();
                    if (n == 4 && precisa == 4) {
                        uint32_t pos;
                        memcpy(&pos, buf, 4);
                        const long resto = total - (long)pos;
                        if ((long)pos > feito || resto <= 0) break;  // posição impossível
                        precisa = 4 + (resto < (long)BLOCO ? (size_t)resto : BLOCO) + 4;
                    }
                } else {
                    esp_task_wdt_reset();
                    delay(1);
                }
            }
            if (!n) continue;
            vivo = millis();
            if (n < precisa || precisa == 4) {  // parou no meio ou posição impossível
                while (Serial.available()) Serial.read();
                Serial.println("erro crc");
                continue;
            }
            const size_t q = precisa - 8;
            uint32_t crc = 0xFFFFFFFF;
            for (size_t i = 0; i < 4 + q; i++) {
                crc ^= buf[i];
                for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
            }
            crc = ~crc;
            uint32_t veio, pos;
            memcpy(&veio, buf + 4 + q, 4);
            memcpy(&pos, buf, 4);
            if (crc != veio) { Serial.println("erro crc"); continue; }
            if ((long)pos < feito) { Serial.printf("ok %ld\n", (long)pos + (long)q); continue; }  // repetido
            if (g_envio.write(buf + 4, q) != q) { Serial.println("erro: gravacao"); break; }
            feito += q;
            g_enviados += q;
            esp_task_wdt_reset();
            Serial.printf("ok %ld\n", feito);
        }
        if (feito < total) Serial.println("erro: tempo");
        free(buf);
        Serial.printf("[shell] arq-bin: %ld bytes em %lu ms\n", feito, millis() - t0);
    } else if (!strcmp(cmd, "arq-fechar")) {
        if (g_envio) g_envio.close();
        Serial.printf("ok %u\n", (unsigned)g_enviados);
    } else if (!strcmp(cmd, "rm")) {
        if (!caminhoPermitido(arg)) { Serial.println("erro: caminho fora de /apps/"); return; }
        Serial.println(SD.exists(arg) && arquivos::apagarRecursivo(arg) ? "ok" : "erro: nao apagou");
    }
}

// Tira o próximo argumento de p (aceita "entre aspas" para nomes com espaço).
char* proximoArg(char*& p) {
    while (p && *p == ' ') p++;
    if (!p || !*p) return nullptr;
    char* ini = p;
    if (*p == '"') {
        ini = ++p;
        while (*p && *p != '"') p++;
    } else {
        while (*p && *p != ' ') p++;
    }
    if (*p) *p++ = 0;
    return ini;
}

// Os comandos que só existem na serial (o envio de arquivos do PC e o Aurium Remote); o resto
// é o shell de todos (core/shell.h), o mesmo da tela do Terminal.
void executar(char* linha) {
    while (*linha == ' ') linha++;
    char cmd[16] = "";
    const char* sp = strchr(linha, ' ');
    strlcpy(cmd, linha, sp && (size_t)(sp - linha) < sizeof(cmd) ? (size_t)(sp - linha) + 1 : sizeof(cmd));
    char* arg = sp ? (char*)sp + 1 : nullptr;
    while (arg && *arg == ' ') arg++;

    // "remote quem" e "remote usb" valem fora do modo desenvolvedor: a sessão pelo cabo só
    // começa com a chave de um PC que já foi aceito no aparelho (core/m5remote.cpp).
    if (!strcmp(cmd, "remote") && arg && (!strcmp(arg, "quem") || !strcmp(arg, "usb"))) {
        if (!strcmp(arg, "quem")) m5remote::quem();
        else m5remote::iniciarUsb();
        return;
    }
    const bool soSerial = !strcmp(cmd, "arq-abrir") || !strcmp(cmd, "arq-b64") || !strcmp(cmd, "arq-fechar") ||
                          !strcmp(cmd, "arq-bin") || !strcmp(cmd, "rm") || !strcmp(cmd, "remote") || !strcmp(cmd, "tecla") || !strcmp(cmd, "mouse") || !strcmp(cmd, "hid") || !strcmp(cmd, "arq-ler") ||
                          !strcmp(cmd, "tela-ler");
    if (soSerial && !shell::liberado()) {
        Serial.printf("%s: so com o modo desenvolvedor ligado (Configuracoes > Sistema)\n", cmd);
        return;
    }
    if (!strcmp(cmd, "remote")) {
        // Aurium Remote sem abrir o app (teste). "aceitar" responde ao pedido pendente
        // pela serial: é acesso físico ao aparelho, como apertar o Sim no pop-up.
        if (arg && !strcmp(arg, "on")) m5remote::ligar(true);
        else if (arg && !strcmp(arg, "off")) m5remote::ligar(false);
        else if (arg && !strcmp(arg, "aceitar")) m5remote::responder(true);
        else if (arg && !strcmp(arg, "seguro")) m5remote::responder(true, true);
        else if (arg && !strcmp(arg, "recusar")) m5remote::responder(false);
        else if (arg && !strcmp(arg, "fim")) m5remote::encerrarSessao();
        else if (arg && !strncmp(arg, "pedir ", 6)) m5remote::pedir(arg + 6);
        else if (arg && !strncmp(arg, "servidor", 8)) {
            char* resto = arg + 8;
            char* h = proximoArg(resto);
            char* modo = proximoArg(resto);
            m5remote::definirServidor(h, modo && !strcmp(modo, "ws"));
        }
        m5remote::imprimirEstado();
        return;
    }
    if (!strcmp(cmd, "tecla")) {  // teste: "tecla opt+v" (hal/teclado.h)
        Serial.println(arg && teclado::simular(arg) ? "ok" : "uso: tecla <opt+v|fn+;|enter|...>");
        return;
    }
    if (!strcmp(cmd, "mouse")) {  // teste, sem o receptor: mouse em X Y | clique [d] | aperta | solta | roda N | onde
        int a = 0, b = 0;
        if (arg && sscanf(arg, "em %d %d", &a, &b) == 2) { ponteiro::irPara(a, b); ponteiro::mover(0, 0, 0, ponteiro::estado().botoes); }
        else if (arg && !strncmp(arg, "clique", 6)) {
            ponteiro::mover(0, 0, 0, strchr(arg + 6, 'd') ? ponteiro::DIREITO : ponteiro::ESQUERDO);
            ponteiro::mover(0, 0, 0, 0);
        } else if (arg && !strcmp(arg, "some")) ponteiro::sumir();
        else if (arg && !strcmp(arg, "aperta")) ponteiro::mover(0, 0, 0, ponteiro::ESQUERDO);
        else if (arg && !strcmp(arg, "solta")) ponteiro::mover(0, 0, 0, 0);
        else if (arg && sscanf(arg, "roda %d", &a) == 1) ponteiro::mover(0, 0, a, 0);
        const auto e = ponteiro::estado();
        Serial.printf("mouse em %d,%d %s; receptor %d (teclado %d, mouse %d)\n", e.x, e.y, e.visivel ? "na tela" : "escondido",
                      (int)receptor::estado(), receptor::temTeclado(), receptor::temMouse());
        if (arg && !strcmp(arg, "onde")) alvo::listar([](const char* s) { Serial.println(s); });
        return;
    }
    if (!strcmp(cmd, "hid")) {  // teste: o que o receptor mandaria, "hid 1 02 00 04" (1 teclado, 2 mouse)
        uint8_t d[8] = {};
        int n = 0;
#ifdef AURIUM_TESTE_SERIAL
        if (arg && !strcmp(arg, "testar")) {  // descritores de mouses de verdade e um relatório de cada
            struct T { const char* nome; std::initializer_list<uint8_t> desc, rel; int8_t quer[4]; };
            static const T TESTES[] = {
                {"comum", {5, 1, 9, 2, 0xA1, 1, 9, 1, 0xA1, 0, 5, 9, 0x19, 1, 0x29, 3, 0x15, 0, 0x25, 1, 0x95, 3, 0x75, 1, 0x81, 2,
                           0x95, 1, 0x75, 5, 0x81, 3, 5, 1, 9, 0x30, 9, 0x31, 9, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 8, 0x95, 3,
                           0x81, 6, 0xC0, 0xC0}, {1, 5, 0xFB, 0xFF}, {1, 5, -5, -1}},
                {"12 bits", {5, 1, 9, 2, 0xA1, 1, 0x85, 2, 9, 1, 0xA1, 0, 5, 9, 0x19, 1, 0x29, 0x10, 0x15, 0, 0x25, 1, 0x95, 0x10,
                             0x75, 1, 0x81, 2, 5, 1, 0x16, 1, 0xF8, 0x26, 0xFF, 7, 0x75, 0x0C, 0x95, 2, 9, 0x30, 9, 0x31, 0x81, 6,
                             0x15, 0x81, 0x25, 0x7F, 0x75, 8, 0x95, 1, 9, 0x38, 0x81, 6, 5, 0x0C, 0x0A, 0x38, 2, 0x95, 1, 0x81, 6,
                             0xC0, 0xC0}, {2, 1, 0, 0xFD, 0x2F, 0, 1, 0}, {1, -3, 2, 1}},
                {"16 bits", {5, 0x0C, 9, 1, 0xA1, 1, 0x85, 3, 0x19, 1, 0x2A, 0x3C, 2, 0x75, 0x10, 0x95, 1, 0x81, 0, 0xC0,
                             5, 1, 9, 2, 0xA1, 1, 0x85, 1, 9, 1, 0xA1, 0, 5, 9, 0x19, 1, 0x29, 5, 0x15, 0, 0x25, 1, 0x95, 5, 0x75, 1,
                             0x81, 2, 0x95, 1, 0x75, 3, 0x81, 1, 5, 1, 9, 0x30, 9, 0x31, 0x16, 1, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10,
                             0x95, 2, 0x81, 6, 0xA4, 9, 0x48, 0x75, 2, 0x95, 1, 0xB1, 2, 0xB4, 9, 0x38, 0x15, 0x81, 0x25, 0x7F,
                             0x75, 8, 0x95, 1, 0x81, 6, 0xC0, 0xC0}, {1, 2, 0x2C, 1, 0xD4, 0xFE, 0xFF}, {2, 127, -127, -1}},
            };
            for (const T& t : TESTES) {
                const auto m = hid_mouse::ler(t.desc.begin(), t.desc.size());
                int8_t s[4] = {};
                const bool ok = m.vale() && hid_mouse::simples(m, t.rel.begin(), t.rel.size(), (uint8_t*)s) && !memcmp(s, t.quer, 4);
                Serial.printf("mouse %s: %s (%d %d %d %d)\n", t.nome, ok ? "ok" : "FALHOU", s[0], s[1], s[2], s[3]);
            }
            const uint8_t outro[] = {3, 1, 2};
            const auto m = hid_mouse::ler(TESTES[2].desc.begin(), TESTES[2].desc.size());
            uint8_t s[4];
            Serial.printf("relatorio de outro: %s; descritor cortado: %s\n", hid_mouse::simples(m, outro, 3, s) ? "FALHOU" : "ok",
                          hid_mouse::ler(TESTES[0].desc.begin(), 9).vale() ? "FALHOU" : "ok");
            return;
        }
#endif
        const int qual = arg ? atoi(arg) : 0;
        for (char* p = arg ? strchr(arg, ' ') : nullptr; p && n < 8; p = strchr(p + 1, ' ')) d[n++] = strtoul(p + 1, nullptr, 16);
        if (qual == 1 || qual == 2) receptor::simular(qual, d, qual == 1 ? 8 : max(n, 3));
        return;
    }
#ifdef AURIUM_TESTE_SERIAL
    if (!strcmp(cmd, "bt-dados")) {  // teste: base64 do que o celular mandaria
        uint8_t b[96];
        size_t n = 0;
        if (arg) mbedtls_base64_decode(b, sizeof(b), &n, (const uint8_t*)arg, strlen(arg));
        bluetooth::testar(b, n);
        return;
    }
#endif
    if (!strcmp(cmd, "tela-ler")) {  // teste: a tela de agora em base64 (RGB565), mesmo sem conta
        static uint16_t px[120];
        static int linha;
        uint8_t t[324];
        size_t k;
        Serial.println("tela 240 135");
        for (int i = 0; i < 270; i++) {
            linha = i;
            hal::entre([] { hal::lerCru(linha % 2 * 120, linha / 2, 120, 1, px); });  // com a seta do mouse
            mbedtls_base64_encode(t, sizeof(t), &k, (uint8_t*)px, sizeof(px));
            Serial.printf(":%s\n", (char*)t);
            esp_task_wdt_reset();
            delay(1);
        }
        Serial.println("fim");
        return;
    }
    if (!strcmp(cmd, "arq-ler")) {  // teste: um print da tela em base64 (só da pasta prints)
        if (!arg || !strstr(arg, "/prints/") || strstr(arg, "..")) { Serial.println("erro: so da pasta prints"); return; }
        File f = drives::de(arg).open(arg, FILE_READ);
        if (!f) { Serial.println("erro: nao abriu"); return; }
        uint8_t b[96], t[132];
        size_t n, k;
        Serial.printf("arq %u\n", (unsigned)f.size());
        while ((n = f.read(b, sizeof(b))) > 0) {
            mbedtls_base64_encode(t, sizeof(t), &k, b, n);
            Serial.printf(":%s\n", (char*)t);
            esp_task_wdt_reset();
            delay(1);
        }
        f.close();
        Serial.println("fim");
        return;
    }
    if (soSerial) { cmdArquivo(cmd, arg); return; }
    if (!shell::executar(linha, Serial, shell::Origem::Serial))
        Serial.printf("%s: comando nao encontrado (help)\n", linha);
}

}  // namespace

void atualizar() {
    if (m5remote::usbAtivo()) return;  // a serial está levando uma sessão do Aurium Remote
    while (Serial.available()) {
        int c = Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            g_linha[g_tam] = 0;
            // Nunca repetir uma senha na serial: o conta-criar só ecoa o nome do comando.
            if (!strncmp(g_linha, "conta-criar", 11)) Serial.println("> conta-criar ...");
            else if (!strncmp(g_linha, "conta-testar", 12)) Serial.println("> conta-testar ...");
            else Serial.printf("> %s\n", g_linha);
            // Uma cópia: um comando que espera a pessoa ("popup") volta a ler a serial aqui dentro.
            char linha[sizeof(g_linha)];
            memcpy(linha, g_linha, g_tam + 1);
            g_tam = 0;
            executar(linha);
        } else if (g_tam < sizeof(g_linha) - 1) {
            g_linha[g_tam++] = (char)c;
        }
    }
}

}  // namespace shell_serial
