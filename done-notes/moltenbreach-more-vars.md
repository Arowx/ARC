# Request from MOLTEN BREACH: raise the arc_var limit (256)

**From:** D:\Projects\MechBattleArc (MOLTEN BREACH), 3 Dec 2026

## The problem
`arc_core.c` keeps vars in `static var_rec g_vars[256]`. MOLTEN BREACH registers about 270 (every rules number is an
`arc_var`, as ARC's docs recommend). Past 256, `arc_var()` quietly stops registering: the pointer keeps its value, but
the var isn't listed by `vars`, `--set name=value` does nothing, and the inspector doesn't show it. About 55 of our
career and campaign tuning vars (`career.start_credits`, `camp.loot`, `camp.militia` ...) have been silently dead for
balance sweeps. We only found it when adding two more vars knocked `camp.crew_food` off and a test failed.

## What would help
1. Raise the limit (1024, or grow the table), so a rules-heavy game fits.
2. When a var can't be registered, say so once: an `ARC warn var table full: <name> not registered` line (and in
   `arc_report.py` / doctor), instead of failing silently.
3. Optional: `frame.vars_count` / `vars_max` in the dump, so a test can assert nothing was dropped.

## On our side
Until then the game registers fewer per-weapon vars (no dmg/heat/range/ammo for the shield; no heat/ammo/energy for
rifles). When this lands we'll drop that and add a test that every `reg()` name appears in `vars`.


## Done in ARC 0.10.27

- The table holds `ARC_VARS_MAX` = 1024 (was 256).
- Past it: `ARC warn var table full (1024): NAME not registered` (the first 16 drops); the var still works as a plain float.
- Dump: `vars_count`, `vars_max`, and `vars_dropped` after drops.
- `arc_report` runs the game for 60 ticks and fails on any `ARC warn` line; the doctor warns past 1024 distinct `arc_var("...")` names.
