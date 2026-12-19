#include "idioma.h"

#include <stdio.h>

namespace idioma {

namespace {

Lingua g_atual = Lingua::Pt;

// Uma linha por texto: português, inglês, espanhol. Mesma ordem do enum T.
const char* const TEXTOS[(int)T::_Total][3] = {
    {"Selecionar", "Select", "Seleccionar"},
    {"Entrar", "Sign in", "Entrar"},
    {"Senha incorreta", "Wrong password", "Contraseña incorrecta"},
    {"Tente de novo em %d s.", "Try again in %d s.", "Inténtalo de nuevo en %d s."},
    {"Ok", "Ok", "Ok"},
    {"Sim", "Yes", "Sí"},
    {"Não", "No", "No"},
    {"Cancelar", "Cancel", "Cancelar"},
    {"Erro", "Error", "Error"},
    {"Nenhuma conta", "No accounts", "Ninguna cuenta"},
    {"Crie uma pela serial: conta-criar", "Create one over serial: conta-criar",
     "Crea una por la serie: conta-criar"},
    {"Área de trabalho em construção", "Desktop under construction", "Escritorio en construcción"},
    {"Trocar de perfil [Opt + Esc]", "Switch profile [Opt + Esc]", "Cambiar de perfil [Opt + Esc]"},
    {"Tudo o que estiver aberto será salvo.", "Everything that is open will be saved.",
     "Todo lo que esté abierto se guardará."},
    {"Atenção", "Attention", "Atención"},
    {"Trocar de conta", "Switch account", "Cambiar de cuenta"},
    {"Dormir", "Sleep", "Dormir"},
    {"Desligar", "Shut down", "Apagar"},
    {"Voltar", "Back", "Volver"},
    {"Você já pode desligar", "You can now turn off", "Ya puedes apagar"},
    {"o seu equipamento.", "your device.", "tu equipo."},
    {"Para ligar novamente,", "To turn on again,", "Para encender de nuevo,"},
    {"aperte o botão G0.", "press the G0 button.", "pulsa el botón G0."},
    {"Este app ainda não existe.", "This app does not exist yet.", "Esta app todavía no existe."},
    {"Senha", "Password", "Contraseña"},
    {"Repetir", "Repeat", "Repetir"},
    {"Nome", "Name", "Nombre"},
    {"Data", "Date", "Fecha"},
    {"Hora", "Time", "Hora"},
    {"Pular", "Skip", "Omitir"},
    {"Buscando redes…", "Searching for networks…", "Buscando redes…"},
    {"Conectando…", "Connecting…", "Conectando…"},
    {"Não conectou", "Could not connect", "No se pudo conectar"},
    {"Confira a senha e tente de novo.", "Check the password and try again.",
     "Comprueba la contraseña e inténtalo de nuevo."},
    {"Recomendado. Deixe vazio para continuar sem senha.",
     "Recommended. Leave empty to continue without a password.",
     "Recomendado. Déjalo vacío para continuar sin contraseña."},
    {"As senhas não conferem", "Passwords do not match", "Las contraseñas no coinciden"},
    {"Continuar sem senha?", "Continue without a password?", "¿Continuar sin contraseña?"},
    {"Qualquer pessoa poderá usar o aparelho.", "Anyone will be able to use the device.",
     "Cualquier persona podrá usar el equipo."},
    {"Data ou hora inválida", "Invalid date or time", "Fecha u hora no válida"},
    {"Confira os números e tente de novo.", "Check the numbers and try again.",
     "Comprueba los números e inténtalo de nuevo."},
};

}  // namespace

void definir(Lingua l) { g_atual = l; }
Lingua atual() { return g_atual; }
const char* tr(T t) { return TEXTOS[(int)t][(int)g_atual]; }

void dataCurta(char* out, unsigned tam, int diaSemana, int dia, int mes) {
    static const char* const SEMANA[3][7] = {
        {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"},
        {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"},
        {"dom", "lun", "mar", "mié", "jue", "vie", "sáb"},
    };
    static const char* const MESES[3][12] = {
        {"jan", "fev", "mar", "abr", "mai", "jun", "jul", "ago", "set", "out", "nov", "dez"},
        {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
        {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"},
    };
    const int l = (int)g_atual;
    const char* s = SEMANA[l][diaSemana % 7];
    const char* m = MESES[l][(mes - 1) % 12];
    switch (g_atual) {
        case Lingua::Pt: snprintf(out, tam, "%s, %d de %s", s, dia, m); break;
        case Lingua::En: snprintf(out, tam, "%s, %s %d", s, m, dia); break;
        case Lingua::Es: snprintf(out, tam, "%s, %d %s", s, dia, m); break;
    }
}

}  // namespace idioma
