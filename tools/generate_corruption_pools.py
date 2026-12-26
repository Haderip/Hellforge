"""Generate config/corruption_pools.json directly from local PD2 Season 14 CubeMain.txt & Properties.txt."""

from __future__ import annotations

import csv
import json
from pathlib import Path
from typing import Any

EXCEL_DIR = Path(r"D:\Games\Diablo II\ProjectD2\PD2 antigravity\data\global\excel")
CUBEMAIN_PATH = EXCEL_DIR / "CubeMain.txt"
PROPERTIES_PATH = EXCEL_DIR / "Properties.txt"
ITEMSTATCOST_PATH = EXCEL_DIR / "ItemStatCost.txt"
ITEMTYPES_PATH = EXCEL_DIR / "ItemTypes.txt"
OUTPUT_PATH = Path(__file__).resolve().parent.parent / "config" / "corruption_pools.json"

# Maps D2/PD2 property code -> (display_stat_name, unit, short_label, transform)
# transform: "normal" | "thorns_lvl" | "rep_dur" | "flag"
PROP_MAP: dict[str, tuple[str, str, str, str]] = {
    "dmg%": ("Enhanced Damage", "%", "Enhanced Damage", "normal"),
    "dmg-min": ("Min Damage", "", "Min Damage", "normal"),
    "dmg-max": ("Max Damage", "", "Max Damage", "normal"),
    "att": ("Attack Rating", "", "Attack Rating", "normal"),
    "att-demon": ("AR vs Demons", "", "AR vs Demons", "normal"),
    "dmg-demon": ("ED vs Demons", "%", "ED vs Demons", "normal"),
    "att-undead": ("AR vs Undead", "", "AR vs Undead", "normal"),
    "dmg-undead": ("ED vs Undead", "%", "ED vs Undead", "normal"),
    "heal-hit": ("Life on Hit", "", "Life on Hit", "normal"),
    "ease": ("Requirements", "%", "Requirements", "normal"),
    "mag%": ("Magic Find", "%", "Magic Find", "normal"),
    "gold%": ("Gold Find", "%", "Gold Find", "normal"),
    "heal-kill": ("Life after Kill", "", "LAEK", "normal"),
    "mana-kill": ("Mana after Kill", "", "MAEK", "normal"),
    "cast1": ("Faster Cast Rate", "%", "FCR", "normal"),
    "cast2": ("Faster Cast Rate", "%", "FCR", "normal"),
    "pierce-fire": ("Enemy Fire Res", "%", "-Enemy Fire Res", "normal"),
    "pierce-ltng": ("Enemy Light Res", "%", "-Enemy Light Res", "normal"),
    "pierce-cold": ("Enemy Cold Res", "%", "-Enemy Cold Res", "normal"),
    "pierce-pois": ("Enemy Poison Res", "%", "-Enemy Poison Res", "normal"),
    "extra-fire": ("Fire Skill Damage", "%", "Fire Skill Dmg", "normal"),
    "extra-ltng": ("Light Skill Damage", "%", "Light Skill Dmg", "normal"),
    "extra-cold": ("Cold Skill Damage", "%", "Cold Skill Dmg", "normal"),
    "extra-pois": ("Poison Skill Damage", "%", "Poison Skill Dmg", "normal"),
    "lifesteal": ("Life Stolen per Hit", "%", "Life Leech", "normal"),
    "manasteal": ("Mana Stolen per Hit", "%", "Mana Leech", "normal"),
    "dmg-ac": ("Monster Defense per Hit", "", "Monster Def/Hit", "normal"),
    "reduce-ac": ("Target Defense", "%", "-Target Defense", "normal"),
    "deadly": ("Deadly Strike", "%", "Deadly Strike", "normal"),
    "swing1": ("Increased Attack Speed", "%", "IAS", "normal"),
    "crush": ("Crushing Blow", "%", "Crushing Blow", "normal"),
    "ignore-ac": ("Ignore Target's Defense", "", "Ignore Target Def", "flag"),
    "allskills": ("All Skills", "", "+1 All Skills", "normal"),
    "ac%": ("Enhanced Defense", "%", "Enhanced Defense", "normal"),
    "balance1": ("Faster Hit Recovery", "%", "FHR", "normal"),
    "balance2": ("Faster Hit Recovery", "%", "FHR", "normal"),
    "res-fire": ("Fire Resist", "%", "Fire Res", "normal"),
    "res-cold": ("Cold Resist", "%", "Cold Res", "normal"),
    "res-ltng": ("Lightning Resist", "%", "Light Res", "normal"),
    "res-pois": ("Poison Resist", "%", "Poison Res", "normal"),
    "res-all": ("All Resistances", "", "All Res", "normal"),
    "res-fire-max": ("Max Fire Resist", "%", "Max Fire Res", "normal"),
    "res-cold-max": ("Max Cold Resist", "%", "Max Cold Res", "normal"),
    "res-ltng-max": ("Max Lightning Resist", "%", "Max Light Res", "normal"),
    "res-pois-max": ("Max Poison Resist", "%", "Max Poison Res", "normal"),
    "res-all-max": ("Max All Resistances", "%", "Max All Res", "normal"),
    "mana": ("Mana", "", "Mana", "normal"),
    "hp": ("Life", "", "Life", "normal"),
    "hp%": ("Maximum Life", "%", "Max Life %", "normal"),
    "regen": ("Replenish Life", "", "Replenish Life", "normal"),
    "regen-mana": ("Regenerate Mana", "%", "Mana Regen", "normal"),
    "move1": ("Faster Run/Walk", "%", "FRW", "normal"),
    "nofreeze": ("Cannot Be Frozen", "", "Cannot Be Frozen", "flag"),
    "half-freeze": ("Half Freeze Duration", "", "Half Freeze Duration", "flag"),
    "red-dmg": ("Physical Damage Reduced", "", "Phys DR (Flat)", "normal"),
    "red-mag": ("Magic Damage Reduced", "", "Magic DR (Flat)", "normal"),
    "red-dmg%": ("Phys Damage Taken Reduced", "%", "Phys DR %", "normal"),
    "rep-dur": ("Repairs 1 Durability / 4s", "", "Repairs Durability", "rep_dur"),
    "light": ("Light Radius", "", "Light Radius", "normal"),
    "block": ("Increased Chance of Blocking", "%", "Chance to Block", "normal"),
    "block1": ("Faster Block Rate", "%", "FBR", "normal"),
    "block2": ("Faster Block Rate", "%", "FBR", "normal"),
    "pierce": ("Piercing Attack", "%", "Pierce", "normal"),
    "str": ("Strength", "", "Strength", "normal"),
    "dex": ("Dexterity", "", "Dexterity", "normal"),
    "vit": ("Vitality", "", "Vitality", "normal"),
    "enr": ("Energy", "", "Energy", "normal"),
    "all-stats": ("All Attributes", "", "All Stats", "normal"),
    "addxp": ("Experience Gained", "%", "XP Gained", "normal"),
    "thorns/lvl": ("Attacker Takes Damage / clvl", "", "Thorns / clvl", "thorns_lvl"),
    "curse-effectiveness": ("Curse Duration Reduction", "%", "Curse Duration Red.", "normal"),
    "curse-res": ("Curse Resistance", "%", "Curse Resistance", "normal"),
}

