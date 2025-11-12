## Interstellar Black Hole

This project renders the original Interstellar-style accretion disk backed by a procedural starfield environment.

### Controls

- Mouse drag / scroll: orbit and dolly the camera.
- `-` / `=`: scale the black-hole mass.
- `,` / `.`: adjust exposure.
- `9` / `0`: slow down or speed up the disk animation rate.
- `H`: toggle the global starfield backdrop on/off.
- `Shift` + `Right Click`: open the AA menu (None, MSAA 2x/4x, SSAA 2x) and select with `Left Click`.
- `Esc`: quit.

Rendering now runs through a fixed 1920×1080 off-screen target; enabling MSAA or SSAA via the menu upsamples or supersamples that buffer before it is blitted to the window. The top-left HUD shows smoothed FPS, AA mode, current speed multiplier, and starfield state so you can keep an eye on performance while you tweak settings.
