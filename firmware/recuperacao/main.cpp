// Programa de recuperação do Aurium (2026-12-23), na parte "factory" da flash. É separado do
// sistema de propósito: funciona mesmo com o sistema estragado, e é ele que grava a app0.
//
// - Com um pedido (atualização, voltar de versão), confere o arquivo do cartão e grava sozinho.
// - Sem pedido, o sistema travou ou não abriu: mostra a manutenção.
//
// Só grava o que tem a assinatura do Aurium ou o .mac deste aparelho (core/ota_comum.h), e
// confere o arquivo inteiro antes de apagar qualquer coisa. Se a energia cair no meio, o pedido
// continua na NVS e o bootloader volta para cá: a gravação recomeça.
//
// Sem Wi-Fi, sem ler contas nem documentos.

#include <Arduino.h>
#include <SD.h>
#include <Update.h>
#include <esp_image_format.h>
#include <esp_task_wdt.h>
#include <mbedtls/sha256.h>
#include "../src/core/assinatura.h"
#include "../src/core/ota_comum.h"
#include "../src/hal/hal.h"
#include "../src/hal/teclado.h"
#include "../src/ui/cores.h"
#include "../src/ui/texto.h"
#ifdef AURIUM_TESTE_SERIAL
#include <mbedtls/base64.h>
#endif

using namespace ota_comum;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

SET_LOOP_TASK_STACK_SIZE(12 * 1024);

