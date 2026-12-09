# Native UI validation — 1.1.4

These checks exercise the launcher and the real ImGui Technical layout without
preparing game files, downloading updates, extracting a PKG or running the game.
The benchmark data and guide illustrations are synthetic UI fixtures.

## Complete Essentiel dialogs — 1.1.4

The launcher operation check now covers **23 states × 12 languages × two window
sizes = 552 cases**. All cases passed input/geometry checks and all deterministic
states matched full/partial repaint pixels. Coverage includes closing with or
without a running game, forced stop, busy notices, cache confirmation, compatibility
and HUD errors, manual update checking and results, and long translated actions.
Existing update/PKG states and selector background blocking remain covered.

Additional checks verify that a manual request reuses a background check, Cancel
suppresses late results, normal completion closes the checking panel, and completion
does not dismiss an unrelated dialog. Fixtures do not start a network worker.

| Local measured path | Maximum per-case 95th percentile |
| --- | --- |
| Progress refresh (update, extraction and update checking) | 1.89 ms |
| Action hover repaint | 1.36 ms |
| Entire modal repaint, including static notices | 7.22 ms |

These are local CPU draw measurements, not a sub-3-ms guarantee for complete window
paints or all hardware. The 1.1.3 measurements below are retained as historical data.

The **bootstrap-essential-popup** check also passed: it renders the standalone
startup error to `bootstrap-popup.bmp` and verifies keyboard dismissal. The root
launcher retains Windows-only imports and the existing child handoff. Its actual
system error text comes from Windows, independently of launcher language settings.

## Retained 1.1.3 coverage

## Run the isolated checks

From a configured Windows/MSYS2 CLANG64 checkout:

```powershell
cmake --build out/gpu --target ps4rt-launcher so5-bootstrap technical-overlay-test
ctest --test-dir out/gpu -R '^(technical-overlay|launcher-operation-ui|bootstrap-essential-popup)$' --output-on-failure
```

The normal `build.sh --test` target list includes the Technical executable before
CTest runs. The launcher executable is already built by the normal build workflow.
Reports and screenshots are written beneath the configured build directory, not
the source tree's game/user folders.

| Check | Coverage | Output |
| --- | --- | --- |
| `technical-overlay` | 12 languages × five ratios × six anchors × three scales; unavailable/changing counters, provider names and long hardware names | `technical-ui-reports/technical.json`, illustrative BMPs |
| `launcher-operation-ui` | 12 languages × two sizes × 23 operation states; background tab blocking, disabled choices, modal geometry, cancel availability and partial/full pixel comparison | `operation-ui-reports/operations.json`, native PNGs |
| `bootstrap-essential-popup` | Standalone startup popup paint and Escape dismissal | `bootstrap-popup.bmp` |
| `--ui-benchmark` | Eight existing pages × 12 languages × two sizes, full and clipped hover repaint | Caller-selected JSON report and screenshots |

To exercise existing pages directly, pass an output filename and the source/assets root:

```powershell
& '.\out\gpu\Star Ocean 5 Launcher.exe' --ui-benchmark '.\out\gpu\pages.json' (Get-Location).Path
```

## Interpretation and measured limits

Local checks passed **7,560** changing-reading geometry comparisons. The operation
fixtures passed all **192** cases, including full/partial pixel equivalence for the
deterministic states. The existing-page benchmark also passed **192** pixel comparisons.
Indeterminate animations use real time and are excluded from deterministic pixel equality.

The final registered operation test measured a maximum per-case 95th percentile of
approximately **0.80 ms** for progress refresh and **0.27 ms** for actionable-button
hover. The Technical CPU draw path measured approximately **0.008 ms** at the 95th
percentile, excluding screenshot encoding and initial font setup.

> [!IMPORTANT]
> **3 ms is a repeated-draw target, not a universal latency guarantee.** The broader
> existing-page run included a **3.59 ms** hover 95th percentile on the Simplified
> Chinese Cheats page at 1720 × 1040 (median 0.79 ms). Full initial page paints reached
> roughly 11.2 ms in that run. Window presentation, GPU work, font texture uploads,
> image decoding, scheduling delays and package work are not certified by these CPU
> figures. Performance timings are reported rather than used as hardware-dependent
> pass/fail assertions in CTest.

The native overlay integration was also checked with the renderer's compile options
using syntax-only compilation. This UI validation does not build a complete player
package or replace an installed gameplay test. See the [rendering verification](RELEASE.md#in-game-verification-for-the-corrective-changes) for the separate floor-projection fix.

## Runtime corrective checks — 1.1.4

The corrective runtime work adds deterministic scene-task/map/party cancellation,
automatic restoration settling and bounded follower retry cases to `exploration-leader`.
The new `audio-recovery` check runs the real output path against SDL audio queues with
a virtual clock and no physical device. It covers normal cadence, short stalls, 30-second
and one-hour interruptions, grouped ports, null output, x1/x2 speed, downmix and timer-only
output. The standard `build.sh --test` list builds this new executable before CTest.

On 2026-11-30, **10 targeted checks passed**: exploration leader, scene camera history,
menu input, pad input, Crowbar pause/state/unlock, fast-forward and its conflicts, and
audio recovery. Both modified production translation units also compiled with their
normal CMake target flags. This was not a full player-package build or a full test-suite run.

```powershell
cmake --build out/gpu --target exploration-leader-test scene-camera-history-test menu-input-test pad-input-test crowbar-pause-test crowbar-state-test crowbar-unlock-test fast-forward-test audio-recovery-test
ctest --test-dir out/gpu -R '^(exploration-leader|scene-camera-history|menu-input|pad-input|crowbar-pause|crowbar-state|crowbar-unlock|fast-forward|fast-forward-conflicts|audio-recovery)$' --output-on-failure
```

The leader fixture also retained **zero additional native roster queries or transfers**
across 1,000 steady updates/returns. These synthetic results do not certify scene scripts,
savepoints, Private Actions or hardware sleep recovery. Follow the
[in-game checklist](RELEASE.md#in-game-verification-for-the-corrective-changes) before
treating the related reports as resolved.
