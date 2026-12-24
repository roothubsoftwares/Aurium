import sys
sys.path.insert(0, r"D:\Aurium M5\.claude\skills\aurium-layout\scripts")
from aurium_tela import Tela, prancha, atalhos, fonte, rgb, L, A
from PIL import Image, ImageDraw
from functools import lru_cache
import math
K=2
BRANCO,CLARO,CINZA,ESCURO="#FFFFFF","#CFD8DC","#78909C","#455A64"
AZUL,AMARELO,VERDE,VERMELHO,LARANJA="#1E9BE0","#FFC928","#43C04A","#E5483F","#F2A31B"
class D:
    def __init__(s): s.i=Image.new("RGBA",(512*K,512*K)); s.d=ImageDraw.Draw(s.i)
    def r(s,a,b,c,e,cor,r=0): s.d.rounded_rectangle([v*K for v in(a,b,c,e)],r*K,fill=cor)
    def b(s,x,y,r,cor): s.d.ellipse([(x-r)*K,(y-r)*K,(x+r)*K,(y+r)*K],fill=cor)
    def p(s,ps,cor): s.d.polygon([(x*K,y*K) for x,y in ps],fill=cor)
    def t(s,ps,w,cor):
        s.d.line([(x*K,y*K) for x,y in ps],fill=cor,width=w*K,joint="curve")
        for x,y in ps: s.b(x,y,w/2,cor)
def tv(d):
    d.r(8,56,504,392,ESCURO,40); d.r(48,96,464,352,AZUL,10); d.r(140,424,372,464,CINZA,16); d.r(226,380,286,440,CINZA)
def ar(d):
    d.r(8,80,504,300,CLARO,44); d.r(56,230,456,268,CINZA,16); d.b(430,150,22,VERDE)
    for x in(130,256,382): d.t([(x,350),(x-34,440)],40,AZUL)
def vent(d):
    d.r(232,330,280,480,CINZA); d.r(130,452,382,500,CINZA,20); d.b(256,190,186,CLARO)
    for k in range(3):
        a=k*2*math.pi/3-math.pi/2; d.b(256+88*math.cos(a),190+88*math.sin(a),70,AZUL)
    d.b(256,190,40,ESCURO)
def box(d):
    d.r(16,210,496,420,ESCURO,44); d.b(420,316,26,VERDE); d.r(76,296,260,336,CINZA,16)
    d.d.arc([v*K for v in(136,50,376,290)],215,325,fill=AZUL,width=40*K); d.b(256,150,34,AZUL)
def dvd(d):
    d.b(256,180,164,CLARO); d.b(256,180,48,ESCURO); d.r(8,250,504,440,ESCURO,36); d.r(60,300,330,336,CINZA,12); d.b(424,344,30,LARANJA)
def proj(d):
    d.r(8,150,504,400,CLARO,50); d.b(176,275,104,ESCURO); d.b(176,275,60,AMARELO); d.r(340,220,450,252,CINZA,12); d.r(340,290,450,322,CINZA,12); d.r(70,390,140,440,CINZA); d.r(372,390,442,440,CINZA)
def ctl(d):
    d.r(150,8,362,504,ESCURO,60); d.b(256,96,40,VERMELHO)
    for y in(210,300,390):
        for x in(210,302): d.b(x,y,30,CLARO if y!=210 else AMARELO)
FN=dict(tv=tv,ar=ar,vent=vent,box=box,dvd=dvd,proj=proj,ctl=ctl)
@lru_cache(None)
def ic(n,l):
    d=D(); FN[n](d); im=d.i.crop(d.i.getbbox()); k=l/max(im.size)
    return im.convert("RGBa").resize((max(1,round(im.width*k)),max(1,round(im.height*k))),Image.LANCZOS).convert("RGBA")
