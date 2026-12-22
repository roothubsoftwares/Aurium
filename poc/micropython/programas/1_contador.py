import os, sys, io
import M5
from M5 import *
from hardware import MatrixKeyboard
import time

# No formato que o UIFlow2 gera: contador, texto digitado, retangulo que anda e som.
title0 = None
label0 = None
label1 = None
rect0 = None
kb = None
n = 0
x = 0
texto = ""
antes = 0


def kb_pressed_event(kb_0):
    global texto
    k = kb.get_key()
    if k == 0x08:
        texto = texto[:-1]
    elif k is not None and 0x20 <= k <= 0x7E:
        texto = (texto + chr(k))[-16:]
    label1.setText("Voce digitou: " + texto)
    Speaker.tone(1200, 40)


def setup():
    global title0, label0, label1, rect0, kb
    M5.begin()
    Widgets.fillScreen(0x222222)
    title0 = Widgets.Title("Projeto UIFlow2", 3, 0xFFFFFF, 0x0000FF, Widgets.FONTS.DejaVu12)
    label0 = Widgets.Label("0", 10, 28, 1.0, 0xFFC107, 0x222222, Widgets.FONTS.DejaVu24)
    label1 = Widgets.Label("Voce digitou: ", 10, 64, 1.0, 0xFFFFFF, 0x222222, Widgets.FONTS.DejaVu12)
    rect0 = Widgets.Rectangle(0, 90, 20, 14, 0xFFFFFF, 0x39D353)
    kb = MatrixKeyboard()
    kb.set_callback(kb_pressed_event)


def loop():
    global n, x, antes
    M5.update()
    if time.ticks_diff(time.ticks_ms(), antes) >= 50:
        antes = time.ticks_ms()
        n += 1
        x = (x + 4) % 220
        label0.setText(str(n))
        rect0.setCursor(x=x, y=90)


if __name__ == "__main__":
    try:
        setup()
        while True:
            loop()
    except (Exception, KeyboardInterrupt) as e:
        try:
            from utility import print_error_msg

            print_error_msg(e)
        except ImportError:
            print("please update to latest firmware")
