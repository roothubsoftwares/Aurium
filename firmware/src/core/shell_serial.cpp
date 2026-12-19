#include "shell_serial.h"

#include <Arduino.h>
#include <SD.h>
#include "../hal/hal.h"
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
    return c && !strncmp(c, "/apps/", 6) && !strstr(c, "..") && strlen(c) < 96;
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
    if (!config::aparelho().modoDesenvolvedor) { Serial.println("erro: ligue o modo desenvolvedor"); return; }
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
        uint8_t buf[96];
        size_t n = 0;
        if (mbedtls_base64_decode(buf, sizeof(buf), &n, (const uint8_t*)arg, strlen(arg)) != 0) {
            Serial.println("erro: base64");
            return;
        }
        g_envio.write(buf, n);
        g_enviados += n;
        Serial.println("ok");
    } else if (!strcmp(cmd, "arq-fechar")) {
        if (g_envio) g_envio.close();
        Serial.printf("ok %u\n", (unsigned)g_enviados);
    } else if (!strcmp(cmd, "rm")) {
        if (!caminhoPermitido(arg)) { Serial.println("erro: caminho fora de /apps/"); return; }
        Serial.println(SD.exists(arg) && arquivos::apagarRecursivo(arg) ? "ok" : "erro: nao apagou");
    }
}

void cmdLs(const char* caminho) {
    if (!hal::sdMontado()) { Serial.println("sd: nao montado"); return; }
    File d = SD.open(caminho);
    if (!d) { Serial.printf("ls: %s: nao existe\n", caminho); return; }
    if (!d.isDirectory()) { Serial.printf("%s %u\n", d.name(), (unsigned)d.size()); d.close(); return; }
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        if (f.isDirectory()) Serial.printf("  %s/\n", f.name());
        else Serial.printf("  %-24s %u\n", f.name(), (unsigned)f.size());
        f.close();
    }
    d.close();
}

