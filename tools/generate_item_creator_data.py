"""Generate config/item_creator.json from local PD2 Season 14 excel tables (read-only)."""

from __future__ import annotations

import csv
import json
import re
from pathlib import Path
from typing import Any

EXCEL_DIR = Path(r"D:\Games\Diablo II\ProjectD2\PD2 antigravity\data\global\excel")
OUTPUT_PATH = Path(__file__).resolve().parent.parent / "config" / "item_creator.json"

CRAFT_FAMILIES: dict[str, str] = {
    "blood": "Blood",
    "caster": "Caster",
    "hitpower": "Hit Power",
    "safety": "Safety",
    "bountiful": "Bountiful",
    "brilliant": "Brilliant",
    "vampiric": "Vampiric",
}

SKILL_TAB_NAMES: dict[int, str] = {
    0: "Bow & Crossbow (Amazon)",
    1: "Passive & Magic (Amazon)",
    2: "Javelin & Spear (Amazon)",
    3: "Fire Skills (Sorceress)",
    4: "Lightning Skills (Sorceress)",
    5: "Cold Skills (Sorceress)",
    6: "Curses (Necromancer)",
    7: "Poison & Bone (Necromancer)",
    8: "Summoning (Necromancer)",
    9: "Combat Skills (Paladin)",
    10: "Offensive Auras (Paladin)",
    11: "Defensive Auras (Paladin)",
    12: "Combat Skills (Barbarian)",
    13: "Masteries (Barbarian)",
    14: "Warcries (Barbarian)",
    15: "Summoning (Druid)",
    16: "Shape Shifting (Druid)",
    17: "Elemental (Druid)",
    18: "Traps (Assassin)",
    19: "Shadow Disciplines (Assassin)",
    20: "Martial Arts (Assassin)",
}

