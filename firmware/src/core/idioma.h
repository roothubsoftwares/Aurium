#pragma once
// Textos do sistema em português, inglês e espanhol (CLAUDE.md, seção 9.6).
// Por enquanto ficam no firmware; depois vêm de /system/lang/<idioma>.json.

namespace idioma {

enum class Lingua : unsigned char { Pt, En, Es };

enum class T : unsigned char {
    Selecionar,
    Entrar,
    SenhaIncorreta,
    TenteDeNovoEm,      // "Tente de novo em %d s."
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
    _Total
};

void definir(Lingua l);
Lingua atual();
const char* tr(T t);

// Data curta no idioma atual: "sex, 18 de dez" (pt), "Fri, Dec 18" (en), "vie, 18 dic" (es).
// diaSemana: 0 = domingo; mes: 1 a 12.
void dataCurta(char* out, unsigned tam, int diaSemana, int dia, int mes);

}  // namespace idioma
