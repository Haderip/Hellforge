"""Generate config/character_data.json from local PD2 Season 14 excel tables (read-only)."""

from __future__ import annotations

import csv
import json
import re
import struct
from pathlib import Path
from typing import Any

EXCEL_DIR = Path(r"D:\Games\Diablo II\ProjectD2\PD2 antigravity\data\global\excel")
LNG_DIR = EXCEL_DIR.parent.parent / "local" / "lng" / "eng"
OUTPUT_PATH = Path(__file__).resolve().parent.parent / "config" / "character_data.json"

CLASSES: list[tuple[int, str, str, list[str]]] = [
    (0, "ama", "Amazon", ["Bow & Crossbow", "Passive & Magic", "Javelin & Spear"]),
    (1, "sor", "Sorceress", ["Fire Spells", "Lightning Spells", "Cold Spells"]),
    (2, "nec", "Necromancer", ["Curses", "Poison & Bone", "Summoning"]),
    (3, "pal", "Paladin", ["Combat Skills", "Offensive Auras", "Defensive Auras"]),
    (4, "bar", "Barbarian", ["Combat Skills", "Combat Masteries", "Warcries"]),
    (5, "dru", "Druid", ["Summoning", "Shape Shifting", "Elemental"]),
    (6, "ass", "Assassin", ["Traps", "Shadow Disciplines", "Martial Arts"]),
]


def strip_d2_color(s: str) -> str:
    return re.sub(r"\xffc.", "", s)


def parse_tbl_file(path: Path) -> dict[str, str]:
    out: dict[str, str] = {}
    if not path.exists():
        return out
    data = path.read_bytes()
    if len(data) < 21:
        return out
    num_elements = struct.unpack_from("<H", data, 2)[0]
    hash_size = struct.unpack_from("<I", data, 4)[0]
    indices_off = 21
    hash_off = indices_off + num_elements * 2
    for i in range(hash_size):
        eo = hash_off + i * 17
        if eo + 17 > len(data):
            break
        if not data[eo]:
            continue
        key_off, val_off = struct.unpack_from("<II", data, eo + 7)
        if key_off >= len(data) or val_off >= len(data):
            continue
        kend = data.find(b"\x00", key_off)
        vend = data.find(b"\x00", val_off)
        if kend < 0 or vend < 0:
            continue
        k = data[key_off:kend].decode("latin-1", "replace")
        v = strip_d2_color(data[val_off:vend].decode("utf-8", "replace")).strip()
        if k and v:
            out[k] = v
    return out


def load_tbls() -> dict[str, str]:
    merged: dict[str, str] = {}
    for fname in ("string.tbl", "expansionstring.tbl", "patchstring.tbl"):
        merged.update(parse_tbl_file(LNG_DIR / fname))
    return merged


def parse_int_safe(val: str | None, default: int = 0) -> int:
    if val is None:
        return default
    s = val.strip()
    if not s:
        return default
    try:
        return int(s)
    except ValueError:
        return default


def load_skilldesc() -> dict[str, dict[str, str]]:
    out: dict[str, dict[str, str]] = {}
    with (EXCEL_DIR / "skilldesc.txt").open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            key = (row.get("skilldesc") or "").strip()
            if key:
                out[key] = row
    return out


def load_experience_table() -> list[int]:
    # Rows with Level == '0'..'98' store the minimum total XP to reach level (Level + 1).
    by_lvl: dict[int, int] = {}
    with (EXCEL_DIR / "experience.txt").open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            lvl_str = (row.get("Level") or "").strip()
            if not lvl_str.isdigit():
                continue
            lvl = int(lvl_str)
            if 0 <= lvl <= 98:
                by_lvl[lvl + 1] = parse_int_safe(row.get("Amazon"), 0)
    return [by_lvl.get(lvl, 0) for lvl in range(1, 100)]


def main() -> None:
    if not EXCEL_DIR.exists():
        raise FileNotFoundError(f"Excel dir not found: {EXCEL_DIR}")

    tbl = load_tbls()
    skilldesc = load_skilldesc()

    skills_by_code: dict[str, list[dict[str, Any]]] = {code: [] for _, code, _, _ in CLASSES}
    with (EXCEL_DIR / "skills.txt").open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            cc = (row.get("charclass") or "").strip()
            if cc not in skills_by_code:
                continue
            sd_key = (row.get("skilldesc") or "").strip()
            sd = skilldesc.get(sd_key)
            if not sd:
                continue
            page = parse_int_safe(sd.get("SkillPage"), 0)
            srow = parse_int_safe(sd.get("SkillRow"), 0)
            scol = parse_int_safe(sd.get("SkillColumn"), 0)
            if not (1 <= page <= 3 and 1 <= srow <= 6 and 1 <= scol <= 3):
                continue
            skill_id = parse_int_safe(row.get("Id"), -1)
            if skill_id < 0:
                continue
            raw_name = (row.get("skill") or "").strip()
            str_key = (sd.get("str name") or "").strip()
            display_name = tbl.get(str_key, "").strip() if str_key else ""
            if not display_name or len(display_name) > 48 or "\n" in display_name:
                display_name = raw_name
            skills_by_code[cc].append({
                "id": skill_id,
                "name": display_name,
                "page": page,
                "row": srow,
                "col": scol,
            })

    classes_out: list[dict[str, Any]] = []
    for cid, code, cname, tabs in CLASSES:
        skills = sorted(skills_by_code[code], key=lambda s: (s["page"], s["row"], s["col"], s["id"]))
        classes_out.append({
            "id": cid,
            "code": code,
            "name": cname,
            "tab_names": tabs,
            "skills": skills,
        })

    exp_table = load_experience_table()
    if len(exp_table) != 99:
        raise RuntimeError(f"Expected 99 experience entries, got {len(exp_table)}")

    payload = {
        "schema_version": 1,
        "pd2_season": "Season 14",
        "classes": classes_out,
        "experience_table": exp_table,
    }

    OUTPUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    with OUTPUT_PATH.open("w", encoding="utf-8", newline="\n") as f:
        json.dump(payload, f, indent=2)
        f.write("\n")

    print(f"Wrote {OUTPUT_PATH}")
    for c in classes_out:
        print(f"  {c['name']}: {len(c['skills'])} skills")
    print(f"  experience_table: {len(exp_table)} levels (lvl1={exp_table[0]}, lvl2={exp_table[1]}, lvl99={exp_table[-1]})")


if __name__ == "__main__":
    main()