PROP_DISPLAY: dict[str, tuple[str, str, int]] = {
    "dmg%": ("Enhanced Damage", "%", 1),
    "dmg-norm": ("Damage", "", 1),
    "dmg-min": ("Min Damage", "", 1),
    "dmg-max": ("Max Damage", "", 1),
    "dmg-fire": ("Fire Damage", "", 1),
    "dmg-ltng": ("Lightning Damage", "", 1),
    "dmg-cold": ("Cold Damage", "", 1),
    "dmg-pois": ("Poison Damage", "", 1),
    "dmg-mag": ("Magic Damage", "", 1),
    "att": ("Attack Rating", "", 1),
    "att%": ("Bonus Attack Rating", "%", 1),
    "att-demon": ("AR vs Demons", "", 1),
    "dmg-demon": ("ED vs Demons", "%", 1),
    "att-undead": ("AR vs Undead", "", 1),
    "dmg-undead": ("ED vs Undead", "%", 1),
    "ac": ("Defense", "", 1),
    "ac%": ("Enhanced Defense", "%", 1),
    "ac-miss": ("Defense vs Missile", "", 1),
    "ac-hth": ("Defense vs Melee", "", 1),
    "str": ("Strength", "", 1),
    "dex": ("Dexterity", "", 1),
    "vit": ("Vitality", "", 1),
    "enr": ("Energy", "", 1),
    "all-stats": ("All Attributes", "", 1),
    "hp": ("Life", "", 1),
    "hp%": ("Max Life", "%", 1),
    "mana": ("Mana", "", 1),
    "mana%": ("Max Mana", "%", 1),
    "stam": ("Stamina", "", 1),
    "regen": ("Replenish Life", "", 1),
    "regen-mana": ("Regenerate Mana", "%", 1),
    "regen-stam": ("Heal Stamina", "%", 1),
    "lifesteal": ("Life Stolen per Hit", "%", 1),
    "manasteal": ("Mana Stolen per Hit", "%", 1),
    "heal-kill": ("Life after Kill", "", 1),
    "mana-kill": ("Mana after Kill", "", 1),
    "heal-hit": ("Life on Hit", "", 1),
    "mana-hit": ("Mana on Hit", "", 1),
    "res-fire": ("Fire Resist", "%", 1),
    "res-cold": ("Cold Resist", "%", 1),
    "res-ltng": ("Lightning Resist", "%", 1),
    "res-pois": ("Poison Resist", "%", 1),
    "res-all": ("All Resistances", "", 1),
    "res-fire-max": ("Max Fire Resist", "%", 1),
    "res-cold-max": ("Max Cold Resist", "%", 1),
    "res-ltng-max": ("Max Lightning Resist", "%", 1),
    "res-pois-max": ("Max Poison Resist", "%", 1),
    "res-all-max": ("Max All Resistances", "%", 1),
    "res-pois-len": ("Poison Length Reduced", "%", 1),
    "swing1": ("Increased Attack Speed", "%", 1),
    "swing2": ("Increased Attack Speed", "%", 1),
    "swing3": ("Increased Attack Speed", "%", 1),
    "cast1": ("Faster Cast Rate", "%", 1),
    "cast2": ("Faster Cast Rate", "%", 1),
    "cast3": ("Faster Cast Rate", "%", 1),
    "balance1": ("Faster Hit Recovery", "%", 1),
    "balance2": ("Faster Hit Recovery", "%", 1),
    "balance3": ("Faster Hit Recovery", "%", 1),
    "move1": ("Faster Run/Walk", "%", 1),
    "move2": ("Faster Run/Walk", "%", 1),
    "move3": ("Faster Run/Walk", "%", 1),
    "block": ("Increased Chance to Block", "%", 1),
    "block1": ("Faster Block Rate", "%", 1),
    "block2": ("Faster Block Rate", "%", 1),
    "block3": ("Faster Block Rate", "%", 1),
    "deadly": ("Deadly Strike", "%", 1),
    "crush": ("Crushing Blow", "%", 1),
    "openwounds": ("Open Wounds", "%", 1),
    "pierce": ("Piercing Attack", "%", 1),
    "knock": ("Knockback", "", 1),
    "mag%": ("Magic Find", "%", 1),
    "gold%": ("Gold Find", "%", 1),
    "light": ("Light Radius", "", 1),
    "ease": ("Requirements", "%", 1),
    "red-dmg": ("Phys Damage Reduced", "", 1),
    "red-dmg%": ("Phys Damage Reduced", "%", 1),
    "red-mag": ("Magic Damage Reduced", "", 1),
    "thorns": ("Attacker Takes Damage", "", 1),
    "thorns/lvl": ("Attacker Takes Damage / lvl", "", 8),
    "reduce-ac": ("Target Defense", "%", 1),
    "dmg-ac": ("Monster Defense / Hit", "", 1),
    "ignore-ac": ("Ignore Target Defense", "", 1),
    "allskills": ("All Skills", "", 1),
    "ama": ("Amazon Skills", "", 1),
    "sor": ("Sorceress Skills", "", 1),
    "nec": ("Necromancer Skills", "", 1),
    "pal": ("Paladin Skills", "", 1),
    "bar": ("Barbarian Skills", "", 1),
    "dru": ("Druid Skills", "", 1),
    "ass": ("Assassin Skills", "", 1),
    "skilltab": ("Skill Tab", "", 1),
    "oskill": ("Oskill", "", 1),
    "pierce-fire": ("Enemy Fire Res", "%", 1),
    "pierce-cold": ("Enemy Cold Res", "%", 1),
    "pierce-ltng": ("Enemy Light Res", "%", 1),
    "pierce-pois": ("Enemy Poison Res", "%", 1),
    "extra-fire": ("Fire Skill Damage", "%", 1),
    "extra-cold": ("Cold Skill Damage", "%", 1),
    "extra-ltng": ("Light Skill Damage", "%", 1),
    "extra-pois": ("Poison Skill Damage", "%", 1),
    "nofreeze": ("Cannot Be Frozen", "", 1),
    "half-freeze": ("Half Freeze Duration", "", 1),
    "rep-dur": ("Repairs Durability", "", 1),
    "rep-quant": ("Replenishes Quantity", "", 1),
    "stack": ("Increased Stack Size", "", 1),
    "sock": ("Sockets", "", 1),
    "ethereal": ("Ethereal", "", 1),
    "indestruct": ("Indestructible", "", 1),
    "dur": ("Max Durability", "", 1),
    "dur%": ("Max Durability", "%", 1),
    "howl": ("Hit Causes Monster to Flee", "%", 1),
    "freeze": ("Freezes Target", "", 1),
    "slow": ("Slows Target", "%", 1),
    "stupidity": ("Hit Blinds Target", "", 1),
    "gethit-skill": ("Chance to Cast When Struck", "", 1),
    "hit-skill": ("Chance to Cast On Striking", "", 1),
    "att-skill": ("Chance to Cast On Attack", "", 1),
    "kill-skill": ("Chance to Cast On Kill", "", 1),
    "charged": ("Charges", "", 1),
    "addxp": ("Experience Gained", "%", 1),
    "curse-res": ("Curse Resistance", "%", 1),
    "curse-effectiveness": ("Curse Duration Reduced", "%", 1),
    "ac/lvl": ("Defense / lvl", "", 8),
    "hp/lvl": ("Life / lvl", "", 8),
    "mana/lvl": ("Mana / lvl", "", 8),
    "dmg/lvl": ("Max Damage / lvl", "", 8),
    "dmg%/lvl": ("Enhanced Damage / lvl", "%", 8),
    "att/lvl": ("Attack Rating / lvl", "", 2),
    "str/lvl": ("Strength / lvl", "", 8),
    "dex/lvl": ("Dexterity / lvl", "", 8),
    "vit/lvl": ("Vitality / lvl", "", 8),
    "enr/lvl": ("Energy / lvl", "", 8),
    "mag%/lvl": ("Magic Find / lvl", "%", 8),
    "gold%/lvl": ("Gold Find / lvl", "%", 8),
}

