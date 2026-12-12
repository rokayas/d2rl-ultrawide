Optional corner shade for 32:9 screens - for use with the Ultrawide plugin
=========================================================================

What it is
  vignette.texture is a darkened copy of the game's own vignette picture (the soft darkening towards the picture's
  edges). It fades the four screen corners to black, to hide the bare ground the game shows there on very wide
  screens. The middle of the picture and the middles of its sides are left exactly as the game has them.

  Made for 32:9 screens only (such as 5120x1440 or 3840x1080), with Ultrawide's default vignette = "window". On other
  screen shapes, or with another vignette setting, the dark parts will not sit in the corners.
  It is a game file, so it darkens the corners everywhere the game uses its vignette, the menus included, and it stays
  in use even when the plugin is switched off or removed.

Where to copy it
  It only works inside a mod: a mod must be loaded. Copy vignette.texture into the active mod's folder, at

    <game folder>\mods\<mod name>\<mod name>.mpq\data\hd\global\textures\vignette\vignette.texture

  (create the folders that are missing), then start the game with that mod. Do not put it anywhere in the game's own
  files.

How to undo it
  Delete that one file (mods\<mod name>\<mod name>.mpq\data\hd\global\textures\vignette\vignette.texture).

Licence
  This picture is derived from the game's own vignette picture (data/hd/global/textures/vignette/vignette.texture of
  Diablo II: Resurrected, version 3.4.95041). It is NOT covered by the MIT licence of the plugin. The game's assets
  belong to Blizzard Entertainment.

  vignette.texture  2,359,340 bytes  SHA-256 39F557E6601E1AA603E02082348BEFB008ACAC863A2766223CC99CBFC1B29DFB