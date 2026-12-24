"""Banners da Loja e o ícone do Dado: desenhos próprios, com os bonecos dos nossos jogos."""
import re, sys
from PIL import Image, ImageDraw
sys.path.insert(0, r"D:\Aurium M5\.claude\skills\aurium-layout\scripts")
from aurium_tela import fonte, rgb
B = "D:/AuriumStore/oficiais/"
CAR = ["......WWWW......","RRRRRRRWWRRRRRRR","RRRRRRRRRRRRRRRR","K....SRRRRS....K","KPPP.RRRRRR.PPPK","PPPPPRRRRRRPPPPP","PPPPPRRLLRRPPPPP","PPPPPSRLLRSPPPPP","PPPPPKKKKKKPPPPP","PPPP.KKKKKK.PPPP"]
CCAR = dict(R="#E32636",W="#FFFFFF",S="#A3121F",K="#101418",P="#1E2126",L="#FFC107")
def boneco(d, s, larg, x, y, p, cores):
    for i, c in enumerate(s):
        if c in cores: d.rectangle([x+i%larg*p, y+i//larg*p, x+i%larg*p+p-1, y+i//larg*p+p-1], fill=cores[c])
def letras(d, s, x, y, f, cor):
    fo = fonte(f)
    for ox, oy, c in ((1,1,"#101418"),(0,0,cor)):
        px = x
        for ch in s:
            d.text((px+ox, y+fo.subida+oy), ch, font=fo.f, fill=c, anchor="ls"); px += fo.avanco(ch)
def gt(w, h, cx, texto, car=2):
    """cx: o meio da estrada. texto: [(linha, x, y, fonte)]"""
    im = Image.new("RGB", (w, h), "#3E9BE8"); d = ImageDraw.Draw(im); hz = h*2//5
    d.rectangle([0, hz*5//9, w, hz], fill="#A9DBFA")
    for x, a in ((-14,8),(10,11),(38,7),(62,10),(92,8),(118,12),(150,8),(182,11),(212,7)):
        a = a*min(hz,20)//14
        d.polygon([(x-a*2, hz), (x, hz-a), (x+a*2, hz)], fill="#5B7F9E")
    for y in range(hz, h):
        t = (y-hz)/(h-hz); c = int(9/(t+.28)) % 2; m = 3+t*(24*car/2+8)
        d.line((0,y,w,y), fill=("#3C9A3F","#358A38")[c])
        z = 1+round(t*3); d.line((cx-m-z,y,cx+m+z,y), fill=("#E23B3B","#FFFFFF")[c]); d.line((cx-m,y,cx+m,y), fill="#5C6068")
        if c: d.line((cx-round(t),y,cx+round(t),y), fill="#FFFFFF")
    boneco(d, "".join(CAR), 16, cx-8*car, h-10*car-2, car, CCAR)
    for s, x, y, f in texto: letras(d, s, x, y, f, "#FFD54A")
    return im
def _pip():
    s = open(B+"pipoca/main.lua", encoding="utf8").read()
    pega = lambda a, b: "".join(re.findall(r'"([.A-Z]+)"', s[s.index(a):s.index(b)]))
    return pega("local COZINHEIRO","local BICHOS")[:156], pega("local PANELA","local COR_PANELA")
CC = dict(W="#FFFFFF",S="#D5DBE4",P="#F2B98A",K="#14161C",R="#E23B3B",A="#2F6FD0",B="#7A4A2A")
CP = dict(M="#FFF4D2",Y="#FFC93C",S="#59616F",R="#E23B3B",W="#FF9C9C")
def pipoca(w, h, coz, pan, texto, p=2, graos=()):
    im = Image.new("RGB", (w, h)); d = ImageDraw.Draw(im); q = 12
    for j in range(h//q+1):
        for i in range(w//q+1): d.rectangle([i*q,j*q,i*q+q-1,j*q+q-1], fill="#4E8A45" if (i+j)%2 else "#467F3E")
    for x, y, r, c in graos: d.ellipse([x-r,y-r,x+r,y+r], fill=c)
    a, b = _pip()
    boneco(d, b, 12, *pan, p, CP); boneco(d, a, 12, *coz, p, CC)
    for s, x, y, f in texto: letras(d, s, x, y, f, "#FFD54A")
    return im

# --- Dado: desenhado em 36x36 pixels e ampliado, para sair nítido na Loja.
def dado(modo):
    im = Image.new("RGB", (36, 36)); d = ImageDraw.Draw(im)
    def cubo(ox, oy, a, alt, cores, pip, topos=(0,)):
        t, e, r = cores; b = a//2
        d.polygon([(ox-a,oy+b),(ox,oy+2*b),(ox,oy+2*b+alt),(ox-a,oy+b+alt)], fill=e)
        d.polygon([(ox+1,oy+2*b),(ox+a+1,oy+b),(ox+a+1,oy+b+alt),(ox+1,oy+2*b+alt)], fill=r)
        d.polygon([(ox,oy),(ox+1,oy),(ox+a+1,oy+b),(ox+1,oy+2*b),(ox,oy+2*b),(ox-a,oy+b)], fill=t)
        def ponto(x, y, w=2, h=2): d.rectangle([round(x),round(y),round(x)+w-1,round(y)+h-1], fill=pip)
        for u in topos: ponto(ox-1+u*a//2, oy+b-1, 4, 2) if u else (ponto(ox-1, oy+b-1, 4, 3))
        k = a//4
        for q in (-1, 0, 1):   # face da esquerda: 3 em diagonal
            ponto(ox-a//2+q*k-1, oy+b+b//2+alt//2+q*(k//2+3)-1)
        for q in (-1, 1):      # face da direita: 2
            ponto(ox+a//2+q*k, oy+b+b//2+alt//2+q*(1)-1 + (0 if q<0 else 0))
    VERM = ("#FF5A52","#D92B2B","#A3161C"); BRANCO = ("#FFFFFF","#DCE3EC","#AEB9C9")
    d.rectangle([0,0,36,36], fill="#1F7A4D")
    for y in range(36):
        for x in range(36):
            if (x+y)%6 == 0 and (x-y)%6 == 0: im.putpixel((x,y), (0x2B,0x8C,0x5B))
    if modo == "um":
        d.polygon([(8,21),(18,27),(35,20),(26,15)], fill="#145A37")
        cubo(17, 1, 12, 13, VERM, "#FFFFFF")
        d.rectangle([0,27,36,36], fill="#101418"); d.line((0,27,36,27), fill="#FFC107")
        FT = dict(D=["XX.","X.X","X.X","X.X","XX."],A=["XXX","X.X","XXX","X.X","X.X"],O=["XXX","X.X","X.X","X.X","XXX"])
        for k, ch in enumerate("DADO"):
            for j, l in enumerate(FT[ch]):
                for i, c in enumerate(l):
                    if c == "X":
                        x0 = 5+k*7+i*2-(i==2)*0; d.rectangle([x0, 29+j, x0+(1 if i<2 else 0), 29+j], fill="#FFD54A")
    else:
        d.polygon([(4,27),(15,33),(26,28),(34,33),(35,24)], fill="#145A37")
        cubo(23, 3, 10, 11, BRANCO, "#D92B2B", (-1,1))
        cubo(12, 11, 10, 11, VERM, "#FFFFFF")
    g = im.resize((144,144), Image.NEAREST).resize((576,576), Image.NEAREST).convert("RGBA")
    m = Image.new("L", (576,576), 0); ImageDraw.Draw(m).rounded_rectangle([0,0,575,575], 88, fill=255); g.putalpha(m)
    return g.resize((144,144), Image.LANCZOS)
def gt_lado(): return gt(108,36,82,[("Fórmula",5,2,"M14"),("GT",5,16,"M14")])
def pip_lado(): return pipoca(108,36,(57,7),(82,14),[("Pipoca",4,7,"M16")],2,((86,9,2,"#FFF4D2"),(93,6,3,"#FFFFFF"),(100,10,2,"#FFC93C")))
def gt_largo(): return gt(216,36,168,[("Fórmula GT",10,7,"R18")])
def pip_largo(): return pipoca(216,36,(140,7),(176,14),[("Pipoca",10,7,"R18")],2,((180,9,2,"#FFF4D2"),(187,6,3,"#FFFFFF"),(196,10,2,"#FFC93C")))
def gt_alto(): return gt(98,94,49,[("Fórmula GT",10,3,"M14")],4)
def pip_alto(): return pipoca(98,94,(8,42),(52,50),[("Pipoca",18,5,"R18")],3,((58,40,4,"#FFF4D2"),(70,33,5,"#FFFFFF"),(82,41,4,"#FFC93C"),(64,30,3,"#FFC93C")))
if __name__ == "__main__":
    f = Image.new("RGB", (1500, 900), "#777")
    for i, k in enumerate((gt_lado, pip_lado)): f.paste(k().resize((432,144),0), (10+i*450, 10))
    for i, k in enumerate((gt_largo, pip_largo)): f.paste(k().resize((648,108),0), (10+i*665, 165))
    for i, k in enumerate((gt_alto, pip_alto)): f.paste(k().resize((294,282),0), (10+i*310, 285))
    ant = Image.open(B+"dado/icon.png").convert("RGBA"); x = 10
    for ic in (ant, dado("um"), dado("dois")):
        for t, k in ((36,6),(20,6),(10,6)):
            j = ic.resize((t,t), Image.LANCZOS).resize((t*k,)*2, 0); f.paste(j, (x, 590), j); x += t*k+10
        x += 40
    f.save("arte.png")
