#include "ajuda.h"

#include "../hal/teclado.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include "../core/apps.h"
#include <string.h>
#include "../core/config.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "barra.h"
#include "cores.h"
#include "fundo.h"
#include "texto.h"

namespace ajuda {

namespace {

using teclado::Tecla;
using teclado::Tipo;
using texto::Alinha;
using texto::Fonte;

// Layout (proposta; ajustar se vier um protótipo), no estilo da tela "Informação" das
// Configurações (9): fundo do tema, título em Roboto 18 (x 10, topo em y 20) e o texto em
// Roboto 12 (x 10, largura 214), 6 linhas de 14 px a partir de y 46. Barra de rolagem de
// 3 px em x 230, só quando o texto não cabe numa tela.
constexpr int TEXTO_X = 10, TEXTO_W = 214, TEXTO_Y = 46, LINHA = 14, VISIVEIS = 6;
constexpr int TITULO_Y = 20, ROLAGEM_X = 230, ROLAGEM_W = 3;
constexpr int MAX_LINHAS = 1500;   // ~6 KB de começos de linha: um manual bem grande
constexpr int MAX_BYTES_LINHA = 160;

const char* txt(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

// O texto vem de um arquivo do SD ou de um buffer na RAM (ficha do manifesto, ajuda do sistema).
struct Origem {
    File f;
    const char* mem = nullptr;
    size_t tam = 0;

    size_t ler(size_t pos, char* buf, size_t n) {
        if (pos >= tam) return 0;
        if (n > tam - pos) n = tam - pos;
        if (mem) { memcpy(buf, mem + pos, n); return n; }
        f.seek(pos);
        return f.read((uint8_t*)buf, n);
    }
};

struct Visor {
    Origem o;
    uint32_t* inicio = nullptr;  // byte em que cada linha começa (+ o fim, em inicio[n])
    int n = 0;
    int topo = 0;
    uint16_t fundo, cor, corRolagem;
};

// Quebra o texto em linhas de até TEXTO_W px, por palavra, lendo aos poucos.
void quebrar(Visor& v) {
    v.inicio = (uint32_t*)malloc((MAX_LINHAS + 1) * sizeof(uint32_t));
    if (!v.inicio) return;
    char linha[MAX_BYTES_LINHA + 8];
    int len = 0, espaco = -1;  // espaco: posição do último espaço na linha
    uint32_t ini = 0;
    v.inicio[0] = 0;
    char bloco[128];
    size_t pos = 0;
    auto fechar = [&](uint32_t proxima) {
        if (v.n >= MAX_LINHAS) return;
        v.inicio[++v.n] = proxima;
    };
    for (;;) {
        size_t lidos = v.o.ler(pos, bloco, sizeof(bloco));
        if (lidos == 0) break;
        for (size_t i = 0; i < lidos && v.n < MAX_LINHAS; i++) {
            const uint32_t p = pos + i;
            const char c = bloco[i];
            if (c == '\r') continue;
            if (c == '\n') {
                fechar(p + 1);
                ini = p + 1; len = 0; espaco = -1;
                continue;
            }
            linha[len++] = c;
            linha[len] = 0;
            if (c == ' ') espaco = len - 1;
            // Mede só ao fim de um caractere UTF-8 (o próximo byte não é de continuação).
            const bool fimDoCaractere = (i + 1 < lidos) ? ((bloco[i + 1] & 0xC0) != 0x80) : true;
            if (!fimDoCaractere && len < MAX_BYTES_LINHA) continue;
            if (texto::largura(Fonte::R12, linha) <= TEXTO_W && len < MAX_BYTES_LINHA) continue;
            // Passou da largura: quebra no último espaço ou, sem espaço, antes deste caractere.
            int corte = espaco > 0 ? espaco + 1 : len;
            if (espaco <= 0) {
                corte = len - 1;
                while (corte > 0 && (linha[corte] & 0xC0) == 0x80) corte--;
                if (corte <= 0) corte = len;
            }
            fechar(ini + corte);
            ini += corte;
            memmove(linha, linha + corte, len - corte);
            len -= corte;
            linha[len] = 0;
            espaco = -1;
            for (int k = 0; k < len; k++) if (linha[k] == ' ') espaco = k;
        }
        pos += lidos;
    }
    if (len > 0 || v.n == 0) fechar(v.o.tam);
}

void textoDaLinha(Visor& v, int i, char* out, size_t tam) {
    size_t n = v.inicio[i + 1] - v.inicio[i];
    if (n >= tam) n = tam - 1;
    n = v.o.ler(v.inicio[i], out, n);
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) n--;
    out[n] = 0;
}

void desenharTexto(Visor& v) {
    auto& t = hal::tela();
    const Fundo f = Fundo::cor(v.fundo);
    t.fillRect(0, TEXTO_Y, 240, 135 - TEXTO_Y, v.fundo);
    char buf[MAX_BYTES_LINHA + 8];
    for (int k = 0; k < VISIVEIS && v.topo + k < v.n; k++) {
        textoDaLinha(v, v.topo + k, buf, sizeof(buf));
        if (*buf) texto::desenhar(f, Fonte::R12, buf, TEXTO_X, TEXTO_Y + k * LINHA, v.cor);
    }
    if (v.n > VISIVEIS) {
        const int h = VISIVEIS * LINHA;
        const int alca = max(8, h * VISIVEIS / v.n);
        const int y = TEXTO_Y + (h - alca) * v.topo / (v.n - VISIVEIS);
        t.fillRect(ROLAGEM_X, TEXTO_Y, ROLAGEM_W, h, v.corRolagem);
        t.fillRect(ROLAGEM_X, y, ROLAGEM_W, alca, v.cor);
    }
}

void cortarTitulo(char* s, int max) {
    if (texto::largura(Fonte::R18, s) <= max) return;
    char tmp[80];
    size_t n = strlen(s);
    while (n > 0) {
        do { n--; } while (n > 0 && (s[n] & 0xC0) == 0x80);
        snprintf(tmp, sizeof(tmp), "%.*s…", (int)n, s);
        if (texto::largura(Fonte::R18, tmp) <= max) break;
    }
    strlcpy(s, tmp, 80);
}

// Setas com ou sem o Fn: aqui não se digita nada.
Tecla seta(const teclado::Evento& ev) {
    if (ev.tecla != Tecla::Caractere) return ev.tecla;
    switch (ev.c) {
        case ';': case ':': return Tecla::Cima;
        case '.': case '>': return Tecla::Baixo;
        case ',': case '<': return Tecla::Esquerda;
        case '/': case '?': return Tecla::Direita;
    }
    return ev.tecla;
}

void mostrar(Origem o, const char* titulo) {
    Visor v;
    v.o = o;
    const bool escuro = config::conta().temaEscuro;
    v.fundo = cor::tema(escuro).fundo;
    v.cor = cor::tema(escuro).texto;
    v.corRolagem = cor::tema(escuro).trilho;
    const uint32_t t0 = millis();
    quebrar(v);
    // Sem o título: pode ser o de uma mensagem do celular.
    Serial.printf("[ajuda] %d linha(s), %u bytes, quebrado em %lu ms\n", v.n, (unsigned)o.tam, millis() - t0);

    barra::desenhar();
    hal::tela().fillRect(0, 15, 240, 120, v.fundo);
    char tit[80];
    strlcpy(tit, titulo, sizeof(tit));
    cortarTitulo(tit, 220);
    texto::desenhar(Fundo::cor(v.fundo), Fonte::R18, tit, TEXTO_X, TITULO_Y, v.cor);
    if (v.inicio) desenharTexto(v);

    const int ultimoTopo = max(0, v.n - VISIVEIS);
    for (bool aberto = v.inicio != nullptr; aberto;) {
        sistema::tick();
        barra::atualizar();
        if (sistema::bloqueioPendente()) break;
        teclado::Evento ev;
        while (aberto && teclado::proximo(ev)) {
            if (ev.tipo == Tipo::Atalho) {
                if (ev.c != 'i') continue;
                aberto = false;
                break;
            }
            if (ev.tipo != Tipo::Tecla) continue;
            int novo = v.topo;
            const Tecla t = seta(ev);
            if (t == Tecla::Baixo) novo++;
            else if (t == Tecla::Cima) novo--;
            else if (t == Tecla::Direita || ev.tecla == Tecla::Espaco) novo += VISIVEIS - 1;
            else if (t == Tecla::Esquerda) novo -= VISIVEIS - 1;
            else if (ev.ehEsc() || ev.tecla == Tecla::Del) { aberto = false; break; }
            novo = constrain(novo, 0, ultimoTopo);
            if (novo != v.topo) { v.topo = novo; desenharTexto(v); }
        }
        delay(5);
    }
    free(v.inicio);
    if (v.o.f) v.o.f.close();
}

// ---------------------------------------------------------------------------------------
// Ficha do manifesto (app sem manual) e ajuda do sistema
// ---------------------------------------------------------------------------------------

const char* nomePermissao(const char* p) {
    struct P { const char* id; const char* pt; const char* en; const char* es; };
    static const P TABELA[] = {
        {"net", "Internet", "Internet", "Internet"},
        {"sd", "Cartão SD", "SD card", "Tarjeta SD"},
        {"docs", "Documentos", "Documents", "Documentos"},
        {"audio", "Áudio", "Audio", "Audio"},
        {"mic", "Microfone", "Microphone", "Micrófono"},
        {"bt", "Bluetooth", "Bluetooth", "Bluetooth"},
        {"ir", "Infravermelho", "Infrared", "Infrarrojo"},
    };
    for (const P& t : TABELA)
        if (!strcmp(t.id, p)) return txt(t.pt, t.en, t.es);
    return p;
}

String ficha(const char* appId, const char* nome) {
    String s;
    char c[64];
    (void)c;
    JsonDocument doc;
    File f = apps::abrir(appId, "manifest.json");
    if (f) { deserializeJson(doc, f); f.close(); }
    s += txt("Nome: ", "Name: ", "Nombre: "); s += nome; s += '\n';
    s += txt("Versão: ", "Version: ", "Versión: "); s += (const char*)(doc["versao"] | "?"); s += '\n';
    s += txt("Autor: ", "Author: ", "Autor: "); s += (const char*)(doc["autor"] | "?"); s += '\n';
    s += txt("Permissões: ", "Permissions: ", "Permisos: ");
    JsonArrayConst ps = doc["permissoes"].as<JsonArrayConst>();
    if (ps.size() == 0) s += txt("nenhuma", "none", "ninguno");
    bool primeiro = true;
    for (const char* p : ps) {
        if (!p) continue;
        if (!primeiro) s += ", ";
        s += nomePermissao(p);
        primeiro = false;
    }
    s += "\n\n";
    s += txt("Este app não tem manual.", "This app has no manual.", "Esta app no tiene manual.");
    return s;
}

String textoSistema() {
    struct A { const char* teclas; const char* pt; const char* en; const char* es; };
    static const A ATALHOS[] = {
        {"Opt", "Lançador", "Launcher", "Lanzador"},
        {"Alt + Tab", "Trocar de app", "Switch apps", "Cambiar de app"},
        {"Opt + Tab", "Visão de tarefas", "Task view", "Vista de tareas"},
        {"Opt + .", "Minimizar o app", "Minimize the app", "Minimizar la app"},
        {"Opt + Q", "Fechar o app", "Close the app", "Cerrar la app"},
        {"Opt + L", "Bloquear a tela", "Lock the screen", "Bloquear la pantalla"},
        {"Opt + S", "Configurações", "Settings", "Ajustes"},
        {"Opt + V", "Volume", "Volume", "Volumen"},
        {"Opt + W", "Wi-Fi", "Wi-Fi", "Wi-Fi"},
        {"Opt + B", "Bluetooth", "Bluetooth", "Bluetooth"},
        {"Opt + T", "Terminal", "Terminal", "Terminal"},
        {"Opt + I", "Esta ajuda", "This help", "Esta ayuda"},
        {"Opt + Espaço", "Print da tela", "Screenshot", "Captura de pantalla"},
        {"Opt + Del", "Gerenciador de tarefas", "Task manager", "Administrador de tareas"},
        {"Opt + N", "Notificações", "Notifications", "Notificaciones"},
        {"Ctrl + C, X, V", "Copiar, recortar, colar", "Copy, cut, paste", "Copiar, cortar, pegar"},
        {"Ctrl + Z, Y", "Desfazer, refazer", "Undo, redo", "Deshacer, rehacer"},
        {"Ctrl + A", "Selecionar tudo", "Select all", "Seleccionar todo"},
        {"Teclado USB", "Windows = Opt, F1 = ajuda", "Windows = Opt, F1 = help", "Windows = Opt, F1 = ayuda"},
        {"Mouse USB", "direito = opções, ou voltar no vazio", "right = options, or back on empty space", "derecho = opciones, o volver en lo vacío"},
    };
    String s = txt("Atalhos do sistema\n", "System shortcuts\n", "Atajos del sistema\n");
    for (const A& a : ATALHOS) {
        s += a.teclas; s += "  ·  "; s += txt(a.pt, a.en, a.es); s += '\n';
    }
    s += '\n';
    s += txt("Navegação\n"
             "Fn: um toque trava, outro destrava. Com o Fn: ; sobe, . desce, , esquerda e / direita.\n"
             "Enter abre. Segurar o Enter abre as opções do item. Esc ou Del volta.\n"
             "Letras sublinhadas: aperte a letra para usar aquele botão ou item.\n"
             "Caixas de texto: Enter começa a digitar, Enter de novo confirma e Esc para.\n"
             "No Status, Enter liga e desliga o Wi-Fi, o Bluetooth e as mensagens do celular; segurar o Enter abre as configurações.\n"
             "Numa caixa de texto, minimizar pede o Fn: Opt + Fn + .\n"
             "Tab passa pelos itens da tela e pela barra de cima.\n"
             "Os prints ficam em Documentos, na pasta prints.\n"
             "Shift com o Fn segurado liga o Caps Lock (Aa na barra).",
             "Navigation\n"
             "Fn: one tap locks it, another unlocks it. With Fn: ; up, . down, , left and / right.\n"
             "Enter opens. Holding Enter opens the item's options. Esc or Del goes back.\n"
             "Underlined letters: press the letter to use that button or item.\n"
             "Text boxes: Enter starts typing, Enter again confirms and Esc stops.\n"
             "In Status, Enter on Wi-Fi turns it on and off; holding Enter opens its settings.\n"
             "In a text box, minimizing needs Fn: Opt + Fn + .\n"
             "Tab goes through the items on the screen and the top bar.\n"
             "Screenshots are in Documents, in the prints folder.\n"
             "Shift while holding Fn turns on Caps Lock (Aa on the bar).",
             "Navegación\n"
             "Fn: un toque lo bloquea, otro lo desbloquea. Con Fn: ; arriba, . abajo, , izquierda y / derecha.\n"
             "Enter abre. Mantener Enter abre las opciones del elemento. Esc o Del vuelve.\n"
             "Letras subrayadas: pulsa la letra para usar ese botón o elemento.\n"
             "Cuadros de texto: Enter empieza a escribir, Enter otra vez confirma y Esc para.\n"
             "En el Status, Enter en Wi-Fi lo enciende y apaga; mantener Enter abre sus ajustes.\n"
             "En un cuadro de texto, minimizar pide Fn: Opt + Fn + .\n"
             "Tab pasa por los elementos de la pantalla y la barra de arriba.\n"
             "Las capturas están en Documentos, en la carpeta prints.\n"
             "Shift con Fn pulsado activa el Bloq Mayús (Aa en la barra).");
    return s;
}

}  // namespace

void doApp(const char* appId, const char* nome) {
    Origem o;
    char c[64];
    for (const char* cod : {config::codigo(idioma::atual()), "en"}) {
        snprintf(c, sizeof(c), "ajuda/%s.txt", cod);
        o.f = apps::abrir(appId, c);  // C: ou cartão, onde o app estiver
        if (o.f) break;
    }
    if (o.f) {
        o.tam = o.f.size();
        mostrar(o, nome);
        return;
    }
    const String s = ficha(appId, nome);
    o.mem = s.c_str();
    o.tam = s.length();
    mostrar(o, nome);
}

void doTexto(const char* titulo, const char* texto) {
    Origem o;
    o.mem = texto;
    o.tam = strlen(texto);
    mostrar(o, titulo);
}

void doSistema() {
    const String s = textoSistema();
    Origem o;
    o.mem = s.c_str();
    o.tam = s.length();
    mostrar(o, txt("Ajuda do sistema", "System help", "Ayuda del sistema"));
}

}  // namespace ajuda
