# Request: set the colour of the cutaway's cap (the inside of a cut wall)

From: Moonbase Raid (3D view), 21 Nov 2026, ARC 0.10.12

## Problem
With `arc_set_cutaway(..., ARC_CUTAWAY_CLIP)`, a cut wall shows its back faces as a flat cap where it is open. The
cap's grey is fixed in `arc_set_cutaway` (`c[10] = 0.16f`, arc_gfx.c ~line 1701). Under Moonbase Raid's post effects
(tone mapping, exposure .85, contrast .12) that grey comes out as a light mid-grey. So the inside of every cut wall
reads brighter than the walls themselves, and the open "troughs" draw the eye. Allan: "the inside of cut through walls
could be darker".

## Ask
- `arc_set_cutaway_cap(uint32_t rgb)` (or an extra `cap_rgb` in a `_ex` form), lasting until changed, so a game sets
  the cap's colour. Linear like the other colours, then the world mask and fog as now. 0 = the current default.
- Perhaps a darker default (about 0.05), as a cut is a hole, not a surface; that's your call for the other games.
- `frame` could list it under the cutaway (`frame.cutaway.cap`) so arc_check can test it.

## Check (Moonbase Raid, once it calls arc_set_cutaway_cap(0x0c0e12))
```arc-check
exe ../../Moonbase Raid/port/build/moonbase_raid_headless.exe
args --seed 7 --mission 0
step 30
do view3d on; focus 6 6; cam3d 30 7 50
step 20
expect frame.cutaway.cap == 0x0c0e12
```


## Done in ARC 0.10.27

- `arc_set_cutaway_cap(0xRRGGBB)`, lasting until changed, on GL, D3D11 and the software renderer; 0 = the default.
- The default stays the dark grey it was (`#292929`), so existing scenes and golden images don't move. For a darker cap call `arc_set_cutaway_cap(0x0d0d0d)`.
- `frame.cutaway {on, mode, radius, cap}` (`cap` as "#rrggbb"), so `expect frame.cutaway.cap == "#0d0d0d"` works. `ARC_HAS_CUTAWAY_CAP` 1027.
