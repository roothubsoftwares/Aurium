#pragma once
// Wallpapers e dirty rectangles (CLAUDE.md, seção 6).
//
// Um Fundo é um wallpaper 240x135 em RGB565 big-endian (a ordem de bytes da tela):
// um arquivo .raw no SD e, de reserva, uma cópia embutida na flash. Também pode ser uma
// cor sólida. Nada de framebuffer: o fundo vai para a tela em faixas e, quando algo muda
// por cima, só o pedaço daquela área é relido.

#include <stdint.h>

struct Fundo {
    const char* caminhoSD = nullptr;  // ex.: "/system/wallpapers/locked.raw"
    const uint8_t* flash = nullptr;   // reserva embutida (ou nullptr)
    uint16_t corSolida = 0;           // usada se não houver imagem
    bool solido = false;
    // Área de trabalho (2026-12-19): gradiente escuro nas últimas 25 linhas, de 0% (y = 110)
    // a 20% de preto (y = 134), por trás do nome do item em foco. Vale para tudo o que é
    // lido deste fundo (textos, ícones, apagar), então nada precisa saber dele.
    bool gradiente = false;
    // Tamanho e força do gradiente (tela de bloqueio, 2026-12-20: 110 linhas, até 80%).
    uint8_t gradAltura = 25;
    uint8_t gradMax = 51;  // escurecimento na última linha, em 1/256 (51 = 20%)

    // Área de trabalho (2026-12-22): a barra e o dock são placas 30% opacas por cima da foto,
    // pretas ou, numa foto clara, brancas (o texto fica #333333). Medidas em fundo::medirMesa.
    uint8_t barraAltura = 0;  // 0 = sem placas
    bool barraClara = false, dockClaro = false;
    int16_t dockX = 0, dockL = 0;

    static Fundo cor(uint16_t c) {
        Fundo f;
        f.corSolida = c;
        f.solido = true;
        return f;
    }
};

namespace fundo {

constexpr int LARGURA = 240, ALTURA = 135;
constexpr int GRADIENTE_ALTURA = 25, GRADIENTE_Y = ALTURA - GRADIENTE_ALTURA;

// Wallpapers padrão do sistema (SD com reserva na flash).
Fundo bloqueioPadrao();
Fundo areaDeTrabalhoPadrao();

// Wallpapers do sistema (2026-12-20): 0 = o padrão da área de trabalho, 1 = o do bloqueio (sem
// ele no cartão, vale o 0). Só o 0 está na flash e não pode ser apagado.
constexpr int N_WALLPAPERS = 6;
constexpr int MINI_L = 44, MINI_A = 25;
Fundo wallpaper(int i);
bool falta(int i);            // não está no firmware nem no cartão: precisa baixar
const char* caminho(int i);   // o arquivo dele
int numero(const char* id);   // "noite" -> 1; -1 se não for um dos do sistema

// Os papéis de parede do cartão (2026-12-23), os do sistema e os que vieram da Loja:
// /system/wallpapers/<id>.raw. Todos aparecem em Personalizar, e a pessoa apaga os que quiser.
constexpr int MAX_PAPEIS = 60, TAM_ID = 24;
void caminhoPapel(const char* id, char* buf, int tam);
int listarPapeis(char (*ids)[TAM_ID], int max);  // em ordem alfabética, sem o padrão
bool apagarPapel(const char* id);
// Põe um papel na conta aberta e grava. Os que não são do sistema são copiados para o C: dela,
// para continuarem lá sem o cartão. Falso se não deu para copiar.
bool usarPapel(const char* id, bool bloqueio);
// A miniatura (MINI_L x MINI_A) de um fundo, em RGB565 big-endian.
void miniatura(const Fundo& f, uint16_t* destino);

// Preferência de fundo da conta (fundo_area / fundo_bloqueio):
//   -1 = o padrão; 0..0xFFFF = cor sólida RGB565; PREF_IMAGEM - i = o wallpaper i do sistema;
//   PREF_PROPRIA = a imagem escolhida nos arquivos, convertida em
//   /usuarios/<conta>/config/fundo_area.raw (ou fundo_bloqueio.raw).
constexpr int32_t PREF_IMAGEM = -10, PREF_PROPRIA = -100;
inline int32_t prefImagem(int i) { return PREF_IMAGEM - i; }
inline int imagemDaPref(int32_t p) {  // -1 se não for um wallpaper do sistema
    return p <= PREF_IMAGEM && p > PREF_IMAGEM - N_WALLPAPERS ? PREF_IMAGEM - p : -1;
}
// Caminho da imagem própria de uma conta.
void caminhoProprio(const char* idConta, bool bloqueio, char* buf, int tam);
// O fundo de uma conta a partir da preferência (bloqueio = wallpaper de bloqueio).
Fundo daConta(int32_t pref, bool bloqueio, const char* idConta);

// Copia para o SD os wallpapers embutidos que faltarem (primeiro boot, seção 10).
void instalarPadroes();

// O dock da área de trabalho: 24 px de altura a partir de y = 105, cantos de raio 4.
constexpr int DOCK_Y = 105, DOCK_ALTURA = 24;
// Liga as placas da barra e do dock e mede a foto embaixo de cada uma (podem dar diferente).
void medirMesa(Fundo& f, int barraAltura);

// Desenha o fundo na tela inteira, em faixas.
// Preferência da conta (config::COR_PADRAO = o padrão; senão, uma cor sólida RGB565).
void desenhar(const Fundo& f);

// Redesenha só um retângulo do fundo (apaga o que estava por cima).
void restaurar(const Fundo& f, int x, int y, int w, int h);

// Copia um retângulo do fundo para um buffer RGB565 big-endian de w*h pixels.
void ler(const Fundo& f, int x, int y, int w, int h, uint16_t* destino);

}  // namespace fundo