IGNORED_PROPS = {"dye"}

POOL_DEFS: list[dict[str, Any]] = [
    {
        "id": "weapons",
        "display_name": "Weapons",
        "input1": "weap,nos",
        "input1_sock": "weap,sock,uni",
        "input2_token": "wss",
        "item_categories": [
            "sword", "axe", "mace", "polearm", "spear", "bow", "crossbow",
            "staff", "wand", "scepter", "dagger", "claw", "orb", "throwing",
        ],
        "root_item_types": ["weap"],
        "require_unique": False,
        "socket_range": (1, 6),
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 250,
    },
    {
        "id": "body_armor",
        "display_name": "Body Armor",
        "input1": "tors,nos",
        "input1_sock": "tors,sock,uni",
        "input2_token": "wss",
        "item_categories": ["armor"],
        "root_item_types": ["tors"],
        "require_unique": False,
        "socket_range": (1, 3),
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 250,
    },
    {
        "id": "helms",
        "display_name": "Helms & Circlets",
        "input1": "helm,nos",
        "input1_sock": "helm,sock,uni",
        "input2_token": "wss",
        "item_categories": ["helm", "circlet", "pelt", "primal_helm"],
        "root_item_types": ["helm"],
        "require_unique": False,
        "socket_range": (1, 3),
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 250,
    },
    {
        "id": "shields",
        "display_name": "Shields",
        "input1": "shld,nos",
        "input1_sock": "shld,sock,uni",
        "input2_token": "wss",
        "item_categories": ["shield", "auric_shield", "shrunken_head"],
        "root_item_types": ["shld"],
        "require_unique": False,
        "socket_range": (1, 3),
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 250,
    },
    {
        "id": "gloves",
        "display_name": "Gloves",
        "input1": "glov,nos",
        "input1_sock": None,
        "input2_token": "wss",
        "item_categories": ["gloves"],
        "root_item_types": ["glov"],
        "require_unique": False,
        "socket_range": None,
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 0,
    },
    {
        "id": "boots",
        "display_name": "Boots",
        "input1": "boot,nos",
        "input1_sock": None,
        "input2_token": "wss",
        "item_categories": ["boots"],
        "root_item_types": ["boot"],
        "require_unique": False,
        "socket_range": None,
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 0,
    },
    {
        "id": "belts",
        "display_name": "Belts",
        "input1": "belt",
        "input1_sock": None,
        "input2_token": "wss",
        "item_categories": ["belt"],
        "root_item_types": ["belt"],
        "require_unique": False,
        "socket_range": None,
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 0,
    },
    {
        "id": "quivers",
        "display_name": "Quivers",
        "input1": "misl,nos",
        "input1_sock": "misl,sock,uni",
        "input2_token": "wss",
        "item_categories": ["arrow_quiver", "bolt_quiver"],
        "root_item_types": ["bowq", "xboq"],
        "require_unique": False,
        "socket_range": (1, 2),
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 250,
    },
    {
        "id": "rings",
        "display_name": "Rings",
        "input1": "rin,nos",
        "input1_sock": None,
        "input2_token": "wss",
        "item_categories": ["ring"],
        "root_item_types": ["ring"],
        "require_unique": False,
        "socket_range": None,
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 0,
    },
    {
        "id": "amulets",
        "display_name": "Amulets",
        "input1": "amul",
        "input1_sock": None,
        "input2_token": "wss",
        "item_categories": ["amulet"],
        "root_item_types": ["amul"],
        "require_unique": False,
        "socket_range": None,
        "brick_label": "Brick (Reroll to Rare)",
        "brick_value": 250,
        "brick_value_sock": 0,
    },
    {
        "id": "annihilus",
        "display_name": "Annihilus",
        "input1": "Annihilus",
        "input1_sock": None,
        "input2_token": "cwss",
        "item_categories": ["annihilus"],
        "root_item_types": ["scha"],
        "require_unique": True,
        "socket_range": None,
        "brick_label": "Brick (Small Charm)",
        "brick_value": 200,
        "brick_value_sock": 0,
    },
]


