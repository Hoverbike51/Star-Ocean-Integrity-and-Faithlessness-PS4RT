> [!WARNING]
> **Windows 1.2.0 development build (work in progress).** This branch does not yet include all planned features and fixes. More will be added incrementally.
> **Source only:** no prebuilt download is published for this development snapshot. To try it, check out `windows-native-devs` and [build it yourself](#building-from-source-on-windows). The release links below point to published builds, not this snapshot.

> [!NOTE]
> Tested with `Ryzen 9 9950X3D2` CPU with `Radeon RX 9070 XT` GPU running Windows 11 x64 <br>
> Tested with `Intel i5 7th Gen` CPU with `Nvidia GTX 1050 Ti` GPU running Windows 10 x64 (laptop)

> [!IMPORTANT]
> The `4:3`, `16:10`, `21:9` and `32:9` aspect ratios are supported. <br>
> However, actual image-quality improvements are **not guaranteed** when using `AMD FSR 4 v7 (INT8)` shader models or `AMD FSR 4.1.2` through the official `SDK 2.4`.
> I've worked hard to make the `HUD` [customizable!](https://github.com/Hoverbike51/hoverbike51.github.io/tree/main/SO5-HUD-Layout-Studio)

# Star Ocean 5 — Windows port

![logo_cover](docs/images/readme/cover_logo_windows.png)
<p align="center">
<a href="https://ps4rt.dev" rel="nofollow"><img src="icons/Website-ps4rt-greenlight.svg" alt="Website PS4RT"></a></p>
<p align="center">  
<a href="https://github.com/Hoverbike51/Star-Ocean-Integrity-and-Faithlessness-PS4RT/releases" rel="nofollow"><img src="icons/Windows-release-blue.svg" alt="Windows Release"></a>
<a href="https://github.com/HekamiAeon/Star-Ocean-Integrity-and-Faithlessness-PS4RT/releases" rel="nofollow"><img src="icons/Linux-release-yellow.svg" alt="Linux Release"></a>
</p>



Development target **1.2.0**, for **Windows 10/11 x64**. This branch adapts the game-specific PS4RT
compatibility runtime for Star Ocean: Integrity and Faithlessness (PS4).
It is experimental and has not been validated across a complete playthrough or every PC.

No PS4 game data or firmware is included. Supply your own supported, decrypted game files.
CUSA03219 is the tested PS4 edition. CUSA03246, CUSA01722 and CUSA03567 are recognized
but marked as untested; unrelated titles and PS3 editions are rejected.

## Guides and changes

- [Illustrated launcher guide](docs/LAUNCHER_GUIDE.md): setup, saves, video, input, updates and diagnostics.
- [Illustrated in-game menu guide](docs/IN_GAME_MENU_GUIDE.md): live settings and preset limits.
- [Texture mods](docs/TEXTURE_MODS.md): pack layout, texture compatibility, and independent Japanese pack installation.
- [PDF user guides](launcher/assets/guides/README.txt): separate illustrated editions, including the Quick Start and Glossary.
- [Complete Windows changelog](CHANGELOG.md): current changes, earlier development stages and known limits.
- [1.1.4 gameplay verification](docs/RELEASE.md#in-game-verification-for-the-corrective-changes): leader changes, Fidel follow, transitions, battles and audio recovery.

> [!NOTE]
> **1.1.4 rendering fix:** corrected the camera-dependent floor-tile doubling seen at
> non-16:9 ratios in Fidel's house, verified in-game at 21:9 and 32:9. This does not
> resolve unrelated pixelation or reconstruction issues. The full-window blackout separately
> masks the native 16:9 fallback on tested 21:9 and 32:9 transitions.
> See [1.1.4 validation and limits](docs/RELEASE.md#validation-status).

## Reporting an issue

Use the [GitHub issue chooser](https://github.com/Hoverbike51/Star-Ocean-Integrity-and-Faithlessness-PS4RT/issues/new/choose)
to file a bug or suggest a feature. For rendering reports, include the **applied** internal
resolution, not just the output resolution. Review any logs for personal information before
attaching them. See the [performance capture steps](docs/LAUNCHER_GUIDE.md#performance-probe-111).

## Playing

![sample_cover](docs/images/readme/sample/sample_cover.png)

For a locally built player folder or an earlier published package, keep the entire folder together and double-click **Star Ocean 5 Launcher.exe**.
The root executable starts the real launcher in `bin/`. Keep the complete folder together;
all application DLLs and internal executables are in `bin/`. Assets and player data remain outside it.
Follow `README-Windows.txt`, included in the player package.

Players do not need to install Python, MSYS2, a Linux subsystem, PowerShell or .NET.
A Vulkan 1.3-capable graphics driver and a supported x86-64 CPU are required.
The launcher checks the environment and selects the game directory or imports a supported PKG.
PKG import uses the independent native **PkgExtractor.exe**. It needs a known creation
passcode; the launcher supports the standard all-zero passcode. See [format limits](docs/LAUNCHER_GUIDE.md#game).

The Windows launcher provides game/save management, input mapping, video settings, diagnostics,
optional [performance capture and Stream mode](docs/LAUNCHER_GUIDE.md#stream-diagnostics-opt-in),
and a native GitHub updater. Console diagnostics remain English;
the launcher supports 12 interface languages.

Graphics settings can also be opened in game with **Insert** or **L2 + R3 click**.
The launcher offers a Target monitor selector when multiple displays are connected, with
remembered display identity and automatic fallback if that monitor is disconnected.
Aspect ratio filters output choices by All, `4:3`, `16:9`, `16:10`, `21:9` or `32:9`; unavailable
families are omitted. Windowed/borderless outputs fit the physical monitor bounds, while
exclusive fullscreen choices also require an exact Windows display mode. The runtime
independently validates the selected monitor and output. See the supported catalog and
limits in [window presentation](docs/LAUNCHER_GUIDE.md#video). On the verified
CUSA03219 / APP_VER 01.00 profile, **Windowed + All** also allows compatible output
and aspect changes in the in-game **Display** tab.
The default scene input is 1080p. With reconstruction disabled, manual internal scene
resolution can be selected up to 2160p subject to device/runtime checks. With reconstruction
enabled, use the provider's presets. See [image settings and limits](docs/IN_GAME_MENU_GUIDE.md#image).
**AMD FSR 3.1.5**, **AMD FSR 4 v7 (INT8)**, **AMD FSR 4.1.2** and **DLSS** are distinct
reconstruction choices. The AMD FSR 4.1.2 option uses the official SDK 2.4 Vulkan provider;
the effective provider remains subject to hardware checks and is reported in the performance overlay. Its signed provider binaries and app-local Microsoft
runtime are included by the packaging scripts. See [integration and validation limits](docs/AMD_FSR_SDK.md).
The launcher initially uses 84% of the work area, capped at 1580 x 940, with scrolling for
long settings pages. Its UI grows with available window space while keeping laptop controls
readable; clickable areas and the native log console use the same scale. Anisotropic filtering changes require a game restart.
Windowed output sets the initial client size and permits manual resizing. Native `21:9`/`32:9`
scene rendering is separate from final image fitting and HUD layout. Prerendered video
keeps its original aspect ratio. See [display settings](docs/LAUNCHER_GUIDE.md#video).
The experimental renderer has been reported stable in local 4K/FSR 4/16x AF tests and
OBS recording; these observations do not establish compatibility on other hardware.

## Saves and backups

Prepared files and runtime user data live under `out/CUSA03219/`.
Save files use `user/savedata/<user-id>/<title-id>/`; a custom title save directory is supported.
The Game tab's **Automatic save backups** switch controls the runtime's existing
`sceSaveDataUmountWithBackup` mechanism. It controls snapshots at launch and when the game requests backup after supported saves.
Both use the same runtime backup engine.

Backups use `user/savedata-backups/<user-id>/<title-id>/<save-slot>/backup-.../`,
including when saves use a custom directory. Each completed snapshot contains `data/` and
optional `sce_sys/` metadata. **Open backups** opens the detected edition's backup directory.
Switch changes apply on the next game launch. Disabling backups preserves normal save/load.
Legacy `save-backups` copies are left untouched, but the launcher no longer creates them.

The optional native performance probe is disabled by default in a fresh player installation.
Enable it only for a diagnostic session; reports stay local and are excluded from packages.
Enable **Performance capture tools** in Advanced to show the two controls in Logs & diagnostics.
Enabling the tools alone does not start a recording.

**1.1.1 diagnostic update:** capture reports now distinguish presentation stages, completed
runtime synchronization waits and requested/effective reconstruction settings. Bounded
contexts around frames over 100 ms include sampled busy threads and runtime wait snapshots.
See the [updated capture procedure](docs/LAUNCHER_GUIDE.md#performance-probe-111).
The capture tools collect diagnostics; they do not enable Performance Compatibility.

## Building from source on Windows

These instructions apply to the source checkout, not to a player package.
Install the MSYS2 CLANG64 dependencies listed in `packaging/windows/README.md`.
Full builds also require Visual Studio 2022 or newer with the x64 C++ build tools
and Windows SDK for the separate DLSS bridge. The wrapper downloads the pinned
official NVIDIA SDK build files and verifies their SHA-256 hashes on first use.
For an offline build, pass `-DlssSdk` or set `DLSS_SDK_ROOT` to a complete SDK.
Use `-NoDlss` only when intentionally building a reduced package without DLSS.
Players do not need the SDK, Visual Studio, MSYS2 or Python.
The project uses **CMake + Ninja + clang/MinGW-w64**, because the PS4 guest boundary needs
System V ABI support and GNU assembly. MSVC is not supported for that boundary.

From a terminal in the `windows-native-devs` checkout:

```powershell
.\build-windows.cmd
& '.\dist\ps4rt-star-ocean-5-windows-x64-v1.2.0-latest\Star Ocean 5 Launcher.exe'
```

The CMD build creates a separate, clean player folder without a ZIP by default.
On success, the build waits five seconds before exiting. Use `-NoExitDelay` to skip
this delay in automation. An existing terminal remains open.
The explicit form remains available:

```powershell
.\build-windows.cmd -PlayerFolder
```

When you see
```powershell
OK: the native runtime, launcher, extractor and updater are complete without MSYS2 or Python.
```
Job is done!

The folder is created under `dist/ps4rt-star-ocean-5-windows-x64-v1.2.0-latest/`.
The name is read from `VERSION`; no user-specific absolute path is stored in the build scripts.
Keep that entire folder for playing; source files and build intermediates stay in the checkout.
The root launcher is a small native bootstrap, with no application DLLs at the root.
If an earlier player folder contains saves/settings/cache, move or rename it before rebuilding;
packaging refuses to overwrite player data. For developer output only, run
`./build-windows.ps1 -PlayerFolder:$false` in PowerShell.
Only an approved release workflow should create and publish the distributable ZIP.

Developer tests use `build-windows.cmd -Test`. Python is a developer test/reference tool only.
The build detects relocated CMake caches so a copied source checkout can be rebuilt elsewhere.

### Performance Compatibility shortcut (Issue #11)

If you experience the thread-scheduling slowdown with the standard launcher, close it.
Open PowerShell in the player folder (next to the launcher EXE) and run:

```powershell
& ".\Star Ocean 5 Launcher.exe" --create-performance-compatibility-shortcut
```

Open **Star Ocean 5 Launcher - Performance Compatibility** from the desktop and click **Play**.
This optional shortcut lets Windows place game threads without changing their priorities.
The standard launcher and normal shortcuts are unchanged; no second build is needed.

## Updates and project credits

The launcher queries published Windows player releases from the Hoverbike51 fork.
A Git tag or GitHub source archive is not an installable player update.
See [Native Windows updates](docs/LAUNCHER_GUIDE.md#updates) for package verification and recovery.
No update should replace game data, settings, saves, shader caches or external mods.

The original PS4RT project, adapted shadPS4 renderer and third-party components retain their
licenses and attribution. See [Upstream credits](docs/UPSTREAM_CREDITS.md) and the included
license files. The Windows work does not claim ownership of the game or its assets.
