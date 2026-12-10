# Low VRAM and AVX1 test status

## Low VRAM mode (Video)
- Available on all adapters, off by default. Labelled **recommended** only for a detected game adapter with nonzero dedicated VRAM strictly below 8 GiB. Unknown and shared-only memory do not produce a recommendation. Match the Vulkan adapter to DXGI by LUID rather than the monitor, first adapter or shared-memory total.
- Applies on next launch. Keeps resolution of the window, HUD and FSR/DLSS presets unchanged. Caps the native internal scene height at 1080 when it was higher, without overwriting the preferred render height. When the driver exposes a current memory budget, the texture cache starts retiring eligible images sooner. Texture quality and shaders are not replaced.
- Measure usage and frame-time at the same camera, output and provider on a real low-VRAM card before recommending the effect broadly. Earlier cache eviction may increase reloading or stutter; disable the option if that happens. There is no fixed reduction promised.

## Issue #23: AVX1
- For CPUs missing optional guest instruction sets, the loader can now find a matching `boot-linked.bin.isa` beside the prepared game image. An explicit `--isa-rewrite` path takes precedence. Compatible CPUs do not probe or read the automatic sidecar and still execute natively.
- This is a prerequisite, not a complete AVX1 fix. No game-specific table generator or table is shipped by this change. A mismatched table is rejected, and an unsupported F16C site or a skipped mandatory rewrite prevents an incomplete run. Validate the game on an actual affected processor before closing #23.
