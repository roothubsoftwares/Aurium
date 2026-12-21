#include "idioma.h"

#include <stdio.h>
#include <string.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include "drives.h"
#include "../hal/hal.h"

namespace idioma {

namespace {

Lingua g_atual = Lingua::Pt;

// Uma linha por texto: português, inglês, espanhol. Mesma ordem do enum T.
const char* const TEXTOS[(int)T::_Total][3] = {
    {"Selecionar", "Select", "Seleccionar"},
    {"Entrar", "Sign in", "Entrar"},
    {"Senha incorreta", "Wrong password", "Contraseña incorrecta"},
    {"Tente de novo em %d s.", "Try again in %d s.", "Inténtalo de nuevo en %d s."},
    {"A senha digitada não confere.", "The password you typed is wrong.", "La contraseña escrita no es correcta."},
    {"Sair", "Sign out", "Salir"},
    {"Reiniciar", "Restart", "Reiniciar"},
    {"Todos os programas serão fechados e o que não foi salvo será perdido.",
     "All programs will be closed and anything not saved will be lost.",
     "Todos los programas se cerrarán y lo que no se haya guardado se perderá."},
    {"Você já pode desligar esse equipamento", "You can now turn off this device", "Ya puedes apagar este equipo"},
    {"Para ligar de novo, aperte o botão G0", "To turn on again, press the G0 button", "Para encender de nuevo, pulsa el botón G0"},
    {"Bloquear", "Lock", "Bloquear"},
    {"Apps", "Apps", "Apps"},
    {"Notificações", "Notifications", "Notificaciones"},
    {"Brilho", "Brightness", "Brillo"},
    {"Volume", "Volume", "Volumen"},
    {"Wi-Fi/Bluetooth", "Wi-Fi/Bluetooth", "Wi-Fi/Bluetooth"},
    {"Configurações", "Settings", "Ajustes"},
    {"Em breve", "Coming soon", "Próximamente"},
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
    {"Dispositivo", "Device", "Dispositivo"},
    {"Concluir", "Finish", "Finalizar"},
    {"Fuso horário", "Time zone", "Zona horaria"},
    {"Hora atual", "Current time", "Hora actual"},
    {"Hora inválida", "Invalid time", "Hora no válida"},
    {"A hora vai de 00 a 23 e o minuto, de 00 a 59.", "Hours go from 00 to 23 and minutes from 00 to 59.",
     "La hora va de 00 a 23 y los minutos, de 00 a 59."},
    {"Sobre a hora", "About the time", "Sobre la hora"},
    {"Se o aparelho for desligado pela chave, a hora será perdida. Ela só continua contando enquanto "
     "o aparelho estiver em Dormir. Conectado ao Wi-Fi, ela é acertada sozinha.",
     "If the device is turned off with the switch, the time will be lost. It only keeps counting while "
     "the device is in Sleep. Connected to Wi-Fi, it is set automatically.",
     "Si el equipo se apaga con el interruptor, la hora se perderá. Solo sigue contando mientras el "
     "equipo está en Dormir. Conectado al Wi-Fi, se ajusta sola."},
    {"Atualizando", "Updating", "Actualizando"},
    {"Baixando %s", "Downloading %s", "Descargando %s"},
    {"Conferindo %s", "Checking %s", "Comprobando %s"},
    {"Instalando %s", "Installing %s", "Instalando %s"},
    {"Tudo pronto", "All set", "Todo listo"},
    {"Não foi possível baixar %s", "Could not download %s", "No se pudo descargar %s"},
};

// Nome de cada texto nos pacotes de idioma (as chaves de "textos"), na ordem do enum T.
const char* const CHAVES[(int)T::_Total] = {
    "Selecionar",
    "Entrar",
    "SenhaIncorreta",
    "TenteDeNovoEm",
    "SenhaNaoConfere",
    "Sair",
    "Reiniciar",
    "ProgramasFechados",
    "PodeDesligar",
    "PodeLigarG0",
    "Bloquear",
    "LanApps",
    "LanNotificacoes",
    "LanBrilho",
    "LanVolume",
    "LanWifiBt",
    "LanConfiguracoes",
    "EmBreve",
    "Ok",
    "Sim",
    "Nao",
    "Cancelar",
    "Erro",
    "NenhumaConta",
    "CrieContaSerial",
    "EmConstrucao",
    "TrocarPerfil",
    "TudoSeraSalvo",
    "Atencao",
    "TrocarConta",
    "Dormir",
    "Desligar",
    "Voltar",
    "DesligarLinha1",
    "DesligarLinha2",
    "DormirLinha1",
    "DormirLinha2",
    "AppEmConstrucao",
    "Senha",
    "Repetir",
    "Nome",
    "Data",
    "Hora",
    "Pular",
    "BuscandoRedes",
    "Conectando",
    "NaoConectou",
    "ConfiraSenhaWifi",
    "SenhaRecomendada",
    "SenhasNaoConferem",
    "ContinuarSemSenha",
    "QualquerPessoa",
    "DataInvalida",
    "ConfiraDataHora",
    "Dispositivo",
    "Concluir",
    "FusoHorario",
    "HoraAtual",
    "HoraInvalida",
    "ConfiraHora",
    "SobreAHora",
    "HoraSeraPerdida",
    "Atualizando",
    "BaixandoItem",
    "ConferindoItem",
    "InstalandoItem",
    "TudoPronto",
    "FalhaItem",
};

// Idiomas de pacote. Por enquanto só o francês (teste do passo 7 do setup, 2026-12-19).
struct Pacote {
    Lingua lingua;
    const char* codigo;
    const char* nome;          // nome no próprio idioma, até o pacote ser lido
    bool carregado;
    char* buf;                 // todos os textos, um atrás do outro
    const char* textos[(int)T::_Total];
};
Pacote g_pacotes[] = {{Lingua::Fr, "fr", "Français", false, nullptr, {}}};

Pacote* pacote(Lingua l) {
    for (auto& p : g_pacotes)
        if (p.lingua == l) return &p;
    return nullptr;
}

bool carregarPacote(Pacote& p) {
    char caminho[32];
    snprintf(caminho, sizeof(caminho), "/system/lang/%s.json", p.codigo);
    if (!drives::cMontado() || !drives::existe(caminho)) return false;
    File f = drives::c().open(caminho, FILE_READ);
    if (!f) return false;
    JsonDocument doc;
    DeserializationError erro = deserializeJson(doc, f);
    f.close();
    if (erro || strcmp(doc["codigo"] | "", p.codigo)) {
        Serial.printf("[idioma] %s invalido\n", caminho);
        return false;
    }
    JsonObject t = doc["textos"];
    size_t tam = 0;
    for (int i = 0; i < (int)T::_Total; i++) tam += strlen(t[CHAVES[i]] | "") + 1;
    char* buf = (char*)malloc(tam);
    if (!buf) return false;
    free(p.buf);
    p.buf = buf;
    char* w = buf;
    for (int i = 0; i < (int)T::_Total; i++) {
        const char* s = t[CHAVES[i]] | "";
        p.textos[i] = *s ? w : nullptr;  // vazio = cai para o inglês
        strcpy(w, s);
        w += strlen(s) + 1;
    }
    p.carregado = true;
    Serial.printf("[idioma] pacote %s carregado (%u bytes)\n", p.codigo, (unsigned)tam);
    return true;
}

}  // namespace

void definir(Lingua l) { g_atual = l; }
Lingua atual() { return g_atual; }
const char* tr(T t) {
    if ((int)g_atual < 3) return TEXTOS[(int)t][(int)g_atual];
    Pacote* p = pacote(g_atual);
    const char* s = p && p->carregado ? p->textos[(int)t] : nullptr;
    return s ? s : TEXTOS[(int)t][1];
}

int indice() { return (int)g_atual < 3 ? (int)g_atual : 1; }

bool disponivel(Lingua l) {
    if ((int)l < 3) return true;
    Pacote* p = pacote(l);
    return p && p->carregado;
}

const char* nomeNativo(Lingua l) {
    switch (l) {
        case Lingua::Pt: return "Português";
        case Lingua::En: return "English";
        case Lingua::Es: return "Español";
        default: {
            Pacote* p = pacote(l);
            return p ? p->nome : "?";
        }
    }
}

const char* codigo(Lingua l) {
    switch (l) {
        case Lingua::Pt: return "pt";
        case Lingua::En: return "en";
        case Lingua::Es: return "es";
        default: {
            Pacote* p = pacote(l);
            return p ? p->codigo : "en";
        }
    }
}

int carregarInstalados() {
    int n = 0;
    for (auto& p : g_pacotes)
        if (carregarPacote(p)) n++;
    return n;
}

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
    const int l = indice();
    const char* s = SEMANA[l][diaSemana % 7];
    const char* m = MESES[l][(mes - 1) % 12];
    switch (g_atual) {
        case Lingua::Pt: snprintf(out, tam, "%s, %d de %s", s, dia, m); break;
        case Lingua::En: snprintf(out, tam, "%s, %s %d", s, m, dia); break;
        case Lingua::Es: snprintf(out, tam, "%s, %d %s", s, dia, m); break;
        default: snprintf(out, tam, "%s, %s %d", s, m, dia); break;
    }
}

void dataLonga(char* out, unsigned tam, int diaSemana, int dia, int mes, int ano) {
    char curta[32];
    dataCurta(curta, sizeof(curta), diaSemana, dia, mes);
    if (curta[0] >= 'a' && curta[0] <= 'z') curta[0] -= 'a' - 'A';  // "Dom", "Sáb"
    switch (g_atual) {
        case Lingua::Pt:
        case Lingua::Es: snprintf(out, tam, "%s de %d", curta, ano); break;
        default: snprintf(out, tam, "%s, %d", curta, ano); break;
    }
}

}  // namespace idioma
