Glide2-CIF for Need for Speed II Special Edition

Requirements

Windows 98, ATI 3D Rage Pro, an ATI driver with ATI3DCIF.DLL and the
Windows CD edition of the game. The display mode is 640 x 480, 16-bit.

Installation

1. Back up any existing GLIDE2X.DLL in the game folder.
2. Copy GLIDE2X.DLL beside NFS2SEA.EXE. Leave the Windows system folder
   unchanged.
3. Insert the game CD and run NFS2SEA.EXE. NFS2SEN.EXE starts the
   software renderer.

To uninstall, remove this DLL and restore your backup.

Optional settings

Copy NFS2CIF.INI into the same folder. Edit it before starting the game.

GlideSkyFog=0 keeps the darker sky. Set it to 1 for a brighter sky
closer to the 3dfx version.

UseVQ=0 disables texture compression. VQ reduces texture memory use
and can slow rendering in 86Box.

Copy NFS2VQ.exe into the game folder and double-click it. It searches
the current folder and subfolders for SE track archives, then checks
CD drives if none were found. Mount or extract disc images first.
You can also drag an extracted game folder onto NFS2VQ.exe.

The converter creates or replaces NFS2.VQP in the current folder.
Keep this file beside GLIDE2X.DLL and set UseVQ=1 in NFS2CIF.INI.
Rebuild older packs to include eligible transparent track textures.
With a pack loaded, the DLL also uses shared palettes for suitable car,
HUD and menu textures. No separate conversion is needed for these.

BlitPresent=1 copies the finished frame to the display. Try BlitPresent=0
for page flipping if the picture tears or the copy is slower on your card.
Leave GroupBatches=0 for the lowest CPU overhead. Set it to 1 to test
fewer driver calls without VQ. VQMinSize=128 limits compression to larger
textures when UseVQ=1. Set it to 64 for all eligible sizes.

Profile=0 disables frame timing. Set it to 1 to save up to 32,768
frames when you quit normally. The game folder receives the next
available file from NCF000.CSV through NCF999.CSV.
