# Nintendo Switch

The original game as a homebrew program, on a screen of 1064 x 600, from the
[POSIX port](porting.md).

`tools/switch/build.sh` makes `build/switch/Game/homm3.nro` and needs only
Docker. On the SD card:

```text
/switch/homm3/         homm3.nro, and Data, Maps and Mp3 of an installed Complete
                       log.txt, what went wrong in the last run; it can be
                       read while the game runs
/switch/homm3-saves/   a folder for each user of the console: Games, settings.toml
                       and profile.txt with the user's nickname
```

The user is the one the console asked for as it started the program, or the only
one it has; else the system's window asks. A user who is deleted and made again
gets a new folder.

The console renames no file over another. While a new file takes the place of a
saved game the old one is `NAME.before` for a moment, and the next start brings it
back if the program ended just then.

Start it from the homebrew menu opened over a game (hold R), not from the album.

The touch screen works [as elsewhere](porting.md#touch-screens). A touch on black
bars beside the picture does nothing. The controllers work [as on a computer](porting.md#gamepads), with
A to click and B to go back; a single Joy-Con held sideways does nothing. SDL
also reads a mouse and a keyboard on the console's
USB ports, which has not been tried.

Minus opens the system's keyboard with the text of the field that has the focus, and
so does a tap or a click on the field. The right stick, pressed on the map and in battle, opens the
chat line in it. OK there also saves under the name, sends the line and takes the
name for the high scores.

`build.sh` takes CMake's options, and the title and the icon (a 256 x 256 baseline
JPEG) for the homebrew menu. Later builds keep them:

```sh
tools/switch/build.sh --title "My title" --icon ~/icon.jpg -DHOMM3_FREE_MAP_SCROLL=OFF
```

These options are only what a new player begins with;
[More Options](porting.md#more-options) in the game changes them. Here all of
them are on, but for the turn order and the kills, and battles begin at the
middle speed.

`HOMM3_FIX_BUGS` is on here, unlike elsewhere: some of the original's
[mistakes](optional-fixes.md) end the game, which the PC survived by luck of its
memory layout.

SDL3 has no pixel art for OpenGL ES 2, so the port scales the picture with
[a shader of its own](../src/Platform/Sdl3/PixelArt.h). Showing a picture waits for the
display, and small changes wait a little for the next map, so that a scrolled map
keeps 60 pictures a second. With [SaltyNX](https://github.com/masagrator/SaltyNX) the
game [tells overlays](../src/Platform/Switch/Overlay.h) such as Status Monitor its
pictures a second and its memory.

Clang compiles, because GCC has no `-mms-bitfields` for AArch64 and the saved
games depend on it; devkitA64 links.

devkitPro has no released SDL3. [The image](../tools/switch/Dockerfile) builds a
fixed commit of its branch `switch-sdl-3.4`, with the fixes of
[sdl3.patch](../tools/switch/sdl3.patch) for the touch screen, the dock and the
sound's thread.

After a crash Atmosphere writes a report to
`/atmosphere/crash_reports/`; its addresses are those of `heroes3.elf`, which the
same build leaves beside `homm3.nro`.
