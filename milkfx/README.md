# MilkFX

A fork of FHU Companion 0.8.0.2 (itself a fork of OStrands 0.8.0) for BF Heredity, under the same GPL-3.0.
Upstream: https://github.com/dwhcn/OStrands-FHU (commit 4f6ddb5), OStrands https://gitlab.com/LilRicefield/ostrands

The build checks out upstream at that commit and copies `overlay/` over it. The changes:
- a `MilkFX_Lactate` mod event (`akActor.SendModEvent("MilkFX_Lactate", "", strength)`) that spurts the simulated
  fluid from both nipples (3BA Breast01 -> Breast03 gives the direction), landing on anyone within reach;
- everything else OStrands does (OStim/SexLab/OCum/arousal bridges, settings menu) is not connected;
- its own DLL, plugin name, ini (MilkFX.ini) and log (MilkFX.log). It uses OStrands' meshes (needs OStrands installed).
