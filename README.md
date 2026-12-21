# Glide2-CIF

Glide2-CIF lets you play the 3dfx version of **Need for Speed II Special
Edition** on an ATI 3D Rage Pro under Windows 98. It translates the game's
Glide calls to ATI 3D CIF through [CIFCore](https://github.com/SubpixelDynamics/CIFCore).
You don't need a 3dfx card.

## Installation

Use the Windows CD edition with `NFS2SEA.EXE` and an ATI display driver
that includes `ATI3DCIF.DLL`. The game runs at 640 × 480 in 16-bit colour.

1. Extract the `Glide2-CIF-NFS2SE` release ZIP or [build the DLL](BUILD.md).
2. Back up any existing `GLIDE2X.DLL` in the game folder.
3. Copy `GLIDE2X.DLL` beside `NFS2SEA.EXE`. Leave the Windows system
   folder unchanged.
4. Insert the game CD and run `NFS2SEA.EXE`. The other executable,
   `NFS2SEN.EXE`, starts the software renderer.

To uninstall, remove the DLL you copied and restore your backup.

## Settings

To change the defaults, copy [NFS2CIF.INI](release/NFS2CIF.INI) beside
the DLL. Edit the file before starting the game.

```ini
[Rendering]
GlideSkyFog=0
Profile=0
```

| Setting | Effect when set to 1 |
| --- | --- |
| `GlideSkyFog` | Brightens the sky to approximate the 3dfx version. The default retains more cloud contrast. |
| `Profile` | Saves frame timings to a new `NCFnnn.CSV` in the game folder when you quit normally. |

## Compatibility

Single-player driving on Outback and Proving Grounds has been tested in
86Box with a 4 MB Rage Pro and ATI driver 4.10.1.2628. Fog, transparency
and distant road markings can differ from the 3dfx version. Physical
hardware and multiplayer remain unverified.