void cmdCat(const char* caminho) {
    if (!hal::sdMontado()) { Serial.println("sd: nao montado"); return; }
    File f = SD.open(caminho);
    if (!f || f.isDirectory()) { Serial.printf("cat: %s: nao e arquivo\n", caminho); return; }
    uint8_t buf[128];
    while (f.available()) {
        size_t n = f.read(buf, sizeof(buf));
        Serial.write(buf, n);
    }
    f.close();
    Serial.println();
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

// Comandos de contas. PROVISÓRIO: enquanto o setup (seção 10) não existe. Antes de
// lançar, só valer no modo desenvolvedor (qualquer um com um cabo USB criaria contas).
void cmdContas() {
    int n = contas::quantidade();
    if (!n) { Serial.println("nenhuma conta"); return; }
    for (int i = 0; i < n; i++) {
        const auto& c = contas::conta(i);
        Serial.printf("  %d: %s (%s) %s, avatar %d, %s\n", i, c.nome, c.id, c.admin ? "admin" : "usuario",
                      c.avatar, c.temSenha ? "com senha" : "sem senha");
    }
}

void cmdCriarConta(char* arg) {
    char* nome = proximoArg(arg);
    char* senha = proximoArg(arg);
    char* tipo = proximoArg(arg);
    if (!nome) { Serial.println("uso: conta-criar \"Nome\" [senha|-] [admin]"); return; }
    if (senha && !strcmp(senha, "-")) senha = nullptr;
    bool admin = tipo && !strcmp(tipo, "admin");
    int i = contas::criar(nome, senha, admin);
    if (i < 0) Serial.println("conta-criar: falhou (limite de 10 contas?)");
    else cmdContas();
}

void executar(char* linha) {
    while (*linha == ' ') linha++;
    char* arg = strchr(linha, ' ');
    if (arg) { *arg++ = 0; while (*arg == ' ') arg++; }
    if (!*linha) return;

    // Segurança (2026-12-19): quem está do outro lado do cabo pode ser um PC qualquer (ou um
    // programa malicioso nele). Fora do modo desenvolvedor, que só um administrador liga no
    // próprio aparelho, valem só os comandos que leem o estado geral, sem arquivos nem contas.
    static const char* const LIVRES[] = {"help", "ver", "free", "uptime", "df", "reboot"};
    bool livre = false;
    for (const char* c : LIVRES) livre = livre || !strcmp(linha, c);
    if (!livre && !config::aparelho().modoDesenvolvedor) {
        Serial.printf("%s: so com o modo desenvolvedor ligado (Configuracoes > Sistema)\n", linha);
        return;
    }

    if (!strcmp(linha, "help")) {
        Serial.println("comandos: help ver free uptime df (os outros so com o modo desenvolvedor:) ls [pasta] cat <arquivo> data contas conta-criar conta-apagar fabrica arq-abrir arq-b64 arq-fechar rm remote [on|off|aceitar|recusar|fim|pedir <id>|servidor host[:porta] [ws]|servidor padrao] reboot");
    } else if (!strcmp(linha, "ver")) {
        Serial.printf("Aurium OS %s (build %s %s) em %s\n", AURIUM_VERSAO, __DATE__, __TIME__,
                      hal::nomeModelo());
    } else if (!strcmp(linha, "free")) {
        memoria::imprimir("free");
    } else if (!strcmp(linha, "uptime")) {
        uint32_t s = millis() / 1000;
        Serial.printf("ligado ha %luh %02lum %02lus\n", s / 3600, (s / 60) % 60, s % 60);
    } else if (!strcmp(linha, "df")) {
        if (!hal::sdMontado()) { Serial.println("sd: nao montado"); return; }
        Serial.printf("sd: %.2f GB usados de %.2f GB\n", SD.usedBytes() / 1e9, SD.totalBytes() / 1e9);
    } else if (!strcmp(linha, "ls") || !strcmp(linha, "dir")) {
        cmdLs(arg && *arg ? arg : "/");
    } else if (!strcmp(linha, "cat") || !strcmp(linha, "type")) {
        if (arg && *arg) cmdCat(arg); else Serial.println("uso: cat <arquivo>");
    } else if (!strcmp(linha, "data") || !strcmp(linha, "date")) {
        int a, me, d, h, mi;
        if (arg && sscanf(arg, "%d-%d-%d %d:%d", &a, &me, &d, &h, &mi) == 5) {
            Serial.println(relogio::acertar(a, me, d, h, mi) ? "data: acertada" : "data: valor invalido");
        } else if (arg && *arg) {
            Serial.println("uso: data AAAA-MM-DD HH:MM");
            return;
        }
        int hh, mm, sem, dd, mes;
        relogio::horaMinuto(hh, mm);
        if (relogio::data(sem, dd, mes)) Serial.printf("%02d/%02d %02d:%02d\n", dd, mes, hh, mm);
        else Serial.printf("%02d:%02d (hora nao acertada)\n", hh, mm);
    } else if (!strcmp(linha, "contas")) {
        cmdContas();
    } else if (!strcmp(linha, "conta-criar")) {
        cmdCriarConta(arg);
    } else if (!strcmp(linha, "conta-apagar")) {
        if (!arg || !*arg) { Serial.println("uso: conta-apagar <numero>"); return; }
        if (contas::apagar(atoi(arg))) cmdContas();
        else Serial.println("conta-apagar: nao pode (ultimo administrador?)");
    } else if (!strcmp(linha, "arq-abrir") || !strcmp(linha, "arq-b64") || !strcmp(linha, "arq-fechar") ||
               !strcmp(linha, "rm")) {
        cmdArquivo(linha, arg);
    } else if (!strcmp(linha, "barra")) {
        // Teste de desenvolvimento: liga os itens da caixa de status que ainda não têm quem
        // os ligue (notificações e Aurium Update). "barra notif on|off", "barra update on|off".
        char o[12] = "";
        const char* v = "";
        if (arg) {
            const char* sp = strchr(arg, ' ');
            strlcpy(o, arg, sp && (size_t)(sp - arg) < sizeof(o) ? (size_t)(sp - arg) + 1 : sizeof(o));
            v = sp ? sp + 1 : "";
        }
        const bool on = !strcmp(v, "on");
        if (!strcmp(o, "notif")) barra::definirNotificacao(on);
        else if (!strcmp(o, "update")) barra::definirAtualizacao(on);
        else { Serial.println("uso: barra notif|update on|off"); return; }
        Serial.printf("barra: %s %s\n", o, on ? "on" : "off");
    } else if (!strcmp(linha, "popup")) {
        // Teste de desenvolvimento: mostra um pop-up por cima da tela atual (seção 5).
        // Ao fechar, a tela de baixo não é redesenhada: é só um teste.
        static const char* LONGA =
            "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Nullam sed vulputate tortor. "
            "Donec et magna nisi. Pellentesque molestie tempus nisi, vitae pulvinar dolor faucibus "
            "dignissim. Nullam vel lectus quis justo posuere tincidunt. Sed at mi eu libero "
            "commodo sodales. Fim da mensagem.";
        const char* a = arg ? arg : "";
        popup::Categoria c = !strcmp(a, "decisao") || !strcmp(a, "nao") ? popup::Categoria::Decisao
                           : !strcmp(a, "erro") ? popup::Categoria::Erro
                           : !strcmp(a, "bloqueio") ? popup::Categoria::Bloqueio
                           : !strcmp(a, "sucesso") ? popup::Categoria::Sucesso
                           : !strcmp(a, "info") ? popup::Categoria::Info : popup::Categoria::Alerta;
        const bool curta = !strcmp(a, "erro") || !strcmp(a, "bloqueio") || !strcmp(a, "sucesso") || !strcmp(a, "nao");
        popup::Escolha e = popup::mostrar(c, "Atenção", curta ? "Mensagem curta, cabe numa tela só." : LONGA,
                                          !strcmp(a, "nao"));
        Serial.printf("popup: escolha %d (0 sim, 1 nao, 2 cancelar, 3 ok)\n", (int)e);
    } else if (!strcmp(linha, "previa")) {
        // Teste de desenvolvimento: reinicia e mostra a tela de idioma do setup antes do
        // login, sem apagar nada.
        const int qual = arg && !strcmp(arg, "idioma") ? 1 : arg && !strcmp(arg, "wifi") ? 2
                       : arg && !strcmp(arg, "nome") ? 3 : arg && !strcmp(arg, "senha") ? 4
                       : arg && !strcmp(arg, "aparelho") ? 5
                       : arg && !strcmp(arg, "fuso") ? 6
                       : arg && !strcmp(arg, "atualizacao") ? 7 : 0;
        if (!qual) { Serial.println("uso: previa idioma|wifi|nome|senha|aparelho|fuso|atualizacao"); return; }
        tela_setup::g_previaPedida = qual;
        Serial.printf("previa: reiniciando para mostrar a tela de %s...\n", arg);
        Serial.flush();
        delay(200);
        ESP.restart();
    } else if (!strcmp(linha, "fabrica")) {
        // PROVISÓRIO (só para testar o setup): apaga contas, redes, configurações e
        // /usuarios, e reinicia na primeira inicialização. A Recuperação de verdade (9.12)
        // vem com as Configurações. Exige "fabrica sim" para não ser digitado sem querer.
        if (!arg || strcmp(arg, "sim")) { Serial.println("uso: fabrica sim  (apaga TUDO e reinicia no setup)"); return; }
        Preferences p;
        for (const char* ns : {"contas", "wifi", "remote"}) { p.begin(ns, false); p.clear(); p.end(); }
        if (hal::sdMontado()) {
            arquivos::apagarRecursivo("/usuarios");
            SD.remove("/config/settings.json");
        }
        Serial.println("fabrica: tudo apagado; reiniciando no setup...");
        Serial.flush();
        delay(200);
        ESP.restart();
    } else if (!strcmp(linha, "remote")) {
        // Aurium Remote sem abrir o app (teste). "aceitar" responde ao pedido pendente
        // pela serial: é acesso físico ao aparelho, como apertar o Sim no pop-up.
        if (arg && !strcmp(arg, "on")) m5remote::ligar(true);
        else if (arg && !strcmp(arg, "off")) m5remote::ligar(false);
        else if (arg && !strcmp(arg, "aceitar")) m5remote::responder(true);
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
    } else if (!strcmp(linha, "reboot")) {
        Serial.println("reiniciando...");
        Serial.flush();
        ESP.restart();
    } else {
        Serial.printf("%s: comando nao encontrado (help)\n", linha);
    }
}

}  // namespace

void atualizar() {
    while (Serial.available()) {
        int c = Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            g_linha[g_tam] = 0;
            // Nunca repetir uma senha na serial: o conta-criar só ecoa o nome do comando.
            if (!strncmp(g_linha, "conta-criar", 11)) Serial.println("> conta-criar ...");
            else if (!strncmp(g_linha, "conta-testar", 12)) Serial.println("> conta-testar ...");
            else Serial.printf("> %s\n", g_linha);
            executar(g_linha);
            g_tam = 0;
        } else if (g_tam < sizeof(g_linha) - 1) {
            g_linha[g_tam++] = (char)c;
        }
    }
}

}  // namespace shell_serial
