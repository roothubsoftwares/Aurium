#pragma once
// Textos do sistema em português, inglês e espanhol (CLAUDE.md, seção 9.6).
// Por enquanto ficam no firmware; depois vêm de /system/lang/<idioma>.json.

namespace idioma {

// Pt, En e Es vêm no firmware. Os outros são pacotes instalados em /system/lang/<código>.json
// (9.6); o que faltar num pacote cai para o inglês.
enum class Lingua : unsigned char { Pt, En, Es, Fr };
constexpr int LINGUAS = 4;

enum class T : unsigned char {
    Selecionar,
    Entrar,
    SenhaIncorreta,
    TenteDeNovoEm,      // "Tente de novo em %d s."
    SenhaNaoConfere,    // corpo do pop-up de senha errada
    Sair,
    Reiniciar,
    ProgramasFechados,  // aviso de Sair, Desligar e Reiniciar com uma conta aberta
    PodeDesligar,       // tela de desligar (2026-12-20)
    PodeLigarG0,        // tela de dormir
    Bloquear,           // painel de energia com a conta aberta
    LanApps,            // menu do Launcher (2026-12-20)
    LanNotificacoes,
    LanBrilho,
    LanVolume,
    LanWifiBt,
    LanConfiguracoes,
    EmBreve,
    Ok,
    Sim,
    Nao,
    Cancelar,
    Erro,
    NenhumaConta,       // aviso provisório até existir o setup
    CrieContaSerial,
    EmConstrucao,
    TrocarPerfil,       // "Trocar de perfil [Opt + Esc]"
    TudoSeraSalvo,      // aviso antes de trocar de conta, desligar e dormir
    Atencao,
    TrocarConta,
    Dormir,
    Desligar,
    Voltar,
    DesligarLinha1,     // "Você já pode desligar"
    DesligarLinha2,     // "o seu equipamento."
    DormirLinha1,       // "Para ligar novamente,"
    DormirLinha2,       // "aperte o botão G0."
    AppEmConstrucao,    // provisório: os apps ainda não existem
    // Setup (seção 10)
    Senha,
    Repetir,
    Nome,
    Data,
    Hora,
    Pular,
    BuscandoRedes,
    Conectando,
    NaoConectou,
    ConfiraSenhaWifi,
    SenhaRecomendada,
    SenhasNaoConferem,
    ContinuarSemSenha,
    QualquerPessoa,
    DataInvalida,
    ConfiraDataHora,
    Dispositivo,        // título da tela do nome do equipamento
    Concluir,
    FusoHorario,
    HoraAtual,
    HoraInvalida,
    ConfiraHora,
    SobreAHora,         // pop-up depois de acertar a hora à mão no setup
    HoraSeraPerdida,
    // Atualização do setup (passo 7)
    Atualizando,
    BaixandoItem,       // "Baixando %s"
    ConferindoItem,
    InstalandoItem,
    TudoPronto,
    FalhaItem,          // "Não foi possível baixar %s"
    _Total
};

void definir(Lingua l);
Lingua atual();
const char* tr(T t);

// Índice 0 a 2 (pt, en, es) para as tabelas de 3 idiomas do firmware: um idioma de pacote
// usa o inglês (9.6).
int indice();

// Pt, En e Es sempre; os outros, se o pacote estiver instalado e carregado.
bool disponivel(Lingua l);
const char* nomeNativo(Lingua l);   // "Português", "Français"...
const char* codigo(Lingua l);       // "pt", "fr"...

// Lê os pacotes instalados em /system/lang/ (no boot, depois de montar o SD, e depois de
// instalar um). Devolve quantos carregou.
int carregarInstalados();

// Data curta no idioma atual: "sex, 18 de dez" (pt), "Fri, Dec 18" (en), "vie, 18 dic" (es).
// diaSemana: 0 = domingo; mes: 1 a 12.
void dataCurta(char* out, unsigned tam, int diaSemana, int dia, int mes);
// "Dom, 20 de dez de 2026" (pt), "Sun, Dec 20, 2026" (en), "Dom, 20 de dic de 2026" (es).
void dataLonga(char* out, unsigned tam, int diaSemana, int dia, int mes, int ano);

}  // namespace idioma