namespace {

int g_idioma = 0;  // 0 pt, 1 en, 2 es
constexpr cor::Tema g_t = cor::AZUL;
uint8_t g_motivo = BOOTLOADER;
char g_versao[16] = "?";

const char* L(const char* pt, const char* en, const char* es) { return g_idioma == 0 ? pt : g_idioma == 2 ? es : en; }
Fundo liso() { return Fundo::cor(g_t.fundo); }
void escrever(Fonte f, const char* s, int x, int y, uint16_t c, Alinha a = Alinha::Esquerda) { texto::desenhar(liso(), f, s, x, y, c, a); }

void seta(int xTexto, int cy, bool ativo) {
    static const uint8_t W[] = {1, 2, 3, 4, 4, 3, 2, 1};
    for (int i = 0; i < 8; i++) hal::tela().fillRect(xTexto - 8, cy - 4 + i, W[i], 1, ativo ? g_t.texto : g_t.fundo);
}

// Quebra por palavra. Devolve o y depois da última linha.
int paragrafo(const char* s, int x, int y, int w, int maxLinhas = 8) {
    String resto = s;
    for (int l = 0; l < maxLinhas && resto.length(); l++) {
        int corte = resto.length();
        while (texto::largura(Fonte::R12, resto.substring(0, corte).c_str()) > w) {
            const int e = resto.lastIndexOf(' ', corte - 1);
            if (e <= 0) break;
            corte = e;
        }
        escrever(Fonte::R12, resto.substring(0, corte).c_str(), x, y, g_t.texto);
        resto = resto.substring(corte);
        resto.trim();
        y += 14;
    }
    return y;
}

void tela(const char* titulo) {
    hal::tela().fillScreen(g_t.fundo);
    escrever(Fonte::M14, titulo, 14, 6, g_t.texto);
}

#ifdef AURIUM_TESTE_SERIAL
void lerSerial() {
    static String l;
    while (Serial.available()) {
        const char c = Serial.read();
        if (c != '\n') { l += c; continue; }
        l.trim();
        if (l.startsWith("tecla ")) teclado::simular(l.c_str() + 6);
        else if (l == "tela-ler") {
            uint16_t px[120];
            uint8_t t[324];
            size_t k;
            Serial.println("tela 240 135");
            for (int i = 0; i < 270; i++) {
                hal::tela().readRect(i % 2 * 120, i / 2, 120, 1, px);
                mbedtls_base64_encode(t, sizeof(t), &k, (uint8_t*)px, sizeof(px));
                Serial.printf(":%s\n", (char*)t);
                delay(1);
            }
            Serial.println("fim");
        } else if (l == "virar-byte") {  // estraga a reserva; de novo, conserta
            File f = SD.open(RESERVA, "r+");
            uint8_t b = 0;
            const bool ok = f && f.seek(1000000) && f.read(&b, 1) == 1 && f.seek(1000000) && f.write(b ^ 1) == 1;
            if (f) f.close();
            Serial.printf("virar-byte: %s, era %02x\n", ok ? "ok" : "falhou", b);
        }
        l = "";
    }
}
#endif

teclado::Evento esperar() {
    for (teclado::Evento e;; delay(10)) {
        hal::atualizar();
        teclado::atualizar();
#ifdef AURIUM_TESTE_SERIAL
        lerSerial();
#endif
        if (teclado::proximo(e)) return e;
    }
}

// As setas valem com ou sem o Fn, como no resto do sistema fora das caixas de texto.
Tecla normal(const teclado::Evento& e) {
    if (e.ehEsc()) return Tecla::Esc;
    if (e.tecla != Tecla::Caractere) return e.tecla;
    return e.c == ';' ? Tecla::Cima : e.c == '.' ? Tecla::Baixo : e.c == ',' ? Tecla::Esquerda : e.c == '/' ? Tecla::Direita : Tecla::Nenhuma;
}

// Devolve o item escolhido, ou -1 com o Esc.
int lista(const char* const* itens, int n, int y, int foco = 0, bool podeSair = true) {
    const auto linha = [&](int i) {
        const int cy = y + 17 * i;
        hal::tela().fillRect(0, cy, 240, 16, g_t.fundo);
        escrever(i == foco ? Fonte::M12 : Fonte::R12, itens[i], 24, cy, g_t.texto);
        if (i == foco) seta(24, cy + 8, true);
    };
    for (int i = 0; i < n; i++) linha(i);
    for (;;) {
        const Tecla t = normal(esperar());
        const int antes = foco;
        if (t == Tecla::Cima && foco > 0) foco--;
        else if ((t == Tecla::Baixo && foco < n - 1)) foco++;
        else if (t == Tecla::Tab) foco = (foco + 1) % n;
        else if (t == Tecla::Enter) return foco;
        else if (podeSair && (t == Tecla::Esc || t == Tecla::Del)) return -1;
        if (foco != antes) { linha(antes); linha(foco); }
    }
}

void aviso(const char* titulo, const char* msg) {
    tela(titulo);
    paragrafo(msg, 14, 28, 212, 6);
    const char* ok[] = {"Ok"};
    lista(ok, 1, 115);
}

// Não vem primeiro: estas ações apagam ou regravam o sistema.
bool confirmar(const char* titulo, const char* msg) {
    tela(titulo);
    paragrafo(msg, 14, 28, 212, 5);
    const char* op[] = {L("Não", "No", "No"), L("Sim", "Yes", "Sí")};
    return lista(op, 2, 100) == 1;
}

void progresso(int por100) {
    static int antes = -1;
    if (por100 == antes) return;
    if (por100 < antes || por100 == 0) hal::tela().fillRoundRect(14, 84, 212, 8, 4, g_t.trilho);
    antes = por100;
    if (por100 > 3) hal::tela().fillRoundRect(14, 84, 212 * por100 / 100, 8, 4, g_t.texto);
    char s[8];
    snprintf(s, sizeof(s), "%d%%", por100);
    hal::tela().fillRect(180, 96, 46, 16, g_t.fundo);
    escrever(Fonte::M12, s, 226, 96, g_t.texto, Alinha::Direita);
}

void telaProgresso(const char* titulo) {
    tela(titulo);
    paragrafo(L("Não desligue o aparelho. Leva menos de um minuto.", "Don't turn off the device. It takes less than a minute.",
                "No apagues el equipo. Tarda menos de un minuto."), 14, 34, 212, 3);
    progresso(0);
}

// --- Gravar o sistema -----------------------------------------------------------------------

struct Pacote {
    char arquivo[64] = "";
    char versao[16] = "";
    char sha[65] = "";
    uint32_t tamanho = 0;
    bool copia = false;  // feita por este aparelho: já rodou aqui, não precisa de teste
};

bool abrirFonte(const char* arq, Pacote& o) {
    if (!hal::sdMontado() || !SD.exists(arq)) return false;
    strlcpy(o.arquivo, arq, sizeof(o.arquivo));
    Copia c;
    if (lerMac(arq, c)) {
        o.copia = true;
        o.tamanho = c.tamanho;
        strlcpy(o.versao, c.versao, sizeof(o.versao));
        strlcpy(o.sha, c.sha, sizeof(o.sha));
    } else {
        assinatura::Manifesto m;
        if (assinatura::conferirManifesto((String(arq) + ".sig").c_str(), &m) != assinatura::Resultado::Ok) return false;
        if (strcmp(m.tipo, "sistema")) return false;
        o.copia = false;
        o.tamanho = m.tamanho;
        strlcpy(o.versao, m.versao, sizeof(o.versao));
        hex(m.sha256, o.sha);
        File f = SD.open(arq, FILE_READ);
        const bool certo = f && f.size() == m.tamanho;
        if (f) f.close();
        if (!certo) return false;
    }
    const esp_partition_t* p = parteSistema();
    return p && o.tamanho > 1024 && o.tamanho <= p->size;
}

// Lê o arquivo inteiro e confere o SHA-256; com 'gravar', manda os mesmos bytes para a flash.
bool passada(const Pacote& o, bool gravar, int de, int ate) {
    File f = SD.open(o.arquivo, FILE_READ);
    static uint8_t b[4096];
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    bool ok = (bool)f;
    for (uint32_t feito = 0; ok && feito < o.tamanho;) {
        const size_t n = min((uint32_t)sizeof(b), o.tamanho - feito);
        ok = f.read(b, n) == n;
        if (!ok) break;
        mbedtls_sha256_update(&sha, b, n);
        if (gravar) ok = Update.write(b, n) == n;
        feito += n;
        progresso(de + (int)((uint64_t)(ate - de) * feito / o.tamanho));
        delay(0);
    }
    if (f) f.close();
    uint8_t h[32];
    char s[65];
    mbedtls_sha256_finish(&sha, h);
    mbedtls_sha256_free(&sha);
    hex(h, s);
    return ok && !strcmp(s, o.sha);
}

void marcar(const char* chave, uint8_t v) {
    Preferences n;
    n.begin(NS, false);
    n.putUChar(chave, v);
    n.end();
}
void apagarPedido() {
    Preferences n;
    n.begin(NS, false);
    n.putString("pedido", "");
    n.end();
}

[[noreturn]] void reiniciar() {
    SD.end();
    Serial.flush();
    delay(200);
    esp_restart();
    for (;;) {}
}

// Só volta se falhou. 'mexeu' diz se a app0 já tinha sido apagada.
const char* gravar(const Pacote& o) {
    char t[64];
    snprintf(t, sizeof(t), L("Instalando o Aurium OS %s", "Installing Aurium OS %s", "Instalando Aurium OS %s"), o.versao);
    telaProgresso(t);
    Serial.printf("[recupera] %s: %s, %lu bytes, %s\n", o.arquivo, o.versao, (unsigned long)o.tamanho, o.copia ? "copia deste aparelho" : "assinado");
    if (!passada(o, false, 0, 15))
        return L("O arquivo do cartão está estragado. Nada mudou no aparelho.", "The file on the card is damaged. Nothing changed on the device.",
                 "El archivo de la tarjeta está dañado. Nada cambió en el equipo.");
    const char* erro = L("A gravação não terminou. Confira o cartão e tente de novo.", "Writing didn't finish. Check the card and try again.",
                         "La grabación no terminó. Revisa la tarjeta e inténtalo de nuevo.");
    if (!Update.begin(o.tamanho, U_FLASH)) { Serial.printf("[recupera] begin: %s\n", Update.errorString()); return erro; }
    if (!passada(o, true, 15, 100)) { Update.abort(); return erro; }
    marcar("pend", o.copia ? 0 : 1);
    marcar("tent", 0);
    marcar("quedas", 0);
    if (!Update.end(true)) { Serial.printf("[recupera] end: %s\n", Update.errorString()); return erro; }
    apagarPedido();
    Serial.println("[recupera] gravado: abrindo o sistema");
    reiniciar();
}

// --- As telas -------------------------------------------------------------------------------

bool sistemaInteiro() {
    const esp_partition_t* p = parteSistema();
    if (!p) return false;
    const esp_partition_pos_t pos = {p->address, p->size};
    esp_image_metadata_t m;
    return esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &m) == ESP_OK;
}

