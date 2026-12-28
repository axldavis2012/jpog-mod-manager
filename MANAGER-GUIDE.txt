# JPOG Mod Manager — full handoff

This is a separate Windows app for **Jurassic Park: Operation Genesis (JPOG)**. It does not use the Jurassic World Evolution manager, OVL folders, or JWE profiles. The package contains the runnable manager, full source, project files, and this README; it does not contain the game, mods, saves, or either game installation.

## Choose a game

The app starts on a visual game-selection screen with original artwork for two entries: **Original JPOG** and **The Legacy Dream: Hammond’s Dream Edition**. Selecting one opens that edition’s manager page; **Change Game** returns to the selector. Each page shows only its own tools and install path.

## Hammond’s Dream support

The app has separate path fields and launch buttons for:

- Original JPOG: supports the installed `JPOGMods.exe` ZIP asset loader, mod profiles, local ZIP import, preview, and loader restore.
- The Legacy Dream: Hammond’s Dream Edition: recognizes and launches its own installation, runs its setup utility, and can switch among the included DLC roster files.

This separation is deliberate. The Hammond’s Dream creator describes the edition as a complete game remake and says it is incompatible with other mods. See the creator’s [installation and compatibility notes](https://www.moddb.com/mods/the-legacy-dream-jurassic-park-hammonds-dream/tutorials/the-legacy-dream-jurassic-park-park-characteristics-install-tutorial). Keep it as a standalone install and do not mix Original JPOG content into its files.

## Run and configure

1. Extract the ZIP to a writable folder.
2. Run `JPOGModManager.exe` (Windows x64; the .NET 8 runtime is bundled).
3. Select a game on the illustrated chooser. On that game’s page, browse to its installation by selecting its `SimJP.exe`. The app remembers both folders in `Data\Settings.json` beside the manager.
4. Keep the two game roots separate. The app detects the current PC’s `E:\jurassic park` and Hammond’s Dream download folder as initial convenience defaults when those paths exist; otherwise select the folders yourself.
5. `Data` is created beside the manager and contains its settings, Original JPOG profiles, and loader-config backups. It is not part of the ZIP, so the creator starts with a clean manager configuration.

For a future clean vanilla base, install a separate copy to `D:\JPOG-Vanilla-Base`. Keep the current `E:\jurassic park` copy as its own working install and keep Hammond’s Dream in its existing `TLD-JP` folder. Once the vanilla copy is installed, browse to its `SimJP.exe` in the Original JPOG page and save the path; do not point two manager entries at the same folder.

## Screen layout and features

### Game chooser

The opening screen has two large edition cards. **Original JPOG** opens the ZIP-loader and mod-profile page. **Hammond’s Dream** opens the standalone install page and DLC roster switcher. **Change Game** returns to this screen. The chooser artwork and custom app icon use the same forest-green and amber palette.

### Original JPOG page

- The install card at the top stores the Original JPOG folder and provides ZIP import, loader preview, launch, and loader restore.
- The package panel lists ZIPs in `Mods`, provides enable checkboxes and load-order controls, and lets you save/apply named profiles. Profile files are stored beside the manager in `Data\Profiles`.
- The health panel reports the selected install, ZIP count, enabled state, configuration, and loader report. A scan does not claim that gameplay has been tested.
- The footer shows where manager settings and backups are stored.

### Hammond’s Dream page

- The install card stores the separate `TLD-JP` folder. **Run Setup** opens its graphics configuration utility; **Launch Hammond’s Dream** starts `SimJP.exe` directly from that folder.
- The DLC controls select one roster and either **Main Game** or **Sandbox**. **Apply DLC Files…** installs the selected pair by overwriting only `Data\DinoList.ini` and `Data\FslHunt.ini`. **Restore Original Lists…** restores the exact pair saved before the first switch.
- The health panel checks the three DLCs’ main and sandbox files and reports roster sizes. Current included rosters each contain 40 entries.
- The switcher makes a dated snapshot of the active pair each time and stores its original baseline under `Data\Backups\HammondDreamDlc`. Close the game before applying or restoring.
- ReShade, controller support, saves, all other game files, and Original JPOG are outside the switcher’s write scope.

### Package contents

The downloadable ZIP is self-contained for running the manager: it includes the self-contained Windows x64 executable, this guide, the full WPF source project, the game-selection artwork, and the custom multi-size icon. It does not include either game, DLC source files, saves, profiles, or personal path settings. Extract it anywhere writable and run `JPOGModManager.exe`; the per-user settings and backups are created beside that executable in `Data`.

The manager delegates content installation and asset preparation to the `JPOGMods.exe` already present in each game folder. It does not replace that loader or bundle its executable. The existing loader documents a .NET Framework 4.x requirement. If `JPOGMods.exe` is absent, the Launch button can run `SimJP.exe` directly, but ZIP import, Preview, and Restore are unavailable.

## Original JPOG workflow

### Add a local mod

Choose **Import ZIP Mod**. The app copies the archive into `Original JPOG\Mods`; it does not extract it or overwrite a ZIP with the same name. It marks the new ZIP disabled until you explicitly include it in a profile, preventing an unexpected load. The archive must have supported game files under a root `Data/` folder, matching the installed JPOGMods loader’s package format. ZIPs that put `Data/` inside another outer folder are rejected with a clear message. RAR/7z packages and installers must be handled outside this app.

### Build and apply a profile

The package list reads top-level ZIP files in Original JPOG’s `Mods` folder. Check the packages to enable and use ↑/↓ to set priority (later package entries win where the loader permits an overlap). Type a profile name and choose **Save Current**. To use a saved profile, select its name and choose **Apply**.

Applying writes the loader’s `Mods/loadorder.txt` and `Mods/disabled.txt`; immediately beforehand, JMM saves any existing copies to `Data\Backups\LoaderConfig-<timestamp>`. It does not edit game asset files during profile application. It enables exactly the ZIPs in the profile and excludes the other ZIPs listed in that Mods folder. A missing ZIP referenced by a profile stops the operation and names the missing file.

Choose **Preview Loader Set** before launching. This runs `JPOGMods.exe preview`, which checks that loader’s paths, package format, dependencies, and file conflicts without applying game assets. The loader report is opened with **Open Report**. A clean preview is not proof of gameplay compatibility or a guarantee that every dinosaur, building, animation, or save will work.

Choose **Launch Original** to start the installation’s `JPOGMods.exe` from its own working directory (or `SimJP.exe` if the loader is absent). The loader prepares its configured package set before starting the game. Close JPOG before changing packages or profiles.

**Restore Loader Files…** asks before running `JPOGMods.exe restore` for Original JPOG. This restores the loader’s saved originals and removes files that the loader manages. Keep the loader’s `.JPOGMods` recovery data intact.

## Hammond’s Dream workflow

Choose the Hammond installation path, then use **Run Setup** for its graphics setup or **Launch Hammond’s Dream** to start `SimJP.exe` directly from that folder. Its path is stored separately from Original JPOG. The manager does not show its packages in the Original package list, import ZIPs into Hammond’s Dream, or apply Original profiles to it.

### Switch Hammond’s Dream DLC rosters

The three included DLC folders each provide an alternate full roster: **The Exclusive Dinosaurs**, **The InGen Forgotten**, and **The Site B Enigma**. Only one roster can be active at a time. Choose the DLC, choose **Main Game** or **Sandbox**, then select **Apply DLC Files…**. This follows the DLC’s overwrite-based installation: the selected pair replaces only Hammond’s Dream `Data\DinoList.ini` and `Data\FslHunt.ini`.

On the first switch, the manager saves the original two files under its own `Data\Backups\HammondDreamDlc` folder. Before every subsequent switch or restore, it also saves a dated copy of the currently installed pair. **Restore Original Lists…** restores the original pair captured before the first switch. Close Hammond’s Dream before switching or restoring. The manager validates that each selected roster contains 40 dinosaur entries and requires the three DLC folders to be next to `TLD-JP` as provided in the package. If applying a pair fails partway through, it copies the snapshot back to both target files.

The DLC switcher writes only those two list files. It does not edit or replace Hammond’s `d3d8.dll` / `d3d9.dll`, `ReShade.ini`, `reshade-shaders`, `Shaders`, `JPOGController.ini`, controller DLLs, saves, other game data, or any file in Original JPOG. This keeps the existing ReShade and controller setup in place while changing which DLC roster the game reads.

The separate install is the compatibility boundary: updates, profiles, and imported ZIPs for Original JPOG remain in its folder only. The app does not create a merged install, overlay, or shared `Data` directory.

## Health Scan

**Refresh Scan** checks the selected game root for `SimJP.exe`, `JPOGMods.exe`, and `Data`. For Original JPOG it also reports the number of top-level ZIPs, which are enabled by the current `loadorder.txt` and `disabled.txt`, whether an explicit order is in use, and whether a `JPOGMods-report.txt` exists. For Hammond’s Dream it reports the presence and 40-entry count of the three Main Game/Sandbox roster pairs. These checks inspect files and configuration; they do not launch the game or claim that a mod works in gameplay.

## Source layout

`Source/` contains the complete WPF project and game-selection artwork:

- `GameSelectWindow.xaml` and code-behind: the illustrated Original JPOG / Hammond’s Dream chooser.
- `MainWindow.xaml` and code-behind: the selected edition’s install path, profiles, imports, scan, preview and launch controls.
- `assets/game-selection.png`: original two-era selector artwork.
- `ManagerService.cs`: settings, package inspection, profile persistence/application, safe ZIP intake, and loader invocation.
- `Models.cs`: app settings and mod/profile records.
- `JPOGModManager.csproj`, `App.xaml`, and `App.xaml.cs`: Windows desktop project setup.

## Build from source

Requirements: Windows 10/11 x64 and the .NET 8 SDK with Windows Desktop support.

```powershell
cd Source
dotnet build -c Release
dotnet publish -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true
```

The root `JPOGModManager.exe` is already published as a self-contained single-file app. Source build output is not included.

## Known scope

- The app supports the user’s PC paths but stores them in its own settings; it does not copy game files into the package.
- JPOGMods remains responsible for parsing packages, applying assets, conflict handling, and restoring its own backups.
- Hammond’s Dream support here means separate path detection, scanning, folder opening, setup, direct launch, and safe switching among its included DLC roster files. It does not promise compatibility for third-party mods.
- No in-game gameplay validation is claimed by this manager build.



## Included controller, HUD and pricing beta

Both edition pages include **Install / Update Controller + HUD** and **Controller Guide**. Close the selected game before installing. The manager verifies the bundled Runtime payload, backs up replaced files in the selected game folder under JPOGControllerBackups, and installs its controller DLL, HUD, icons, launcher and configuration. Existing pricing settings are preserved; new installations default automatic pricing to off. Controller tuning and custom bindings are retained while enabling the required HUD components. ReShade, game Data, saves and display settings are not replaced.

Read Runtime/README.txt for the full controls, pricing behavior, removal procedure and beta limitations. The current release has passing automated input/pricing checks, but reliable map pointer movement, controller Mods access, and corrected path Undo still need live verification. This is a beta package, not a claim that all gameplay functions passed. The unfinished direct-ZIP filesystem runtime is not included. Existing Original JPOG loader operations still require the separately installed JPOGMods.exe; this package does not silently bundle its older extraction loader.

The published program embeds its Runtime payload. Source builds require the sibling Runtime folder at build time only.


HAMMOND DREAM FEATURE MODE
Selecting Hammond Dream and choosing Install / Update Gameplay Features sets
ModBrowserEnabled=0. Mods UI, F8 browser access, and controller Mods shortcuts
are disabled. The shared HUD DLL remains for Pause/Undo and native cursor input.
No ZIP loader or game Data files are installed. Pricing is controlled through
Gameplay Settings in this manager, independently of the disabled Mods panel.
This does not establish that DLL hooks are supported by the total conversion.

BETA TEST RESULTS - 2026-11-22
- Controller mapping, DirectInput forwarding, click routing, native cursor
  callback routing and focus-handoff automated tests passed.
- Pricing logic: 12 checks passed. Native adapter fixture: 9 checks passed.
- Four deterministic pricing exercises passed, including empty-park recovery,
  guest turnover and retry cooldown. Known demand model reached mean fee
  301.19 with mean guests 99.79/100 against a known full-attendance ceiling 300.
  Those figures are from a model, not from JPOG gameplay.
- Actual JPOG telemetry/logs previously recorded fee 200 to 190, and the
  isolated park recorded 300 to 310 to 320. This confirms native fee changes,
  not maximum attendance, maximum revenue, or correct long-term economics.
  The isolated park had more guests than its deliberately reduced capacity;
  that exercise cannot validate price optimization.
- Ten manager installer/configuration checks passed: clean install defaults,
  features-only mode, pricing on/off persistence, backups, preservation,
  payload hash rejection and rollback.
- Latest map/cursor/A/controller Mods behavior still needs physical-controller
  sign-off. Corrected path Undo and Hammond feature compatibility remain
  unverified in live gameplay. Distribute this package as a BETA.

The existing Original JPOG asset-loader integration still needs JPOGMods.exe
already installed in that game. The unfinished direct-ZIP VFS is not included.


OPTIONAL MANAGER / IN-GAME ADDON INTEGRATION
The manager and controller/HUD addon are independent. Either may be used alone.
Having the manager installed does not automatically install the gameplay DLLs.
Install / Update Controller + HUD (or Gameplay Features for Hammond Dream)
is optional. If already installed by another route, the manager detects it.
The addon does not require the manager to run; launch the game normally or
through JPOGPlay.exe after installing its files beside SimJP.exe.

The manager refresh scan reads the selected game's DLL export tables and INI
flags without executing DLLs. It reports controller/HUD/tools readiness,
disabled components, and incomplete installations. Presence detection is not
proof that a running game loaded the hooks or that gameplay works.

Original JPOG launch preference: existing JPOGMods.exe asset launcher, then
JPOGPlay.exe, then SimJP.exe. An installed input-proxy addon is loaded by the
game itself; the manager does not inject it into another running process.
Hammond Dream always bypasses JPOGMods.exe and uses JPOGPlay.exe or SimJP.exe.
Its features-only installer disables the in-game Mods browser.
Missing addon files do not block normal launch and are not silently installed.
The old asset launcher and in-game HUD are separate components; this change
does not finish or add the unfinished direct-ZIP virtual filesystem runtime.


GAMEPLAY ADDON ZIP IMPORT
Use Import Gameplay Addon ZIP on either edition page to install our gameplay
addon from its standalone ZIP or from the Runtime payload inside this manager
bundle. Close that game first. Original JPOG's existing Import ZIP Mod button
also recognizes this gameplay format automatically; ordinary asset ZIPs still
use the existing asset-mod import path.

The addon is installed once by copying its whitelisted runtime files beside
SimJP.exe. This is different from loading ordinary asset mods directly from
an archive. This update does not implement the unfinished direct-ZIP VFS.
The importer rejects duplicate names, oversized or incomplete payloads, and
files whose hashes differ from the included payload manifest. Checksums check
integrity, not publisher identity. Only import DLL addons from sources you trust.

Original JPOG installs controller, Pause, Undo, pricing and Mods access.
Hammond Dream installs the same gameplay features with ModBrowserEnabled=0;
no asset ZIPs, external JPOG loader or roster changes are installed there.
Its controller/Pause/Undo gameplay compatibility still needs live testing.
Use Gameplay Settings for pricing, or edit [TicketPricing] Enabled in
JPOGTools.ini if using the addon without the external manager.

Users can use just this external manager, just the in-game addon, or both.
The supplied 'new JPOG mod manager - JPOG edition.zip' was checked against this
source: only the three integration files differed, plus the added integration
classes and optional gameplay installer. Existing selector, profiles and DLC
roster features were retained.


SELF-CONTAINED ALL-IN-ONE UPDATE
The published JPOGModManager.exe now embeds the controller, HUD, Pause/Undo,
pricing, icons, guide and payload manifest. The same program installs either
Original JPOG mode or Hammond Dream features-only mode. No separate addon ZIP,
Runtime folder, .NET installation or second manager is required to run it.
Windows and an existing licensed game installation are still required.

Installation resources are verified and cached under LocalAppData/JPOGModManager/
BundledGameplay, then installed only after choosing the feature-install button.
The program does not silently modify a game on startup or during detection.
Existing game configuration is preserved and new pricing defaults to OFF.

The external Original JPOG asset launcher JPOGMods.exe is detected when already
installed; it is not silently installed or replaced. The unfinished direct-ZIP
VFS remains unfinished and is not represented as complete by this package.
Hammond Dream does not invoke that asset launcher.

Source builds: Development/Source expects Development/Runtime beside it at
build time; those files become embedded resources. They are not required next
to the published executable. Development files are optional for end users.
All gameplay limitations and beta test status still apply.
