# Changelog

This changelog covers the **native Windows branch** of Star Ocean 5 / PS4RT.
Version numbers refer to this Windows project, not to the PS4 game version or the original
upstream release tags. The runtime remains experimental and is not a reconstruction of
the original game's complete source code.


[README](README.md) · [Launcher guide](docs/LAUNCHER_GUIDE.md) · [In-game menu guide](docs/IN_GAME_MENU_GUIDE.md)

## Unreleased - Windows 1.2.0 development

This source-only snapshot is not the final release. Planned features and fixes
will be added incrementally. See the [Windows build instructions](README.md#building-from-source-on-windows).

- Add a Mods tab to the Windows launcher and the in-game cockpit. Enable HUD
  texture packs by folder, with shared and language-specific variants. Changes
  apply on restart; original archives and HUD layout presets are not overwritten.
- Detect the separately installed Japanese CPK for CUSA03219. Only a Japanese
  launch loads it; the original English base supplies resources absent from the pack.
- Stop repeating texture fingerprint work across candidates, retain descriptor
  caching where no replacement can apply, and correct the observed red/blue
  channel swap on compatible PNG overrides.
- Keep the player's saved controller profile. The Japanese Type A diagram uses
  Circle for confirmation and Cross for cancellation.
- Recover audio after a long interruption even when an empty submission occurs.
  Actual Windows sleep/resume is still to be verified.
- Add an optional Low VRAM mode with a recommendation for adapters below 8 GB
  of dedicated VRAM. It remains off by default and available on all adapters.
- Resolve a matching ISA rewrite table beside the prepared game image when the
  CPU lacks required instructions. Reject unsupported F16C and incomplete
  mandatory rewrites. Issue #23 remains open pending validation on real AVX1 hardware.
- Fix the launcher Logs layout: show **Export stream diagnostics** above the
  console actions instead of covering **Export log**.
- Prevent Vulkan shadow depth comparisons from being redirected to an associated
  stencil depth image in Welch's lab (issue #29). Checked in native rendering
  and with FSR 3.1; DLSS and FSR 4 were not verified.
- Add regression tests for leader selection around battle entry and Private
  Actions. These fixtures do not establish coverage of every gameplay scene.
- Add 24:9 output choices from 1280 × 480 through 3840 × 1440 wherever the
  selected display mode can accommodate them. Use the verified executable's
  3D projection path, with the original proportions for prerendered movies.
- Add **Match output** for native rendering. It removes the final enlargement
  when the scene can render at output size and keeps the allocation fallback.
  Low VRAM and reconstruction presets retain their own input policy. The
  residual stair-stepped edges and the reported DLSS case in #3 remain open.
- Adapt the Linux temporal-jitter guard for the title screen, scene changes and
  frames following a skipped resolve. [Linux change](https://github.com/HekamiAeon/Star-Ocean-Integrity-and-Faithlessness-PS4RT/commit/dd372f9)
- Add local launcher **Achievements**, using the same journal format as Crowbar
  and a separate per-edition file. Show an in-game Cockpit toast and cue once for
  each newly recorded unlock. An optional exported catalog supplies names, icons,
  hidden entries and total progress. Import verified prior unlocks through JSON.
- Show the branch's development version and short commit in the launcher and
  game. Update comparisons and Windows version resources retain the numeric form.

## 1.1.4 — Essentiel dialogs and guarded runtime recovery

- Fix Fidel remaining stationary with the full late-game party during exploration.
  Reinitialize native follow only in the verified stale-stop state.
- Start the reselect-leader instruction on a new line in Tweaks.
- Return eligible alternate exploration leaders to Fidel at the verified Private
  Action entry, before native party preparation. Confirmed in Miki's tested
  Private Action; behavior in other scenes is not yet verified.
- Confirmed locally: the two tested Welch entries no longer trigger repeated leader switches;
  Fidel follows other leaders in the tested late-game, full-party save.
- Allow live resolution and 3D aspect changes on the verified executable profile in
  Windowed + All, limited to modes available on the selected monitor. Preserve HUD
  proportions and reset temporal history when geometry changes.
- Fix camera-dependent floor-tile doubling at non-16:9 ratios by keeping the affected
  world pass out of HUD scaling. Verified in Fidel's house with FSR 4 v7 Native at
  21:9 on the QA build and at 32:9 on the repository build; custom HUD scaling remains active.
- Mask the temporary 16:9 fallback during supported widescreen map links and
  in-game save loads, then reveal the new scene at the selected aspect ratio.
- Extend verified black loading masks to the entire render target, without changing
  their blend or alpha. Keep foreground HUD and menu background treatment separate.
- Add separate GitHub issue forms for bug reports and feature requests.
- Add an opt-in Performance Compatibility launcher shortcut for Issue #11.
  Standard launch keeps the original scheduling; the compatibility launch lets Windows
  place game threads without changing priorities. Diagnostics record the active policy.
- Add opt-in Stream mode under Advanced. It collects lightweight gameplay and
  frame-pacing diagnostics during play and exports them locally as a ZIP from
  Logs and diagnostics. Local endurance and export passed; multi-hour OBS
  streaming and an independent overhead comparison are not yet verified.
- Validate OS-enabled AVX state at startup. This does not certify AVX1 gameplay compatibility.
- Add regression checks for requested ultrawide render sizes at 3440 x 1440.
  The separate ultrawide pixelation report remains open.

- Apply the shared Essentiel layout to launcher/game closing, forced-stop prompts,
  busy notices, cache confirmation, upscaler warnings, HUD-folder errors and game
  compatibility notices. Preserve their existing actions and conservative keyboard defaults.
- Show a cancelable activity bar during manual update checks. Reuse an already-running
  background check and suppress its result when the user cancels.
- Fit translated action labels to the footer, stacking long actions when necessary;
  align selection panels with the same frame and add an explicit close button.
- Style the root launcher's startup-error window using Windows-only drawing dependencies;
  retain the full system error text and Ctrl+C copying.
- Cover 23 operation states across all 12 languages and two window sizes, plus the
  standalone startup popup. Checks do not download, extract or start the game.
- Set the source/player version to **1.1.4** and Windows resources to **1.1.4.0**.
  Append the launcher guide and retain existing illustrations and PDF editions.
- Guard exploration leader changes with the verified native scene-task predicate.
  Cancel stale choices when their map, party or native control context changes.
  Keep the saved preference without replaying it over native transitions; Fidel takes
  over when the game resets the lead. Update the Tweaks description to match.
  Explicit eligible manual changes remain immediate.
- Allow Fidel's existing native follow repair to recognize the previously selected
  leader and retry after an observed temporary script/movement lock is released.
  Retain bounded attempts, native eligibility checks and script ownership.
- Reset each audio port's queued PCM and drift estimate after an output interruption
  longer than 250 ms (or eight buffer periods, whichever is greater), including grouped
  outputs. Report interruption resets/failures without reopening the audio device.
- Add deterministic scene-task/map/party/follower regressions and a real SDL queue test
  for normal cadence, short stalls, long pauses, grouped outputs, speed and downmix.
  Include the audio test in the normal Windows test-build list.

> [!NOTE]
> Runtime changes are bounded safeguards, pending gameplay validation. They do not
> certify savepoint/Private Action compatibility, every Fidel follower case or hardware
> recovery after hibernation. The targeted floor correction does not cover every
> rendering artifact or reconstruction provider.
> Standard scheduling, thread priorities and the Crowbar protocol are unchanged;
> the Issue #11 compatibility launch only changes host thread placement.

## 1.1.3 — Cockpit operation panels and Technical overlay

- Replace the launcher update dialogs with the **Essentiel** Cockpit layout under
  **SO5 PS4RT-WIN Updates**: installed/new versions, release notes, preserved data,
  real transfer progress, phase labels and a compact result with an open-backup action.
- Give PKG confirmation, progress and result dialogs the same presentation. Separate
  the extraction destination from the package name and place **Change folder** beside it.
- Make selection popups own the complete launcher surface, including the header.
  Block background tab actions and caption-button focus while a selector is open;
  support Escape, Enter and arrow navigation, skipping unavailable choices.
- Present Technical telemetry in fixed columns with GPU, CPU and memory colors.
  Keep the panel and value column stable across numeric/provider/device-name changes,
  support six anchors and viewport fitting, and preserve unavailable readings as N/A.
- Translate new operation text and telemetry labels across all 12 launcher languages.
  Use the menu font's selected CJK fallback in the Technical overlay.
- Limit progress redraws to the changing status/bar and cancel-button regions;
  cache body measurement and coalesce identical log-driven refreshes.
- Add isolated native UI fixtures and CPU-only ImGui geometry checks. These validate
  interface behavior and draw cost; they do not certify game performance or GPU latency.
- Include the merged Crowbar integration: Guide pause/resume, synchronized guest clocks,
  controller filtering across resume, movie safeguards and orderly application exit.
  Trophy test-profile replies reflect successful persistence through the game's journal.
- Retain pending Crowbar state replies when Windows temporarily locks the state file,
  retry publication without repeating commands, and keep the newest reply.
- Set source/player version to **1.1.3**, Windows resources to **1.1.3.0**. Preserve
  existing guide layouts and screenshots, append interface documentation to the Markdown
  guides, and update PDF version references to **1.1.3** without claiming a full content audit.

> [!WARNING]
> Residual camera-dependent rendering artifacts, issue #11 and location-dependent
> Fidel follower failures remain known limitations. This interface update does not
> claim to resolve them.

## 1.1.2 — Aspect-ratio composition and update maintenance

### Rendering and black fades

- Improve scene/UI composition at **4:3**, **16:10**, **21:9** and **32:9** while
  preserving the standard **16:9** path. Restrict title-menu scene composition to
  verified title-screen draws instead of treating generic perspective UI as a menu.
- Extend verified full-screen solid-black GUI fades across **both width and height**,
  including the rest sequence. Handle the native **QuadList** drawing path and keep
  partial panels, gradients, textured UI and movies outside this override.
- Preserve the higher-resolution depth surface across native read-only depth tests;
  retain invalidation for writes and clears. This avoids unnecessary depth resampling
  before later depth-tested passes at custom aspect ratios.
- Add bounded scene-pass details and black-mask rejection counters to exported diagnostics
  to investigate remaining visual defects without claiming that they are resolved.

### Updates and packaging

- Retain compatibility handling for updates started from **1.0.1**, with package-layout
  checks and a dedicated ZIP/SHA-256 verification tool before distribution.
- Correct third-party notice staging when packaging is repeated, and isolate updater
  self-tests from the player's installation and user data.
- Set the source/player version to **1.1.2** and Windows resource version to **1.1.2.0**.
  Preserve the illustrated guides, screenshots and existing PDF editions.

> [!WARNING]
> **Residual rendering artifacts remain a known issue.** Local gameplay validation
> accepted the update, including the black fade, but camera-dependent shader/texture
> patterns remain visible in some locations, including with reconstruction disabled.
> A definitive correction for these residual artifacts is **not included** in 1.1.2.
> Existing issue #11 and location-dependent Fidel follower limitations remain open.

## 1.1.1 — Performance diagnostic tools

### Sampling and overlay

- Normalize process CPU usage across all logical processors and retain the busiest
  thread's single-core percentage. Preserve sample age, interval and collection time.
- Match Windows GPU-engine readings to the current process and Vulkan adapter. Use
  unavailable readings instead of displaying stale values as current measurements.
- Add the Technical overlay layout with frame history, CPU/thread information and sampling
  metadata. Cache thread handles; discover new threads periodically and retire exited ones.
- Keep the eight busiest sampled threads in fixed-size storage for diagnostic contexts.
  Publish main/host runtime thread names through Windows thread descriptions.

### Performance capture

- Extend CSV/JSON capture to format 7. Existing CSV columns retain their names and order;
  new columns are appended.
- Separate CPU wall times for acquire/resize, composition recording, submission, swapchain
  presentation and frame retirement. Explicitly label time outside the Present call;
  it is not a measurement of guest-code execution.
- Capture the queued frame's effective provider/preset separately from requested settings,
  actual swapchain output size and the sampled applied internal-render setting.
- Instrument completed mutex, condition-variable, semaphore and thread-join calls during
  capture only. Keep per-thread wait state, object identifiers and cumulative counts/durations.
  Parallel-thread totals may overlap and are not added to or subtracted from frame time.
- Group stalls over 100 ms into up to 32 contexts with approximately two seconds before
  and after, merging overlapping events. Previous context is limited to 240 frames.
  Retain a runtime-thread snapshot and eight sampled busy threads at each context's worst
  frame; report events exceeding the context limit and the 256 lifetime-thread registry limit.
- Add separate counts for frames over 100, 250 and 500 ms, and regression checks for
  bounded tracking, nested waits, thread retirement and actual CSV/JSON serialization.
- Preserve the illustrated launcher/in-game guides and append the 1.1.1 investigation procedure.

> [!IMPORTANT]
> This release improves diagnostics. It does not yet resolve issue #11 or the
> location-dependent Fidel follower issue. Snapshots are taken after a stall, not inside
> its call stack. A Windows CPU trace on the affected computer may still be required.

## 1.1.0 — Reconstruction, HUD and launcher update

### Rendering and reconstruction

- Correct the official AMD FSR Vulkan dispatch resource formats and SDR/HDR input
  declaration. Gameplay testing validated the correction for the reported black 3D scene.
- Clearly distinguish **AMD FSR 3.1.5**, **AMD FSR 4 v7 (INT8)**, **AMD FSR 4.1.2**
  and **DLSS** in both interfaces while preserving saved provider selections.
  Retain GPU, component and resource checks; report the effective provider after initialization.
- Keep reconstruction presets separate from manual internal resolution. Show the applied
  render size and show the requested input size when it differs, instead of implying that
  a pending request is already active.
- Show contextual in-game explanations for the selected preset, FXAA and pending changes
  without permanently filling the menu with unrelated text.

### HUD layouts and background composition

- Correct custom HUD layout application for **4:3** and **16:10**, alongside **16:9**,
  **21:9** and **32:9**. Retain original placement without an active custom layout.
- Fill the loading blackout across the complete output in **both width and height**,
  including narrow aspect ratios. Keep this safety mask independent of custom HUD placement.
- Support optional schema-4 JSON background sizing overrides: **Original / Extended**.
  Explicit preset values take priority over automatic sizing at every supported ratio;
  Extended fills both axes of recognized menu backgrounds.
- Keep foreground text, icons and prerendered video separate from backdrop extension.
  Add a dedicated pause-controls mapping, including the Options/Back prompt.
- Preserve compatibility with schema-1/2/3 HUD presets and widen group tracking for the
  additional mappings. Updated HUD and blackout behaviour has been accepted in local testing.

### Launcher, logs and performance display

- Scale the launcher interface with available window space, including text, hit targets,
  caption buttons and the selectable console.
- Reduce unnecessary refreshes and clip navigation repainting to changed regions.
  Reuse unchanged console contents and placement rather than rebuilding them on every refresh.
- Restore explicit light console text on the dark background, including theme changes.
- Use UE4SS-style local timestamps: **[YYYY-MM-DD HH:mm:ss.fffffff]**. Stamp complete
  records once and preserve their timestamps when copied or exported.
- Keep independent GPU/CPU model-name switches and six overlay positions, including
  top center and bottom center. Report the effective reconstruction preset, DLAA for
  DLSS Native (100%), and NO PRESET without reconstruction.

### Tweaks and documentation

- Block exploration leader cycling while **L2 or R2** is held, avoiding accidental
  changes during trigger combinations.
- Refresh both illustrated English guides for **1.1.0** using the updated screenshots,
  captioned controls, comparison tables, application timing and troubleshooting guidance.

> [!WARNING]
> **Known issue:** Fidel can still stop following the party in some locations when another
> exploration leader is selected. Restore Fidel as leader if this occurs. The follower
> behaviour is not considered fully fixed by this release.

Subtitle layout support remains incomplete. The title-screen globe and some zone-boundary
framing states retain separate aspect-ratio limitations. Image-quality reports still need
the active provider, preset and applied render dimensions; the validated black-scene fix
is not a claim that every reconstruction artifact or hardware configuration is resolved.

## 1.0.2 — Ending credits hotfix

- Fix the unsupported-import stop before the ending credits reported in [issue #8](https://github.com/Hoverbike51/Star-Ocean-Integrity-and-Faithlessness-PS4RT/issues/8).
  Resolve `sceGameLiveStreamingInitialize` and `sceGameLiveStreamingEnableLiveStreaming`
  as explicit offline acknowledgements. Host capture and network state remain unchanged.
- Add loader regression checks for the ending capture-service calls, successful return
  to guest code, and rejection of unknown APIs or mismatched libraries.
- Gameplay validation confirmed that the ending credits and subsequent videos now
  play without crashing. This validates the reported ending sequence, not every
  hardware configuration or a complete playthrough.

## 1.0.1 — SO5 hotfix 1

- Include verified HUD resource/object identities in the runtime, so compatible HUD
  presets work without an external authoring catalog.
- Acquire pinned, SHA-256-verified NVIDIA build dependencies for full builds and require
  both DLSS components and their license in the player package. Keep GPU compatibility
  checks and the explicit reduced-build opt-out.
- Implement the missing `sceKernelConvertUtcToLocaltime` import identified in the
  trophy-menu crash diagnostic, with timezone/DST and output-width regression checks.
- Improve update installation handoff, temporary file-lock handling and failure recovery.
- Create separate desktop shortcuts for the launcher and quick play with saved settings.
  Quick play stays hidden unless setup or diagnostics require attention.
- Add stable local-time console timestamps that survive copying and report export.
- Correct standalone public tests and PowerShell hashing portability.
- Complete the FSR 4 v07 bundle with 84 missing `4320`-tier shader modules for
  the existing six model variants, preserving existing shaders/weights. Verify
  the full asset inventory during packaging to catch incomplete downloads.


## 1.0.0 — Windows source update

### Rendering and compatibility

- Add native ultrawide scene rendering for `21:9` and `32:9`. Keep prerendered video at
  its original aspect ratio and retain centered game menus without stretching their artwork.
- Extend loading/menu backdrops while preserving foreground text and UI proportions.
- Support validated HUD JSON layouts through the launcher and the in-game menu, including
  `16:9`. Retain the original HUD when no custom layout is active.
- Add manual `720p`/`1080p`/`1440p`/`2160p` internal scene resolution with reconstruction off.
  FSR/`DLSS` continue to own the render size through their presets. Source UI textures
  and some guest post-processing stages retain their original resolution.
- Integrate finite-range GCN color/half-float export corrections and harden Windows fibers.
- Add optional `NVIDIA` `DLSS` Super Resolution through a separately built native bridge;
  gate it on device/SDK availability. Keep unavailable reconstruction options visible
  but disabled, retaining the explicit `FSR 3.1` override for lower-tier devices.
- Preserve stable submission/cache defaults and report memory peaks/refusals. Memory
  overrides are explicit; default allowances remain unchanged.
- Acknowledge video-recording metadata requests so the runtime can continue after the
  final movie. Optional trophy journaling remains a local, opt-in host feature.

### Launcher, controls and in-game menu

- Add matching `Cheats` and `Tweaks` tabs in the Cockpit launcher and in-game menu.
- Include eight verified-version native cheats: independent infinite HP/MP, fast level-up,
  maximum stats/money/SP, one-hit kills and movement speed. Remove imported profiles and
  the unsafe mass-inventory code. Check title/version and original executable bytes.
- Use a three-position movement control: off (`x1`), `x1.5` and `x2`. Keep the scripted-battle
  warning for one-hit kills. Previously gained items/stats are not undone by disabling a code.
- Add guarded exploration leader switching, `O`/`P` and `D-pad` cycling, camera-follow modes,
  and access to the `HUD preset` folder under `Tweaks`. These options are optional.
- Restore controller hot-plug/reconnection and custom keyboard/mouse bindings.
- Use `F2` or `R2+L2` for hold-to-accelerate, with focus/menu safeguards.
- Report the actual displayed-frame provider/preset, selected GPU and process CPU usage.
  Add independent device-name visibility and top/bottom-center overlay positions.
- Update all twelve UI languages, caption buttons and resize handling.
- Retain the clean player-folder layout: root launcher bootstrap, application binaries
  in bin, and a versioned dist folder produced by build-windows.cmd. Build outputs,
  settings, saves and captures are excluded from the source repository.


## 0.4.0 — Experimental Windows update

### Windows runtime and performance

- Continued specialization of the x86-64 game/runtime boundary for Windows 10/11.
- Reduced CPU overhead in the rendering submission path, including resource-binding,
  descriptor/state reuse and repeated bookkeeping in frequently executed draw preparation.
- Retained guarded transition snapshots and corrections to image ownership, aliasing,
  subresources and CPU/GPU writeback instead of discarding synchronization for a higher FPS count.
- Refined draw-preparation worker use and the separation between preparation and resource
  binding. Parallel preparation is not a claim that every stage is safely parallelizable.
- Reduced repeated hot-path diagnostic output that could block the game on the launcher's log pipe.
- Retained local shader/pipeline cache reuse and added cache inspection/capture infrastructure
  for developer investigations.
- Disabled the experimental bulk/parallel pipeline warm-up at normal game startup after an
  AMD Vulkan-driver crash. Existing cached pipelines remain usable on demand.
- Addressed observed transition-related visual regressions, including black character
  squares and corrupted scene textures. User retests reported those artifacts absent on
  the exercised routes; other scenes and drivers still require testing.
- User gameplay reports showed a substantial improvement over 0.3.5, including tested 4K
  FSR 4 / x16 anisotropy sessions and OBS recording without the earlier severe stutter.
  These are observations from particular systems and routes, not a universal 60 FPS guarantee.

### Launcher interface and Windows integration

- Updated the Cockpit identity to **STAR OCEAN 5 / WINDOWS** with the supplied high-quality
  icon, game logo and space background.
- Kept Home deliberately minimal: game logo, large Play button and bottom status dock.
- Enlarged text and controls, improved disabled/hover states and corrected overlapping or
  clipped controls, badges and translated button labels.
- Added a clear draggable top strip, proper minimize/close buttons, close confirmation and
  automatic minimization when the game starts.
- Adapted initial window size to the Windows work area and added scrolling to long pages.
- Improved hover responsiveness with retained drawing and smaller invalidation regions;
  unchanged logs and control geometry are not rebuilt for each mouse movement.
- Kept English console diagnostics while localizing user-facing launcher/menu controls in
  12 languages, with Windows-language selection on first launch.
- Kept launcher language independent of the game's language.
- Applied versioned PE metadata and application icons consistently. The displayed company
  is HoverMods Vault; bundled third-party code and game assets retain their own attribution.

### Game setup, native preparation and PKG import

- Retained and integrated the native C++ preparation path; no Python installation is needed
  on a player's machine.
- Replaced the external ShadPS4Plus extractor/wrapper with the independent native
  **PkgExtractor.exe** reader, using Windows cryptography and miniz support.
- Added extraction confirmation, a selectable/remembered destination, real expanded-byte
  progress, cancellation cleanup and automatic detection/preparation after extraction.
- Store successful imports under the detected Title ID. Existing game directories are not
  silently overwritten.
- Report unsupported formats, malformed content and unknown creation passcodes instead of
  treating a selected PKG as an already extracted game.
- Preserved the tested/untested/refused PS4 identity policy and display detected information
  only after validation. PS3 and unrelated titles remain rejected.
- Added branded desktop shortcuts through the launcher.

### Saves and backups

- Show the actual Windows live-save path, with Change, Default and Open actions.
- Refresh save images and metadata when returning to Game. Load preview images into detached
  memory so the launcher does not hold the live-save image file open.
- Unified pre-launch and supported game-requested backups through the existing native
  snapshot engine and one launcher switch, rather than maintaining a second backup format.
- Added direct access to the detected Title ID's backup folder.
- Keep live saves replaceable while the launcher is open; completed backup snapshots are
  protected against replacement/deletion for the launcher's lifetime without changing ACLs.
- Keep backup paths tied to user, Title ID and save slot, including with a custom live-save directory.
- Hide the old save-import button; replacing or migrating an incompatible save is not
  presented as an automatic conversion operation.
- Fixed the save-loading crash introduced by the title-screen observer: depth-only pipelines
  can lack a fragment shader, and title recognition now checks the optional stage safely.
  The affected user subsequently confirmed that save loading worked again.

### Display, monitors and GPU checks

- Added graphics-adapter and target-monitor selectors, remembered display identity and an
  available-monitor fallback after disconnection.
- Added output aspect filters for All, 4:3, `16:9`, 16:10, `21:9` and `32:9` when verified choices exist.
- Filter output dimensions against the selected monitor and the supported resolution catalog;
  exclusive fullscreen also requires an exact verified Windows/SDL mode.
- Include 480p, `720p`, `1080p`, `1440p` and `2160p` `16:9` choices when supported, plus verified
  catalog entries for the additional aspect families.
- Apply selected windowed output dimensions to the initial client size while allowing
  ordinary mouse resizing.
- Added Original/Stretch to window image fitting. This changes presentation, not camera
  field of view or native HUD layout.
- Kept VSync, presentation frame caps and asynchronous shader controls connected to the runtime.
- Strengthened FSR 4 capability/asset checks and safe fallback reporting.
- Added a conservative default availability policy for `FSR 3.1`, plus an off-by-default,
  confirmed force option for technically capable devices outside that policy. The override
  is bound to the selected GPU and cannot bypass missing Vulkan features.
- Repaired low-output reconstruction selection so a supported provider is not disabled
  merely because the output is below `1080p`; scaled-input validation still applies.
- Do not expose `DLSS`, `XeSS` or unsupported rendering features as functional UI choices.

### In-game Cockpit

- Replaced the old single-page settings layout with **Display, Image, Smoothness,
  Controller and Performance** tabs.
- Added keyboard/mouse and controller navigation, including `Q`/`E` or `L1/R1` tab changes.
- Open with Insert or `L2 + R3`; use Resume to return or Exit game for a confirmation before shutdown.
- Pass the launcher's selected language to the menu at game startup and support the required fonts.
- Improved the exit-confirmation layout, wrapping and default cancel behavior.
- Restore a usable pointer and release relative/grabbed mouse input while the menu is open,
  including after display-mode or resolution changes.
- Added anisotropy selection back to Image with separate requested/current-session values.
  Changes are saved for the next game launch, not advertised as live sampler replacement.
- Added optional Windows build-version reporting in the performance overlay and a separate
  title-screen version label based on recognized title-screen artwork/draws.

### Experimental reconstruction presets

- Added Original `1080`p, Native (100%), Quality, Balanced, Performance and Ultra Performance
  scene-input requests with per-preset explanations.
- Renamed the former Native AA label to **Native (100%)** to distinguish native-resolution
  temporal anti-aliasing from a lower-resolution Quality reconstruction preset.
- Show the requested input, observed render input, per-axis input scale and pixel percentage.
- Apply a requested preset when the menu closes, with frame-boundary resource updates,
  temporal-history reset and FSR 4 model/context selection based on the actual dimensions.
- Added scaled-target allocation checks, guarded color/depth input validation and safe
  preset restoration. A failed preset does not silently masquerade as a working native render size.
- Added `Scene preset refused` and `Scene preset inputs` diagnostics for real-game refusals.
- **Known limitation:** Native (100%), Quality, Balanced and Ultra Performance have been
  refused in tested scenes. Their presence in the list is not full gameplay validation.
  Original `1080`p remains the conservative baseline; at 4K, Performance requests the same input size.

### Input and vibration

- Corrected AZERTY/QWERTY keyboard-layout handling and the transfer of custom bindings to the runtime.
- Exposed complete keyboard-button and directional mappings, saved immediately in the launcher
  and applied on the next game launch.
- List detected SDL controllers and keyboard mode instead of decorative device profiles.
- Added an 8% resting-stick dead zone with continuous rescaling to reduce small unintended
  camera motion while preserving full stick travel.
- Preserved DS4/DualSense/Xbox-style SDL controls and touchpad-click emulation paths.
- Verified the native vibration export through an SDL virtual-controller test: independent
  motors, intensity scaling, zero/stop behavior, invalid arguments and driver-failure handling.
- Added bounded vibration-failure logging and summary counters. Standard rumble remains
  dependent on the real device, connection, driver and the game's vibration events.

### Diagnostics and performance capture

- Added an optional native gameplay probe with local CSV timelines and JSON summaries,
  including frame-time, shader and CPU-side rendering/queue diagnostics.
- Added **Performance capture tools** in Advanced, off by default. It only reveals Capture
  next session and Open captures; recording must be requested separately.
- Kept capture independent of the on-screen overlay and supported report finalization during
  normal custom-menu shutdown. Forced termination can still leave a partial report.
- Replaced the console display with a read-only native Rich Edit control supporting text
  selection, `Ctrl+A`, `Ctrl+C` and independent horizontal/vertical scrolling.
- Preserve the reader's selection/scroll position while output arrives instead of forcing
  every reader back to the newest line.
- Corrected premature console wrapping, duplicate presentation and badge/button layout.
- Export English diagnostic reports and keep personal captures, settings and logs out of player packages.

### Updates, packaging and source builds

- Added native GitHub release discovery for the Hoverbike51 fork, with localized download,
  progress, release-page and postponement dialogs.
- Verify package size, SHA-256 digest, Windows archive paths, executable versions and staged
  startup before installation. A tag or GitHub source ZIP alone is not an installable update.
- Added a static native update helper, controlled launcher shutdown/restart, per-file backups
  and transactional rollback of attempted replacements. Preserve player data and unknown files.
- Automatic installation targets standalone player folders, not development checkouts.
- Renamed the public applications to **Star Ocean 5.exe**, **Star Ocean 5 Launcher.exe**
  and **PkgExtractor.exe**, with **SO5-Updater.exe** as the internal installer.
- Moved internal executables and DLLs to `bin`. A small statically linked root launcher
  forwards startup to the real launcher without a visible shell.
- Adapted application lookup, shortcuts, update validation/handoff and smoke tests to the bin layout.
- `build-windows.cmd` now builds a clean player folder by default under
  `dist/ps4rt-star-ocean-5-windows-x64-v<VERSION>-latest/`, without creating a ZIP.
- Keep `out` as developer intermediates; refuse to overwrite a previously played player
  folder containing data under its `out` directory.
- Retain relocated-CMake-cache recovery and path-independent build-script discovery.
- Keep the required clang/MinGW-w64 System V guest boundary, GNU assembly and winpthreads.
  MSVC is not a supported replacement compiler for that boundary.

### Source cleanup and documentation

- Removed obsolete Linux launch/control scripts, container packaging, Linux player guides
  and the superseded extractor wrapper/binaries.
- Removed inactive non-Windows branches from the standalone runtime and local shims,
  and specialized the adapted renderer platform/thread/file/page helpers for Windows.
- Removed the unused adaptive pthread-mutex helper while preserving the Windows SpinLock path.
- Corrected Linux/script-era descriptions without removing required PS4 ABI contracts,
  vendored dependency sources, copyright or license notices.
- Removed the Linux-only protected-page writeback fixture from the Windows target: it ran
  no assertions on Windows. Portable writeback checks remain; native Windows fault coverage
  still needs a separate equivalent.
- Added public English launcher and in-game-menu guides with the supplied screenshots and
  portable relative image links. Updated public documentation references and packaging
  to avoid restoring documents kept exclusively for development.

### Validation and remaining limits

- Earlier test builds passed 34 native CTest cases; the Python developer suite ran 42
  cases with 3 skipped. Those results predate the latest bin-layout/source-cleanup changes.
- The later cleanup received C/C++ syntax checks for 34 source files, plus targeted
  rechecks. These checks do not replace a complete rebuild, package smoke test or gameplay test.
- Windows 10 Acer VX-15 testing with a GTX 1050 and seventh-generation Core i5 reported
  roughly 50–60 FPS in tested `1080`p scenes without reconstruction. `FSR 3.1` reduced performance
  on that system. Delayed textures and a black-scene incident occurred with async enabled;
  their exact cause was not established by that report.
- User tests on the higher-end AMD system do not establish full compatibility on every
  `NVIDIA`, Intel, laptop, driver version, region or game update.
- A complete playthrough and final validation of the newly built distributable remain outstanding.
- Native ultrawide camera/HUD changes, general texture/mesh mods, cheats, free camera,
  UI replacement, leader-switching mods and Android/iOS/macOS ports are not shipped features.

## 0.3.6 — Internal experimental development

This was a private development stage later superseded by 0.4.0, not a separately verified
public release in this repository.

- Added runtime-connected video checks, graphics-adapter selection and performance/overlay tools.
- Investigated severe frame-time spikes, shader compilation, CPU rendering overhead and
  transition/resource correctness through repeated real gameplay captures.
- Explored cache reuse and precompilation/warm-up strategies; reverted unsafe startup
  warm-up behavior after a driver-side crash prevented game launch.
- Began correcting input-profile overrides, camera drift symptoms and visual regressions
  found during extended testing.
- Promoted the ongoing experimental work to 0.4.0 when the Windows-specialization phase began.

## 0.3.5 — Tagged Windows experimental baseline

The local repository contains the `v0.3.5` tag. It does not imply that a matching installable
Windows Release asset was published, or that the entire game was validated.

- Established the native Windows x64 branch with the Cockpit launcher and native preparation.
- Included game-folder/PKG selection, remembered paths, video/input preferences, saves and diagnostics.
- Used the older external PKG extractor integration, subsequently replaced in 0.4.0.
- Corrected Logs badge overlap and showed the bare Title ID only after validation.
- Kept CUSA03219 green, accepted the recognized alternative PS4 editions with an orange
  untested warning, and refused unrelated/PS3 titles.
- Prepared English Windows documentation and documented the experimental testing status.
- Severe gameplay stutter remained a reason for the subsequent runtime/performance work.

## 0.3.0–0.3.4 — Early Windows development milestones

These entries summarize the development sequence rather than inventing individual release
dates or claiming a separately published package for every patch number.

- Introduced the native Windows graphical Cockpit concept, supplied artwork and six-tab launcher.
- Iterated on scaling, text size, translations, window chrome, dropdowns and genuine editable input controls.
- Replaced the player's Python-based preparation requirement with native C++ preparation.
- Addressed executable/DLL placement, save detection, localized interface selection and runtime integration.
- Added PKG import UI, larger save previews, extraction-destination selection and diagnostic usability fixes.
- Refined the minimal Home page with the game logo, Play button and status dock.

## Upstream history

The inherited `v1.0` and `v1.1` tags belong to the original project's history and are not
Windows-native update numbers. Original PS4RT, the adapted shadPS4 renderer and third-party
components retain their own authorship and licenses. See [Upstream credits](docs/UPSTREAM_CREDITS.md).