void abrirDeNovo() {
    marcar("tent", 0);
    marcar("quedas", 0);
    if (esp_ota_set_boot_partition(parteSistema()) == ESP_OK) reiniciar();
    aviso(L("O sistema está estragado", "The system is damaged", "El sistema está dañado"),
          L("Ele não pode ser aberto. Use Restaurar o sistema, com o cartão SD, ou grave de novo pelo computador.",
            "It can't be opened. Use Restore the system, with the SD card, or install again from a computer.",
            "No se puede abrir. Usa Restaurar el sistema, con la tarjeta SD, o instala de nuevo desde un ordenador."));
}

void restaurar() {
    const char* tit = L("Restaurar o sistema", "Restore the system", "Restaurar el sistema");
    if (!hal::sdMontado()) hal::montarSD();
    if (!hal::sdMontado()) {
        aviso(tit, L("Sem cartão SD. Ponha o cartão e tente de novo, ou grave o sistema pelo computador, com o cabo USB.",
                     "No SD card. Insert the card and try again, or install the system from a computer with the USB cable.",
                     "Sin tarjeta SD. Pon la tarjeta e inténtalo de nuevo, o instala el sistema desde un ordenador con el cable USB."));
        return;
    }
    const char* const ARQS[] = {RESERVA, ANTERIOR, INSTALAR, NOVO};
    static Pacote f[4];
    static char nomes[4][64];
    const char* itens[4];
    int n = 0;
    for (const char* a : ARQS) {
        if (!abrirFonte(a, f[n])) continue;
        const char* de = a == RESERVA ? L("cópia do cartão", "copy on the card", "copia de la tarjeta")
                       : a == ANTERIOR ? L("versão anterior", "previous version", "versión anterior")
                                       : L("pacote do cartão", "package on the card", "paquete de la tarjeta");
        snprintf(nomes[n], sizeof(nomes[n]), "%s · %s", f[n].versao, de);
        itens[n] = nomes[n];
        n++;
    }
    if (!n) {
        aviso(tit, L("Este cartão não tem uma cópia do sistema feita por este aparelho. Grave o sistema pelo computador, com o cabo USB.",
                     "This card has no copy of the system made by this device. Install the system from a computer with the USB cable.",
                     "Esta tarjeta no tiene una copia del sistema hecha por este equipo. Instala el sistema desde un ordenador con el cable USB."));
        return;
    }
    tela(tit);
    paragrafo(L("Suas contas e arquivos ficam como estão.", "Your accounts and files stay as they are.", "Tus cuentas y archivos se quedan como están."), 14, 28, 212, 2);
    const int e = lista(itens, n, 62);
    if (e < 0) return;
    if (const char* erro = gravar(f[e])) aviso(tit, erro);
}

