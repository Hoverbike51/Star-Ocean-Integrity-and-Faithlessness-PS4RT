# Star Ocean 5 for Windows - v1.1.4

**Windows 10/11 x64 player build**

[README](../README.md) | [Launcher guide](LAUNCHER_GUIDE.md) |
[In-game menu guide](IN_GAME_MENU_GUIDE.md) | [Full changelog](../CHANGELOG.md)

This Windows adaptation combines a native Cockpit launcher, C++ game preparation and a
game-specific compatibility runtime. It requires your own supported PS4 game files;
the original game's complete source code has not been reconstructed.

## Changes in v1.1.4

- In Windowed + All, change output resolution and 3D aspect from the Cockpit on the
  verified game profile. Only resolutions supported by the selected monitor are
  offered. Close the Cockpit to allow the game camera to apply its new projection.
- Fix camera-dependent floor-tile doubling outside 16:9 without changing custom HUD
  scaling. Verified in Fidel's house with FSR 4 v7 Native: 21:9 (2560 x 1080) on
  the QA build and 32:9 (3200 x 900) on the runtime rebuilt from this branch.
- Return eligible alternate leaders to Fidel at the verified Private Action entry,
  before native party preparation. Locally tested with Miki; this is not a universal
  validation of all Private Actions.
- Mask the native 16:9 fallback with full-window black during supported transitions.
  Tested in 21:9 and 32:9 on Stah–cliffs in both directions, the exit from Fidel's
  house, and in-game save loading. The original transition projection is unchanged.
- Issue #11 has an opt-in Performance Compatibility launcher shortcut; see the
  packaged Windows README. It is not a second build or a new default.

- Complete the **Essentiel** layout for close/stop confirmations, busy notices,
  cache and compatibility warnings, HUD errors and startup failures.
- Give **Check for updates** an activity bar and Cancel action. Reuse an active
  background check; canceled checks cannot show a late offer or result.
- Fit long translated actions, stack them when needed, and add an explicit close
  button to selection panels while retaining background navigation blocking.
- Retain all 12 launcher languages, update/PKG progress and the stable Technical overlay.
- Expand isolated operation checks to **552 cases** and test the root startup popup.
  Existing screenshots and the separate PDF guide layouts are preserved.

- Reject leader changes during verified native scene tasks and discard queued choices
  after map/party/context changes. Leave native control intact during transitions;
  the saved preference is not automatically reapplied. Manual selection stays available
  whenever the native scene allows it.
- Improve the existing bounded Fidel follower repair when its target still refers to
  the previous leader or a temporary script lock has ended.
- Clear stale audio and drift estimates after a long interruption on every output port,
  including grouped ports; retain normal cadence, short-stall and fast-forward behavior.

> [!IMPORTANT]
> The tests cover the routes and scenes listed here. Savepoint interactions, other
> Private Actions, location-specific follower failures and hardware sleep recovery
> are not certified fixed. This rendering fix does not cover unrelated pixelation,
> bottom-edge artifacts or every reconstruction provider.
> The standard launch and Crowbar protocol are unchanged.

### In-game verification for the corrective changes

Use a separate save slot and compare the same route with **Change leader** disabled
and enabled. Record the game ID/version, selected leader and location for any failure.

| Test | Expected result / evidence to keep |
| --- | --- |
| Cycle every available supported leader, including two consecutive non-Fidel leaders; walk through the location where Fidel previously stopped | Fidel rejoins and follows without teleporting. Script-controlled characters remain under native control. |
| Enter/leave several areas and trigger a transition immediately after a leader choice | No saved choice is replayed. At area transitions, control returns to Fidel when the game resets the lead. |
| Enter at least ten battles, including after switching leader | No repeated takeover during battle entry; manual battle control works; normal exploration resumes afterward. |
| Use a savepoint as another leader; save into the test slot and reload | Saving requires Fidel. Switch back to Fidel before using the save point; leader switching does not change native save eligibility. |
| Enter/leave a Private Action as Anne and another eligible leader; rejoin the party | Normal scripted departure/rejoining, movement and collisions. Return to Fidel for a failing sequence and retain diagnostics. |
| Pause/resume with Crowbar; return from a 30-second interruption and then a real sleep/wake cycle | Audio resumes without repeating old queued sound; movement, clock and controller input resume normally. Record any lost device or persistent crackle. |
| Switch x1/x2 speed and return to x1; test stereo and the usual audio output | Fast-forward remains silent and ordinary audio resumes. The runtime summary reports interruption resets and reset failures. |
| Revisit a graphical failure in 16:9 and the affected ratio, with reconstruction off then the usual provider | Capture any persistent artifact with fresh diagnostics. The targeted floor pattern should not double or follow the camera. |

## Changes in v1.1.3

- Refresh update and PKG extraction dialogs with the **Essentiel** Cockpit design.
  Update windows use **SO5 PS4RT-WIN Updates**, show version details and real progress,
  and offer a compact completion view with access to the backup folder.
- Make the extraction destination and **Change folder** action easier to find.
- Block background tabs while a selection popup is open; retain keyboard navigation
  and prevent unavailable options from being applied.
