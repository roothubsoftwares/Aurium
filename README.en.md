<p align="center"><img src="docs/imagens/area-de-trabalho.png" alt="Aurium OS desktop" width="480"></p>

<p align="center"><a href="README.md">Português</a> · <b>English</b></p>

# Aurium OS

An operating system for the **M5Stack Cardputer**.

A Cardputer usually runs one firmware at a time. Aurium stays on the device and opens programs in windows, with a desktop, user accounts, settings and an app store. It has two purposes:

- **Use it.** Computer keyboard and mouse, infrared remote control, phone messages, files and games.
- **Build on it.** Write an app in **Lua** or **Python** (or ask an AI to write it), send it to the device and open it without erasing anything else.

> **Testing stage (0.0.13).** Developed and tested on the original Cardputer. There is no ready-made download yet: you install it by building the source. The Cardputer-Adv is planned but has not been tested.

The system itself speaks English, Portuguese and Spanish. The detailed guides are in Portuguese for now.

## Install

You need Python 3, Git and a USB-C **data** cable. This replaces the firmware on the device.

```powershell
pip install platformio
git clone https://github.com/roothubsoftwares/Aurium.git
cd Aurium/firmware
python -m platformio run -e recuperacao
python -m platformio run -e cardputer -t upload --upload-port COM3
```

- Find your port with `python -m platformio device list` and use it in place of `COM3`.
- If the upload can't connect, unplug the cable, hold **G0**, plug it back in, release G0 and try again.
- To go back to the original firmware, use M5Stack's [M5Burner](https://docs.m5stack.com/en/uiflow/m5burner/intro).

Full guide (Portuguese): [docs/INSTALAR.md](docs/INSTALAR.md)

## Write an app

| Language | For | How it gets there |
|---|---|---|
| **Lua** | Aurium apps and games | USB cable or an `.aup` package |
| **Python** (MicroPython) | [UIFlow2](https://uiflow2.m5stack.com) projects | a `.py` file on the SD card |
| **C++** | changing the system itself | building the firmware |

See the [app guide](docs/CRIAR-APPS.md), the [Lua API](docs/api-apps.md) and the [examples](exemplos).

## Related projects

- [**Aurium Store**](https://github.com/roothubsoftwares/AuriumStore): official apps and the catalog the device reads.
- [**Aurium Remote**](https://github.com/roothubsoftwares/AuriumRemote): the Windows program and the remote access server. Access is approved on the device, but it is **not end-to-end encrypted**.

## License

[GPL version 3 or later](LICENSE), with an [exception](docs/licenca/EXCEPTION-APPS.md) that lets Lua apps use any license. Examples are MIT. "Aurium OS" is a project trademark. Aurium is independent and is not an M5Stack product.
