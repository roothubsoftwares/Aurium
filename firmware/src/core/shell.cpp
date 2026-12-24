#include "shell.h"
#include "../ui/janela.h"
#include "../ui/tela_azul.h"

#include <nvs.h>

#include <Arduino.h>
#include <SD.h>
#include <Preferences.h>
#include "drives.h"
#include "ota.h"
#include "../hal/hal.h"
#include "arquivos.h"
#include "aup.h"
#include "config.h"
#include "contas.h"
#include "relogio.h"
#include "memoria.h"
#include "../ui/aviso_bateria.h"
#include "../ui/tela_setup.h"
#include "../ui/popup.h"
#include "../ui/barra.h"
#include "recuperacao.h"
#include "registro.h"

namespace shell {

namespace {

void cmdLs(Print& out, const char* caminho) {
    // "ls /int/config" lista a memória interna (core/drives.h); "/sd/..." ou sem nada, o cartão.
    // "c:/config", o nome antigo, ainda vale.
    const bool i = !strncmp(caminho, "/int", 4) && (!caminho[4] || caminho[4] == '/');
    const bool c = i || !strncasecmp(caminho, "c:", 2);
    if (c) caminho += i ? 4 : 2;
    else if (!strncmp(caminho, "/sd", 3) && (!caminho[3] || caminho[3] == '/')) caminho += 3;
    if (!*caminho) caminho = "/";
    if (c ? !drives::cMontado() : !hal::sdMontado()) { out.println(c ? "int: nao montado" : "sd: nao montado"); return; }
    if (c && !drives::existeEm(drives::c(), caminho)) { out.printf("ls: /int%s: nao existe\n", caminho); return; }
    File d = c ? drives::c().open(caminho) : SD.open(caminho);
    if (!d) { out.printf("ls: %s: nao existe\n", caminho); return; }
    if (!d.isDirectory()) { out.printf("%s %u\n", d.name(), (unsigned)d.size()); d.close(); return; }
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        if (f.isDirectory()) out.printf("  %s/\n", f.name());
        else out.printf("  %-24s %u\n", f.name(), (unsigned)f.size());
        f.close();
    }
    d.close();
}

void cmdCat(Print& out, const char* caminho) {
    if (!hal::sdMontado()) { out.println("sd: nao montado"); return; }
    File f = SD.open(caminho);
    if (!f || f.isDirectory()) { out.printf("cat: %s: nao e arquivo\n", caminho); return; }
    uint8_t buf[128];
    while (f.available()) {
        size_t n = f.read(buf, sizeof(buf));
        out.write(buf, n);
    }
    f.close();
    out.println();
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
void cmdContas(Print& out) {
    int n = contas::quantidade();
    nvs_stats_t e;
    if (nvs_get_stats(nullptr, &e) == ESP_OK)
        out.printf("nvs: %u de %u entradas em uso\n", (unsigned)e.used_entries, (unsigned)e.total_entries);
    if (!n) { out.println("nenhuma conta"); return; }
    for (int i = 0; i < n; i++) {
        const auto& c = contas::conta(i);
        out.printf("  %d: %s (%s) %s, avatar %d, %s\n", i, c.nome, c.id, c.admin ? "admin" : "usuario",
                      c.avatar, c.temSenha ? "com senha" : "sem senha");
    }
}

void cmdCriarConta(Print& out, char* arg) {
    char* nome = proximoArg(arg);
    char* senha = proximoArg(arg);
    char* tipo = proximoArg(arg);
    if (!nome) { out.println("uso: conta-criar \"Nome\" [senha|-] [admin]"); return; }
    if (senha && !strcmp(senha, "-")) senha = nullptr;
    bool admin = tipo && !strcmp(tipo, "admin");
    int i = contas::criar(nome, senha, admin);
    if (i < 0) out.println("conta-criar: falhou (limite ou falta de espaco?)");
    else cmdContas(out);
}

}  // namespace

// Apaga um caminho recursivamente SÓ no cartão (SD.*), mesmo em pastas cujo nome também
// existe no C: (config, system, usuarios); o drives::de roteia esses para o C:, então aqui
// não dá para usar o apagarRecursivo comum.
static bool apagarNoCartao(const char* caminho) {
    File d = SD.open(caminho);
    if (!d) return false;
    if (!d.isDirectory()) { d.close(); return SD.remove(caminho); }
    bool ok = true;
    for (;;) {
        String filhos[24];
        int n = 0;
        d.rewindDirectory();
        for (File f = d.openNextFile(); f && n < 24; f = d.openNextFile()) {
            String nm = f.name();
            const int sl = nm.lastIndexOf('/');
            filhos[n++] = String(caminho) + "/" + (sl >= 0 ? nm.substring(sl + 1) : nm);
            f.close();
        }
        if (n == 0) break;
        for (int i = 0; i < n; i++) ok &= apagarNoCartao(filhos[i].c_str());
        if (!ok) break;
    }
    d.close();
    return SD.rmdir(caminho) && ok;
}

// Teste da tela azul (ui/tela_azul.h). "memoria" enche a RAM de verdade; "sistema" e "laco"
// derrubam o sistema, e a tela azul aparece quando ele reinicia.
static void cmdTravar(Print& out, const char* o) {
    if (o && !strcmp(o, "memoria")) {
        constexpr size_t BLOCO = 4096, RESTO = 14 * 1024;  // o resto é das outras tarefas (Wi-Fi)
        void* b[96];
        int n = 0;
        while (n < 96 && ESP.getFreeHeap() > RESTO + BLOCO && (b[n] = malloc(BLOCO))) {
            memset(b[n++], 0xA5, BLOCO);
            if (n % 4 == 0) { out.printf("%d KB\n", n * 4); delay(60); }
        }
        char d[40];
        snprintf(d, sizeof(d), janela::L("Memória cheia: %d KB", "Memory full: %d KB", "Memoria llena: %d KB"), n * 4);
        while (n) free(b[--n]);
        tela_azul::mostrar(nullptr, d);
    }
    if (o && (!strcmp(o, "sistema") || !strcmp(o, "laco"))) {
        out.println("travando de proposito...");
        delay(300);
        if (*o == 'l') for (;;) {}
        *(volatile int*)4 = 1;
    }
    out.println("uso: travar memoria  (enche a RAM ate a tela azul)");
    out.println("     travar sistema  (um erro no sistema)");
    out.println("     travar laco     (o sistema para de responder)");
}

bool liberado() {
#ifdef AURIUM_TESTE_SERIAL  // só em builds de teste (nunca nos publicados): testar a instalação pelo cabo
    return true;
#else
    return config::aparelho().modoDesenvolvedor;
#endif
}

bool executar(char* linha, Print& out, Origem origem) {
    while (*linha == ' ') linha++;
    char* arg = strchr(linha, ' ');
    if (arg) { *arg++ = 0; while (*arg == ' ') arg++; }
    if (!*linha) return true;

    // Segurança (2026-12-19): quem está do outro lado do cabo pode ser um PC qualquer (ou um
    // programa malicioso nele). Fora do modo desenvolvedor, que só um administrador liga no
    // próprio aparelho, valem só os comandos que leem o estado geral, sem arquivos nem contas.
    static const char* const LIVRES[] = {"help", "ver", "free", "uptime", "df", "reboot"};
    bool livre = false;
    for (const char* c : LIVRES) livre = livre || !strcmp(linha, c);
    // Na tela do Terminal quem digita está com o aparelho na mão: o teste da tela azul vale sempre.
    livre = livre || (origem == Origem::Tela && !strcmp(linha, "travar"));
    if (!livre && !liberado()) {
        out.printf("%s: so com o modo desenvolvedor ligado (Configuracoes > Sistema)\n", linha);
        return true;
    }

    if (!strcmp(linha, "help")) {
        out.println("comandos: help ver free uptime df (os outros so com o modo desenvolvedor:) ls [pasta] cat <arquivo> data contas conta-criar conta-apagar sistema aup travar fabrica reboot");
        if (origem == Origem::Serial)
            out.println("so na serial: arq-abrir arq-b64 arq-bin arq-fechar rm remote [on|off|aceitar|recusar|fim|pedir <id>|servidor host[:porta] [ws]|servidor padrao]");
    } else if (!strcmp(linha, "ver")) {
        out.printf("Aurium OS %s (build %s %s) em %s\n", AURIUM_VERSAO, __DATE__, __TIME__,
                      hal::nomeModelo());
    } else if (!strcmp(linha, "free")) {
        if (origem == Origem::Serial) memoria::imprimir("free");  // o formato que os scripts do PC leem
        else { const auto e = memoria::ler(); out.printf("livre %.1f KB, maior bloco %.1f KB, menor marca %.1f KB\n", e.livre / 1024.0f, e.maiorBloco / 1024.0f, e.menorMarca / 1024.0f); }
    } else if (!strcmp(linha, "uptime")) {
        uint32_t s = millis() / 1000;
        out.printf("ligado ha %luh %02lum %02lus\n", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
    } else if (!strcmp(linha, "df")) {
        if (!hal::sdMontado()) out.println("sd: nao montado");
        else out.printf("sd: %.2f GB usados de %.2f GB\n", SD.usedBytes() / 1e9, SD.totalBytes() / 1e9);
        if (drives::cMontado()) out.printf("c: %u KB usados de %u KB\n", (unsigned)(drives::cUsado() / 1024), (unsigned)(drives::cTotal() / 1024));
    } else if (!strcmp(linha, "ls") || !strcmp(linha, "dir")) {
        cmdLs(out, arg && *arg ? arg : "/");
    } else if (!strcmp(linha, "cat") || !strcmp(linha, "type")) {
        if (arg && *arg) cmdCat(out, arg); else out.println("uso: cat <arquivo>");
    } else if (!strcmp(linha, "data") || !strcmp(linha, "date")) {
        int a, me, d, h, mi;
        if (arg && sscanf(arg, "%d-%d-%d %d:%d", &a, &me, &d, &h, &mi) == 5) {
            out.println(relogio::acertar(a, me, d, h, mi) ? "data: acertada" : "data: valor invalido");
        } else if (arg && *arg) {
            out.println("uso: data AAAA-MM-DD HH:MM");
            return true;
        }
        int hh, mm, sem, dd, mes;
        relogio::horaMinuto(hh, mm);
        if (relogio::data(sem, dd, mes)) out.printf("%02d/%02d %02d:%02d\n", dd, mes, hh, mm);
        else out.printf("%02d:%02d (hora nao acertada)\n", hh, mm);
    } else if (!strcmp(linha, "contas")) {
        cmdContas(out);
    } else if (!strcmp(linha, "conta-criar")) {
        cmdCriarConta(out, arg);
    } else if (!strcmp(linha, "conta-apagar")) {
        if (!arg || !*arg) { out.println("uso: conta-apagar <numero>"); return true; }
        if (contas::apagar(atoi(arg))) cmdContas(out);
        else out.println("conta-apagar: nao pode (ultimo administrador?)");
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
        else { out.println("uso: barra notif|update on|off"); return true; }
        out.printf("barra: %s %s\n", o, on ? "on" : "off");
    } else if (!strcmp(linha, "aviso-bateria")) {
        // Teste: mostra o aviso da Saúde da bateria de 20% ou de 80% (9.12) na próxima chance.
        const int l = arg ? atoi(arg) : 0;
        if (l != 20 && l != 80) { out.println("uso: aviso-bateria 20|80"); return true; }
        aviso_bateria::testar(l);
        out.printf("aviso-bateria: %d%% na proxima chance (conta aberta, sem bloqueio nem pop-up)\n", l);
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
        out.printf("popup: escolha %d (0 sim, 1 nao, 2 cancelar, 3 ok)\n", (int)e);
    } else if (!strcmp(linha, "previa")) {
        // Teste de desenvolvimento: reinicia e mostra a tela de idioma do setup antes do
        // login, sem apagar nada.
        const int qual = arg ? tela_setup::numeroDaPrevia(arg) : 0;
        if (!qual) { out.println("uso: previa idioma|wifi|nome|senha|aparelho|fuso|atualizacao|aparencia|cor|restaurar"); return true; }
        tela_setup::g_previaPedida = qual;
        out.printf("previa: reiniciando para mostrar a tela de %s...\n", arg);
        out.flush();
        delay(200);
        ESP.restart();
    } else if (!strcmp(linha, "fabrica")) {
        // O mesmo que Configurações → Recuperação → Apagar tudo, sem as perguntas (teste).
        // Exige "fabrica sim" para não ser digitado sem querer.
        if (!arg || strcmp(arg, "sim")) { out.println("uso: fabrica sim  (apaga TUDO e reinicia na instalacao)"); return true; }
        recuperacao::apagarTudo([](float, const char*) {});
        out.println("fabrica: tudo apagado; reiniciando na instalacao...");
        out.flush();
        delay(200);
        ESP.restart();
    } else if (!strcmp(linha, "sd-limpar")) {
        // PROVISÓRIO (dev): zera o cartão SD (só o cartão, nunca o C:), mantendo a conta e o
        // Wi-Fi (NVS). O aparelho recria as pastas do sistema no próximo boot. Exige "sim".
        if (!arg || strcmp(arg, "sim")) {
            out.println("uso: sd-limpar sim  (apaga TUDO do cartao; conta e Wi-Fi ficam no aparelho)");
            return true;
        }
        if (!hal::sdMontado()) { out.println("sd-limpar: cartao nao montado"); return true; }
        String nomes[48];
        int n = 0;
        File raiz = SD.open("/");
        for (File f = raiz.openNextFile(); f && n < 48; f = raiz.openNextFile()) {
            String nm = f.name();
            const int sl = nm.lastIndexOf('/');
            nomes[n++] = String("/") + (sl >= 0 ? nm.substring(sl + 1) : nm);
            f.close();
        }
        raiz.close();
        int ok = 0, falha = 0;
        for (int i = 0; i < n; i++) {
            if (nomes[i] == "/System Volume Information") continue;  // do Windows: não dá para apagar
            out.printf("apagando %s\n", nomes[i].c_str());
            out.flush();
            if (apagarNoCartao(nomes[i].c_str())) ok++;
            else falha++;
        }
        out.printf("sd-limpar: %d apagado(s), %d falha(s)\n", ok, falha);
    } else if (!strcmp(linha, "sistema")) {
        // "sistema" (estado), "sistema instalar <arquivo>" e "sistema anterior" (core/ota.h).
        if (!arg || !strcmp(arg, "estado")) {
            char v[16];
            const bool ant = ota::versaoAnterior(v, sizeof(v));
            out.printf("sistema: %s em %s%s; reserva: %s; anterior: %s\n", AURIUM_VERSAO, ota::parteAtual(),
                          ota::emTeste() ? " (em teste)" : "", ota::temReserva() ? "no cartao" : "nao", ant ? v : "nao ha");
        } else if (!strncmp(arg, "instalar ", 9)) {
            const ota::Resultado r = ota::instalar(arg + 9);
            out.printf("sistema instalar: %s\n", ota::texto(r));
            if (r == ota::Resultado::Ok) ota::reiniciar();
        } else if (!strcmp(arg, "anterior")) {
            if (ota::voltarAnterior()) ota::reiniciar();
            else out.println("sistema: sem versao anterior no cartao");
        } else {
            out.println("uso: sistema [estado|instalar <arquivo>|anterior]");
        }
    } else if (!strcmp(linha, "registro")) {
        // "registro [linhas]": o registro de uso, do mais novo para o mais antigo.
        const int k = arg ? atoi(arg) : 0;
        if (registro::listar(out, k > 0 ? k : 20) < 0) out.println("registro: sem o C: ou sem memoria");
    } else if (!strcmp(linha, "aup")) {
        // Teste de desenvolvimento: "aup conferir|instalar <arquivo do cartão> [c]" (core/aup.h),
        // sem a tela do Instalador.
        char* op = proximoArg(arg);
        char* arq = proximoArg(arg);
        char* disco = proximoArg(arg);
        if (!op || !arq) { out.println("uso: aup conferir|instalar <arquivo> [c]"); return true; }
        aup::Info i;
        aup::Resultado r = aup::conferir(SD, arq, i);
        if (r == aup::Resultado::Ok) {
            out.printf("aup: %s %s, %s, %u arquivo(s), %u bytes%s%s\n", i.id, i.versao,
                       i.assinado ? (i.chaveTeste ? "assinado (teste)" : "assinado") : "NAO ASSINADO", (unsigned)i.arquivos,
                       (unsigned)i.tamanho, i.instalado ? ", ja instalado: " : "", i.instalado ? i.versaoInstalada : "");
            if (!strcmp(op, "instalar")) r = aup::instalar(SD, arq, i, i.instalado ? i.instaladoNoC : disco && !strcasecmp(disco, "c"));
        }
        out.printf("aup %s: %s\n", op, aup::texto(r));
    } else if (!strcmp(linha, "travar")) {
        cmdTravar(out, arg);
    } else if (!strcmp(linha, "reboot")) {
        out.println("reiniciando...");
        out.flush();
        ESP.restart();
    } else {
        return false;
    }
    return true;
}


}  // namespace shell
