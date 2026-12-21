# Build Glide2-CIF

Use Windows Command Prompt in the repository root. You need Python 3.9
or newer on PATH and Visual C++ 6.0 SP6 for x86.

## Compiler setup

Set `VC6ROOT` to the folder containing `VC98` and `Common`. The included
[activation script](tools/activate.cmd) configures the compiler.

```bat
set "VC6ROOT=C:\Program Files (x86)\Microsoft Visual Studio"
set "CIFVSDIR=%CD%\tools"
```

## CIFCore

Choose one of the following options. Adjust the example paths to match
your installation.

### Prebuilt library

Download the x86 ZIP from [CIFCore releases](https://github.com/SubpixelDynamics/CIFCore/releases).
Extract the entire ZIP and point `CIFCORE` at the folder containing
`build\CIFCore_MT.lib` and `include\cifcore.h`. This option requires
no ATI SDK.

```bat
set "CIFCORE=C:\Dev\CIFCore-x86"
```

### Source checkout

Clone [CIFCore](https://github.com/SubpixelDynamics/CIFCore) and set
`CIFSDK` to the ATI 3D Rage Pro SDK 4.1 folder containing `ati3dcif.h`.
The build compiles CIFCore before linking the DLL.

```bat
git clone https://github.com/SubpixelDynamics/CIFCore.git C:\Dev\CIFCore
set "CIFCORE=C:\Dev\CIFCore"
set "CIFSDK=C:\Dev\ragesdk\include"
```

## Build and package

```bat
native.cmd --build-only
package.cmd
```

[Install](README.md#installation) **`build\native\GLIDE2X.DLL`** or
use the ZIP in `build\release`. The ZIP contains the DLL, optional
settings and installation instructions.
