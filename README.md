## Fightcade-fbneo
Fightcade emulator built with FBNeo and GGPO
Public Release: https://www.fightcade.com

## FinalBurn Neo
Official Forum: https://neo-source.com

## Build with Visual Studio
Choose a Visual Studio toolset with C11 support for the Atari GT interpreter. The project is in the original `visualstudio-2015` directory.

**1)** Download, install and run Visual Studio IDE Community Edition from https://visualstudio.microsoft.com/.

**2)** Download and install the 2010 DirectX SDK from https://www.microsoft.com/en-gb/download/details.aspx?id=6812). Make sure that you install it to the default location. The installer may also error out at the end, you can ignore it.

**3)** Go to '*projectfiles\visualstudio-2015*' and open '*fbneo_vs2015.sln*' in Visual Studio.

**4)** Select development with C++ if you are asked.

**5)** If you are asked to change the C++ toolchain, download and install the one it is asking for.

**6)** Install the PERL interpreter for Windows. We reccomend ActivePerl (https://www.activestate.com/products/activeperl/downloads/).
Make sure that you have enabled the checkbox to add PERL to the PATH variable list.

**7)** Install NASM for the assembly files from https://www.nasm.us/.
You need to put NASM.EXE somewhere in your PATH. You can put it in your Windows directory (IE: *'C:\Windows*'), but I do not recommend this for a number of reasons.

**8)** Open a command line shell and run the '*games.bat*' script. This will populate the games list, do this if you add a new game and want it to appear on the internal list and test it.

**9)** Make sure the build settings are set to '*Release, x86*'. Debug, x86 configuration also builds correctly, but is intended for developers and debugging sessions.

**10)** Build using '*Build / Build Solution*' Menu (or using keyboard shortcuts, depending on your setup, F6, F7 or Ctrl+Shift+B).

**11)** Install Fightcade from https://www.fightcade.com/.

**12)** Copy all the DLL's from the Fightcade FBNeo path (IE: '*emulator\fbneo*') to the '*build*' directory where '*fcadefbneo.exe*' was just compiled to.

**13)** Run '*fcadefbneo.exe*' that was compiled in the 'build' directory, or you can use '*Debug*' it from Visual Studio, it will launch it from that folder (debug version is '*fcadefbneod.exe*'

**14)** If you want to test a new detector, put it in '*build\detector*'.

## Build with portable MinGW on Windows

Use Python 3.10 or newer, the x64 w64devkit 2.10 release with the i686 compiler tools, and Perl. The build script reads the Visual Studio Win32 Release project and generates its driver registry and resources.

From the repository root, run the following command with the path to your extracted w64devkit.

    python tools/build-fcadefbneo-mingw.py --toolchain C:\tools\w64devkit

The build writes build/mingw-i686/fcadefbneo.exe. Use --out to select another output directory. The script finds Perl on PATH or in the default Git for Windows installation. Use --perl to specify another perl.exe.

For a local compatibility test, stage the executable with the runtime DLLs and data from your Fightcade FBNeo installation in a separate directory. The executable imports the existing 32-bit ggponet.dll and d3dx9_43.dll.

### Direct-session diagnostics

Add --ggpo-diagnostics when building to enable trace output for primrage and primrageo. In each test process environment, set FBNEO_GGPO_TRACE to the path for that player's trace. Set FBNEO_GGPO_SCRIPTED_INPUT to 1 to exercise synchronized coin, start, directional and attack inputs.

Run each player with this direct-session argument format, using the same game revision on both peers.

    fcadefbneo.exe "quark:direct,<game>,<local-port>,<peer-ip>,<peer-port>,<player>,<delay>,0" -w

Player numbers are 0 and 1. Swap the local and peer ports for the other player. The trace reports GGPO's save, load, and rollback callbacks. It also logs a game-state checksum every 30 GGPO frames. Compare the last recorded checksum for a shared frame because a corrected replay can save the same frame again.
