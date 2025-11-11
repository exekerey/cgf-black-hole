## Interstellar Black Hole

This project now exposes two rendering paths:

- **Classic shader** – the original Interstellar-style accretion disk renderer, now backed by a starfield environment.
- **Lensing shader** – a far-field gravitational lensing view lifted from `final_project copy`, wired into the existing app.

### Controls

- Mouse drag / scroll: orbit and dolly the camera.
- `G`: toggle between classic and lensing renderers.
- `1` / `2`: switch the lensing mode between fast LUT bending and accurate RK4 tracing.
- `B` / `D`: toggle background stars or the accretion disk (lensing mode).
- `-` / `=`: scale the black-hole mass (shared).
- `,` / `.`: adjust exposure (shared).
- `[` / `]`: shift disk temperature (lensing mode).
- `;` / `'`: tweak turbulence intensity (lensing mode).
- `9` / `0`: slow down or speed up the disk animation rate.
- `H`: toggle the global starfield backdrop on/off.
- `Shift` + `Right Click`: open the AA menu (None, MSAA 2x/4x, SSAA 2x) and select with `Left Click`.
- `Esc`: quit.

Rendering now runs through a fixed 1920×1080 off-screen target; enabling MSAA or SSAA via the menu upsamples or supersamples that buffer before it is blitted to the window. The top-left HUD shows smoothed FPS, AA mode, current speed multiplier, and starfield state so you can keep an eye on performance while you tweak settings.