void detalhes() {
    tela(L("Detalhes", "Details", "Detalles"));
    int y = 28;
    char s[80];
    const auto info = [&](const char* nome, const char* valor) {
        escrever(Fonte::R12, nome, 14, y, g_t.texto);
        escrever(Fonte::M12, valor, 226, y, g_t.texto, Alinha::Direita);
        y += 16;
    };
    const char* const M[] = {L("não abriu", "didn't open", "no abrió"), L("instalação", "install", "instalación"),
                             L("versão nova não abriu", "new version failed", "la nueva no abrió"),
                             L("travou 3 vezes", "crashed 3 times", "se bloqueó 3 veces"), L("tecla Del", "Del key", "tecla Del")};
    info(L("Motivo", "Reason", "Motivo"), M[g_motivo < 5 ? g_motivo : 0]);
    info(L("Versão", "Version", "Versión"), g_versao);
    info(L("Sistema na memória", "System in memory", "Sistema en memoria"), sistemaInteiro() ? L("inteiro", "intact", "completo") : L("estragado", "damaged", "dañado"));
    info(L("Cartão SD", "SD card", "Tarjeta SD"), hal::sdMontado() ? L("ok", "ok", "ok") : L("não encontrado", "not found", "no encontrada"));
    snprintf(s, sizeof(s), "%s, %d%%", hal::nomeModelo(), hal::bateriaPorcento());
    info(L("Aparelho", "Device", "Equipo"), s);
    esperar();
}

