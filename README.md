# Ultrawide

A plugin for [D2RLoader](https://d2rloader.net) (Diablo II: Resurrected).

On a window wider than 19:9 the game shows a 19:9 picture in the middle with black bars at the sides, and keeps its interface in the middle 19:9. With this plugin, in a game, the picture and the interface use the whole width. It also draws the ground one room further out, and it can make monsters to your left and right notice you from as far away as the wide screen shows them.

HD graphics only. In legacy graphics, and on a window that is 19:9 or narrower, the picture is exactly as the game has it.

## What it does

- **Full-width picture.** No black bars at the sides: the world fills the whole window.
- **The mouse reaches the edges.** You can click across the whole width.
- **The vignette sits at the window's edges.** The game's soft darkening towards the picture's edges is painted for the whole window instead of the middle 19:9.
- **The interface goes to the screen's ends.** The mercenary portrait, the clock and minimap, and the side menus (inventory, character, stash, cube) sit at the window's ends, or as wide as you choose.
- **Menus before a game are left as the game has them** (by default): the title screen and character selection keep the black bars at 19:9.
- **The ground is drawn one ring further.** The game draws the room your character is in and the rooms touching it. The plugin has it also draw the rooms touching those, where the game has already built them, so the far corners of a wide picture are filled.
- **Monsters notice you sideways (aggro stretch, ON by default).** See below.

## Monsters to the left and right: the aggro stretch

The game wakes a monster when a player comes within a fixed range, the same in every direction. That range fits a 16:9 screen. On a wider screen, monsters near the left and right ends stay idle until you come closer.

With `aggro = "wide"` (the default) the plugin counts distances across the screen as shorter, in proportion to the window's width; up and down nothing changes. Monsters to your left and right then notice you from as far away, relative to the screen, as they would on a 16:9 screen. Once a monster has noticed you, it uses the true distance for everything it does.

- **This makes the game harder.** Monsters to the left and right notice you from further away, so more of them come at once. On 32:9 the reach sideways is twice the game's.
- **On by default.** Set `aggro = "game"` to switch it off.
- **Reach to the screen's edge only.** With `"wide"`, the reach sideways is about 1.4 times the distance to the screen's left and right edges, as the game's own reach is on a 16:9 screen, so monsters somewhat beyond the edges notice you too. To end it at the side edges instead, set `aggro` to about your window's shape divided by 1.4. On 32:9 that is `aggro = "23:9"`. On 21:9 the game's own reach already ends at about the side edges, so `"game"` does that.
- **Where it works.** The plugin runs this part where the game's rules run: in single player, and when your PC hosts a TCP/IP game. When you host, it applies to every player in your game with your setting; the host does not know the guests' screens. When you join someone else's game, the host's rules apply.
- **Character history.** Because this part changes a game rule, D2RLoader lists the plugin in each character's plugin history.
- **When it is on.** In a game, with HD graphics, on a window wider than 16:9. Otherwise the game's own distances are used.

## Settings

At the first start the plugin writes its settings file, `d2rloader\config\ultrawide.toml`, with an explanation above every line. The file is read when the game starts, so restart the game after a change.

| Setting | Values | Default |
|---|---|---|
| `enabled` | `true`: the plugin works. `false`: it changes nothing at all. | `true` |
| `vignette` | `"window"`: the vignette at the window's edges. `"game"`: where the game puts it, at the 19:9 edges (the sides then stay dark). A width such as `"28:9"` or `3.1`: the vignette's edges at that width in the middle of the window; the strips outside it are black, with a soft fade just inside. Takes effect at the next start of the game. | `"window"` |
| `interface` | `"window"`: the interface spans the whole window. `"game"`: the game's middle 19:9. A width such as `"24:9"` or `2.67`: that wide (never narrower than 19:9, never wider than the window). | `"window"` |
| `title_screen` | `"game"`: the title screen, character selection and other menus before a game as the game has them (black bars at 19:9, mouse and interface in the middle). `"wide"`: the settings above apply there too. | `"game"` |
| `draw_distance` | `"far"`: the ground drawn two rooms out from your character's room. `"game"`: one room out, as the game has it. | `"far"` |
| `aggro` | `"wide"`: monsters notice you sideways in proportion to the window's width (see above). `"game"`: as the game has it. A shape such as `"23:9"` or `2.56`: as if the window had that shape. | `"wide"` |

A setting that is not understood is replaced by its default, and the log says so.

With `vignette = "window"` and `title_screen = "game"`, the black bars at the menus end with a hard edge instead of the game's soft fade. The game paints its vignette only at start and when the window changes size, so it cannot follow a game starting or ending.

## Known limits

- **Bare ground in the far corners.** The game draws its detailed ground (the ground's texture, grass and small clutter) only on a fixed-size square around your character. On very wide screens the far corners lie outside it and show flat ground. The plugin does not change that square.
- **Monsters and objects further out** still appear only when the game sends them, as before. The extra ring of ground comes a moment after you enter a new room, so a dark patch can show briefly in a far corner.
- **Small rooms.** Where rooms are small (some dungeons, caves, towns), two rooms may still not reach the corners.
- **HD graphics only.** Legacy graphics are left exactly as the game has them.
- **Game and loader version.** Built for game version 3.4.95041 with D2RLoader 1.4.0-beta; it runs unchanged with 1.4.1-beta. At every start the plugin looks up each game routine it uses by its bytes and cross-checks them. If anything differs, for example after a game update, it changes nothing and says so in its log. The ground ring and the aggro stretch are checked on their own: if only their places differ, they stay off and the rest works.

## Tested with

Game version 3.4.95041 (Steam), D2RLoader 1.4.1-beta and 1.4.0-beta, one PC with a 5120x1440 (32:9) screen, single player.

Not tested: other screen shapes, TCP/IP games (hosting or joining), and legacy graphics beyond being left unchanged by design.

## Install

With the game closed, copy `d2rl-ultrawide.dll` into `d2rloader\plugins` in your game folder, or install it from the D2RLoader hub. Start the game through D2RLoader.

- **Settings:** `d2rloader\config\ultrawide.toml`, written at the first start.
- **Log:** `d2rloader\logs\ultrawide.log`. It says at start what was found and changed, and in a game when the picture is lifted, when drawing further and the aggro stretch turn on or off, and why. The loader starts the log afresh at every start.
- **Remove:** with the game closed, delete `d2rloader\plugins\d2rl-ultrawide.dll`. The settings file can be deleted too.
- **A problem?** Please send `d2rloader\logs\ultrawide.log` from the start where it happened, before you start the game again.

## Optional: corner shade for 32:9

`extras/optional - corner shade for 32x9/` holds a darkened copy of the game's vignette picture that fades the four screen corners to black, to hide the bare ground there. It is a separate, optional file for a mod folder, made for 32:9 only. It is not covered by the MIT licence; read the note in that folder.

## Build from source

You need [w64devkit](https://github.com/skeeto/w64devkit) (MinGW-w64 GCC). Version 0.4.1 was built with w64devkit 2.11.0 (GCC 16.2.0).

```powershell
.\build.ps1 -Compiler "C:\path\to\w64devkit\bin"
```

The result is `build\d2rl-ultrawide.dll`. The same sources and compiler give the same file byte for byte. For 0.4.1 its SHA-256 is:

```
E6A5A38A1E73D0904354150CAF35FE5F4AD9749D695D292FBECB0111A2A821C4
```

`tests\test_ultrawide.cpp` is an offline test that needs no running game. Its first part searches a copy of the game's memory image, which is not part of this repository; without it that part is skipped. How to run it is described at the top of the file.

The details, with the game's addresses, are at the top of `src/ultrawide.cpp`.

## Licence

MIT, see [LICENSE](LICENSE). The headers in `sdk/` are the D2RLoader plugin SDK (SDK 0.4.0, plugin ABI 5), also MIT, see `sdk/LICENSE`. The optional corner shade picture is not covered by the MIT licence (see its note).

This is a fan-made plugin. It is not affiliated with or endorsed by Blizzard Entertainment or the D2RLoader project.
