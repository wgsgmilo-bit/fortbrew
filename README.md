# Fortbrew

**Fortbrew is an original, open-source battle royale homebrew game for Nintendo 3DS, PS Vita, Wii U, and the web.**

Drop into a tiny island arena with up to 8 brewers, loot chests for Brew Blasters, build walls, outrun the purple storm, and be the last one standing. Every platform uses the same C game code, the same software 3D renderer, and the same online relay, so 3DS, Vita, Wii U, and browser players can share rooms.

[![Build and Release](https://github.com/wgsgmilo-bit/fortbrew/actions/workflows/build.yml/badge.svg)](https://github.com/wgsgmilo-bit/fortbrew/actions/workflows/build.yml)

![Fortbrew banner](assets/banner/banner_256x128.png)

## Play now

| Platform | Download / entry | Notes |
| --- | --- | --- |
| **Nintendo 3DS** | [fortbrew-3ds.cia](https://github.com/wgsgmilo-bit/fortbrew/releases/download/v1.0.0/fortbrew-3ds.cia) · [fortbrew-3ds.3dsx](https://github.com/wgsgmilo-bit/fortbrew/releases/download/v1.0.0/fortbrew-3ds.3dsx) | CIA: CFW with signature patches + FBI Remote Install. 3DSX: Homebrew Launcher (put `fortbrew.3dsx` and `fortbrew.smdh` in `/3ds/fortbrew/`). |
| **PS Vita** | [fortbrew-vita.vpk](https://github.com/wgsgmilo-bit/fortbrew/releases/download/v1.0.0/fortbrew-vita.vpk) | Install with VitaShell on HENkaku / Enso firmware. |
| **Wii U** | [fortbrew-wiiu.wuhb](https://github.com/wgsgmilo-bit/fortbrew/releases/download/v1.0.0/fortbrew-wiiu.wuhb) · [fortbrew-wiiu.rpx](https://github.com/wgsgmilo-bit/fortbrew/releases/download/v1.0.0/fortbrew-wiiu.rpx) | Put the WUHB in `/wiiu/apps/fortbrew/` and launch it from the Aroma (or Tiramisu) WUHB launcher. The RPX is for the Homebrew Launcher. |
| **Web** | [Play in your browser](https://wgsgmilo-bit.github.io/fortbrew/) · [fortbrew-web.zip](https://github.com/wgsgmilo-bit/fortbrew/releases/download/v1.0.0/fortbrew-web.zip) | Works in current desktop Chrome, Firefox, Edge, and Safari. Click the game to capture the mouse and turn on sound. |

All release files live on the [v1.0.0 release page](https://github.com/wgsgmilo-bit/fortbrew/releases/tag/v1.0.0).

## Install on 3DS with FBI (QR code)

1. Use a 3DS with custom firmware (Luma3DS) and signature patches enabled. Homebrew CIAs are unsigned and will not launch without them.
2. Open **FBI** and choose **Remote Install → Scan QR Code**.
3. Point the camera at this QR code:

![QR code for fortbrew-3ds.cia](assets/qr/fortbrew-3ds-cia-qr.png)

The QR code opens `https://github.com/wgsgmilo-bit/fortbrew/releases/download/v1.0.0/fortbrew-3ds.cia`. FBI downloads and installs the CIA directly. Fortbrew then appears on the HOME Menu as **Fortbrew** with its own icon and banner.

If the scan does not work, download `fortbrew-3ds.cia` on a PC and copy it to the SD card, then install it from FBI's file browser.

## Screenshots

| Online match | Lobby with a guest | Server browser | Outfits |
| --- | --- | --- | --- |
| ![Match](assets/screenshots/match.png) | ![Lobby](assets/screenshots/lobby.png) | ![Browser](assets/screenshots/browser.png) | ![Outfits](assets/screenshots/outfits.png) |

The screenshots come from the browser preview during a cross-platform online session with the native client.

## Online play

- **FIND ROOMS** lists live public lobbies. Rooms appear as soon as a host opens one, and disappear when the host leaves.
- **HOST ROOM** opens a lobby for up to 8 players and shows a 4-letter room code to share. Press **Confirm / Enter** in the lobby to start the match for everyone.
- **Join by code** works on the web page and from the room list; consoles use **FIND ROOMS**.
- Fortbrew talks MQTT 3.1.1 inside a WebSocket to the public `test.mosquitto.org` test broker:
  - Consoles and the native client: `ws://test.mosquitto.org:8080/mqtt`
  - Browsers on HTTPS: `wss://test.mosquitto.org:8081/mqtt`
  - Topic prefix: `fortbrew/v1`
- The browser and native clients share the same broker and topics. A web host and a native guest were verified in the same lobby and match, with positions, hits, and match start syncing in both directions.
- **Public relay warning:** `test.mosquitto.org` is a shared, best-effort test service. Console traffic is plain WebSocket, so do not send private data. Rooms are not password protected. For a private community, change `FB_BROKER_*` in `src/fortbrew.h` and rebuild.

## Gameplay

- **Format:** 8 players per match. Solo Drop fills the other slots with 7 bots; online rooms fill with other brewers.
- **Loot:** open chests in the plaza and around the island for Brew Blasters (COMMON to LEGENDARY), shield potions (+50 shield), and wood (+30).
- **Harvest and build:** press Interact near trees and rocks for wood, then build a wall (costs 12 wood) to block shots.
- **Storm:** a purple circle shrinks over the match. It hurts outside the safe zone; the HUD shows the timer and minimap.
- **Win condition:** be the last brewer alive. The host decides the winner and sends the result to every client; eliminated players can spectate until the match ends.

## Controls

| Action | Web | Nintendo 3DS | PS Vita | Wii U (GamePad) |
| --- | --- | --- | --- | --- |
| Move | `W` `A` `S` `D` | Circle Pad | Left stick | Left stick (or `WASD`) |
| Look | Mouse (click to capture) | New 3DS C-stick, or drag on the bottom touch screen | Right stick | Right stick |
| Shoot | Left click | `R` / `ZR` | `R` shoulder | `ZR` / `R` (or `F`) |
| Build wall | `Q` | `L` / `ZL` | `L` shoulder | `ZL` / `L` (or `Q`) |
| Interact (chest, tree, rock) | `E` | `Y` | Triangle | `Y` (or `E`) |
| Reload | `R` | `X` / `B` | Square | `X` (or `R`) |
| Jump | `Space` | `A` | Cross | `A` (or `Space`) |
| Menus / pages | Arrow keys | D-pad | D-pad | D-pad (or arrows) |
| Confirm | `Enter` | `A` | Cross | `A` (or `Enter`) |
| Back / cancel | `Esc` | `B` | Circle | `B` (or `Esc`) |
| Pause / leave room | — | `START` | `START` | `PLUS` |

On the 3DS, the bottom screen shows this control legend. On Wii U, a USB keyboard also works for movement and actions.

## About the hero model and Jonesy

Fortbrew uses **one shared original low-poly hero mesh with six colour palettes** (Outfits screen). The default palette is named **JONESY**; the others are original colourways. Only colours change between outfits.

The attached Jonesy model could not be received in this workspace, and no properly licensed Jonesy model was found on GitHub. To respect Epic Games' intellectual property, **no third-party character model is bundled**. If you own the rights to a model you want to use, you can replace the mesh in `src/hero.c` and rebuild.

## Disclaimer

Fortbrew is an original, fan-made open-source game. It is **not affiliated with, sponsored, or endorsed by Epic Games**. It contains **no Fortnite code, art, audio, models, names, or other assets**. "Battle royale" is a genre; Fortbrew's island, characters, weapons, names, art, and code are original to this project.

## Sound effects

The game embeds eight CC0 sound effects and synthesizes its own music loops and UI blips. Source files and SHA-256 hashes are recorded in [`assets/sfx/SOURCES.json`](assets/sfx/SOURCES.json) and [`assets/sfx/UPSTREAM-ATTRIBUTION.md`](assets/sfx/UPSTREAM-ATTRIBUTION.md):

- Shoot, hit, footstep, pickup, win, lose, and error sounds come from CC0 packs in [`Mcamento8/open-game-sfx-index`](https://github.com/Mcamento8/open-game-sfx-index) (including Juhani Junkala's *The Essential Retro Video Game Sound Effects Collection* via OpenGameArt, and wobbleboxx's coin sound).
- The storm thunder comes from [`BytesNRust/spirited-drive`](https://github.com/BytesNRust/spirited-drive) (`data/sounds/thunder.wav`), traced to WuxiaScrub's "rain long thunder" on OpenGameArt, CC0 1.0.
- CC0 requires no attribution; credit is given anyway.

`tools/gen_audio.py` converts the WAV files into the C arrays in `src/generated_audio.c`, so the builds do not need a filesystem at runtime.

## Build from source

The whole game lives in `src/` and has no platform-specific game logic. Only the thin front ends in `src/main_3ds.c`, `src/main_vita.c`, `src/main_wiiu.c`, and `src/api.c` (web) differ.

### Web preview (Emscripten)

```bash
./tools/build_web.sh                 # writes web/fortbrew.js + web/fortbrew.wasm
python3 -m http.server 3005 --directory web
# open http://localhost:3005/
```

The prebuilt `web/fortbrew.js` and `web/fortbrew.wasm` are committed, so the page also runs without rebuilding.

### Nintendo 3DS (devkitARM + libctru)

```bash
make -C platform/3ds                 # -> dist/3ds/fortbrew.3dsx and fortbrew.smdh
make -C platform/3ds cia-tools       # optional: download makerom + bannertool into build/tools
make -C platform/3ds cia MAKEROM=$PWD/build/tools/makerom BANNERTOOL=$PWD/build/tools/bannertool
# -> dist/3ds/fortbrew.cia
```

Requires devkitPro with devkitARM and libctru. The CIA target needs `makerom` (v0.18) and `bannertool` (v1.2.0) on `PATH`, or passed through `MAKEROM` and `BANNERTOOL`.

### PS Vita (VitaSDK + SDL2)

```bash
export VITASDK=/usr/local/vitasdk
export PATH="$VITASDK/bin:$PATH"
cmake -S platform/vita -B build/vita -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake"
cmake --build build/vita
# -> build/vita/fortbrew.vpk
```

### Wii U (devkitPPC + wut + SDL2 portlibs)

```bash
make -C platform/wiiu                # -> dist/wiiu/fortbrew.rpx and fortbrew.wuhb
```

Requires devkitPro with devkitPPC, wut, and the Wii U SDL2 portlibs (`wiiu-sdl2`).

### CI and release pipeline

`.github/workflows/build.yml` builds all four targets on every push to `main` and on every published release:

- 3DS job: devkitARM container + `makerom` + `bannertool` → `fortbrew-3ds.cia`, `.3dsx`, `.smdh`
- Vita job: VitaSDK container → `fortbrew-vita.vpk`
- Wii U job: devkitPPC container → `fortbrew-wiiu.wuhb`, `.rpx`
- Web job: Emscripten 7.0.5 → `fortbrew-web.zip` + GitHub Pages deployment
- Release job: uploads every renamed artifact and the QR code to the published release

### Native helper and tests

```bash
gcc -std=gnu99 -O2 -w -Isrc \
  tests/headless.c src/api.c src/fb.c src/render.c src/hero.c src/audio.c \
  src/generated_audio.c src/net.c src/transport_posix.c src/game.c \
  src/game_online.c src/game_render.c -lm -o build/fortbrew-headless

build/fortbrew-headless offline_sim          # full offline match against bots
build/fortbrew-headless audio                # checks mixer output
build/fortbrew-headless shots out_dir        # renders PPM screenshots of every screen
build/fortbrew-headless join CODE 20         # joins a live room through the real relay
```

### Regenerating assets

```bash
python3 tools/gen_audio.py          # assets/sfx/*.wav -> src/generated_audio.c/.h
python3 tools/gen_assets.py         # icons, 3DS banner, Wii U splash images
python3 tools/gen_banner_tune.py    # 3DS banner jingle
python3 tools/gen_qr.py             # assets/qr/fortbrew-3ds-cia-qr.png
```

## Verification status

- **Verified in this workspace:** the native headless harness (offline match vs bots, mixer, rendered screenshots) and the web preview in a browser (menus, match, room browser, lobby, and a live online match between the web host and the native guest through the public relay).
- **Compile-verified only:** the 3DS (3DSX and CIA), Vita (VPK), and Wii U (RPX and WUHB) builds were compiled with their toolchains but could not be run on real console hardware or an emulator here. Controls, audio output, and framerate on those systems still need a hardware check.

## License

MIT. See [LICENSE](LICENSE). Sound effects are CC0; see [assets/sfx/](assets/sfx/).
