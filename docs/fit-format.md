# Fit format: how an attachment sits on a gun, and the per-gun json

This document answers "how does H1 place an attachment?" (checked on the assets, the game
scripts and the engine structs) and defines `F:\hmw-workspace\fit\<weapon>.json`, the
intermediate format the Fitter mode in hmw-workbench writes. A later task builds weapon zones
from it; nothing here writes game files.

## 1. How H1 places an attachment

**An attachment is placed by a bone name, not by an offset.** The attachment's *view* model
(`attachments/*.json` → `viewModels[0]`, world: `worldModels[0]`) has a root bone whose name is
the weapon tag it mounts on, and the engine puts the attachment model's origin on that tag of the
weapon model:

```
mount (model space) = inverse(attachment root bind) * pose(weapon tag)
```

Evidence:

- `WeaponAttachment` (`F:\hmw-client\src\client\game\database.hpp`, lines 4334-4364) has
  `worldModels`, `viewModels`, `reticleViewModels`, `hideTags`/`showTags` (`stringArray1/2`),
  `waFieldOffsets/waFields` - **no position or rotation field**. `waFields` only carries anim
  name replacements (`szXAnims ADS_UP "_ads _reflex_ads"`).
- HMW/iw5 scripts mount by `(model, tag)`: `self attach(getattachmodelname(i),
  getattachtagname(i))` (`_weapons.gsc`), and `getattachtagname` returns the attachment's mount
  tag. The H1 alias resolver maps `tag_weapon_right`/`tag_knife_attach` to `tag_weapon` by bone
  name, i.e. names are the whole mechanism.
- Checked root bones in the dumps: `attach_h1_optic_reflex_vm` → `tag_reflex`,
  `attach_h1_scope_acog_vm` → `tag_acog`, `attach_h1_scope_thermal_vm_mp` →
  `tag_thermal_scope`, `attach_h1_silencer_556_vm` → `tag_silencer`,
  `attach_h2_*_vm` → `tag_acog`/`tag_reflex`/`tag_holo`/`tag_silencer1`/… The reticle models
  (`reticle_h1_optic_reflex`, …) root at the attachment's `tag_reticle_attach`, so moving the
  weapon tag moves the optic *and* its reticle.
- **Two models, two fits:** first person renders the weapon's `gunModel` and mounts the
  attachment's view model on *that* model's tag; third person renders `worldModel` and mounts the
  attachment's world model on the world model's tag. Both models need the value.
- **Composite def models:** some def models are stubs whose `.xmb` holds only part names (e.g.
  `attach_rpd_vm` -> `wpn_h2_rpd_vm`). The workbench poses the first part and the fitter reads/
  writes its tags, so `viewModel`/`worldModel` in the json and the tag blocks name the part file
  (`ResolveFitModelName`), which is the file a zone build edits.
- **Which attachments a gun has** is per gun, from the weapon def `attachments[]`
  (`weapons/<def>.json`), e.g. `h2_m4_mp` = gl, glpre, reflex, silencerar, acog, fmj, holo,
  thermal, xmag, foregrip, heartbeat; `h1_xmlar_mp` = acogmwr, holosightmwr, reflexmwr,
  reflexvarmwr, thermalmwr, glmwr, masterkeymwr, heartbeatmwr, glpremwr, longbarrelmwr,
  masterkeypremwr, silencermwr, xmagmwr. The game composes the variant name
  `<def>_mp_<attachment>` from that list. The CAC additionally filters the list with the
  statstable row + `mp/attachkits.csv` (kit → up to 4 attachment refs + weapon classes), which is
  why the Fitter lists the def's attachments plus the class kits (an attachment with no model is
  marked "(no model)": nothing to fit, it can only be disabled).
  The AW crossbow (`iw5_exocrossbow_mp`) has no statstable row; its kits are added in
  `data/mwx/ui_scripts/aw_weapons/__init__.lua` (`acogh2`, `reflex`), so its list is
  `acog`, `reflex` (crossbow-type specials are exempt from the class kits).

### What can and cannot be expressed

- **One attachment, own tag** (normal case): move or add the tag in the gun's view and world
  model. Fully expressible; this is what the json stores.
- **Several attachments share a tag, only one mountable at a time** (all optics on `tag_reflex`,
  `tag_acog`, `tag_scope`; all silencer variants on `tag_silencer`): one tag value is enough. The
  json still keeps one value per gun × attachment; the exporter merges equal values and reports
  a conflict if two differ.
