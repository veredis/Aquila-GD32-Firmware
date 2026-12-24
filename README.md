# Aquila GD32 Firmware

Dark purple, landscape firmware for the original **Voxelab Aquila** with the GD32 chip and a BLTouch or CR Touch probe. It's a fork of [MRiscoCProUI](https://github.com/classicrocker883/MRiscoCProUI) 2.1.3h-7, which is itself a fork of [Marlin](https://github.com/MarlinFirmware/Marlin).

![Home screen](images/home.png)

You don't open the printer or reflash the screen. The purple theme is drawn by the printer's main board on the stock Voxelab screen.

| Printing | Menus | SD card |
|---|---|---|
| ![Printing](images/print.png) | ![Control menu](images/control.png) | ![SD card](images/files.png) |

*These pictures are rendered from the firmware's own drawing commands. The lettering on a real screen looks a little different.*

## What it adds

- **Dark purple landscape screen** that works with the stock Voxelab display
- **Fast copy to the SD card over USB**, with compression, so you don't have to carry the card back and forth
- **A one-click OctoPrint button** for that copy, in [`octoprint-plugin`](octoprint-plugin)
- **Checked Z homing** at a spot you choose, which refuses positions the probe can't reach
- **A saved probing margin** you can set from the screen

## What it fixes

- Bed mesh reports that dropped columns and showed zeros
- Checking saved settings could change the mesh in use
- Copying to the SD card could overwrite a file or interrupt a job
- Blocky white leftovers and half-screen redraws in landscape

## Will it work on my printer?

Only use it if **all** of these match:

- Original Voxelab Aquila, board FFP0173 V1.0.1
- **GD32F103** chip (Voxelab calls it G32). It is **not** for N32, H32 or STM32 boards.
- BLTouch or CR Touch probe
- The stock DWIN screen. It isn't for screens made by TJC or DACAI.

## Status: early release

| | |
|---|---|
| Installs and starts on a real Aquila | Tested, December 23, 2026 |
| Purple menus on the stock screen | Tested, December 23, 2026 |
| A full print | Not tested yet |
| Fast SD copy on a real printer | Not tested yet, only with a simulated printer |
| Power-loss recovery | Not tested yet |

Expected copy time for a 4.9 MB file is about 2.5 minutes with compression, instead of about 7. That's a calculation, not a measurement.

## Install

1. **Write down your settings first**, above all your Z offset, E-steps and bed mesh. Send `M503` to get a full list.
2. Download the `.bin` from [Releases](../../releases). Keep your old firmware file too, because it's your way back.
3. Turn the printer off. On a FAT32 microSD card, make a folder named `firmware` and put the `.bin` in it as the only file.
4. Put the card in the printer and turn it on. The screen may stay blank for a bit. **Don't cut the power.**
5. **Check your Z offset before you home or print.** The default here is X -42, Y 0, Z -0.90, which fits one particular probe mount. The wrong Z offset can drive the nozzle into the bed.

To go back, do the same with your old firmware file. Give the file a name you haven't used before, or the printer may skip it.

You use this at your own risk. Flashing the wrong firmware can leave a printer unusable until it's reflashed.

## Build it yourself

You need Python and Git.

```bash
python3 -m venv venv && . venv/bin/activate
pip install platformio==6.1.18
pio run -e GD32F103RC_voxelab_maple
```

The settings in `Marlin/` are the ones used for the release. Your file won't match the release byte for byte, because the build date is stored inside it.

Every change on top of MRiscoCProUI is its own commit, so you can read or reuse them one at a time.

## Credits and license

- [MarlinFirmware](https://github.com/MarlinFirmware/Marlin), Miguel A. Risco-Castillo (MRiscoC) and [classicrocker883](https://github.com/classicrocker883/MRiscoCProUI) wrote the firmware this is built on. Their original page is kept in [UPSTREAM-README.md](UPSTREAM-README.md).
- Compression uses [heatshrink](https://github.com/atomicobject/heatshrink) by Scott Vokes.
- The changes here were written with AI agents, reviewed by a second AI, and then flashed and tried on my own printer.

The firmware is open source under the GNU GPL v3, like Marlin. See [MARLIN LICENSE](MARLIN%20LICENSE) and [LICENSE](LICENSE). The OctoPrint plugin is under the MIT license.

This project isn't connected to Voxelab.