def load_property_info() -> tuple[dict[str, int], dict[str, str]]:
    if not PROPERTIES_PATH.is_file():
        raise FileNotFoundError(f"Properties.txt not found at {PROPERTIES_PATH}")

    prop_ids: dict[str, int] = {}
    prop_stat1: dict[str, str] = {}
    prop_id = 0
    with PROPERTIES_PATH.open("r", encoding="utf-8", errors="replace", newline="") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for row in reader:
            code = (row.get("code") or "").strip()
            if not code or code.lower() == "expansion":
                continue
            prop_ids[code] = prop_id
            prop_stat1[code] = (row.get("stat1") or "").strip()
            prop_id += 1
    return prop_ids, prop_stat1


def load_item_type_table() -> dict[str, tuple[int, str, str]]:
    if not ITEMTYPES_PATH.is_file():
        raise FileNotFoundError(f"ItemTypes.txt not found at {ITEMTYPES_PATH}")

    table: dict[str, tuple[int, str, str]] = {}
    type_id = 0
    with ITEMTYPES_PATH.open("r", encoding="latin-1", errors="replace", newline="") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for row in reader:
            item_type_name = (row.get("ItemType") or "").strip().lower()
            if item_type_name == "expansion":
                continue
            code = (row.get("Code") or "").strip()
            equiv1 = (row.get("Equiv1") or "").strip()
            equiv2 = (row.get("Equiv2") or "").strip()
            if code:
                table[code] = (type_id, equiv1, equiv2)
            type_id += 1
    return table