# Category definitions: (id, display_name, item_type_codes_matching_any_equiv)
CATEGORY_ORDER: list[tuple[str, str, set[str]]] = [
    ("swords", "Swords", {"swor"}),
    ("axes", "Axes", {"axe"}),
    ("maces", "Maces", {"mace", "hamm", "club"}),
    ("polearms", "Polearms", {"pole"}),
    ("spears", "Spears", {"spea", "aspe"}),
    ("bows", "Bows", {"bow", "abow"}),
    ("crossbows", "Crossbows", {"xbow"}),
    ("staves", "Staves", {"staf"}),
    ("wands", "Wands", {"wand"}),
    ("scepters", "Scepters", {"scep"}),
    ("daggers", "Daggers", {"knif"}),
    ("claws", "Claws", {"h2h", "h2h2"}),
    ("orbs", "Orbs", {"orb"}),
    ("throwing", "Throwing", {"tkni", "taxe", "jave", "ajav"}),
    ("body_armor", "Body Armor", {"tors"}),
    ("helms", "Helms", {"helm", "circ", "pelt", "phlm"}),
    ("shields", "Shields", {"shld", "ashd", "head"}),
    ("gloves", "Gloves", {"glov"}),
    ("boots", "Boots", {"boot"}),
    ("belts", "Belts", {"belt"}),
    ("quivers", "Quivers", {"bowq", "xboq"}),
    ("rings", "Rings", {"ring"}),
    ("amulets", "Amulets", {"amul"}),
    ("charms", "Charms", {"char"}),
    ("jewels", "Jewels", {"jewl"}),
]


def parse_int_safe(raw: str | None, default: int = 0) -> int:
    if not raw:
        return default
    text = raw.strip()
    if not text:
        return default
    try:
        return int(text)
    except ValueError:
        return default


def humanize_prop(code: str) -> str:
    return code.replace("-", " ").replace("_", " ").replace("%", " %").title().strip()


def load_property_ids() -> dict[str, int]:
    path = EXCEL_DIR / "Properties.txt"
    prop_ids: dict[str, int] = {}
    idx = 0
    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            code = (row.get("code") or "").strip()
            if not code or code.lower() == "expansion":
                continue
            prop_ids[code] = idx
            idx += 1
    return prop_ids


def load_item_types() -> dict[str, tuple[int, str, str]]:
    path = EXCEL_DIR / "ItemTypes.txt"
    table: dict[str, tuple[int, str, str]] = {}
    type_id = 0
    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            it_name = (row.get("ItemType") or "").strip().lower()
            if it_name == "expansion":
                continue
            code = (row.get("Code") or "").strip()
            eq1 = (row.get("Equiv1") or "").strip()
            eq2 = (row.get("Equiv2") or "").strip()
            if code:
                table[code] = (type_id, eq1, eq2)
            type_id += 1
    return table


def get_equiv_chain(code: str, item_types: dict[str, tuple[int, str, str]]) -> list[str]:
    result: list[str] = []
    seen: set[str] = set()
    stack = [code]
    while stack:
        cur = stack.pop()
        if not cur or cur in seen:
            continue
        seen.add(cur)
        result.append(cur)
        if cur in item_types:
            _, eq1, eq2 = item_types[cur]
            if eq1:
                stack.append(eq1)
            if eq2:
                stack.append(eq2)
    return sorted(result)


