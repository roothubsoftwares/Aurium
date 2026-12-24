#pragma once
// Aurium Remote: acesso a este aparelho pela internet, estilo AnyDesk (2026-12-19).
//
// Cada instalação tem um ID de 9 dígitos (e um segredo que prende o ID ao aparelho), na
// NVS. Com o app Aurium Remote aberto, o aparelho se conecta ao servidor intermediário
// (Cloudflare Workers, wss://, só a raiz de confiança gravada aqui) e fica esperando. Um
// PC com o programa Aurium Remote digita o ID, a pessoa aceita no pop-up, e o PC passa a ver a tela e
// apertar as teclas. Sem o "Aceitar", ninguém entra.
//
// Tela: lida pela SPI (sem framebuffer, seção 6), 2 faixas de 8 linhas por volta do loop;
// só as faixas que mudaram vão, cada uma crua ou em RLE (o que for menor). Uma volta pela
// tela inteira vira UMA mensagem WebSocket, mandada em fragmentos (uma faixa por vez), para
// gastar pouca RAM e poucas mensagens no servidor:
//   'S' y(u8) h(u8) modo(u8: 0 cru, 1 RLE) n(u16 LE) dados[n]   ... repetido ...   'F'
//   cru: w*h pixels RGB565 big-endian; RLE: (repetições u8, pixel u16 big-endian)...
// No começo da sessão vai antes 'I' w(u16 LE) h(u16 LE). Do PC chegam 'K' x y estado
// (tecla da matriz apertada/solta), 'R' (soltar todas) e 'U' x y botões rodinha(i8): o mouse do PC
// por cima da tela (x 0 a 239, y 0 a 134; botões: 1 esquerdo, 2 direito; x = 255: saiu de cima).
//
// RAM: ~45 KB do TLS enquanto conectado ao servidor, mais 3,8 KB da faixa na sessão. Fica
// conectado só com o app aberto ou durante uma sessão.
//
// O contrário (2026-12-19): o aparelho pede para acessar um PC pelo ID dele (pedir), o PC
// aceita na tela dele, e o PC manda a tela em JPEG de 240x135, uma mensagem 'J' + jpeg por
// vez; o aparelho só recebe a próxima depois de mandar 'A' (desenhou), então nunca acumula.
// Do aparelho para o PC vão as entradas (app_remote): 'C' utf8 (texto), 'V' tecla ctrl alt,
// 'M' dx dy (i16 LE, em pixels da tela do M5), 'B' botão ação, 'W' rolagem (i8), 'Z' zoom.
// O quadro fica num buffer de 32 KB só enquanto a sessão dura.
//
// Só teclado e mouse (2026-12-21): a primeira mensagem da sessão diz o que o aparelho quer,
// 'E' 0 (a tela, como acima) ou 'E' 1 (só as entradas: o PC não captura nem manda a tela, e
// o buffer do quadro não é alocado). No 'E' 1, 'M' vai em pixels do PC, e a cada 2 s vai um
// 'P' + 4 bytes que o PC devolve igual: o tempo de ida e volta diz a qualidade da conexão.

#include <stddef.h>
#include <stdint.h>

