"""Propostas para responder às mensagens do celular (240x135). Rodar: python -X utf8 mensagens_telas.py <pasta de saida>"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / ".claude/skills/aurium-layout/scripts"))
from aurium_tela import Tela, prancha, fonte

COR = {"WhatsApp": "#128C7E", "Instagram": "#C13584", "Telegram": "#2A7AB8"}


def quebrar(s, larg, f="R12"):
    li, a = [], ""
    for p in s.split(" "):
        x = f"{a} {p}" if a else p
        if a and fonte(f).largura(x) > larg:
            li.append(a)
            a = p
        else:
            a = x
    return li + [a]


def disco(t, app, nome, cx, cy, r=9):
    """A inicial de quem escreveu, na cor do aplicativo."""
    t.d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=COR[app])
    t.texto(nome[0], cx + 1, cy - 7, "M12", "#FFFFFF", "c")


def msg(t):
    return t.tr("Oi! Você consegue chegar às 19h? Vou reservar a mesa agora.",
                "Hi! Can you be there at 7? I'm booking the table now.",
                "¡Hola! ¿Puedes llegar a las 19 h? Voy a reservar la mesa ahora.")


def resp(t):
    return t.tr("Consigo sim, até já", "Yes I can, see you", "Sí que puedo, hasta luego")


def editor(t):
    """Um app aberto qualquer, atrás do aviso."""
    t.barra(janela=True, apps=["editor"], na_tela=0, notif=True)
    t.texto(t.tr("Lista de compras.txt", "Shopping list.txt", "Lista de compras.txt"), 5, 15, "M12")
    t.hlinha(30)
    for i, s in enumerate(t.tr("Arroz|Café|Pão de queijo|Sabão em pó|Leite|Frutas", "Rice|Coffee|Bread|Soap|Milk|Fruit",
                               "Arroz|Café|Pan|Jabón|Leche|Fruta").split("|")):
        t.texto(s, 14, 34 + 16 * i)


def abre(t, foco=None):
    t.barra(janela=True, apps=["Icon/sistema/mensagens.png"], na_tela=0, foco=foco)


# --- A: aplicativo de conversas
def a_chegou(**k):
    t = Tela(**k)
    editor(t)
    t._textos = []  # o aviso cobre o app
    t.ret(0, 15, 240, 38, t.faixa)
    t.ret(0, 52, 240, 1, t.destaque)
    disco(t, "WhatsApp", "Ana", 16, 33)
    t.texto("Ana Beatriz", 32, 18, "M12")
    t.texto("Opt + N", 234, 18, "M12", alinha="d")
    t.texto(t.cortar(msg(t), "R12", 200), 32, 33)
    return t


def a_lista(vazio=False, **k):
    t = Tela(**k)
    abre(t)
    t.texto(t.tr("Mensagens", "Messages", "Mensajes"), 5, 15, "M12")
    cel = t.tr("Celular conectado", "Phone connected", "Móvil conectado")
    t.texto(cel, 234, 15, "R12", t.valor, "d")
    t.d.ellipse((234 - fonte("R12").largura(cel) - 9, 21, 234 - fonte("R12").largura(cel) - 5, 25), fill="#33CC33")
    t.hlinha(30)
    if vazio:
        t.texto(t.tr("Nenhuma mensagem", "No messages", "Sin mensajes"), 120, 62, "M12", alinha="c")
        t.texto(t.tr("As do celular aparecem aqui", "New phone messages show up here",
                     "Los nuevos del móvil salen aquí"), 120, 80, "R12", t.valor, "c")
        return t
    its = [("WhatsApp", "Ana Beatriz", msg(t), "10:15"),
           ("Instagram", "marcelo.fotos", t.tr("Que foto linda!", "Great picture!", "¡Qué foto tan bonita!"), "09:58"),
           ("WhatsApp", t.tr("Família Oliveira Santos", "Family", "Familia Oliveira Santos"),
            t.tr("Tia Rosa: quem leva o bolo no domingo?", "Rosa: who brings the cake?", "Rosa: ¿quién lleva la tarta?"), "09:40")]
    for i, (app, quem, s, h) in enumerate(its):
        y = 34 + 33 * i
        disco(t, app, quem.upper(), 25, y + 15)
        t.texto(t.cortar(quem, "M12", 140), 42, y, "M12")
        t.texto(h, 228, y, "R12", t.valor, "d")
        t.texto(t.cortar(s, "R12", 186), 42, y + 14, "R12", t.valor)
        if i == 0:
            t.seletor(16, y + 15)
    t.rolagem(35, 95, 6, 3, 0)
    return t


def a_conversa(enviada=False, falhou=False, **k):
    t = Tela(**k)
    abre(t)
    t.texto("Ana Beatriz", 5, 15, "M12")
    t.texto("WhatsApp", 234, 15, "R12", t.valor, "d")
    t.hlinha(30)
    y = 35

    def balao(s, meu, y, fraco=None):
        li = quebrar(s, 190)
        w, h = max(fonte("R12").largura(x) for x in li) + 12, 14 * len(li) + 5
        x = 228 - w if meu else 8
        cor = t.destaque if meu else t.faixa if not t.escuro else "#3D434A"
        t.ret(x, y, w, h, cor, 4)
        for i, l in enumerate(li):
            t.texto(l, x + 6, y + 1 + 14 * i, "R12", "#000000" if meu else None)
        return y + h + 4
    y = balao(msg(t), False, y)
    if enviada:
        y = balao(resp(t), True, y)
    if enviada or falhou:
        t.texto(t.tr("Enviada ao celular", "Sent to phone", "Enviado al móvil") if enviada else
                t.tr("Não enviada: sem o celular", "Not sent: no phone", "Sin enviar: falta el móvil"),
                228 if enviada else 14, y - 3 if enviada else 95, "R12", t.valor if enviada else t.vermelho, "d" if enviada else "e")
    t.campo(14, 112, 172, 19, "" if enviada else resp(t))
    t.seletor(14, 121)
    t.texto(t.tr("Enviar", "Send", "Enviar"), 230, 114, "M12", t.destaque, "d")
    return t


# --- B: cartão por cima do que estiver aberto
def b(respondendo=False, enviada=False, **k):
    t = Tela(**k)
    editor(t)
    if respondendo or enviada:
        t.escurecer(0.5)
    t._textos = []
    y = 25 if respondendo else 75
    t.ret(5, y, 230, 130 - y, t.fundo, 3, t.destaque)
    disco(t, "WhatsApp", "Ana", 21, y + 15)
    t.texto("Ana Beatriz", 36, y + 3, "M12")
    t.texto("WhatsApp", 36, y + 16, "R12", t.valor)
    if not respondendo:
        t.texto("Opt + N", 228, y + 3, "M12", t.destaque, "d")
        t.texto(t.cortar(msg(t), "R12", 212), 14, y + 34)
        return t
    t.texto("10:15", 228, y + 3, "R12", t.valor, "d")
    t.paragrafo(msg(t), 14, y + 34, 212, max_linhas=2)
    t.campo(20, 97, 156, 22, resp(t))
    t.seletor(20, 108)
    t.texto(t.tr("Enviar", "Send", "Enviar"), 226, 100, "M12", t.destaque, "d")
    return t


# --- C: a tela Notificações de hoje, com Responder
def c_lista(**k):
    t = Tela(**k)
    t.barra(apps=["editor"])
    t.texto(t.tr("Notificações", "Notifications", "Notificaciones"), 14, 17, "M14")
    t.texto(t.tr("Limpar", "Clear", "Borrar"), 228, 18, "M12", t.destaque, "d", sublinhar=0)
    t.hlinha(35)
    for i, (q, s, h) in enumerate([("Ana Beatriz · WhatsApp", msg(t), "10:15"),
                                   ("marcelo.fotos · Instagram", t.tr("Que foto linda!", "Great picture!", "¡Qué foto!"), "09:58"),
                                   (t.tr("Saúde da bateria", "Battery health", "Salud de la batería"),
                                    t.tr("Carregue o dispositivo.", "Charge your device.", "Carga tu dispositivo."), "09:12")]):
        y = 39 + 32 * i
        t.texto(q, 14, y, "M12", foco=i == 0)
        t.texto(h, 228, y, "R12", t.valor, "d")
        t.texto(t.cortar(s, "R12", 214), 14, y + 14, "R12", t.valor)
    return t


def c_msg(**k):
    t = Tela(**k)
    t.barra(apps=["editor"])
    t.texto("Ana Beatriz", 14, 17, "M14")
    t.texto("WhatsApp · 10:15", 228, 18, "R12", t.valor, "d")
    t.hlinha(35)
    t.paragrafo(msg(t), 14, 40, 212, max_linhas=4)
    t.botoes([t.tr("Apagar", "Delete", "Borrar"), t.tr("Responder", "Reply", "Responder")], 114, 228, foco=1)
    return t


if __name__ == "__main__":
    s = Path(sys.argv[1])
    prancha([a_chegou(nome="A  Conversas: chegou, por cima do app aberto"), a_conversa(nome="A  Opt + N abre a conversa: digitar e Enter"),
             b(nome="B  Cartão: chegou, por cima do app aberto"), b(True, nome="B  Opt + N: o cartão cresce e responde ali mesmo"),
             c_lista(nome="C  Notificações de hoje: Opt + N e Enter"), c_msg(nome="C  Enter em Responder abre a caixa")],
            s / "mensagens_propostas.png", titulo="Responder às mensagens do celular: três caminhos")
    prancha([a_lista(nome="Lista de conversas"), a_conversa(enviada=True, nome="Depois do Enter"),
             a_conversa(falhou=True, nome="Celular longe"), a_lista(vazio=True, nome="Vazio"),
             a_chegou(escuro=True, nome="Chegou, escuro"), a_conversa(escuro=True, enviada=True, nome="Conversa, escuro"),
             a_lista(escuro=True, idioma="es", nome="Espanhol, escuro"), a_conversa(idioma="en", falhou=True, destaque="#FFC107", nome="Inglês, cor amarela")],
            s / "mensagens_conversas.png", titulo="A  Conversas: as outras telas")