CTC_TRIGGERS: dict[str, str] = {
    "hit-skill": "On Striking",
    "gethit-skill": "When Struck",
    "att-skill": "On Attack",
    "kill-skill": "On Kill",
    "death-skill": "When You Die",
    "levelup-skill": "When You Level Up",
}


def load_skills() -> tuple[dict[int, str], dict[str, int], set[int]]:
    path = EXCEL_DIR / "Skills.txt"
    id_to_name: dict[int, str] = {}
    name_to_id: dict[str, int] = {}
    class_skill_ids: set[int] = set()
    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            raw_id = (row.get("Id") or "").strip()
            sname = (row.get("skill") or "").strip()
            if not raw_id.isdigit() or not sname:
                continue
            sid = int(raw_id)
            id_to_name[sid] = sname
            name_to_id[sname.lower()] = sid
            charclass = (row.get("charclass") or "").strip()
            if charclass:
                class_skill_ids.add(sid)
    return id_to_name, name_to_id, class_skill_ids


def make_mod_spec(
    code: str,
    raw_min: str | None,
    raw_max: str | None,
    raw_param: str | None,
    prop_ids: dict[str, int],
    skill_id_to_name: dict[int, str],
    skill_name_to_id: dict[str, int],
) -> dict[str, Any]:
    stat_name, unit, raw_scale = PROP_DISPLAY.get(code, (humanize_prop(code), "", 1))
    param_text = (raw_param or "").strip()
    param_val = parse_int_safe(param_text, 0)
    min_val = parse_int_safe(raw_min, 0)
    max_val = parse_int_safe(raw_max, min_val)

    if code in CTC_TRIGGERS:
        trigger = CTC_TRIGGERS[code]
        if param_text.isdigit():
            skill_id = int(param_text)
            skill_name = skill_id_to_name.get(skill_id, f"Skill {skill_id}")
        elif param_text:
            skill_id = skill_name_to_id.get(param_text.lower(), 0)
            skill_name = param_text
        else:
            skill_id = 0
            skill_name = "Unknown Skill"
        # Do NOT swap min and max: min = % chance, max = skill level!
        return {
            "code": code,
            "stat": f"{trigger}: {skill_name}",
            "min": min_val,
            "max": max_val,
            "unit": "%",
            "prop_id": prop_ids.get(code, -1),
            "param": skill_id,
            "raw_scale": 1,
            "is_ctc": True,
            "skill_name": skill_name,
            "trigger": trigger,
        }

    if code == "charged":
        if param_text.isdigit():
            skill_id = int(param_text)
            skill_name = skill_id_to_name.get(skill_id, f"Skill {skill_id}")
        elif param_text:
            skill_id = skill_name_to_id.get(param_text.lower(), 0)
            skill_name = param_text
        else:
            skill_id = 0
            skill_name = "Unknown Skill"
        # Do NOT swap min and max: min = charges (negative = random), max = level (negative = random)!
        return {
            "code": code,
            "stat": f"Level {abs(max_val)} {skill_name} ({abs(min_val)} Charges)",
            "min": min_val,
            "max": max_val,
            "unit": "",
            "prop_id": prop_ids.get(code, -1),
            "param": skill_id,
            "raw_scale": 1,
            "is_charged": True,
            "skill_name": skill_name,
        }

    if code == "skilltab":
        stat_name = SKILL_TAB_NAMES.get(param_val, f"Skill Tab {param_val}")
    if max_val < min_val:
        min_val, max_val = max_val, min_val
    if raw_scale > 1 and (min_val % raw_scale == 0) and (max_val % raw_scale == 0):
        disp_min = min_val // raw_scale
        disp_max = max_val // raw_scale
        scale = raw_scale
    else:
        disp_min = min_val
        disp_max = max_val
        scale = 1
    return {
        "code": code,
        "stat": stat_name,
        "min": disp_min,
        "max": disp_max,
        "unit": unit,
        "prop_id": prop_ids.get(code, -1),
        "param": param_val,
        "raw_scale": scale,
    }


def categorize_item(equiv_types: set[str]) -> str | None:
    for cat_id, _, match_codes in CATEGORY_ORDER:
        if equiv_types & match_codes:
            return cat_id
    return None


