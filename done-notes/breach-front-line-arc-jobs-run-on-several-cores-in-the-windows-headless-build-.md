# Request from Breach Front Line: arc_jobs_run on several cores in the Windows headless build too

**Why.** `arc__job_threads()` returns NULL when `ARC_HEADLESS_ONLY` is defined on Windows, so `frontline_headless.exe --cores 3` still works on one core (`arc_jobs_count()` is 1) and says nothing about it. A test that compares battles with `--cores 1` and `--cores 8` passes there without testing anything, and headless runs of 40,000 units are slower than they need be. On Linux the headless build does have the threads.

**Ask.** Give the Windows headless build the same threads. If that is not wanted, print an `ARC hint` when `--cores` above 1 cannot be followed.

**Game side (ready).** `tests/same_battle.py` runs the window build with `--headless` instead for now.

## Acceptance

In words: a game that puts `arc_jobs_count()` in its `dump()`, built with `build.bat headless` and run with `--cores 3`, reports 3.

## Done in ARC 0.12.1

The Windows headless build has the window build's threads (`src/plat_threads_win.h`, now shared), so `arc_jobs_count()` is 3 there with `--cores 3`. Where `--cores` cannot be followed (the web, or above 32) an `ARC hint` says so.
The self-test checks the count, on Windows too. `tests/same_battle.py` can use `frontline_headless.exe` again.
