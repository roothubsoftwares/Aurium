"""Propostas do app Aurium Remote para Android (407x904 dp). Rodar: python -X utf8 celular_telas.py <pasta de saida>"""
import sys, importlib.util
from pathlib import Path
R=Path(__file__).resolve().parents[2]; sys.path.insert(0,str(R/".claude/skills/aurium-layout/scripts"))
import aurium_tela as at
from aurium_tela import Tela
from PIL import Image, ImageDraw, ImageFont
S=2; W,H=407,904
AZ="#1F7FD1"; AZC="#379DF1"
CL=dict(f="#F7F7F7",t="#333333",a="#6E6A6A",c="#FFFFFF",l="#D8D8D8")
ES=dict(f="#1D2024",t="#F0F0F0",a="#A9ADB3",c="#2F343A",l="#454B53")
FT=str(R/"firmware/fontes/Roboto-variavel.ttf")
def ft(n,p):
    f=ImageFont.truetype(FT,round(n*S)); f.set_variation_by_axes(None) if 0 else f.set_variation_by_name(p); return f
class Cel:
    def __init__(s,w=W,h=H,tema=CL):
        s.w,s.h,s.t=w,h,tema; s.im=Image.new("RGB",(w*S,h*S),tema["f"]); s.d=ImageDraw.Draw(s.im)
    def tx(s,txt,x,y,n=16,p="Regular",cor=None,an="mm"):
        f=ft(n,p); b=s.d.textbbox((x*S,y*S),txt,font=f,anchor=an)
        if b[0]<0 or b[2]>s.w*S: print("AVISO cortado:",txt)
        s.d.text((x*S,y*S),txt,font=f,fill=cor or s.t["t"],anchor=an)
    def rr(s,x,y,w,h,r,cor=None,borda=None):
        k=4; m=Image.new("L",(round(w*S)*k//2,round(h*S)*k//2),0)
        s.d.rounded_rectangle((x*S,y*S,(x+w)*S-1,(y+h)*S-1),r*S,fill=cor,outline=borda,width=S if borda else 0)
    def ic(s,arq,cx,cy,n=24,cor=None):
        n2=n*S; m=at._mascara(arq,n2,n2); s.im.paste(cor or s.t["t"],(round(cx*S-n2/2),round(cy*S-n2/2)),m)
    def tri(s,cx,cy,r,d,cor=None):
        p={"c":[(0,-r),(r*1.2,r*.7),(-r*1.2,r*.7)],"b":[(0,r),(r*1.2,-r*.7),(-r*1.2,-r*.7)],"e":[(-r,0),(r*.7,-r*1.2),(r*.7,r*1.2)],"d":[(r,0),(-r*.7,-r*1.2),(-r*.7,r*1.2)]}[d]
        s.d.polygon([((cx+a)*S,(cy+b)*S) for a,b in p],fill=cor or s.t["t"])
    def m5(s,tela,x,y,w):
        im=tela.pronta().convert("RGB"); h=w*135/240
        im=im.resize((960,540),Image.NEAREST).resize((round(w*S),round(h*S)),Image.LANCZOS); s.im.paste(im,(round(x*S),round(y*S)))
    def aparelho(s,tela,x,y,w):
        k=w*S/763; im=Image.open(R/"firmware/tools/m5remote/cardputer.png").convert("RGBA").resize((round(763*k),round(487*k)),Image.LANCZOS)
        s.im.paste(im,(round(x*S),round(y*S)),im); s.m5(tela,x+189*w/763,y+27*w/763,236*w/763)
    def status(s):
        s.tx("10:15",28,22,14,"Medium",an="lm"); s.ic("wifiBar.svg",s.w-62,22,15); s.ic("battery.svg",s.w-34,22,18)
def area():
    t=Tela(wallpaper="wallpaper/mountain/alvorada.png"); t.barra(apps=["config"],hora="10:15"); t.dock(foco=3,nome="Aurium Remote"); return t
def pastas(e=False):
    t=Tela(escuro=e); t.pasta("/int/Usuários/Ana/Documentos",[("pasta","Fotos da viagem"),("pasta","Trabalho"),("texto","Lista de compras.txt"),("arquivo","Raptor.aup")],foco=2,lista=True); return t
def pedido():
    t=Tela(wallpaper="wallpaper/mountain/alvorada.png"); t.barra(); t.popup("decisao","Pedido de acesso","Celular da Ana (ID 482 913 057) quer ver e controlar este aparelho. Aceitar?"); return t
spec=importlib.util.spec_from_file_location("mt",R/"docs/propostas/mensagens_telas.py")
mt=importlib.util.module_from_spec(spec); spec.loader.exec_module(mt)
conversa=mt.a_conversa
def inicio():
    c=Cel(); c.status(); c.tx("Aurium Remote",28,72,24,"Medium",an="lm"); c.ic("settings.svg",367,72,24)
    c.aparelho(area(),28,122,351)
    c.tx("Cardputer da Ana",203.5,388,24,"Medium")
    c.d.ellipse((128*S,415*S,137*S,424*S),fill="#2E9E3E"); c.tx("Na sua rede Wi-Fi",145,419.5,16,cor=c.t["a"],an="lm")
    c.rr(28,452,351,56,28,AZ); c.tx("Conectar",203.5,480,18,"Medium","#FFFFFF")
    c.tx("Outros aparelhos",28,560,16,"Medium",an="lm")
    for i,(n,q) in enumerate((("Cardputer do escritório","Pela internet · seguro"),("M5 da sala","Desligado ou sem internet"))):
        y=582+i*72; c.rr(28,y,351,64,14,c.t["c"]); c.ic("device.png" if 0 else "keyboard.svg",56,y+32,26,c.t["t"] if i==0 else c.t["a"])
        c.tx(n,84,y+22,16,"Medium",c.t["t"] if i==0 else c.t["a"],an="lm"); c.tx(q,84,y+43,14,cor=c.t["a"],an="lm")
    c.rr(28,752,351,56,28,None,c.t["a"]); c.tx("Digitar um ID",203.5,780,18,"Medium",AZ); return c
def espera():
    c=Cel(); c.status(); c.tri(36,72,8,"e"); c.tx("Conectar",60,72,20,"Medium",an="lm")
    c.aparelho(pedido(),28,122,351)
    c.tx("Aperte Sim no Cardputer",203.5,392,24,"Medium")
    c.tx("Ele está perguntando se este celular",203.5,428,16,cor=c.t["a"]); c.tx("pode entrar. Só na primeira vez, se você",203.5,450,16,cor=c.t["a"]); c.tx("marcar o celular como seguro.",203.5,472,16,cor=c.t["a"])
    c.rr(28,752,351,56,28,None,c.t["a"]); c.tx("Cancelar",203.5,780,18,"Medium",AZ); return c
def topo(c):
    c.status(); c.d.ellipse((20*S,61*S,29*S,70*S),fill="#5ED16C"); c.tx("Cardputer da Ana",38,65.5,16,"Medium",an="lm"); c.tx("Encerrar",387,65.5,16,"Medium","#FF8A8A",an="rm")
def bt(c,x,y,w,h,txt,ico=None,cor=None,r=14):
    c.rr(x,y,w,h,r,cor or c.t["c"])
    if ico: c.ic(ico,x+w/2,y+h/2-10,24); c.tx(txt,x+w/2,y+h/2+17,14)
    else: c.tx(txt,x+w/2,y+h/2,16,"Medium")
def ctrl():
    c=Cel(tema=ES); topo(c); c.m5(area(),0,92,407)
    cx,cy,r=203.5,496,132
    c.d.ellipse(((cx-r)*S,(cy-r)*S,(cx+r)*S,(cy+r)*S),fill=c.t["c"])
    for d,x,y in(("c",0,-94),("b",0,94),("e",-94,0),("d",94,0)): c.tri(cx+x,cy+y,11,d)
    q=54; c.d.ellipse(((cx-q)*S,(cy-q)*S,(cx+q)*S,(cy+q)*S),fill=AZ); c.tx("OK",cx,cy,24,"Medium","#FFFFFF")
    y=660; w=115; 
    for i,(n,ic) in enumerate((("Voltar","undo.svg"),("Lançador","apps.svg"),("Tarefas","list_24dp_333_FILL0_wght400_GRAD0_opsz24.svg"))): bt(c,20+i*126,y,w,76,n,ic)
    bt(c,20,748,367,60,"",None); c.ic("keyboard.svg",152,778,26); c.tx("Teclado",174,778,18,"Medium",an="lm")
    c.tx("Vire o celular para ver todas as teclas",cx,846,14,cor=c.t["a"]); return c
def tecl():
    c=Cel(tema=ES); topo(c); c.m5(conversa(),0,92,407)
    y=345
    for l,row in enumerate((("Esc","Tab","Fn","Opt","Ctrl","Alt"),)):
        for i,n in enumerate(row): bt(c,8+i*65.8,y,60,62,n,r=10)
    for i,d in enumerate("ecbd"): c.rr(8+i*98.6,y+72,93,76,10,c.t["c"]); c.tri(8+i*98.6+46.5,y+110,11,d)
    # teclado do Android
    y0=556; c.d.rectangle((0,y0*S,W*S,H*S),fill="#121417"); kh=54
    c.tx("Teclado do próprio celular",W/2,y0+22,14,cor=c.t["a"])
    rows=["1234567890","qwertyuiop","asdfghjkl","zxcvbnm"]
    for l,row in enumerate(rows):
        x=(W-len(row)*39.6)/2
        for i,ch in enumerate(row): c.rr(x+i*39.6+2,y0+44+l*58,35.6,50,6,"#33383F"); c.tx(ch,x+i*39.6+19.8,y0+69+l*58,20)
        if l==3:
            c.rr(6,y0+44+l*58,54,50,6,"#262A2F"); c.tri(33,y0+69+l*58,8,"c"); c.rr(347,y0+44+l*58,54,50,6,"#262A2F"); c.tri(374,y0+69+l*58,8,"e")
    y=y0+44+4*58
    c.rr(6,y,60,50,6,"#262A2F"); c.tx("?123",36,y+25,14); c.rr(72,y,236,50,6,"#33383F"); c.tx("Espaço",190,y+25,14,cor=c.t["a"]); c.rr(314,y,87,50,6,AZ); c.tx("Enter",357.5,y+25,16,"Medium","#FFFFFF"); return c
def inteiro():
    c=Cel(904,407,ES); w=407*763/487-10; h=w*487/763; x=(904-w)/2; c.aparelho(pastas(),x,(407-h)/2,w)
    c.d.ellipse((24*S,29*S,33*S,38*S),fill="#5ED16C"); c.tx("Pronto",42,33.5,14,an="lm")
    bt(c,20,300,100,76,"Setas","drag_pan.svg"); bt(c,784,300,100,76,"Encerrar","power.svg"); return c
def quadro(itens,saida,titulo):
    M=44; wt=sum(c.w for _,c,_ in itens)*S+M*(len(itens)+1); ht=max(c.h for _,c,_ in itens)*S+230
    im=Image.new("RGB",(wt,ht),"#8E959E"); d=ImageDraw.Draw(im); d.text((M,28),titulo,font=ft(20,"Medium"),fill="#111111")
    x=M
    for n,c,leg in itens:
        d.text((x,92),n,font=ft(17,"Medium"),fill="#111111"); d.text((x,134),leg,font=ft(12,"Regular"),fill="#111111")
        m=Image.new("L",c.im.size,0); ImageDraw.Draw(m).rounded_rectangle((0,0,c.im.width-1,c.im.height-1),34*S,fill=255); im.paste(c.im,(x,185),m); x+=c.im.width+M
    im=im.resize((round(im.width*.62),round(im.height*.62)),Image.LANCZOS) if im.width>3000 else im
    im.save(saida); print(saida,im.size)
O=Path(sys.argv[1])
quadro([("A. Controle",ctrl(),"Setas grandes, como um controle de TV"),("B. Teclado",tecl(),"Feito para escrever"),("C. Aparelho inteiro",inteiro(),"O Cardputer desenhado, como no PC, com o celular deitado")],O/"celular_propostas.png","Aurium Remote no celular: usando o Cardputer")
quadro([("Início",inicio(),"Acha o Cardputer na mesma rede"),("Esperando o Sim",espera(),"O Cardputer pergunta, como faz com o PC")],O/"celular_inicio.png","Aurium Remote no celular: conectar")