def expand_item_type_ids(
    root_codes: list[str],
    item_type_table: dict[str, tuple[int, str, str]],
) -> list[int]:
    roots = set(root_codes)
    matched: set[int] = set()

    for code, (type_id, _, _) in item_type_table.items():
        stack = [code]
        visited: set[str] = set()
        found = False
        while stack:
            cur = stack.pop()
            if cur in roots:
                found = True
                break
            if cur in visited or cur not in item_type_table:
                continue
            visited.add(cur)
            _, eq1, eq2 = item_type_table[cur]
            if eq1:
                stack.append(eq1)
            if eq2:
                stack.append(eq2)
        if found:
            matched.add(type_id)

    return sorted(matched)


def load_stat_save_params() -> dict[str, tuple[int, int]]:
    if not ITEMSTATCOST_PATH.is_file():
        raise FileNotFoundError(f"ItemStatCost.txt not found at {ITEMSTATCOST_PATH}")

    save_params: dict[str, tuple[int, int]] = {}
    with ITEMSTATCOST_PATH.open("r", encoding="utf-8", errors="replace", newline="") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for row in reader:
            stat = (row.get("Stat") or "").strip()
            if not stat:
                continue
            sb_raw = (row.get("Save Bits") or "").strip()
            if not sb_raw.isdigit():
                continue
            sa_raw = (row.get("Save Add") or "").strip()
            save_bits = int(sb_raw)
            save_add = int(sa_raw) if sa_raw.lstrip("-").isdigit() else 0
            save_params[stat] = (save_bits, save_add)
    return save_params


def compute_unlocked_range(
    code: str,
    transform: str,
    min_val: int,
    max_val: int,
    prop_stat1: dict[str, str],
    stat_save_params: dict[str, tuple[int, int]],
) -> tuple[int, int]:
    if transform in ("flag", "rep_dur"):
        return min_val, max_val
    if code == "dmg%":
        if "item_maxdamage_percent" in stat_save_params:
            sb, sa = stat_save_params["item_maxdamage_percent"]
            cap = (1 << sb) - 1 - sa
            return 1, max(max_val, cap)
        return 1, max(max_val, 1647)
    if code == "ease":
        if "item_req_percent" in stat_save_params:
            _, sa = stat_save_params["item_req_percent"]
            return -sa, -1
        return -100, -1
    if code == "thorns/lvl":
        if "item_thorns_perlevel" in stat_save_params:
            sb, sa = stat_save_params["item_thorns_perlevel"]
            cap = ((1 << sb) - 1 - sa) // 8
            return 1, max(max_val, cap)
        return 1, max(max_val, 511)

    stat_name = prop_stat1.get(code, "")
    if stat_name in stat_save_params:
        sb, sa = stat_save_params[stat_name]
        cap = (1 << sb) - 1 - sa
        u_min = min_val if min_val < 0 else min(1, min_val)
        return u_min, max(max_val, cap)

    u_min = min_val if min_val < 0 else min(1, min_val)
    return u_min, max(max_val, 255)


def parse_int(raw: str, field: str, row_desc: str) -> int:
    text = raw.strip()
    if not text:
        raise ValueError(f"Empty integer field '{field}' in row '{row_desc}'")
    return int(text)