- **Several attachments share a tag and can be mounted together with different values**: a
  single tag cannot hold two transforms. HMW's own answer is a *per-gun attachment variant*
  (`reflexmwr`, `reflexmwrm4`, `reflexmwrg36c` … are separate attachment assets with per-gun
  names, all pointing at the same model today). The json expresses it as `tag` != `mountTag`
  plus `variant`: the build copies the attachment asset, renames the root bone of its view/world
  model to the gun-unique tag (e.g. `tag_reflex_2`), adds that tag to the gun model with the
  fitted transform, and points the gun def's `attachments[]` entry at the variant. No engine
  change is needed - variants are how HMW already ships optics.

### What a zone build has to write (what `-fit-export` prints)

For every gun with `state != "ok"`:

1. **view model** (`viewModel`) and **world model** (`worldModel`): for each tag, add it (new
   bone, parent = the json `parent`) or move it (local position + local rotation, parent
   unchanged). The workbench's tag writer already writes `.xmb` byte-identically otherwise; the
   zone build can use it or x64-zt.
2. **attachment variants** for a `tag` that differs from `mountTag`: one copy of the attachment
   asset per gun, root bone renamed, def `attachments[]` entry renamed.
3. **disabled attachments**: remove the name from the def `attachments[]`, from the statstable
   row cells and from `mp/attachkits.csv` if it is a single-attachment kit.
4. Rebuild the zone (`hmw_weapons`, `hmw_mwr_weapons`, `mwx_*` - the owning zone of the model).
   Nothing is written into the attachment asset for a normal fit.

Precision: tag position is `float32` in the `.xmb` (`XModelTagPos`), the tag rotation is stored
as 4 × `int16` angles (`XModelAngle`) - about 0.005°. The json stores the values the workbench
reads back from the model, so save → reopen is exact at json level and the written tag is the
same value the preview showed.

## 2. The per-gun json

`F:\hmw-workspace\fit\<ref>.json`, one file per CAC weapon ref (`h2_m4`, `h1_xmlar`,
`iw5_exocrossbow`, …). Created on first open, prefilled with the current in-game values. Version
1:

```json
{
  "version": 1,
  "weapon": "h2_m4",
  "weaponDef": "h2_m4_mp",
  "class": "weapon_assault",
  "viewModel": "wpn_h2_m4a1_vm",
  "worldModel": "wpn_h2_m4a1_npc",
  "saved": "2026-12-08T15:12:44",
  "attachments": [
    {
      "name": "reflexmwr",
      "state": "adjusted",              // ok | adjusted | disabled
      "note": "dot sits 0.2 low on the rail",
      "mountTag": "tag_reflex",         // root bone of the attachment model
      "tag": "tag_reflex",              // tag the build writes (differs -> variant needed)
      "variant": "",                    // set when tag != mountTag
      "view": {
        "model": "wpn_h2_m4a1_vm",
        "tagState": "existing",         // existing | added | missing
        "parent": "tag_weapon",
        "original": { "pos": [4.564, 0.009, 5.253], "rot": [0, 0, 0, 1] },
        "fitted":   { "pos": [4.564, 0.009, 5.453], "rot": [0, 0, 0, 1] }
      },
      "world": {
        "model": "wpn_h2_m4a1_npc",
        "tagState": "existing",
        "parent": "tag_weapon",
        "original": { "pos": [-6.677, 0.053, 1.676], "rot": [0, 0, 0, 1] },
        "fitted":   { "pos": [-6.677, 0.053, 1.676], "rot": [0, 0, 0, 1] }
      }
    }
  ]
}
```

Rules:

- `pos` is the tag's **local** position in inches (game space, X forward, Y left, Z up), `rot`
  the local rotation quaternion `[x, y, z, w]`, exactly what `-info` prints as `tagpos`/`angle`
  and what the tag editor edits.
- `original` = the in-game value read from the dump when the gun was first opened (`null` when
  the model has no such tag). `fitted` = what the build writes. `state` is `ok` while they are
  equal, `adjusted` when they differ or the tag is added, `disabled` when the attachment must not
  be offered for this gun.
- `tagState: "added"` means the model had no such tag and the build has to add it; `"missing"`
  means it is not in the model and no fit exists yet (the Fitter offers "add from <tag>").
- A block (`view`/`world`) is omitted when that model does not exist (e.g. a gun with no world
  model); an attachment entry is omitted until the Fitter has read the gun (first open creates
  all entries).
- Unknown keys are ignored on load; the file is rewritten sorted by the def's attachment order.
- `fit\INDEX.md` is generated from all json files: gun, class, adjusted/disabled counts, last
  edit.

## 3. Proof on two guns

Both runs use the CLI (`-fit-move` writes the json, `-fit-export` prints what a build has to
write). Values are game inches; the Fitter shows mm.

**h1_xmlar (MWR DLC assault rifle, ACOG)** - `acogmwr` moved +5 mm on Z in the view *and* the
world model:

```
hmw-workbench.exe -fit-move h1_xmlar acogmwr view  0 0 5
hmw-workbench.exe -fit-move h1_xmlar acogmwr world 0 0 5
hmw-workbench.exe -fit-export h1_xmlar
# fit export: h1_xmlar (h1_xmlar_mp, weapon_assault)
gun h1_xmlar
model wpn_h1_asl_xmlar_patch_vm_camo
  (8 attachments at the in-game value)
  move tag_acog parent j_gun pos 3.938935 0.019326 5.657801 rot 0.000000 0.000000 0.000000 1.000000  (acogmwr)
model wpn_h1_asl_xmlar_patch_npc_camo
  (8 attachments at the in-game value)
  move tag_acog parent tag_weapon pos -7.361065 0.019326 1.957801 rot 0.000000 0.000000 0.000000 1.000000  (acogmwr)
```

The in-game values were `z 5.461010` (view) and `1.761010` (world); both moved by 0.196850 in
= 5 mm. A zone build writes exactly these two tags (same parent, same rotation) into
`wpn_h1_asl_xmlar_patch_vm_camo.xmb` and `wpn_h1_asl_xmlar_patch_npc_camo.xmb`, rebuilds
`hmw_mwr_weapons` and needs nothing else - the ACOG model stays untouched.

**h2_m4 (HMW assault rifle, red dot)** - `reflex` moved -3 mm on Z:

```
hmw-workbench.exe -fit-move h2_m4 reflex view  0 0 -3
hmw-workbench.exe -fit-move h2_m4 reflex world 0 0 -3
hmw-workbench.exe -fit-export h2_m4
# fit export: h2_m4 (h2_m4_mp, weapon_assault)
gun h2_m4
model wpn_h2_m4a1_vm
  (11 attachments at the in-game value)
  move tag_reflex parent j_gun pos 4.563806 0.009459 5.135112 rot 0.000000 0.000000 0.000000 1.000000  (reflex)
model wpn_h2_m4a1_npc
  (9 attachments at the in-game value)
  move tag_reflex parent tag_weapon pos -6.676740 0.052553 1.557441 rot 0.000000 0.000000 0.000000 1.000000  (reflex)
```

In-game: `z 5.253222` (view) / `1.675551` (world); 3 mm = 0.118110 in less. Note that
`reflexmwr` (the MWR red dot, same `tag_reflex`) is listed as "at the in-game value": the export
only writes what differs, and both optics end up on the same tag, so moving the tag moves both.
If the two needed different heights the exporter would print a `conflict` line plus a `variant`
line for the second one (per-gun attachment variant, section 1).

### Findings and the audit (8 Dec 2026)

`-fit-audit` checks every openable CAC gun: it loads the view and world model, every material
json, every texture (pixel data present) and every mount tag of the gun's own def attachments.
The run is in `reports\FIT\audit.txt`; 84 guns are openable now.

- **Geometry and materials:** 84/84 guns load; **0 guns with a missing material json**, **1 gun
  with missing texture pixels** (`h2_mp5`, 15 of 46 — HMW MW2 textures, not part of this dump).
- **Attachments without a tag (fit work, not a render gap):** 56 guns have at least one def
  attachment whose mount tag the model does not have - 11 pairs in view models, 60 in world
  models. Examples: `h2_aac` has no `tag_acog`, `h1_mp44` no `tag_thermal_scope`/
  `tag_heartbeat`, the MW2 world models mostly have no silencer tag (`silencerar(world)` on every
  HMW assault rifle). These are the cases "Add tag" and the json exist for.
- The MW2 pistol world models (`wpn_h2_*_npc`: desert eagle, colt45, usp, p226, m9) have **no
  `tag_reflex`**, so in third person the red dot has nowhere to mount.
- `h1_aprpst` (MWR Prokolot) is the other way round: its **view** model has no `tag_reflex`
  (its world model does); `h1_augpst` behaves the same.
- **Dumped for the Fitter (8 Dec 2026):** the 4 CAC guns that had no model
  (`h1_mp44`, `h1_m60e4`, `h1_saw`, `h1_remington700`) now open. Their view and world models come
  from the retail per-weapon transient zones (`mp_vm/mp_wm_{mp44,m60e4,saw,remington700}_base_tr`,
  dumped with `x64zt dumpzone`), their materials from `techsets_common_mp` and their textures
  from `common_mp` (`dumpasset material|image ... -dump_streamed_image`). The dump lives in
  `F:\hmw-workspace\work\dump\mwr_stock_models` (an existing workbench asset root, not a repo).
  The same pass added the MWR hands' forearm textures (`arab_opfor_viewarms_*`), which had no
  pixel data and made the left forearm red in every first-person view.
- **Preview limits of the workbench (not the game):** placeholder/sticker surfaces are hidden by
  default (`Hide placeholders`), and reticles draw opaque (the renderer has no additive pass), so
  the Fitter and `-noreticles` leave them out.
