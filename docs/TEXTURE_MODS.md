# Texture mods

Use **Mods**, immediately after **Tweaks** in the launcher. Choose **Open Mods folder** to create and open the correct location. For example:

```text
Mods/
  My French HUD/
    Textures/
      NowLoading.aif.png
```

A multilingual pack can keep its own tree without duplicating textures:

```text
Mods/
  HUD HD/
    _Shared/Textures/
    English/Textures/
    French/Textures/
```

Enable **HUD HD** once. The launcher and the game use the selected **game language**, not the launcher interface language. Within a pack, that language overrides `_Shared`; both override the legacy top-level `Textures` folder. Missing files use shared textures or the game's original, never a different language. The other existing game-language folders are `Japanese`, `Spanish`, `German` and `Italian` when available. Empty or unsupported language folders are left alone. **Game language** lists all 12 interface languages for visibility, but only enables languages with a supported runtime route and the installed base text archive. A HUD folder alone cannot enable a translation.

Use the original AIF texture's filename followed by .png. Compatible PNGs are non-interlaced RGBA (8-bit) and no larger than 4096 pixels per side. Keep the original aspect ratio and atlas layout; use the original pixel dimensions unless a higher-resolution redraw shows a visible in-game benefit. The manager does not change the original sprite size or edit presets.

Click **Refresh**, then enable the pack. New packs are disabled by default. The in-game **Mods** tab (open the cockpit with **Insert**) shares the same selection. Texture changes apply on the next launch, not while playing. Where two enabled packs provide the same texture, the first folder name alphabetically wins. The manager shows eligible, skipped and conflicting textures; the runtime log shows actual GPU binding.

This supports catalogued CUSA03219 HUD colour textures only. Unknown or invalid files use the original game texture. It does not import ZIPs, DLLs, scripts, fonts, text tables, CPKs or meshes. Independent game-language packs are installed separately; see below. Save data and game archives are untouched. Disable a pack and restart to return to stock assets.


## Independent Japanese language pack

For CUSA03219, place the separately distributed `SO5-Language-ja.cpk` in the game data folder next to `FAI_main_ps4_LgENG_14.cpk`. Refresh the detected game languages (or reopen the launcher), select Japanese in **Game language**, then launch. Do not rename or replace the original archives. The pack provides Japanese text, fonts and textures; files not included in the pack still load from the English base. It is not enabled in the **Mods** tab and is not part of the executable or repository. English and French never use this pack. To remove it, select another language and move the independent CPK out of the game data folder.

Menu prompts follow the menu controller profile. The Japanese Type A diagram shows Circle to confirm and Cross to cancel; Type B remains available for players who prefer it.