def load_base_items(item_types: dict[str, tuple[int, str, str]]) -> list[dict[str, Any]]:
    categories: dict[str, list[dict[str, Any]]] = {cid: [] for cid, _, _ in CATEGORY_ORDER}
    class_id = 0

    for fname in ("Weapons.txt", "Armor.txt", "Misc.txt"):
        path = EXCEL_DIR / fname
        with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
            for row in csv.DictReader(f, delimiter="\t"):
                name = (row.get("name") or "").strip()
                if name.lower() == "expansion":
                    continue
                code = (row.get("code") or "").strip()
                if not code:
                    continue
                current_id = class_id
                class_id += 1

                it1 = (row.get("type") or "").strip()
                it2 = (row.get("type2") or "").strip()
                spawnable = (row.get("spawnable") or "1").strip()
                if spawnable == "0":
                    continue

                equiv_set = set(get_equiv_chain(it1, item_types))
                if it2:
                    equiv_set.update(get_equiv_chain(it2, item_types))

                cat_id = categorize_item(equiv_set)
                if not cat_id:
                    continue

                item_entry = {
                    "class_id": current_id,
                    "code": code,
                    "name": name,
                    "item_type": it1,
                    "equiv_types": sorted(equiv_set),
                    "min_dmg": parse_int_safe(row.get("mindam"), 0),
                    "max_dmg": parse_int_safe(row.get("maxdam"), 0),
                    "twohand_min_dmg": parse_int_safe(row.get("2handmindam"), 0),
                    "twohand_max_dmg": parse_int_safe(row.get("2handmaxdam"), 0),
                    "min_ac": parse_int_safe(row.get("minac"), 0),
                    "max_ac": parse_int_safe(row.get("maxac"), 0),
                    "req_str": parse_int_safe(row.get("reqstr"), 0),
                    "req_dex": parse_int_safe(row.get("reqdex"), 0),
                    "req_lvl": parse_int_safe(row.get("levelreq"), 0),
                    "max_sockets": parse_int_safe(row.get("gemsockets"), 0),
                    "invfile": (row.get("invfile") or "").strip(),
                    "durability": parse_int_safe(row.get("durability"), 0),
                    "no_durability": parse_int_safe(row.get("nodurability"), 0) != 0,
                }
                categories[cat_id].append(item_entry)

    out_cats: list[dict[str, Any]] = []
    for cat_id, disp_name, _ in CATEGORY_ORDER:
        items = categories[cat_id]
        if items:
            out_cats.append({
                "id": cat_id,
                "display_name": disp_name,
                "items": items,
            })
    return out_cats


def load_craft_recipes(
    prop_ids: dict[str, int],
    skill_id_to_name: dict[int, str],
    skill_name_to_id: dict[str, int],
) -> list[dict[str, Any]]:
    path = EXCEL_DIR / "CubeMain.txt"
    recipes: list[dict[str, Any]] = []
    seen: set[tuple[str, str]] = set()

    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            if (row.get("enabled") or "").strip() != "1":
                continue
            if "crf" not in (row.get("output") or "").lower():
                continue
            in1 = (row.get("input 1") or "").strip()
            if ",eth" in in1.lower():
                continue
            desc = (row.get("description") or "").strip().lower()
            m = re.search(r"->\s*([a-z0-9]+)\s+([a-z0-9]+)", desc)
            if not m:
                continue
            fam_key = m.group(1)
            if fam_key not in CRAFT_FAMILIES:
                continue
            item_type = in1.split(",")[0].strip().lower()
            if not item_type:
                continue
            dedup = (fam_key, item_type)
            if dedup in seen:
                continue
            seen.add(dedup)

            mods: list[dict[str, Any]] = []
            for idx in range(1, 6):
                mcode = (row.get(f"mod {idx}") or "").strip()
                if not mcode or mcode == "ethereal":
                    continue
                mods.append(make_mod_spec(
                    mcode,
                    row.get(f"mod {idx} min"),
                    row.get(f"mod {idx} max"),
                    row.get(f"mod {idx} param"),
                    prop_ids,
                    skill_id_to_name,
                    skill_name_to_id,
                ))

            recipes.append({
                "id": f"{fam_key}_{item_type}",
                "craft_type": CRAFT_FAMILIES[fam_key],
                "item_type": item_type,
                "mods": mods,
            })

    recipes.sort(key=lambda r: (r["craft_type"], r["item_type"]))
    return recipes


