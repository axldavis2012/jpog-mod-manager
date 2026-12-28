JPOG CONTROLLER AND HUD - RELEASE CANDIDATE, NOT YET GAMEPLAY APPROVED

WHAT THIS DOES
Adds XInput controller mappings, icon-only Pause/Undo controls, a Mods
configuration panel, and optional adaptive park admission pricing.
The HUD uses an overlay connected to game input. It is not a replacement
engine or a fully native JWE interface. Vehicle controls translate into
JPOG's existing keyboard/mouse actions rather than new analog physics.

INSTALLATION
1. Close Jurassic Park: Operation Genesis.
2. Find the folder containing SimJP.exe. Back up any existing files with
   the same names as this package before installing. In particular, do not
   overwrite another mod's dinput8.dll without checking compatibility.
3. Copy this package's game files and JPOGHUD folder beside SimJP.exe.
   The DLLs must sit beside the executable, not inside Data or Mods.
4. Launch JPOGPlay.exe. It starts the existing game with its correct working
   directory and suppresses its console window. No executable patch needed.
5. Connect an Xbox-compatible XInput controller. Ordinary keyboard and mouse
   remain available. The controller affects only the foreground game.

Package layout beside SimJP.exe:
  dinput8.dll
  JPOGModMenu.dll
  JPOGTools.dll
  JPOGPlay.exe
  JPOGController.ini
  JPOGTools.ini
  JPOGHUD/pause.png, resume.png, undo.png, mods.png

ReShade is not bundled. Keep your existing graphics DLLs, shader folders,
presets and ReShade configuration. This package uses dinput8.dll, not d3d9.dll.
Game files, saves, third-party animal mods, and display settings are not bundled.
Original JPOG and Legacy Dream are the development targets; other versions
and other DLL loaders are not yet verified.

