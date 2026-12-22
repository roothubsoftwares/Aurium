import time
from random import randint
t = time.ticks_ms()
s = 0
for i in range(200000):
    s = (s + i * 3) & 0xFFFF
print("200 mil voltas:", time.ticks_diff(time.ticks_ms(), t), "ms")
import M5
M5.begin()
t = time.ticks_ms()
for i in range(500):
    M5.Lcd.fillRect(randint(0, 220), randint(0, 100), 20, 20, randint(0, 0xFFFFFF))
print("500 retangulos:", time.ticks_diff(time.ticks_ms(), t), "ms")