def load_affixes(
    filename: str,
    prop_ids: dict[str, int],
    skill_id_to_name: dict[int, str],
    skill_name_to_id: dict[str, int],
) -> list[dict[str, Any]]:
    path = EXCEL_DIR / filename
    affixes: list[dict[str, Any]] = []
    affix_id = 0

    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            name = (row.get("Name") or "").strip()
            if not name or name.lower() == "expansion":
                continue
            affix_id += 1
            if (row.get("spawnable") or "").strip() != "1":
                continue

            itypes = [(row.get(f"itype{i}") or "").strip() for i in range(1, 8)]
            itypes = [t for t in itypes if t]
            if not itypes:
                continue
            etypes = [(row.get(f"etype{i}") or "").strip() for i in range(1, 6)]
            etypes = [t for t in etypes if t]

            mods: list[dict[str, Any]] = []
            for m_idx in (1, 2, 3):
                mcode = (row.get(f"mod{m_idx}code") or "").strip()
                if not mcode:
                    continue
                mods.append(make_mod_spec(
                    mcode,
                    row.get(f"mod{m_idx}min"),
                    row.get(f"mod{m_idx}max"),
                    row.get(f"mod{m_idx}param"),
                    prop_ids,
                    skill_id_to_name,
                    skill_name_to_id,
                ))
            if not mods:
                continue

            affixes.append({
                "id": affix_id,
                "name": name,
                "rare": (row.get("rare") or "").strip() == "1",
                "level": parse_int_safe(row.get("level"), 1),
                "req_lvl": parse_int_safe(row.get("levelreq"), 1),
                "itypes": itypes,
                "etypes": etypes,
                "mods": mods,
            })

    affixes.sort(key=lambda a: (a["mods"][0]["stat"].lower(), -a["mods"][0]["max"], -a["mods"][0]["min"]))
    return affixes


def main() -> None:
    prop_ids = load_property_ids()
    skill_id_to_name, skill_name_to_id, class_skill_ids = load_skills()
    item_types = load_item_types()
    categories = load_base_items(item_types)
    craft_recipes = load_craft_recipes(prop_ids, skill_id_to_name, skill_name_to_id)
    prefixes = load_affixes("MagicPrefix.txt", prop_ids, skill_id_to_name, skill_name_to_id)
    suffixes = load_affixes("MagicSuffix.txt", prop_ids, skill_id_to_name, skill_name_to_id)

    ctc_triggers = [
        {"code": code, "label": label, "prop_id": prop_ids[code]}
        for code, label in CTC_TRIGGERS.items()
        if code in prop_ids
    ]

    ctc_skill_ids = set(class_skill_ids)
    for rec in craft_recipes:
        for mod in rec["mods"]:
            if mod.get("is_ctc") and mod.get("param", 0) > 0:
                ctc_skill_ids.add(mod["param"])
    for aff in prefixes + suffixes:
        for mod in aff["mods"]:
            if mod.get("is_ctc") and mod.get("param", 0) > 0:
                ctc_skill_ids.add(mod["param"])

    ctc_skills = [
        {"id": sid, "name": skill_id_to_name[sid]}
        for sid in ctc_skill_ids
        if sid in skill_id_to_name
    ]
    ctc_skills.sort(key=lambda s: s["name"].lower())

    total_items = sum(len(c["items"]) for c in categories)
    doc = {
        "schema_version": 1,
        "pd2_season": "Season 14",
        "categories": categories,
        "craft_recipes": craft_recipes,
        "prefixes": prefixes,
        "suffixes": suffixes,
        "ctc_triggers": ctc_triggers,
        "ctc_skills": ctc_skills,
    }

    OUTPUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    with OUTPUT_PATH.open("w", encoding="utf-8", newline="\n") as f:
        json.dump(doc, f, separators=(",", ":"))

    print(f"Generated {OUTPUT_PATH} ({OUTPUT_PATH.stat().st_size:,} bytes)")
    print(f"  Categories: {len(categories)} ({total_items} base items)")
    print(f"  Craft recipes: {len(craft_recipes)}")
    print(f"  Prefixes: {len(prefixes)}, Suffixes: {len(suffixes)}")
    print(f"  CTC triggers: {len(ctc_triggers)}, CTC skills: {len(ctc_skills)}")


if __name__ == "__main__":
    main()
