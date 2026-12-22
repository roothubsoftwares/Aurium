import gc
a = []
while True:
    a.append(bytearray(1000))
    print("blocos", len(a), "livre", gc.mem_free()) if len(a) % 20 == 0 else None