def ap(t,n,cx,cy,l):
    im=ic(n,l); t.img.paste(im,(cx-im.width//2,cy-im.height//2),im)
import aurium_tela as at
_o=at.icone_app
at.icone_app=lambda n,l: ic(n[1:],l) if n[0]=="@" else _o(n,l)
B=dict(apps=["@ctl"],na_tela=0)
TIPOS=lambda t:[("tv",t.tr("TV")),("ar",t.tr("Ar-condicionado","Air conditioner","Aire acond.")),("vent",t.tr("Ventilador","Fan","Ventilador")),("box",t.tr("Box","Box","Box")),("dvd",t.tr("DVD e Blu-ray","DVD and Blu-ray","DVD y Blu-ray")),("proj",t.tr("Projetor","Projector","Proyector"))]
def cab(t,s,**b):
    t.barra(janela=True,**{**B,**b}); t.texto(s,4,15,"M12",max_larg=228); t.hlinha(30)
def mais(t,cx,cy,r,cor=None):
    c=cor or t.destaque; t.d.ellipse((cx-r,cy-r,cx+r,cy+r),fill=c); q=r*5//10
    t.d.rectangle((cx-q,cy-1,cx+q,cy),fill=(255,)*3); t.d.rectangle((cx-1,cy-q,cx,cy+q-1),fill=(255,)*3)
CASA=[("tv","TV da sala"),("ar","Ar do quarto"),("vent","Ventilador"),("box","Box da sala"),("proj","Projetor da igreja")]

def casaA(i="pt",e=False,foco=0,vazio=False,**k):
    "janela padrao em lista"
    t=Tela(escuro=e,idioma=i,nome="A  Início: lista, com Adicionar no fim",**k); cab(t,t.tr("Controles","Remotes","Mandos"))
    ad=t.tr("Adicionar","Add","Añadir")
    its=[] if vazio else CASA[:4]
    for n,(a,s) in enumerate(its):
        cy=42+20*n; ap(t,a,22,cy,16); t.texto(s,36,cy-7,"M12" if n==foco else "R12")
        if n==foco: t.seletor(14,cy)
    cy=42+20*len(its); mais(t,22,cy,7); t.texto(ad,36,cy-7,"M12" if vazio else "R12",sublinhar=0)
    if vazio: t.seletor(14,cy); t.nome="Início vazio"
    return t
def casaB(i="pt",e=False,foco=0,**k):
    "cartoes 3x2"
    t=Tela(escuro=e,idioma=i,nome="B  Início: cartões grandes",**k); t.barra(janela=True,**B)
    its=CASA+[("+",t.tr("Adicionar","Add","Añadir"))]
    for n,(a,s) in enumerate(its):
        x=6+77*(n%3); y=20+49*(n//3); f=n==foco
        t.ret(x,y,74,45,t.faixa,4,t.destaque if f else None)
        if f: t.ret(x+1,y+1,72,43,None,3,t.destaque)
        if a=="+": mais(t,x+37,y+22,12)
        else: ap(t,a,x+37,y+22,32)
    t.texto(its[foco][1],120,118,"M12",alinha="c")
    return t
def tecla(t,x,y,s,w=15,ativo=False,h=15):
    t.ret(x,y,w,h,t.destaque if ativo else t.faixa,3,None if ativo else t.linha)
    c="#FFFFFF" if ativo else None
    m=dict(c="cima",b="baixo",e="esq",d="dir").get(s) if s in("^c","^b","^e","^d") else None
    cx,cy=x+w//2,y+h//2; cor=rgb(c) if c else t.cor_texto
    if s=="^c": t.d.polygon([(cx-3,cy+2),(cx+3,cy+2),(cx,cy-2)],fill=cor)
    elif s=="^b": t.d.polygon([(cx-3,cy-2),(cx+3,cy-2),(cx,cy+2)],fill=cor)
    elif s=="^e": t.d.polygon([(cx+2,cy-3),(cx+2,cy+3),(cx-2,cy)],fill=cor)
    elif s=="^d": t.d.polygon([(cx-2,cy-3),(cx-2,cy+3),(cx+2,cy)],fill=cor)
    else: t.texto(s,cx,cy-7,"M12",c,alinha="c",conferir=False)
def casaC(i="pt",e=False,**k):
    "ja e o controle"
    t=Tela(escuro=e,idioma=i,nome="C  Início: já abre no último controle usado",**k); t.barra(janela=True,**B)
    t.d.polygon([(12,58),(12,70),(6,64)],fill=t.cor_texto); t.d.polygon([(228,58),(228,70),(234,64)],fill=t.cor_texto)
    ap(t,"tv",66,58,64); t.texto("TV da sala",66,94,"M14",alinha="c")
    for n,(s,r,w) in enumerate((("Ok",t.tr("Ligar","Power","Encender"),24),("^c",t.tr("Volume +"),24),("^b",t.tr("Volume −"),24),("M",t.tr("Mudo","Mute","Silencio"),24),("Tab",t.tr("Todas","All keys","Todas"),24))):
        tecla(t,132,24+21*n,s,26); t.texto(r,164,25+21*n)
    for n in range(6):
        x=36+12*n
        if n==5: t.d.rectangle((x-3,122,x+3,123),fill=t.cor_texto); t.d.rectangle((x,119,x+1,126),fill=t.cor_texto)
        else: t.d.ellipse((x-2,121,x+2,125),fill=t.destaque if n==0 else t.trilho)
    return t
def tipo(i="pt",e=False,foco=0,**k):
    t=Tela(escuro=e,idioma=i,nome="1  Que aparelho é?",**k); cab(t,t.tr("Que aparelho é?","What device is it?","¿Qué aparato es?"))
    for n,(a,s) in enumerate(TIPOS(t)):
        cx=44+76*(n%3); cy=54+42*(n//3); ap(t,a,cx,cy,30)
        if n==foco: t.seletor(cx-15,cy); t.texto(s,120,117,"M12",alinha="c")
    return t
def marca(i="pt",e=False,busca="",foco=0,**k):
    t=Tela(escuro=e,idioma=i,nome="2  Marca: é só digitar",**k); cab(t,t.tr("TV: qual é a marca?","TV: which brand?","TV: ¿qué marca?"))
    t.icone("search.svg",11,36,13); t.ret(30,34,198,18,"#FFFFFF",borda=t.destaque); w=t.texto(busca or "s",35,35,"R12","#222222")[2]; t.d.line((w+1,37,w+1,48),fill=rgb("#222222"))
    for n,s in enumerate(["Samsung","Sankey","Sanyo","Sceptre"]):
        t.texto(s,30,56+16*n,"M12" if n==foco else "R12")
        if n==foco: t.seletor(30,64+16*n)
    t.rolagem(56,60,9,4,0)
    t.hlinha(119); t.texto(t.tr("Não sei a marca","I don't know the brand","No sé la marca"),30,119)
    return t
def ligada(i="pt",e=False,foco=0,**k):
    t=Tela(escuro=e,idioma=i,nome="3  Como está agora?",**k); cab(t,"TV Samsung"); ap(t,"tv",48,78,60)
    t.texto(t.tr("A TV está ligada?","Is the TV on?","¿La TV está encendida?"),98,42,"M12")
    lt=atalhos([t.tr("Desligada","Off","Apagada"),t.tr("Ligada","On","Encendida")])
    for n,(s,q) in enumerate(((t.tr("Desligada","Off","Apagada"),t.tr("vou tentar ligar","I'll try to turn it on","voy a encenderla")),(t.tr("Ligada","On","Encendida"),t.tr("vou mudar o volume","I'll change the volume","cambiaré el volumen")))):
        y=62+32*n; t.texto(s,98,y,"M12" if n==foco else "R12",sublinhar=lt[n]); t.texto(q,98,y+13,cor=t.valor)
        if n==foco: t.seletor(98,y+8)
    return t
def ondas(t,x,y,on=True):
    for r in(8,15,22): t.d.arc((x-r,y-r,x+r,y+r),-50,50,fill=t.destaque if on else t.trilho,width=3)
def testeA(i="pt",e=False,on=False,**k):
    t=Tela(escuro=e,idioma=i,nome="4  Teste: Enter manda o próximo código",**k); cab(t,t.tr("Aponte para a TV","Point at the TV","Apunta a la TV"))
    ap(t,"ctl",26,64,46); ondas(t,42,58); ap(t,"tv",106,64,60)
    t.texto("3",164,40,"R22",alinha="e"); t.texto(t.tr("de 7","of 7","de 7"),179,47,cor=t.valor)
    t.ret(164,68,64,4,t.trilho,2); t.ret(164,68,27,4,t.destaque,2)
    t.texto(t.tr("Volume +") if on else t.tr("Ligar","Power","Encender"),164,76)
    t.hlinha(94)
    tecla(t,8,99,"Enter",38); t.texto(t.tr("tentar o próximo","try the next one","probar el siguiente"),52,100)
    tecla(t,8,116,"^e",38); t.texto(t.tr("repetir o anterior","repeat previous","repetir anterior"),52,117)
    s=t.tr("Funcionou","It worked","Funcionó"); w=fonte("M12").largura(s); t.ret(232-w-10,104,w+10,20,t.destaque,3); t.texto(s,227-w,107,"M12","#FFFFFF",sublinhar=0,conferir=False)
    return t
def nome(i="pt",e=False,**k):
    t=Tela(escuro=e,idioma=i,nome="5  Nome e Salvar",**k); cab(t,t.tr("Pronto! Dê um nome","Done! Name it","¡Listo! Ponle nombre")); ap(t,"tv",48,78,60)
    t.texto(t.tr("Nome do controle","Remote name","Nombre del mando"),98,46); t.campo(98,64,130,22,"TV da sala")
    t.botoes([t.tr("Voltar","Back","Volver"),t.tr("Salvar","Save","Guardar")],112)
    return t
def ctlTV(i="pt",e=False,ativo="^c",**k):
    t=Tela(escuro=e,idioma=i,nome="6  Controle da TV: as teclas são os botões",**k); cab(t,"TV da sala")
    def l(x,y,s,r,w=16): tecla(t,x,y,s,w,s==ativo); t.texto(r,x+w+5,y+1)
    l(8,36,"L",t.tr("Ligar","Power","Encender")); l(8,55,"M",t.tr("Mudo","Mute","Silencio")); l(8,74,"F",t.tr("Fonte","Source","Fuente")); l(8,93,"H",t.tr("Início","Home","Inicio")); l(8,112,"Esc",t.tr("Voltar","Back","Volver"),26)
    cx,cy=120,66
    for s,dx,dy in(("^c",0,-22),("^b",0,22),("^e",-24,0),("^d",24,0)): tecla(t,cx+dx-10,cy+dy-9,s,21,s==ativo,19)
    tecla(t,cx-10,cy-9,"Ok",21,ativo=="Ok",19)
    t.texto("0 a 9" if i!="en" else "0 to 9",120,102,"M12",alinha="c"); t.texto(t.tr("canais","channels","canales"),120,115,cor=t.valor,alinha="c")
    for n,(a,b,r) in enumerate((("−","+",t.tr("Volume")),("[","]",t.tr("Canal","Channel","Canal")))):
        y=36+19*n; tecla(t,172,y,a); tecla(t,189,y,b)
    t.texto("Vol",208,37); t.texto("Can" if i!="en" else "Ch",208,56)
    tecla(t,172,74,"N",16); t.texto("Netflix",193,75)
    tecla(t,172,93,"I",16); t.texto("Info",193,94)
    tecla(t,172,112,"Tab",26); t.texto(t.tr("Mais","More","Más"),203,113)
    return t
def ctlAr(i="pt",e=False,**k):
    t=Tela(escuro=e,idioma=i,nome="7  Controle do ar: a temperatura manda",**k); cab(t,"Ar do quarto")
    t.texto("23",16,38,"R40"if False else "M34"); x=16+fonte("M34").largura("23"); t.texto("°C",x+3,42,"M14")
    t.texto(t.tr("Ligado","On","Encendido"),16,82,cor=t.valor)
    for n,(s,r,v) in enumerate((("M",t.tr("Modo","Mode","Modo"),t.tr("Frio","Cool","Frío")),("V",t.tr("Vento","Fan","Viento"),t.tr("Médio","Medium","Medio")),("O",t.tr("Oscilar","Swing","Oscilar"),True))):
        y=38+21*n; tecla(t,106,y,s,16); t.texto(r,128,y+1)
        if v is True: t.chave(y+8,True)
        else: t.texto(v,228,y+1,"M12",alinha="d")
    t.hlinha(105); tecla(t,8,112,"^c",16); tecla(t,26,112,"^b",16); t.texto(t.tr("Temperatura","Temperature","Temperatura"),47,113)
    tecla(t,136,112,"Enter",38); t.texto(t.tr("Desligar","Turn off","Apagar"),180,113)
    return t
if __name__=="__main__":
    import os
    P=r"D:\Aurium M5\docs\propostas"
    a=[casaA(),casaB(),casaC(),casaC(e=True)]; a[3].nome="C  no tema escuro"
    prancha(a,os.path.join(P,"controle_remoto_inicio.png"),escala=4)
    prancha([tipo(),marca(),ligada(),testeA(),nome(),ctlTV(),ctlAr(),ctlTV(e=True)],os.path.join(P,"controle_remoto_passos.png"),escala=4)
    prancha([f(i) for i in("en","es") for f in(ligada,testeA,ctlTV,casaC)]+[testeA(on=True),casaA(vazio=True)],"p_idiomas.png",colunas=4,escala=2)
