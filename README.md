# Glide2-CIF

Glide2-CIF lets you play the 3dfx version of **Need for Speed II Special
Edition** on an ATI 3D Rage Pro under Windows 98. It translates the game's
Glide calls to ATI 3D CIF through [CIFCore](https://github.com/SubpixelDynamics/CIFCore).
You don't need a 3dfx card.

## Installation

Use the Windows CD edition with `NFS2SEA.EXE` and an ATI display driver
that includes `ATI3DCIF.DLL`. The game runs at 640 Ã— 480 in 16-bit colour.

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
BlitPresent=1
GroupBatches=0
VQMinSize=64
```

| Setting | Effect when set to 1 |
| --- | --- |
| `GlideSkyFog` | Brightens the sky to approximate the 3dfx version. The default retains more cloud contrast. |
| `UseVQ` | Enables the optional texture pack. |
| `Profile` | Saves frame timings to a new `NCFnnn.CSV` in the game folder when you quit normally. |
| `BlitPresent` | Copies each completed frame to the display. Set to 0 to use page flipping if copying is slower or causes tearing. |
| `GroupBatches` | Combines compatible draws across non-overlapping geometry when VQ is off. This reduces driver calls but adds CPU work. |

With `Profile=1`, run `python tools/profile_report.py NCF000.CSV` on a
modern PC to compare frame times by scene. The CSV records CPU time in
microseconds, including any wait for the driver. A long clear can include
a wait for the previous frame. The counters for uploads, cache hits and
misses are cumulative. Detailed driver timings and grouping require a
CIFCore build with `CIF_HAS_PASS_PROFILE` and `CIF_COALESCE`.

## Optional texture compression

Copy `NFS2VQ.exe` and `NFS2CIF.INI` beside `GLIDE2X.DLL` and
double-click `NFS2VQ.exe`. It searches the current folder and its
subfolders for SE track archives such as `TR000.QFS`. If it finds none,
it checks CD drives. Mount or extract disc images first.

For a game stored elsewhere, drag its folder onto `NFS2VQ.exe` or run
`NFS2VQ.exe D:\` from the game folder. The converter runs on Windows 98
or newer and creates or replaces `NFS2.VQP` in the current folder.
If you converted on another machine, copy that pack beside `GLIDE2X.DLL`.

Set `UseVQ=1` under `[Rendering]` in `NFS2CIF.INI` and restart the game.
Set `VQMinSize=128` to skip 64×64 maps, or `UseVQ=0` to disable compression.

Run the converter again if you have an older pack. It now includes eligible
track textures with transparent cutouts as well as opaque ones. Use the DLL
and converter from the same release.

With a pack loaded, the DLL also uses shared 8-bit palettes (CI8) for
suitable car, HUD and menu textures as the game draws them. You don't need
to convert those archives separately. Textures that need smooth transparency
keep their original alpha channel.

These options save texture memory. Filtering and fine detail can look
different, and frame rates can drop in 86Box.

## Compatibility

Single-player driving on Outback and Proving Grounds has been tested in
86Box with a 4 MB Rage Pro and ATI driver 4.10.1.2628. Fog, transparency
and distant road markings can differ from the 3dfx version. Physical
hardware and multiplayer remain unverified.