void apagarTudo() {
    const char* tit = L("Apagar tudo", "Erase everything", "Borrar todo");
    if (!confirmar(tit, L("Apaga as contas, senhas, redes e a memória interna. O cartão SD não é apagado. Não dá para desfazer.",
                          "Erases accounts, passwords, networks and the internal storage. The SD card is not erased. This can't be undone.",
                          "Borra cuentas, contraseñas, redes y la memoria interna. La tarjeta SD no se borra. No se puede deshacer."))) return;
    static const char LETRAS[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
    char codigo[5] = "", dig[5] = "";
    for (int i = 0; i < 4; i++) codigo[i] = LETRAS[esp_random() % (sizeof(LETRAS) - 1)];
    tela(tit);
    paragrafo(L("Para apagar, digite este código:", "To erase, type this code:", "Para borrar, escribe este código:"), 14, 28, 212, 2);
    escrever(Fonte::M14, codigo, 14, 52, g_t.texto);
    int n = 0;
    for (;;) {
        hal::tela().fillRect(14, 82, 80, 22, cor::BRANCO);
        hal::tela().drawRect(14, 82, 80, 22, cor::BRANCO);
        texto::desenhar(Fundo::cor(cor::BRANCO), Fonte::M12, dig, 20, 85, cor::CLARO.texto);
        const teclado::Evento e = esperar();
        if (e.ehEsc()) return;
        if (e.tecla == Tecla::Del) { if (!n) return; dig[--n] = 0; }
        else if (e.tecla == Tecla::Caractere && n < 4 && isalnum(e.c)) { dig[n++] = toupper(e.c); dig[n] = 0; }
        else if (e.tecla == Tecla::Enter && n == 4) {
            if (!strcmp(dig, codigo)) break;
            dig[n = 0] = 0;
        }
    }
    telaProgresso(tit);
    for (const char* ns : {"contas", "wifi", "remote", "boot", "bt", "nimble_bond"}) {  // como core/recuperacao.cpp
        Preferences p;
        p.begin(ns, false);
        p.clear();
        p.end();
    }
    const esp_partition_t* c = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
    constexpr uint32_t PASSO = 64 * 1024;
    for (uint32_t i = 0; c && i < c->size; i += PASSO) {
        esp_partition_erase_range(c, i, PASSO);
        progresso((i + PASSO) * 100 / c->size);
        delay(1);
    }
    abrirDeNovo();
}

const char* porque() {
    switch (g_motivo) {
        case NAO_SUBIU: return L("A versão nova não conseguiu abrir.", "The new version couldn't start.", "La versión nueva no pudo abrirse.");
        case TRAVOU: return L("O sistema travou três vezes seguidas.", "The system crashed three times in a row.", "El sistema se bloqueó tres veces seguidas.");
        case A_PESSOA: return L("Escolha o que fazer.", "Choose what to do.", "Elige qué hacer.");
        case PEDIDO: return L("A instalação não terminou.", "The installation didn't finish.", "La instalación no terminó.");
        default: return L("O sistema não conseguiu abrir.", "The system couldn't start.", "El sistema no pudo abrirse.");
    }
}

}  // namespace

extern "C" bool verifyRollbackLater() { return true; }  // nada para confirmar aqui

void setup() {
    Serial.setTxTimeoutMs(10);
    Serial.begin(115200);
    hal::iniciar();
    hal::brilho(160);
    String pedido;
    {
        Preferences n;
        n.begin(NS, false);
        g_motivo = n.getUChar("motivo", BOOTLOADER);
        n.putUChar("motivo", BOOTLOADER);  // da próxima, sem um motivo novo, foi o bootloader
        g_idioma = n.getUChar("idioma", 0);
        pedido = n.getString("pedido", "");
        strlcpy(g_versao, n.getString("versao", "?").c_str(), sizeof(g_versao));
        n.end();
    }
    hal::tela().fillScreen(g_t.fundo);
    teclado::iniciar();
    const bool sd = hal::montarSD();
    Serial.printf("\n=== Recuperacao do Aurium %s === motivo %u, cartao %s, pedido \"%s\"\n", AURIUM_VERSAO, g_motivo, sd ? "ok" : "nao", pedido.c_str());
    if (pedido.length()) {
        Pacote f;
        const char* erro = abrirFonte(pedido.c_str(), f)
            ? gravar(f)
            : L("O arquivo não está no cartão, ou não tem uma assinatura válida.", "The file isn't on the card, or has no valid signature.",
                "El archivo no está en la tarjeta o no tiene una firma válida.");
        apagarPedido();
        g_motivo = PEDIDO;
        aviso(L("Não foi possível instalar", "Couldn't install", "No se pudo instalar"), erro);
    }
}

void loop() {
    tela(L("Manutenção do Aurium", "Aurium maintenance", "Mantenimiento de Aurium"));
    paragrafo(porque(), 14, 28, 212, 2);
    hal::tela().drawFastHLine(14, 58, 212, g_t.linha);
    const char* itens[] = {L("Tentar abrir de novo", "Try to open again", "Intentar abrir de nuevo"),
                           L("Restaurar o sistema", "Restore the system", "Restaurar el sistema"),
                           L("Detalhes", "Details", "Detalles"), L("Apagar tudo", "Erase everything", "Borrar todo")};
    switch (lista(itens, 4, 64, g_motivo == TRAVOU || g_motivo == NAO_SUBIU || g_motivo == BOOTLOADER ? 1 : 0, false)) {
        case 0: abrirDeNovo(); break;
        case 1: restaurar(); break;
        case 2: detalhes(); break;
        case 3: apagarTudo(); break;
    }
}
