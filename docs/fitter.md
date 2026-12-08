# Fitter: fit an attachment on any CAC gun

The Fitter is a mode of hmw-workbench. It shows one gun from the mwx Create-a-Class list with
the attachments that gun has, lets you move each one, and writes one json per gun
(`F:\hmw-workspace\fit\<ref>.json`, format in [fit-format.md](fit-format.md)). It never writes
game files: a later zone build applies the json.

1. Start `build\bin\Release\hmw-workbench.exe -fitter` (or **View → Fitter**). The gun list is
   grouped by class; rows marked `(cannot open)` show the reason in the tooltip. Opening a gun
   creates its json from the current in-game values.
2. Tick an attachment to mount it, click its name to select it - the gizmo goes to its tag.
3. Move it with the gizmo in the viewport, or type **position (mm)** / **rotation (deg)**; the
   `step` fields set the drag step. `View model` / `World model` switches first/third person,
   `First person` + `ADS` gives the in-hand view, `Frame` reframes.
4. `Reset` = back to the in-game value, `ok` / `adjusted` / `disabled` set the state (disabled =
   do not offer this attachment for this gun), the note is free text, `Copy` takes the fit from
   another gun's json, `Undo` steps back.
5. Autosave writes 1 s after the last change (`Save now` forces) and refreshes
   `fit\INDEX.md`; `Export (zone build)` copies what a zone build has to write (same as
   `-fit-export <ref>`). `Hide placeholders` and `Reticles` keep the preview readable (the
   workbench draws both opaque).

![Fitter](../review/FIT/fitter-ui.png)

CLI without the window: `-fit-list [file]`, `-fit-show <ref>`, `-fit-export <ref|all> [file]`,
`-fit-move <ref> <attachment> <view|world> <dx> <dy> <dz>` (mm), `-fit-disable|-fit-enable <ref>
<attachment>`, `-fit-prefill [ref|all]`, `-fit-apply <ref>` (with `-screenshot`, previews the
fits).