namespace m5remote {

enum class Estado : uint8_t {
    Desligado,
    SemWifi,       // quer conectar, mas o Wi-Fi não está conectado
    Conectando,
    Pronto,        // registrado no servidor, esperando pedidos
    Pedido,        // alguém pediu para acessar: falta aceitar ou recusar
    EmSessao,      // um PC está vendo e controlando este aparelho
    Pedindo,       // este aparelho pediu para acessar um PC: esperando o PC aceitar
    Vendo,         // este aparelho está vendo e controlando um PC
    Erro,          // falhou; tenta de novo sozinho
    Conferindo,    // um computador seguro está entrando pela internet: falta ele provar a chave
};

// O app (ou o shell) quer o aparelho disponível. Desligar fecha a conexão, a não ser
// que haja uma sessão (aí desliga quando a sessão acabar).
void ligar(bool sim);
bool ligado();
// Desligado no Gerenciador de tarefas: encerra a sessão e não volta nem para os computadores
// seguros, até ligar(true) (o app aberto) ou o aparelho reiniciar.
void pararAteAbrir();

// Computadores seguros (2026-12-23): o PC que a pessoa aceitou e marcou como seguro tem uma chave
// e entra sem o pop-up, pela rede local, pelo cabo ou pela internet, mesmo com o app fechado. Para
// isso, com algum PC seguro na lista, o aparelho fica conectado ao servidor sempre que há Wi-Fi.
// Pela internet, antes de ver a tela, o PC responde a um desafio: 'N' + 16 bytes daqui, 'H' +
// HMAC-SHA256(chave, "pc-net" + desafio em hex + ID deste aparelho) de lá. Os PCs que não são
// seguros só são ouvidos com o app aberto.
bool temSeguro();   // há um PC seguro na lista, mesmo sem Wi-Fi agora
bool disponivel();  // no ar: um PC seguro consegue entrar agora
// Solta a ligação parada com o servidor se falta RAM para outra conexão TLS; ela volta sozinha
// depois de 'ms'. Pode ser chamada de qualquer tarefa. Devolve se agora há RAM.
bool liberarMemoria(uint32_t ms = 60000);
// Solta a ligação parada (nunca uma sessão nem com o app aberto), por pelo menos 'ms'. Quem abre
// um app usa quando a RAM está apertada; ela só volta quando couber de novo.
void soltarParada(uint32_t ms = 60000);
// Solta a ligação parada e não deixa ela voltar enquanto isto existir: um app grande aberto, ou
// um pacote sendo baixado e instalado. Só na tarefa principal.
struct Segurar {
    explicit Segurar(bool sim = true);
    ~Segurar();
    void ligar();
private:
    bool m_sim = false;
};

Estado estado();
const char* id();          // "482913057"
void idFormatado(char* out12);  // "482 913 057"

// Pedido pendente (Estado::Pedido): quem quer acessar.
const char* pedidoDe();    // ID
const char* pedidoNome();  // nome do equipamento de quem pediu
void responder(bool aceitar, bool seguro = false);

const char* sessaoCom();   // ID do outro lado durante a sessão
const char* sessaoNome();
void encerrarSessao();
// O mesmo, mas só volta com a sessão fechada (até 1,5 s). Só na tarefa principal.
void encerrarEsperando();
bool ocupado();  // uma sessão, ou um pedido em andamento

const char* ultimoErro();

// Pedir para acessar outro aparelho (um PC) pelo ID de 9 dígitos. Só com Estado::Pronto.
bool pedir(const char* id9, bool soEntrada = false);
// Por que o último pedido não virou sessão: "recusado", "offline", "ocupado", "invalido",
// "voce_mesmo" ou "" (sem resposta ainda / deu certo).
const char* resultadoPedido();

// Estado::Vendo: a sessão é só de teclado e mouse?
bool soEntrada();
enum class Conexao : uint8_t { Medindo, Estavel, Instavel, Ruim, SemResposta };
Conexao conexao();  // só na sessão de teclado e mouse
int pingMs();       // média da ida e volta (-1 = ainda não mediu)

// Estado::Vendo: o quadro mais novo do PC (JPEG), se ainda não foi desenhado. Depois de
// desenhar, chamar quadroDesenhado() (manda 'A' ao PC, que libera o próximo).
bool quadro(const uint8_t*& jpg, size_t& n);
void quadroDesenhado();
// Estado::Vendo: manda uma entrada (teclas, mouse) ao PC.
void mandarEntrada(const uint8_t* p, size_t n);

// PCs que já se conectaram (nos dois sentidos), o mais recente primeiro.
constexpr int MAX_RECENTES = 5;
struct Recente {
    char id[10];
    char nome[33];
    bool seguro;   // tem a chave: entra sem perguntar
};
int recentes(Recente* out, int max);
void esquecerPc(const char* id);  // também tira a autorização dele

// Cabo USB: o PC autorizado manda "remote usb" no shell e a serial passa a levar a sessão
// (pacotes COBS, como na rede local). Enquanto isso o shell não lê a serial.
bool iniciarUsb();
bool usbAtivo();
// PC sem a chave pedindo pelo cabo: o sistema mostra o pop-up de Decisão e responde.
bool pedidoLocal(const char*& id, const char*& nome);
void responderLocal(bool aceitar, bool seguro);
void quem();  // "remote quem": imprime "aurium-remote <id> <nome>" (o PC procura o aparelho no cabo)

// Modo central (core/central.h): respostas ao PC pela ligação local.
void mandarCentral(const char* json);
void mandarCentral(const uint8_t* dados, size_t n);

// Chamado pelo sistema::tick().
void atualizar();
void imprimirEstado();

// Teste: outro servidor ("10.0.0.200:8787", semTls para o "wrangler dev"), ou "padrao".
void definirServidor(const char* hostPorta, bool semTls);

}  // namespace m5remote
