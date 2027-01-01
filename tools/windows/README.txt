DRIVER 2 FOR NINTENDO 64 - ROM BUILDER
======================================

1. Extract the whole ZIP to a folder.
2. Put the .bin and .cue files of YOUR American Driver 2 discs (SLUS-01161
   and SLUS-01318) in that folder. With disc 1 only, the ROM has 19 of the
   33 videos.
3. Double-click "BUILD ROM.bat" and wait. The videos are the longest part.

The ROM comes out in the same folder: "Driver 2 64.z64".

- 64-bit Windows 10 (version 1903 or later) or Windows 11. Nothing to install,
  no internet needed.
- 2 GB of free space are needed during the build.
- If the game is in another folder, a window opens so you can pick it.
  You can also drag it onto the BAT.
- If Windows shows "Windows protected your PC", that is because the programs
  have no paid signature: "More info" > "Run anyway".
- The Expansion Pak is required on the console or emulator. Saves go to the
  Controller Pak.

This package contains neither the ROM nor any game files.


Programs in the bin folder
--------------------------
- engine, scripts: https://github.com/Sunshinin11/driver-2-n64, on top of
  REDRIVER2, https://github.com/OpenDriver2/REDRIVER2 (MIT)
- tools: libdragon (Unlicense), https://github.com/DragonMinded/libdragon
- ffmpeg.exe (with libx264): GPL v3, built by
  https://www.gyan.dev/ffmpeg/builds/ - source: https://ffmpeg.org
- lz4: https://github.com/python-lz4/python-lz4 (BSD)
- python: Python 3.12, https://www.python.org (PSF License)