def convert_mod(
    code: str,
    raw_min: str,
    raw_max: str,
    row_desc: str,
    prop_ids: dict[str, int],
    prop_stat1: dict[str, str],
    stat_save_params: dict[str, tuple[int, int]],
) -> tuple[dict[str, Any], str]:
    if code not in PROP_MAP:
        raise KeyError(f"Unmapped property code '{code}' in row '{row_desc}'")
    if code not in prop_ids:
        raise KeyError(f"Property code '{code}' missing from Properties.txt in row '{row_desc}'")

    stat_name, unit, short_label, transform = PROP_MAP[code]
    min_val = parse_int(raw_min, f"{code}.min", row_desc)
    max_val = parse_int(raw_max, f"{code}.max", row_desc)

    if min_val > max_val:
        min_val, max_val = max_val, min_val

    raw_scale = 1
    raw_fixed = 0

    if transform == "thorns_lvl":
        if min_val % 8 != 0 or max_val % 8 != 0:
            raise ValueError(f"Unexpected thorns/lvl raw values ({min_val}, {max_val}) in row '{row_desc}'")
        min_val //= 8
        max_val //= 8
        raw_scale = 8
    elif transform == "rep_dur":
        raw_fixed = min_val
        min_val = 1
        max_val = 1
    elif transform == "flag":
        min_val = 1
        max_val = 1

    unlocked_min, unlocked_max = compute_unlocked_range(
        code, transform, min_val, max_val, prop_stat1, stat_save_params
    )

    roll = {
        "stat": stat_name,
        "min": min_val,
        "max": max_val,
        "unlocked_min": unlocked_min,
        "unlocked_max": unlocked_max,
        "unit": unit,
        "prop_id": prop_ids[code],
        "raw_scale": raw_scale,
        "raw_fixed": raw_fixed,
    }
    return roll, short_label


def build_sock_value_map(rows: list[dict[str, str]], input1_sock: str | None, input2_token: str) -> dict[int, int]:
    mapping: dict[int, int] = {}
    if not input1_sock:
        return mapping

    for row in rows:
        if (row.get("enabled") or "").strip() != "1":
            continue
        if (row.get("op") or "").strip() != "16":
            continue
        if (row.get("param") or "").strip() != "361":
            continue
        if (row.get("output") or "").strip() != "useitem":
            continue
        if (row.get("input 1") or "").strip() != input1_sock:
            continue
        if input2_token not in (row.get("input 2") or "").strip():
            continue
        if (row.get("mod 1") or "").strip() != "corrupt":
            continue

        row_desc = (row.get("description") or "").strip()
        corrupt_id = parse_int(row.get("mod 1 min") or "", "mod 1 min", row_desc)
        cube_value = parse_int(row.get("value") or "", "value", row_desc)
        if corrupt_id not in mapping:
            mapping[corrupt_id] = cube_value
    return mapping