PARK CONTROLS
Left stick: camera movement.
Right stick: camera rotation by default.
Click right stick: switch between camera rotation and pointer mode.
Pointer mode: right stick moves the game's cursor; A clicks/selects.
RT / LT: zoom in / out.
A: left click/select.
B: back/cancel.
X: build/control menu (native B binding).
Y: tactical map (requires the game's M binding to open its map).
Start: regular game pause/options menu.
Select / View: pause/resume park time through this mod.
LB + RB: undo one supported recent placement.
Hold left-stick click, press Y: open/close Mods from gameplay.
LB / RB individually: rotate placement using native bracket bindings.
D-pad: mapped native shortcuts; configure [Bindings] scan codes if needed.

GAME MENUS AND POPUPS
D-pad / left stick: keyboard-style navigation.
A: Enter/confirm; B or Start: Escape/back.
Right stick: pointer movement fallback.
RT: pointer click in menus; popup A remains Enter confirmation.
Y: open Mods from game menus.

MODS CONFIGURATION PANEL
The panel is a borderless overlay drawn over the game view, not a desktop
window: no title bar, no taskbar entry, and it is centred on the game.
D-pad / left stick: navigate controls/list rows.
Bumpers or left/right: move between controls.
A: activate a button or toggle a selected item.
B or Start: close the panel.
Right stick: scroll the report.
Physical mouse: click controls normally. Game mouse capture is released while
the panel is open and re-acquired automatically when it closes, so the HUD
icons stay clickable without having to click the game window first.
The Mods icon appears on main/pause menus; the direct shortcut and F8 also
provide gameplay access. Pause and Undo use artwork-only HUD buttons.
Controller, Mods overlay, pause, undo and pricing work on both the Original
JPOG and the Legacy Dream installs.

KEYBOARD
F6: park time pause/resume.
F7: undo the last supported placement.
F8: open/close Mods configuration.
Escape: normal game menu. Existing game keyboard shortcuts still apply.

VEHICLES
Car: left stick steering, RT throttle, LT brake, right stick aim/look.
Helicopter: left stick movement, right stick aim/look, RT action/fire,
LT precision aim, Y land, X activate tool, bumpers native tool rotation.
Helicopter D-pad up/down selects tranquilize/rescue; hold X for heal/lure.
Vehicle B/Start leaves or opens the appropriate native menu.
Context detection attempts to choose vehicle, park, menu or popup mappings.

PAUSE AND UNDO
Park-time pause is separate from opening the normal game menu. The mod
releases only its own pause request; another dialog can still hold time.
Undo stores one supported recent building or new path placement. No Redo.
It does not reverse terrain edits or general park history. Building removal
and refund were previously observed in-game. Corrected path Undo remains
unverified in live gameplay. Use a disposable park when testing Undo.

OPTIONAL AUTOMATIC ADMISSION PRICING
Defaults OFF in this package. Enable/disable its checkbox in Mods.
It reads the park's own numbers through the game's existing functions:
visitor population, its long-run average population, capacity, park rating,
current entry fee and the maximum entry fee.
When enabled it stays hands-off while a park is new, raises the fee only after
the park has been genuinely full for a sustained period at a decent rating,
reverts a raise that cost attendance and waits before trying that price again,
and only lowers the fee a few steps when a well-behaved park stays empty.
Default timings: 4 park minutes per observation, 5 minutes of fullness before
a raise, 30 minutes before retrying a rejected price, 10 minutes of warm-up.
Fee changes default to 25, or 5% of the current fee if that is larger.
It is a feedback loop, not a guarantee of maximum revenue or full attendance.
Turning it off retains the current fee for manual control.
Settings are in JPOGTools.ini. Telemetry=1 writes JPOGPricingTelemetry.csv
beside the executable (including average population and park rating).
Telemetry is local and disabled by default.

MOD PACKAGE LIMITATIONS
The package list is part of Original JPOG only. Legacy Dream installs write
ModPackagesEnabled=0, so their overlay shows the add-on settings and report
without any ZIP list, because no ZIP loader is installed there.
The panel lists ZIP filenames alphabetically and can record selected packages.
This payload does NOT include the unfinished direct-ZIP virtual filesystem
loader. It does not add species or load arbitrary ZIP contents by itself.
Launcher reports and advanced package options require the separate mod-manager
program; its extraction-based older build is not bundled or presented as the
requested direct-ZIP runtime. Do not advertise those unfinished capabilities.

TROUBLESHOOTING
Restart after updating DLLs: a running game retains the old loaded build.
If a controller is absent, check XInput support and ControllerIndex=-1.
Deadzone, CursorSpeed, CameraSpeed and AimSpeed are configurable in
JPOGController.ini. SyncCursor=0 and TestMouseMode=0 are intentional defaults.
NativeHUDEnabled=0 keeps the unverified native-widget experiment disabled.
Some controls require the game's original key bindings. This package does
not overwrite options.ini, so custom key bindings may need adjustment.
Do not run the old external JPOGPad mapper simultaneously.

REMOVAL
Close the game. Remove only the files supplied by this package and restore
any same-named files you backed up before installation. Keep your own saves,
ReShade files and other mods. No game Data files are installed by this payload.

TEST STATUS
Automated mapping, DirectInput forwarding, mouse-click routing, native cursor
callback routing and focus-handoff checks pass. These checks use test devices
and do not replace live controller/gameplay testing. Native cursor behavior,
map access, reliable Mods access and path Undo still require live sign-off
before this candidate is described as a working release.

THIRD-PARTY NOTICE
JPOGTools includes MinHook; its license is in LICENSES/MinHook.txt.
This is an unofficial project, not affiliated with the original game owners.

HAMMOND DREAM SETUP
The bundled manager installs the same controller, Mods overlay, pause, undo
and automatic pricing into Legacy Dream installs as into Original JPOG.
No ZIP loader, imported animal assets, or roster changes are installed, and
each Legacy Dream version starts from its own folder, so nothing is copied
between versions.
Use the manager Gameplay Settings button to turn admission pricing on/off.
These DLL hooks are still a modification of the running game; compatibility
with this total conversion is unverified until tested in its own park.
