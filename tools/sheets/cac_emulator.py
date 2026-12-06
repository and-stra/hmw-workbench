"""W4 CAC emulator (read-only): the same tables the LUI reads, rendered as one HTML page.

    python tools\\sheets\\cac_emulator.py [--out <file>] [--images <dir>]

Per weapon: the statstable row, the attachments it offers (statstable columns 13.. filtered to
attachkits), the camos of the camo table, the localized name / description / attachment names and
the icon material - with the localized text or the RAW KEY, which is how the "MP_VLOBBY_ROOM_PATH.FF"
kind of bug shows up. Images are picked up from the workbench sheets when they exist.

Data (all read-only, this machine):
  statstable/attachkits  F:\\refs\\dumps\\game-newpc\\assets\\mp
  camotable              F:\\refs\\binaries\\h1_dump\\h1_dump\\mp
  localize               F:\\refs\\binaries\\h1_dump\\h1_dump\\localize.json (+ our data\\zonetool sources)
  icons/models           GAME\\zonetool\\<zone>\\weapons\\*.json + GAME\\zone_source\\*.csv
"""
import argparse
import csv
import glob
import html
import json
import os
import re

GAME = r"F:\games\Call of Duty Modern Warfare Remastered"
REFS = r"F:\refs"
SHEETS = r"F:\hmw-workspace\reports\sheets"
STOCK_TABLES = os.path.join(REFS, "dumps", "game-newpc", "assets", "mp")
H1_TABLES = os.path.join(REFS, "binaries", "h1_dump", "h1_dump", "mp")
KEY_RE = re.compile(r"^[A-Z][A-Z0-9_.]{3,}$")


def read_csv(path):
    with open(path, "r", encoding="utf-8", errors="replace", newline="") as f:
        return list(csv.reader(f))


def load_localize():
    keys = {}
    stock = os.path.join(REFS, "binaries", "h1_dump", "h1_dump", "localize.json")
    if os.path.exists(stock):
        keys.update(json.load(open(stock, encoding="utf-8", errors="replace")))
    for path in glob.glob(os.path.join(REFS, "**", "localizedstrings", "*.json"), recursive=True):
        try:
            keys.update(json.load(open(path, encoding="utf-8", errors="replace")))
        except Exception:
            pass
    return keys


def load_asset_index():
    index = {}
    for path in glob.glob(os.path.join(GAME, "zone_source", "*.csv")) + \
            glob.glob(os.path.join(GAME, "asset_listing", "h1", "*.zone")):
        for row in read_csv(path):
            name = (row[1] or (row[2] if len(row) > 2 else "")).strip().lower()
            if not name:
                continue
            if name.startswith("~") and "~" in name[1:]:
                name = name.rsplit("~", 1)[0]
            index.setdefault((row[0].strip().lower(), name), os.path.basename(path))
    return index


def load_defs():
    defs = {}
    for path in glob.glob(os.path.join(GAME, "zonetool", "*", "weapons", "*.json")):
        try:
            doc = json.load(open(path, encoding="utf-8", errors="replace"))
        except Exception:
            continue
        if isinstance(doc, dict):
            defs.setdefault(os.path.splitext(os.path.basename(path))[0].lower(), doc)
    return defs


