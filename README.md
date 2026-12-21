# Glide2-CIF

Glide2-CIF lets you play the 3dfx version of **Need for Speed II Special
Edition** on an ATI 3D Rage Pro under Windows 98. It translates the game's
Glide calls to ATI 3D CIF through [CIFCore](https://github.com/SubpixelDynamics/CIFCore).
You don't need a 3dfx card.

## Installation

Use the Windows CD edition with `NFS2SEA.EXE` and an ATI display driver
that includes `ATI3DCIF.DLL`. The game runs at 640 × 480 in 16-bit colour.

1. Extract the [latest release ZIP](https://github.com/SubpixelDynamics/Glide2-CIF/releases/latest) or [build the DLL](BUILD.md).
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
UseVQ=0
```

| Setting | Effect when set to 1 |
| --- | --- |
| `GlideSkyFog` | Brightens the sky to approximate the 3dfx version. The default retains more cloud contrast. |
| `UseVQ` | Enables the optional texture pack. |
| `Profile` | Saves frame timings to a new `NCFnnn.CSV` in the game folder when you quit normally. |

## Optional texture compression

Run the included `NFS2VQ.exe` on Windows 10 or 11. The converter needs
no Python installation or compiler. Open Command Prompt in the extracted
release folder and replace `D:` with your game CD drive.

```bat
NFS2VQ.exe D:\
```

The converter creates or replaces `NFS2.VQP` in the current folder.
The CD stays unchanged. Copy the pack and `NFS2CIF.INI` beside
`GLIDE2X.DLL` on Windows 98. Set `UseVQ=1` under `[Rendering]` and
restart the game. Set `UseVQ=0` to disable it.

VQ reduces texture memory use on matching opaque track textures. It can
soften detail and reduce frame rates in 86Box. The game uses the original
textures when the pack is missing or a texture has no match.

## Compatibility

Single-player driving on Outback and Proving Grounds has been tested in
86Box with a 4 MB Rage Pro and ATI driver 4.10.1.2628. Fog, transparency
and distant road markings can differ from the 3dfx version. Physical
hardware and multiplayer remain unverified.