- Color-code the Technical overlay and fix its columns/geometry so changing readings
  and hardware/provider names cannot make it jump. Retain scale, opacity and six anchors.
- Translate additions into all 12 launcher languages, retain CJK font fallback, and
  reduce redraw work for progress and repeated log notifications.
- Add support for Crowbar Guide pause/resume and orderly exit, with synchronized guest
  clocks, controller filtering across resume, movie safeguards and persisted trophy
  test-profile replies.
- Retry Crowbar state publication after temporary Windows file locks without repeating
  the associated control command.
- Add native operation-panel fixtures and CPU-only overlay geometry/performance checks.
  UI timings describe the measured local draw paths, not game/GPU performance guarantees.

> [!NOTE]
> Existing guide layouts and screenshots are preserved. PDF version references now target
> 1.1.3; that label update is not a full content audit. The Markdown guides add
> [operation-panel instructions](LAUNCHER_GUIDE.md#cockpit-operation-panels-113) and a
> Technical-overlay color legend. Residual rendering artifacts and Fidel's follower
> limitation remain unresolved.

## Changes in v1.1.2

- Improve scene/UI composition for **4:3, 16:10, 21:9 and 32:9**, preserving the
  standard **16:9** rendering path.
- Extend verified black rest/loading fades across the complete output in both axes,
  including the native QuadList path; keep partial panels and textured content separate.
- Preserve raster-depth samples across native read-only depth tests and enrich the
  bounded scene-pass/mask diagnostics for further investigation.
- Retain 1.0.1 updater compatibility handling, validate player ZIP/SHA-256 packages and
  fix repeated third-party notice staging during packaging.
- Update version metadata and the illustrated Markdown guides without replacing their
  screenshots or the existing PDF documentation editions.

> [!WARNING]
> **Residual shader/texture artifacts are not fully fixed.** The update and black fade
> have been accepted in local gameplay testing, but camera-dependent patterns remain
> visible in some locations, including with reconstruction disabled. This release does
> not claim to resolve those residual artifacts, issue #11 or Fidel's follower issue.

## Changes in v1.1.1

- Diagnostic maintenance release: more reliable CPU/GPU readings and Technical overlay.
- Capture format 7 appends presentation-stage timings, completed runtime synchronization
  waits, sampled applied render size and requested/effective reconstruction IDs to the CSV.
- JSON groups frames over 100 ms into bounded contexts, retaining sampled busy threads and
  runtime wait snapshots at the worst frame. It also counts frames over 100/250/500 ms.
- Detailed tracing activates only during a performance capture. Fixed context/thread limits
  and explicit sampling age help keep collection bounded and interpretation honest.
- Illustrated guides are retained, with an appended [1.1.1 procedure](LAUNCHER_GUIDE.md#performance-probe-111).
- This release gathers evidence for issue #11; it does not claim to fix that slowdown or
  the known location-dependent Fidel follower issue. No rendering/gameplay algorithm is changed.

## Changes in v1.1.0

- Validated correction for the official AMD FSR Vulkan black scene: preserve actual
  input resource formats and correctly declare SDR/HDR color data.
- Clear reconstruction names: AMD FSR 3.1.5, AMD FSR 4 v7 (INT8), AMD FSR 4.1.2,
  and DLSS. Hardware/component checks remain in effect. The SDK may select a
  compatible fallback provider; the performance overlay reports that effective name.
- Responsive launcher scaling, reduced video-page clutter and contextual in-game help.
- Persistent Original/Extended background sizing in compatible HUD JSON presets,
  with explicit JSON choices taking precedence over automatic sizing. Loading blackout
  remains full-output; foreground UI, illustrations and videos retain their proportions.

## Fixes in v1.0.2

- Fix the crash before the ending credits caused by missing PS4 GameLiveStreaming imports.
- The ending credits and subsequent videos have been validated in gameplay.
- Add regression tests for the ending capture-service calls and strict import resolution.
  Console broadcast requests do not start network streaming or control host recording.

## Previous maintenance changes in v1.0.1

- Standalone HUD preset identities, complete default DLSS packaging and the missing
  time-conversion import reported by the trophy-menu crash diagnostic.
- More robust update installation handoff and temporary file-lock handling.
- Separate launcher/quick-play desktop shortcuts and timestamped console records.

These changes are available in the source checkout. Build the 1.1.4 player package locally; this documentation update does not publish or replace any GitHub release asset.

## Highlights since v0.4.0

- Native 21:9 and 32:9 scene rendering, while keeping prerendered videos in their original
  aspect ratio and game menus centered without stretching their illustrations.
- Extended loading/menu backdrops and compatible HUD JSON presets, including 16:9 layouts.
  Without an active custom layout, the original HUD is retained.
- Manual 720p, 1080p, 1440p and 2160p internal scene resolution with reconstruction disabled.
  With FSR or DLSS enabled, provider presets determine the scene input resolution.
- FSR 3.1 and FSR 4 v07 availability checks, plus optional NVIDIA DLSS Super Resolution
  through a separately built bridge. Unavailable modes remain visible but disabled.
- Finite-range shader color/half-float corrections and Windows fiber hardening.
- New **Cheats** and **Tweaks** tabs in both the launcher and the in-game Cockpit menu.
- Eight version-checked native cheats: infinite HP, infinite MP, fast level-up, maximum
  stats, maximum money, maximum SP, one-hit kills and movement speed (x1, x1.5 or x2).
  Imported cheat profiles and the unsafe mass-inventory code have been removed.
- **Change leader (Let Me Lead! Fidel!)** for exploration, with O/P or D-pad left/right
  cycling when allowed by the current party/game state and guards against repeated transitions.
- **Camera fixes** with Original, Light damping and Damped follow modes. These adjust
  positional follow while preserving manual rotation, FOV and native collision handling.
- Controller hot-plug/reconnection, custom keyboard/mouse bindings and hold-to-accelerate
  using F2 or R2+L2 when enabled.
- Performance overlay showing the actual presented-frame reconstruction mode/preset,
  selected GPU and game-process CPU usage. Device names can be hidden independently;
  top-center and bottom-center positions are now available.
- Updated English guides, screenshots and twelve-language interface text.

## Installation and first launch

1. Extract the entire player archive into a new writable folder. Keep its structure intact.
2. Open **Star Ocean 5 Launcher.exe** at the root of that folder.
3. Select your own supported PS4 game folder, or select a supported PKG and confirm its
   extraction destination. Prepare the game if requested, then choose **Play**.
4. Press **Insert** or **L2+R3** in game to open the custom Cockpit menu.

No Python installation is required on a player's machine. A compatible Vulkan 1.3 driver
is required. Reconstruction modes have additional device/provider requirements. DLSS needs
a compatible NVIDIA GPU, the optional bridge and NVIDIA runtime; it is not available in
every build. A published source archive or Git tag is not a ready-to-play package.

CUSA03219 is the tested PS4 Title ID. Other recognized Star Ocean 5 PS4 editions are
marked untested; unrelated games are rejected. Individual patches/cheats additionally
require a matching executable/version. PKGs with unsupported formats or unknown creation
passcodes cannot be imported by the native extractor.

## Clean player folder

The expected distribution folder is
`ps4rt-star-ocean-5-windows-x64-v1.1.4-latest`.

| Entry | Purpose |
| --- | --- |
| Star Ocean 5 Launcher.exe | Root entry point; starts the graphical launcher in bin. |
| bin/Star Ocean 5 Launcher.exe | Cockpit launcher and native preparation. |
| bin/Star Ocean 5.exe | Game runtime. |
| bin/PkgExtractor.exe | Native PKG reader. |
| bin/SO5-Updater.exe | Internal update installer. |

Keep the supplied DLLs, assets and notices with these application files. Do not distribute
game data, personal settings, saves, caches or diagnostic captures. The optional performance
probe is disabled by default; its session controls appear when enabled in Advanced.
For source builds, **build-windows.cmd** creates the player folder under **dist**.

Executable version resources follow **1.1.4 / 1.1.4.0**, with **HoverMods Vault** as the
application company. Third-party code, shader models and game artwork retain their own
authors, licenses and notices. Preserve corresponding-source obligations when redistributing.

## Known limitations

- The 1.1.4 floor-projection fix targets the verified tile doubling. Separate
  ultrawide pixelation and bottom-edge reports are not resolved by this change.

- FSR 4 v07 can lose smoothing and display a bottom-edge line outdoors or after a zone
  transition. No validated fix is included. Disabling reconstruction avoids the reported
  line but reduces temporal smoothing.
- The title-screen globe and the underlying native 16:9 transition composition are
  not fully adapted to ultrawide. The fade masks the tested cases; other routes are
  not certified. Subtitle layout control remains incomplete.
- Higher internal scene resolution does not replace original HUD textures. Some guest
  compute/post-processing stages can retain their original dimensions.
- Camera damping does not lock camera height or completely eliminate terrain-induced
  vertical movement. FOV control, XeSS and frame generation are not implemented.
- One-hit kills can block scripted story battles. Disable that cheat for those battles.
  Progression/currency changes already earned remain after a cheat is disabled.
- Hardware-wide stability and visual quality still require testing. A fixed frame rate,
  complete playthrough compatibility and sub-3-ms launcher latency are not guaranteed.

## Validation status

The ending-crash correction was validated in gameplay: credits and subsequent videos
play without crashing. All 18 loader regression tests and the two targeted trophy/time
checks passed before that gameplay validation.

The source version is now **1.1.4**. Previous local gameplay testing accepted the
full-output black fade in 1.1.2. The targeted floor-projection fix was verified in
21:9 gameplay on the QA build and in 32:9 on the rebuilt 1.1.4 runtime.
The 1.1.4 launcher dialogs and retained Technical layout have separate native UI checks. Isolated compilation and regression checks do not
replace the installed test build or generate a player ZIP. Build and validate the final player package
before publishing it; broader hardware and rendering issues remain separate.

Report issues with the Title ID, APP_VER, Windows version, selected GPU/driver, active
reconstruction/preset, reproduction steps and an exported diagnostic. Keep an earlier
installation and a backup of your saves while testing.
