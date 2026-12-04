[comment]: <> (Todo: Make Light Mode Image)
[comment]: <> (Todo: Make Dark Mode Image)

# 2 Ship 2 Harkinian — Native Keyboard & Mouse (unofficial fork)

This fork adds native keyboard and mouse controls to 2 Ship 2 Harkinian, so Majora's Mask plays like a PC game
while keeping the original game's behaviour, timing and look. It is not affiliated with or endorsed by the
2 Ship 2 Harkinian team. Like the original project, it contains no game assets: you need your own copy of the game.

The changes are on the `feature/pc-controls` branch.

### What it adds

- **Mouse camera.** The mouse turns the camera directly (raw input), with collision and camera limits kept. The
  game's own camera takes over again for Z-targeting, cutscenes and scripted camera moves.
- **Mouse aiming.** First person, bow, hookshot, Deku bubble, Zora fins, Pictograph Box and telescope follow the
  mouse. Hold right click to aim the bow or hookshot, left click to shoot.
- **PC actions.** Separate *Interact* and *Roll* keys (both use the game's A button, each only for its kind of
  action), *Walk*, and shortcuts for the items, map and masks pages and the ocarina. Majora's Mask has no jump
  button, and this fork does not add one.
- **Key prompts.** Button icons in text boxes, tutorials, the pause menu and the ocarina staff show the keys you
  have bound while you play with keyboard and mouse, drawn in the original style. With a controller everything stays
  as it was.
- **Settings.** Camera and aim sensitivity, inversion, smoothing and cursor capture under
  *Settings → Controls*, and every key can be rebound in the Bindings window.

Controller play is unchanged.

### Getting started

Build it like the original project (see [docs/BUILDING.md](docs/BUILDING.md)). In the game, open the menu
(F1 or Esc), go to *Settings → Controls* and click **Apply PC Keyboard & Mouse Layout**:

| Action | Key | Action | Key |
|---|---|---|---|
| Move | WASD | Camera | Mouse |
| Interact | E | Roll | Space |
| Attack | Left Click | Aim bow / hookshot | Hold Right Click |
| Shield | R | Target (Z) | Q |
| C buttons | Arrow keys or F, 1, 2, 3 | D-pad items | 4, 5, 6, 7 |
| Walk | Ctrl | Pause | Enter |
| Items / Map / Masks | Tab / M / X | Ocarina | C |

F2 releases or captures the cursor.

### Credits

Built on [2 Ship 2 Harkinian](https://github.com/2ship2harkinian/2ship2harkinian). The mouse capture handling is
adapted from 2 Ship 2 Harkinian pull request #922 by lightmanLP and Dumbledork01. This fork was developed with the
help of an AI assistant (Claude), as noted in the commits.

---

# 2 Ship 2 Harkinian

## Discord

Official Discord: https://discord.com/invite/sxrPyuh697

If you're having any trouble after reading through this `README`, feel free ask for help in the 2 Ship 2 Harkinian Support text channels. Please keep in mind that we do not condone piracy.

# Quick Start

2Ship does not include any copyrighted assets.  You are required to provide a supported copy of the game.

### 1. Verify your ROM dump
You can verify you have dumped a supported copy of the game by using the compatibility checker at https://2ship.equipment/. If you'd prefer to manually validate your ROM dump, you can cross-reference its `sha1` hash with the hashes [here](docs/supportedHashes.json).

### 2. Download 2 Ship 2 Harkinian from [Releases](https://github.com/2ship2harkinian/2ship2harkinian/releases)

### 3. Launch the Game!
#### Windows
* Extract the zip
* Launch `2ship.exe`

#### Linux
* Place your supported copy of the game in the same folder as the appimage.
* Execute `2ship.appimage`. You may have to `chmod +x` the appimage via terminal.

#### macOS
* Run `2ship.app`.
* When prompted, select your supported copy of the game.

### 4. Play!

Congratulations, you are now sailing with 2 Ship 2 Harkinian! Have fun!

# Configuration

### Default keyboard configuration
| N64 | A | B | Z | Start | Analog stick | C buttons | D-Pad |
| - | - | - | - | - | - | - | - |
| Keyboard | X | C | Z | Space | WASD | Arrow keys | TFGH |

### Other shortcuts
| Keys | Action |
| - | - |
| F1 | Toggle menubar |
| F11 | Fullscreen |
| Tab | Toggle Alternate assets |
| Ctrl+R | Reset |

### Graphics Backends
Currently, there are three rendering APIs supported: DirectX 11 (Windows), OpenGL (all platforms), and Metal (macOS). You can change which API to use in the `Settings` menu of the menubar, which requires a restart.

If you're having an issue with crashing, you can also change the API manually in the `2ship2harkinian.json` file by finding the `"Backend": {` section and updating the backend ID and name. Be sure to use one of the valid values:

- `0` = DirectX 11 (default on Windows)
- `1` = OpenGL
- `2` = Metal (default on macOS)

# Custom Assets

Custom assets are packed in `.o2r` or `.otr` files. To use custom assets, place them in the `mods` folder.

If you're interested in creating and/or packing your own custom asset `.o2r`/`.otr` files, check out the following tools:
* [**retro - OTR and O2R generator**](https://github.com/HarbourMasters/retro/releases/latest)
* [**fast64 - Blender plugin**](https://github.com/HarbourMasters/fast64)

# Development

If you want to manually compile 2S2H, please consult the [building instructions](docs/BUILDING.md).

# Nightly Builds
If you want to playtest a continuous integration build, you can find them at the links below. Keep in mind that these are for playtesting only, and you will likely encounter bugs and possibly crashes. 

* [Windows](https://nightly.link/2ship2harkinian/2ship2harkinian/workflows/main/develop/2ship-windows.zip)
* [Linux](https://nightly.link/2ship2harkinian/2ship2harkinian/workflows/main/develop/2ship-linux.zip)
* [Mac](https://nightly.link/2ship2harkinian/2ship2harkinian/workflows/main/develop/2ship-mac.zip)

<a href="https://github.com/Kenix3/libultraship/">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="./docs/poweredbylus.darkmode.png">
    <img alt="Powered by libultraship" src="./docs/poweredbylus.lightmode.png">
  </picture>
</a>

