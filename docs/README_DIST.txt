Newtonica Recomp {version} - unofficial fan port (Windows x64)
==========================================================

Unofficial PC version of Newtonica (Field System, 2008, iPhone), for preservation. Not affiliated
with or endorsed by Field System. Source: https://github.com/ilariodeangelis77/NewtonicaRecomp

NO GAME FILES ARE INCLUDED. You need your own copy of the iPhone app (an .ipa file or the
newtonica.app folder). On first start its images, sounds and data tables are imported from it
(App Store encrypted copies work).

How to use
----------
1. Unzip this folder anywhere.
@L 2. Start NewtonicaLauncher.exe. On first start it asks for your Newtonica .ipa (or the
@L    newtonica.app folder, or a folder containing either), checks it and imports the files.
@L 3. Press PLAY.
@L
@L You can also skip the launcher: put your .ipa next to newtonica.exe (or run
@L newtonica.exe --import <path to .ipa>) and start newtonica.exe directly.
@N 2. Put your Newtonica .ipa next to newtonica.exe (or run: newtonica.exe --import <path to .ipa>).
@N 3. Start newtonica.exe.
@L
@L The launcher
@L ------------
@L NewtonicaLauncher.exe   setup and settings: display, audio, controls, enhancements (all off by
@L                         default), saves (high scores, the suspended game, export/import/backups,
@L                         import from touchHLE or an unencrypted iPhone backup), desktop and
@L                         Start-menu shortcuts, logs and support info.
@L newtonica.exe           the game. It reads the settings the launcher writes (config.json).
@L fonts\                  the launcher's fallback fonts (Poiret One, Josefin Sans Light; SIL Open
@L                         Font License, texts included). The game's own font comes from your dump.

Controls
--------
Left mouse button  touch / swipe (spin the core, press buttons, tap the space chick)
Mouse wheel, + -   pinch (zoom)
Q / E              turn the phone (landscape / portrait layouts)
F11, Alt+Enter     fullscreen
F12                screenshot
Gamepad: left stick + A = finger, triggers = zoom, shoulder buttons = turn the phone.

Data
----
Settings (config.json), the save file (Documents\newtonica102.dat), save backups, logs and the
imported files are stored in %APPDATA%\NewtonicaRecomp\. Create an empty portable.txt next to
the .exe files to keep everything in a "data" folder here instead.
