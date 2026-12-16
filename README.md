# Mega-RV

Mega-RV is a game engine that uses MegaColor to bring games like Doom and
Duke Nukem 3D to the Sega Mega Drive with a Mega EverDrive PRO.

<p align="center">
  <img src="doom.png" alt="Doom running on the Sega Mega Drive with Mega-RV">
</p>

## Play from an SD card

1. Open [dist](dist/) and copy the **whole folder** for your game to the SD card. Keep the two files inside it together.
2. Add the game data from your own copy of the game to that same folder. Game data is not included.
3. Insert the SD card into the cartridge, turn on the console and select the `.md` file in the cartridge menu.

| Game | Folder to copy | File to add | Select in the menu |
|---|---|---|---|
| Doom | [megadoom-rv](dist/megadoom-rv/) | `DOOM1.WAD`, `DOOM.WAD` or `DOOM2.WAD` | `megadoom-rv.md` |
| Duke Nukem 3D | [megaduke-rv](dist/megaduke-rv/) | `DUKE3D.GRP` (1.3D or Atomic Edition) | `magaduke-rv.md` |

For example, a Doom II folder on your SD card should look like this.

```text
megadoom-rv/
    megadoom-rv.md
    mapper.rbf
    DOOM2.WAD
```

Each game has its own `mapper.rbf`. Keep the games in separate folders.

---

## USB and development

You can skip this section if you play from the SD card.

- **Build from source** — Open the [Engine](engine/README.md#build-on-windows),
  [MegaDoom](megadoom-rv/README.md#build-on-windows) or
  [MegaDuke](megaduke-rv/README.md#build-on-windows) instructions.
  Update `RISCV`, `M68K` and `QUARTUS` in that project's `config.ini` before
  running `python build.py`. Local builds write to `bin/` and leave `dist/` unchanged.
- **USB launch** — After building, run `python run_app.py` in the same directory.
  It uploads only the ROM and `mapper.rbf` in that project's `bin/` folder.
  See [Doom](megadoom-rv/README.md#run-over-usb) or [Duke Nukem 3D](megaduke-rv/README.md#run-over-usb)
  for game data placement. The bundled edlink launcher uses Mono on Linux and macOS.
- **Platform demo** — Copy [dist/engine](dist/engine/) to SD and
  select `mega-rv.md` to test video, sound and controller input. No game files are required.

## Licensing

The [MIT license](LICENSE) covers original Mega-RV code. See each project's
README for third-party components, source repositories and license texts.
Doom uses the GPL. Review the [Build Engine terms](megaduke-rv/src/game/dukenukem3d-master/SRC/BUILDLIC.TXT)
and [MegaDuke distribution notes](megaduke-rv/README.md#licenses-and-upstream-projects)
before redistributing Duke. Game archives are not included.