def localize(key, loc):
    if not key:
        return "", ""
    if key in loc:
        return loc[key], ""
    if KEY_RE.match(key):
        return key, "raw key"
    return key, ""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=os.path.join(SHEETS, "cac.html"))
    parser.add_argument("--images", default=SHEETS)
    parser.add_argument("--limit", type=int, default=0)
    args = parser.parse_args()

    loc = load_localize()
    index = load_asset_index()
    defs = load_defs()

    stat = read_csv(os.path.join(STOCK_TABLES, "statstable.csv"))
    kits = read_csv(os.path.join(STOCK_TABLES, "attachkits.csv"))
    camos = read_csv(os.path.join(H1_TABLES, "camotable.csv"))

    kit_name = {}
    kit_refs = set()
    for row in kits[1:]:
        if len(row) > 10 and row[1]:
            kit_name[row[1]] = row[8]
            for cell in row[2:6]:
                if cell.strip():
                    kit_refs.add(cell.strip())

    camo_rows = []
    for row in camos:
        if len(row) > 8 and row[1] and row[1] != "none":
            text, flag = localize(row[2], loc)
            camo_rows.append({"ref": row[1], "text": text, "flag": flag, "material": row[8]})

    weapons = []
    for row in stat[1:]:
        if len(row) < 13:
            continue
        cls, name_key, ref = row[2], row[3], row[4]
        if not ref or not cls.startswith("weapon_"):
            continue
        text, flag = localize(name_key, loc)
        offered = [c.strip() for c in row[12:40] if c.strip() in kit_refs]
        def_name = ref + "_mp"
        doc = defs.get(def_name)
        icon = (doc or {}).get("hudIcon") or ""
        icon_ok = bool(icon) and ("material", icon.lower()) in index
        weapons.append({
            "class": cls, "ref": ref, "def": def_name, "name": text, "flag": flag,
            "attachments": offered, "icon": icon, "icon_ok": icon_ok,
            "has_def": doc is not None,
            "in_zone": ("weapon", def_name.lower()) in index,
        })
        if args.limit and len(weapons) >= args.limit:
            break

    image_for = lambda ref: os.path.join(args.images, "icons", ref + "_mp", ref + "_mp_icon_cac.png")
    img_rel = lambda path: os.path.relpath(path, args.images).replace("\\", "/") if os.path.exists(path) else ""

    classes = {}
    for weapon in weapons:
        classes.setdefault(weapon["class"], []).append(weapon)

    out = ["<html><head><meta charset='utf-8'><title>MWX CAC emulator (W4)</title>",
           "<style>body{background:#181a1e;color:#ddd;font:13px Segoe UI}table{border-collapse:collapse;width:100%}",
           "td,th{border:1px solid #333;padding:3px 6px;vertical-align:top}th{background:#222;text-align:left}",
           ".raw{color:#ff6a3d;font-weight:bold}.bad{color:#ff6a3d}.ok{color:#8fd18f}img{height:40px}</style></head><body>",
           "<h1>MWX CAC emulator (W4)</h1>",
           "<p>Stock statstable + attachkits + camotable, localized with the stock/HMW/our strings. "
           "A <span class='raw'>raw key</span> is what the player sees when nobody registers it.</p>"]

    raw = [w for w in weapons if w["flag"] == "raw key"]
    missing_icons = [w for w in weapons if w["has_def"] and not w["icon_ok"]]
    out.append("<p>%d weapon rows, <span class='bad'>%d raw name keys</span>, "
               "<span class='bad'>%d missing/unknown icon material</span>, %d camo rows.</p>"
               % (len(weapons), len(raw), len(missing_icons), len(camo_rows)))
    if raw:
        out.append("<p class='raw'>raw name keys: " + ", ".join(sorted({w["name"] for w in raw})) + "</p>")
    if missing_icons:
        out.append("<p class='bad'>icons not in a loaded zone: " +
                   ", ".join(sorted({w["icon"] or "(no hudIcon)" for w in missing_icons})) + "</p>")

    for cls in sorted(classes):
        out.append("<h2>%s</h2><table><tr><th>ref</th><th>icon</th><th>name (localized)</th>"
                   "<th>attachments the row offers</th><th>def</th></tr>" % html.escape(cls))
        for w in sorted(classes[cls], key=lambda x: x["ref"]):
            icon_cell = ""
            rel = img_rel(image_for(w["ref"]))
            if rel:
                icon_cell = "<img src='%s'>" % rel
            elif w["icon"]:
                icon_cell = "<span class='%s'>%s</span>" % ("ok" if w["icon_ok"] else "bad",
                                                           html.escape(w["icon"]))
            elif w["has_def"]:
                icon_cell = "<span class='bad'>no hudIcon</span>"
            else:
                icon_cell = "<span class='ok'>HMW zone</span>" if w["in_zone"] else "<span class='bad'>not shipped</span>"
            name_cell = html.escape(w["name"])
            if w["flag"] == "raw key":
                name_cell = "<span class='raw'>%s</span>" % name_cell
            attach_cell = ", ".join(html.escape(a) for a in w["attachments"]) or "<span class='bad'>none</span>"
            def_cell = "" if w["has_def"] else ("HMW zone" if w["in_zone"] else "<span class='bad'>no def</span>")
            out.append("<tr><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>"
                       % (html.escape(w["ref"]), icon_cell, name_cell, attach_cell, def_cell))
        out.append("</table>")

    out.append("<h2>camos (camotable order = CAC tab order in the stock table)</h2><table>"
               "<tr><th>#</th><th>ref</th><th>name</th><th>material</th></tr>")
    for i, c in enumerate(camo_rows, 1):
        name = ("<span class='raw'>%s</span>" % html.escape(c["text"])) if c["flag"] else html.escape(c["text"])
        out.append("<tr><td>%d</td><td>%s</td><td>%s</td><td>%s</td></tr>"
                   % (i, html.escape(c["ref"]), name, html.escape(c["material"])))
    out.append("</table>")

    # our defs that the stock table does not list: the F3 class (display name key, icon, model)
    known = {w["def"].lower() for w in weapons}
    ours = [d for name, d in sorted(defs.items()) if name not in known]
    if ours:
        out.append("<h2>our weapon defs not in the stock statstable</h2><table>"
                   "<tr><th>def</th><th>display name</th><th>hud icon</th><th>world model</th></tr>")
        for d in ours:
            name = d.get("szDisplayName") or ""
            text, flag = localize(name, loc)
            cell = html.escape(text)
            if flag:
                cell = "<span class='raw'>%s</span>" % cell
            icon = d.get("hudIcon") or ""
            icon_cell = html.escape(icon)
            if icon and ("material", icon.lower()) not in index:
                icon_cell = "<span class='bad'>%s</span>" % icon_cell
            world = d.get("worldModel")
            world = world[0] if isinstance(world, list) and world else (world or "")
            world_cell = html.escape(str(world))
            if world and ("xmodel", str(world).lower()) not in index and not d.get("hasTransientModels"):
                world_cell = "<span class='bad'>%s</span>" % world_cell
            out.append("<tr><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>"
                       % (html.escape(d.get("szInternalName") or ""), cell, icon_cell, world_cell))
        out.append("</table>")

    out.append("</body></html>")

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("cac: %d weapons, %d raw keys, %d icon problems, %d camos -> %s"
          % (len(weapons), len(raw), len(missing_icons), len(camo_rows), args.out))


if __name__ == "__main__":
    main()