def main() -> None:
    if not CUBEMAIN_PATH.is_file():
        raise FileNotFoundError(f"CubeMain.txt not found at {CUBEMAIN_PATH}")

    prop_ids, prop_stat1 = load_property_info()
    stat_save_params = load_stat_save_params()
    item_type_table = load_item_type_table()
    print(f"Loaded {len(stat_save_params)} ItemStatCost SaveBits entries.")
    print(f"Loaded {len(item_type_table)} ItemTypes codes (Expansion row skipped).")
    for check_code in ("sock", "corrupt", "corruptnum", "dye"):
        print(f"Property ID check: {check_code} = {prop_ids[check_code]}")

    with CUBEMAIN_PATH.open("r", encoding="utf-8", errors="replace", newline="") as f:
        reader = csv.DictReader(f, delimiter="\t")
        rows = list(reader)

    pools_output: list[dict[str, Any]] = []
    total_outcomes = 0

    for pool_def in POOL_DEFS:
        pool_id = pool_def["id"]
        input1_target = pool_def["input1"]
        input1_sock = pool_def["input1_sock"]
        input2_token = pool_def["input2_token"]

        sock_values = build_sock_value_map(rows, input1_sock, input2_token)

        outcomes: list[dict[str, Any]] = []
        seen_keys: set[tuple[int, str]] = set()

        for row in rows:
            if (row.get("enabled") or "").strip() != "1":
                continue
            if (row.get("op") or "").strip() != "16":
                continue
            if (row.get("param") or "").strip() != "361":
                continue
            if (row.get("output") or "").strip() != "useitem":
                continue
            if (row.get("input 1") or "").strip() != input1_target:
                continue
            input2 = (row.get("input 2") or "").strip()
            if input2_token not in input2:
                continue
            if (row.get("mod 1") or "").strip() != "corrupt":
                continue
            if (row.get("mod 2") or "").strip() != "corruptnum":
                continue

            row_desc = (row.get("description") or "").strip()
            corrupt_id = parse_int(row.get("mod 1 min") or "", "mod 1 min", row_desc)
            cube_value = parse_int(row.get("value") or "", "value", row_desc)

            rolls: list[dict[str, Any]] = []
            label_parts: list[str] = []

            for mod_idx in (3, 4, 5):
                code = (row.get(f"mod {mod_idx}") or "").strip()
                if not code or code in IGNORED_PROPS:
                    continue
                roll, short_label = convert_mod(
                    code,
                    row.get(f"mod {mod_idx} min") or "",
                    row.get(f"mod {mod_idx} max") or "",
                    row_desc,
                    prop_ids,
                    prop_stat1,
                    stat_save_params,
                )
                rolls.append(roll)
                label_parts.append(short_label)

            if not rolls:
                continue

            dedup_key = (corrupt_id, json.dumps(rolls, sort_keys=True))
            if dedup_key in seen_keys:
                continue
            seen_keys.add(dedup_key)

            label = " & ".join(label_parts)
            outcomes.append(
                {
                    "id": f"{pool_id}_c{corrupt_id}",
                    "label": label,
                    "rolls": rolls,
                    "corrupt_id": corrupt_id,
                    "cube_value": cube_value,
                    "cube_value_sock": sock_values.get(corrupt_id, 0),
                    "cube_value_white": 0,
                    "is_sockets": False,
                    "is_brick": False,
                    "mod_placeholder": f"corrupt_id:{corrupt_id}",
                }
            )

        outcomes.sort(key=lambda o: o["label"].lower())

        socket_range = pool_def["socket_range"]
        if socket_range is not None:
            s_min, s_max = socket_range
            outcomes.append(
                {
                    "id": f"{pool_id}_sockets",
                    "label": "Sockets",
                    "rolls": [
                        {
                            "stat": "Sockets",
                            "min": s_min,
                            "max": s_max,
                            "unlocked_min": 1,
                            "unlocked_max": 6,
                            "unit": "",
                            "prop_id": prop_ids["sock"],
                            "raw_scale": 1,
                            "raw_fixed": 0,
                        }
                    ],
                    "corrupt_id": 32,
                    "cube_value": 500,
                    "cube_value_sock": 0,
                    "cube_value_white": 1000,
                    "is_sockets": True,
                    "is_brick": False,
                    "mod_placeholder": "corrupt_id:32",
                }
            )

        outcomes.append(
            {
                "id": f"{pool_id}_brick",
                "label": pool_def["brick_label"],
                "rolls": [],
                "corrupt_id": -1,
                "cube_value": pool_def["brick_value"],
                "cube_value_sock": pool_def["brick_value_sock"],
                "cube_value_white": 500,
                "is_sockets": False,
                "is_brick": True,
                "mod_placeholder": "brick",
            }
        )

        item_type_ids = expand_item_type_ids(pool_def["root_item_types"], item_type_table)
        if not item_type_ids:
            raise ValueError(f"Pool '{pool_id}' resolved to empty item_type_ids for roots {pool_def['root_item_types']}")

        pools_output.append(
            {
                "id": pool_id,
                "display_name": pool_def["display_name"],
                "item_categories": pool_def["item_categories"],
                "item_type_ids": item_type_ids,
                "require_unique": pool_def["require_unique"],
                "outcomes": outcomes,
            }
        )
        total_outcomes += len(outcomes)

    doc = {
        "schema_version": 2,
        "pd2_season": "Season 14",
        "notes": (
            "Generated directly from local PD2 Season 14 CubeMain.txt and Properties.txt (read-only). "
            "Includes verified prop_id, cube_value, cube_value_sock, and cube_value_white fields for D2Common#10914."
        ),
        "pools": pools_output,
    }

    OUTPUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    with OUTPUT_PATH.open("w", encoding="utf-8", newline="\n") as f:
        json.dump(doc, f, indent=2)
        f.write("\n")

    print(f"Generated {OUTPUT_PATH}")
    for pool in pools_output:
        print(f"  {pool['id']:14s} ({pool['display_name']}): {len(pool['outcomes'])} outcomes, {len(pool['item_type_ids'])} item types")
    print(f"Total outcomes across {len(pools_output)} pools: {total_outcomes}")


if __name__ == "__main__":
    main()
