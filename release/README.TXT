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

To enable VQ, open Command Prompt in the extracted release folder on
Windows 98 or newer. Run the following command with your game CD drive.

    NFS2VQ.exe D:\

This creates or replaces NFS2.VQP in the current folder. Copy that
file beside GLIDE2X.DLL on Windows 98 and set UseVQ=1 in NFS2CIF.INI.

Profile=0 disables frame timing. Set it to 1 to save up to 32,768
frames when you quit normally. The game folder receives the next
available file from NCF000.CSV through NCF999.CSV.
