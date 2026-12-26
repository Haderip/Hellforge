"""Generate config/item_spawner.json from local PD2 Season 14 excel tables (read-only)."""

from __future__ import annotations

import csv
import json
import re
import struct
from pathlib import Path
from typing import Any

# Reuse verified display/skill/category tables from generate_item_creator_data.py
import generate_item_creator_data as gic

EXCEL_DIR = gic.EXCEL_DIR
LNG_DIR = EXCEL_DIR.parent.parent / "local" / "lng" / "eng"
OUTPUT_PATH = Path(__file__).resolve().parent.parent / "config" / "item_spawner.json"

INFUSION_CODES = {"crfb", "crfc", "crfh", "crfp", "crfs", "crfu", "crfv"}

CLASSIC_RENAMES = {
    "McAuley's Paragon": "Sander's Paragon",
    "McAuley's Riprap": "Sander's Riprap",
    "McAuley's Taboo": "Sander's Taboo",
    "McAuley's Superstition": "Sander's Superstition",
    "McAuley's Folly": "Sander's Folly",
    "Cutthroat1": "Bartuc's Cut-Throat",
    "Baezil's Vortex": "Schaefer's Hammer",
    "Bloodletter": "Bloodletter",
    "Todesfaelle Flamme": "Todesfaelle Flamme",
    "Lycander's Aim": "Lycander's Aim",
}

MISC_CODES = {
    "jewf", "lbox", "lpp", "wss", "cwss", "llmr", "lsvl",
    "tes", "ceh", "bet", "fed", "toa", "rvs", "rvl", "imrn", "cm2f",
}

MAP_EXTRA_CODES = {
    "std", "iwss", "upmp", "fort", "scrb",
    "ivea", "ivez", "iveb", "ived", "iven", "ivep", "ives",
}

UBER_CODES = {
    "pk1", "pk2", "pk3",
    "dhn", "bey", "mbr", "ubtm",
    "dcbl", "dcho", "dcso", "dcma",
    "rtmv", "rtmo", "rtma",
    "ubaa", "ubab", "ubac", "uba",
    "lucb", "lucd", "lucc", "luca", "t41",
}

GEM_TYPE_ORDER = {"v": 0, "y": 1, "b": 2, "g": 3, "r": 4, "w": 5, "sk": 6}
GEM_QUAL_ORDER = {"c": 0, "f": 1, "s": 2, "u": 2, "l": 3, "z": 4}
INFUSION_ORDER = ["crfb", "crfc", "crfh", "crfs", "crfu", "crfp", "crfv"]
MISC_ORDER = [
    "jewf", "wss", "cwss", "lbox", "lpp", "imrn", "llmr", "lsvl",
    "tes", "ceh", "bet", "fed", "toa", "cm2f", "rvs", "rvl",
]
MAP_CURRENCY_ORDER = [
    "std", "upmp", "fort", "scou", "scrb", "iwss",
    "imma", "imra", "rera", "irma", "irra", "rrra",
    "ivez", "ivea", "iveb", "ived", "iven", "ivep", "ives",
]
UBER_ORDER = [
    "pk1", "pk2", "pk3", "dhn", "bey", "mbr", "ubtm",
    "ubaa", "ubab", "ubac", "uba",
    "dcbl", "dcho", "dcso", "dcma",
    "rtmv", "rtmo", "rtma",
    "lucb", "lucd", "lucc", "luca", "t41",
]


def gem_sort_key(item: dict[str, Any]) -> tuple[int, int, int, str]:
    c = item["code"].lower()
    if c in INFUSION_ORDER:
        return (1, INFUSION_ORDER.index(c), 0, item["name"].lower())
    if c.startswith("sk") and len(c) == 3:
        qmap = {"c": 0, "f": 1, "u": 2, "l": 3, "z": 4}
        return (0, GEM_TYPE_ORDER["sk"], qmap.get(c[2], 99), item["name"].lower())
    if len(c) == 3 and c[0] == "g":
        qual = c[1]
        gtype = c[2]
        # Note: in D2, gzv is Flawless Amethyst while gpv is Perfect Amethyst
        if c == "gzv":
            q_ord = 3
        elif qual == "p":
            q_ord = 4
        else:
            q_ord = GEM_QUAL_ORDER.get(qual, 99)
        return (0, GEM_TYPE_ORDER.get(gtype, 99), q_ord, item["name"].lower())
    return (2, 99, 99, item["name"].lower())


def map_sort_key(item: dict[str, Any], item_type_map: dict[str, str]) -> tuple[int, int, str]:
    c = item["code"].lower()
    t = item_type_map.get(c, "").lower()
    tier_order = {"t1m": 0, "t2m": 1, "t3m": 2, "t4m": 3, "t5m": 4, "pvpd": 5, "pvpm": 5}
    if t in tier_order:
        return (tier_order[t], 0, item["name"].lower())
    if c in MAP_CURRENCY_ORDER:
        return (6, MAP_CURRENCY_ORDER.index(c), item["name"].lower())
    return (7, 99, item["name"].lower())

UNIQUE_CAT_ORDER = [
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


def load_stat_save_params() -> dict[str, tuple[int, int]]:
    path = EXCEL_DIR / "ItemStatCost.txt"
    params: dict[str, tuple[int, int]] = {}
    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            stat = (row.get("Stat") or "").strip()
            sb = (row.get("Save Bits") or "").strip()
            if not stat or not sb.isdigit():
                continue
            sa = (row.get("Save Add") or "").strip()
            params[stat] = (int(sb), int(sa) if sa.lstrip("-").isdigit() else 0)
    return params


def load_prop_stat1() -> dict[str, str]:
    path = EXCEL_DIR / "Properties.txt"
    mapping: dict[str, str] = {}
    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            code = (row.get("code") or "").strip()
            if not code or code.lower() == "expansion":
                continue
            mapping[code] = (row.get("stat1") or "").strip()
    return mapping


def compute_unlocked(
    code: str,
    min_val: int,
    max_val: int,
    raw_scale: int,
    is_ctc: bool,
    is_charged: bool,
    prop_stat1: dict[str, str],
    stat_save_params: dict[str, tuple[int, int]],
) -> tuple[int, int]:
    if is_ctc:
        return 1, 100
    if is_charged:
        return min_val, max_val
    if code == "sock":
        return 1, 6
    if code == "dmg%":
        if "item_maxdamage_percent" in stat_save_params:
            sb, sa = stat_save_params["item_maxdamage_percent"]
            return 1, max(max_val, (1 << sb) - 1 - sa)
        return 1, max(max_val, 1647)
    if code == "ease":
        if "item_req_percent" in stat_save_params:
            _, sa = stat_save_params["item_req_percent"]
            return -sa, -1
        return -100, -1
    s1 = prop_stat1.get(code, "")
    if s1 in stat_save_params:
        sb, sa = stat_save_params[s1]
        cap = ((1 << sb) - 1 - sa) // max(1, raw_scale)
        u_min = min_val if min_val < 0 else min(1, min_val)
        u_max = max(max_val, cap)
        if u_max < u_min:
            u_min, u_max = u_max, u_min
        return u_min, u_max
    if code in ("nofreeze", "indestruct", "ethereal", "ignore-ac", "knock", "half-freeze"):
        return min_val, max_val
    u_min = min_val if min_val < 0 else min(1, min_val)
    return u_min, max(max_val, 255)


def categorize_unique(equiv_set: set[str]) -> str:
    for _, disp_name, codes in UNIQUE_CAT_ORDER:
        if equiv_set & codes:
            return disp_name
    return "Other"


def strip_d2_color(raw: str) -> str:
    # Handle UTF-8 mojibake (Ã¿cX) or latin-1 (\xffcX) D2 color codes, take first line only
    s = raw.replace("\xc3\xbf", "\xff").replace("Ã¿", "\xff")
    s = re.sub(r"\xffc.", "", s)
    lines = [ln.strip() for ln in s.splitlines() if ln.strip()]
    return lines[0] if lines else s.strip()


def load_patchstring_tbl() -> dict[str, str]:
    tbl_path = LNG_DIR / "patchstring.tbl"
    out: dict[str, str] = {}
    if not tbl_path.is_file():
        return out
    data = tbl_path.read_bytes()
    if len(data) < 21:
        return out
    num_elem = struct.unpack_from("<H", data, 2)[0]
    hash_size = struct.unpack_from("<I", data, 4)[0]
    ht_off = 21 + num_elem * 2
    for i in range(hash_size):
        eo = ht_off + i * 17
        if eo + 17 > len(data):
            break
        if not data[eo]:
            continue
        key_off, val_off = struct.unpack_from("<II", data, eo + 7)
        if key_off >= len(data) or val_off >= len(data):
            continue
        kend = data.find(b"\x00", key_off)
        vend = data.find(b"\x00", val_off)
        k = data[key_off:kend].decode("latin-1", "replace")
        v = strip_d2_color(data[val_off:vend].decode("utf-8", "replace"))
        if k and v:
            out[k] = v
    return out


def resolve_name(raw_name: str, code: str, namestr: str, tbl: dict[str, str]) -> str:
    if raw_name in CLASSIC_RENAMES:
        return CLASSIC_RENAMES[raw_name]
    for k in (raw_name, namestr, code):
        if k and k in tbl:
            cand = tbl[k].strip()
            # Filter out long multi-word item descriptions if any slipped in
            if cand and len(cand) <= 60:
                return cand
    return raw_name


def load_all_items(
    item_types: dict[str, tuple[int, str, str]],
    tbl: dict[str, str],
) -> tuple[dict[str, dict[str, Any]], list[dict[str, Any]]]:
    by_code: dict[str, dict[str, Any]] = {}
    misc_rows: list[dict[str, Any]] = []
    class_id = 0
    for fname in ("Weapons.txt", "Armor.txt", "Misc.txt"):
        path = EXCEL_DIR / fname
        with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
            for row in csv.DictReader(f, delimiter="\t"):
                raw_name = (row.get("name") or "").strip()
                if raw_name.lower() == "expansion":
                    continue
                code = (row.get("code") or "").strip()
                if not code:
                    continue
                namestr = (row.get("namestr") or "").strip()
                name = resolve_name(raw_name, code, namestr, tbl)
                it1 = (row.get("type") or "").strip()
                it2 = (row.get("type2") or "").strip()
                equiv_set = set(gic.get_equiv_chain(it1, item_types))
                if it2:
                    equiv_set.update(gic.get_equiv_chain(it2, item_types))

                entry = {
                    "class_id": class_id,
                    "code": code,
                    "name": name,
                    "type": it1,
                    "equiv_set": equiv_set,
                    "invfile": (row.get("invfile") or "").strip(),
                    "min_dmg": gic.parse_int_safe(row.get("mindam"), 0),
                    "max_dmg": gic.parse_int_safe(row.get("maxdam"), 0),
                    "min_ac": gic.parse_int_safe(row.get("minac"), 0),
                    "max_ac": gic.parse_int_safe(row.get("maxac"), 0),
                    "durability": gic.parse_int_safe(row.get("durability"), 0),
                    "no_durability": gic.parse_int_safe(row.get("nodurability"), 0) != 0,
                    "req_str": gic.parse_int_safe(row.get("reqstr"), 0),
                    "req_dex": gic.parse_int_safe(row.get("reqdex"), 0),
                    "req_lvl": gic.parse_int_safe(row.get("levelreq"), 0),
                    "max_sockets": gic.parse_int_safe(row.get("gemsockets"), 0),
                    "stackable": gic.parse_int_safe(row.get("stackable"), 0) != 0,
                    "max_stack": gic.parse_int_safe(row.get("maxstack"), 1),
                }
                by_code[code] = entry
                if fname == "Misc.txt":
                    misc_rows.append(entry)
                class_id += 1
    return by_code, misc_rows


def build_utility_groups(misc_rows: list[dict[str, Any]]) -> dict[str, list[dict[str, Any]]]:
    groups: dict[str, list[dict[str, Any]]] = {
        "gems_infusions": [],
        "runes": [],
        "misc": [],
        "maps": [],
        "uber_mats": [],
    }
    seen_codes: dict[str, set[str]] = {k: set() for k in groups}

    def add_item(group_key: str, item: dict[str, Any]) -> None:
        if item["code"] in seen_codes[group_key]:
            return
        seen_codes[group_key].add(item["code"])
        groups[group_key].append({
            "class_id": item["class_id"],
            "code": item["code"],
            "name": item["name"],
            "invfile": item["invfile"],
            "req_lvl": item["req_lvl"],
            "stackable": item["stackable"] and item["max_stack"] > 1,
            "max_stack": max(1, item["max_stack"]),
        })

    item_type_map: dict[str, str] = {}
    for item in misc_rows:
        code = item["code"]
        if code == "rtmf":
            # Exclude removed legacy Ancient Bone Fragments
            continue
        item_type_map[code.lower()] = item["type"]
        t = item["type"].lower()
        nl = item["name"].lower()

        if t == "rune":
            add_item("runes", item)
        elif code in INFUSION_CODES or t.startswith("gem") or t == "skul" or "infusion" in nl:
            add_item("gems_infusions", item)
        elif code in UBER_CODES:
            add_item("uber_mats", item)
        elif code in MISC_CODES or any(k in nl for k in ("puzzle", "worldstone shard", "lilith", "lightsong", "essence of ", "token of absolution", "rejuv potion", "fragment")):
            add_item("misc", item)
        elif code in MAP_EXTRA_CODES or t in ("t1m", "t2m", "t3m", "t4m", "t5m", "pvpd", "pvpm", "map", "maps") or \
             any(k in nl for k in ("standard of heroes", "catalyst", "cartograph", "arcane orb", "zakarum orb", "horadrim orb", "scarab", "fortification", "destruction", "treacherous", "invader ear")):
            add_item("maps", item)
        elif t == "ubr":
            add_item("uber_mats", item)

    # Sort to match Season 14 shared stash pages
    groups["gems_infusions"].sort(key=gem_sort_key)
    groups["runes"].sort(key=lambda x: x["code"])
    groups["misc"].sort(key=lambda x: (MISC_ORDER.index(x["code"]) if x["code"] in MISC_ORDER else 999, x["name"].lower()))
    groups["maps"].sort(key=lambda x: map_sort_key(x, item_type_map))
    groups["uber_mats"].sort(key=lambda x: (UBER_ORDER.index(x["code"]) if x["code"] in UBER_ORDER else 999, x["name"].lower()))
    return groups


def make_spawner_mod(
    code: str,
    raw_min: str | None,
    raw_max: str | None,
    raw_param: str | None,
    prop_ids: dict[str, int],
    prop_stat1: dict[str, str],
    stat_save_params: dict[str, tuple[int, int]],
    skill_id_to_name: dict[int, str],
    skill_name_to_id: dict[str, int],
) -> dict[str, Any]:
    mod = gic.make_mod_spec(code, raw_min, raw_max, raw_param, prop_ids, skill_id_to_name, skill_name_to_id)
    u_min, u_max = compute_unlocked(
        code,
        mod["min"],
        mod["max"],
        mod["raw_scale"],
        bool(mod.get("is_ctc", False)),
        bool(mod.get("is_charged", False)),
        prop_stat1,
        stat_save_params,
    )
    mod["unlocked_min"] = u_min
    mod["unlocked_max"] = u_max
    return mod


def load_uniques(
    by_code: dict[str, dict[str, Any]],
    tbl: dict[str, str],
    prop_ids: dict[str, int],
    prop_stat1: dict[str, str],
    stat_save_params: dict[str, tuple[int, int]],
    skill_id_to_name: dict[int, str],
    skill_name_to_id: dict[str, int],
) -> list[dict[str, Any]]:
    path = EXCEL_DIR / "UniqueItems.txt"
    uniques: list[dict[str, Any]] = []
    facets: dict[str, dict[str, dict[str, Any]]] = {}
    file_index = 0
    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            raw_name = (row.get("index") or "").strip()
            if not raw_name or raw_name.lower() == "expansion":
                continue
            cur_idx = file_index
            file_index += 1
            if (row.get("enabled") or "").strip() != "1":
                continue
            code = (row.get("code") or "").strip()
            base = by_code.get(code)
            if not base:
                continue

            mods: list[dict[str, Any]] = []
            for p_idx in range(1, 13):
                pcode = (row.get(f"prop{p_idx}") or "").strip()
                if not pcode:
                    continue
                mods.append(make_spawner_mod(
                    pcode,
                    row.get(f"min{p_idx}"),
                    row.get(f"max{p_idx}"),
                    row.get(f"par{p_idx}"),
                    prop_ids,
                    prop_stat1,
                    stat_save_params,
                    skill_id_to_name,
                    skill_name_to_id,
                ))

            invfile = (row.get("invfile") or "").strip() or base["invfile"]

            if raw_name.lower() == "rainbow facet":
                elem = None
                trig = "die"
                for m in mods:
                    mc = m["code"]
                    if "cold" in mc: elem = "Cold"
                    elif "fire" in mc: elem = "Fire"
                    elif "ltng" in mc: elem = "Lightning"
                    elif "pois" in mc: elem = "Poison"
                    if mc == "death-skill": trig = "die"
                    elif mc == "levelup-skill": trig = "levelup"
                if elem:
                    facets.setdefault(elem, {})[trig] = {
                        "file_index": cur_idx,
                        "name": f"{elem} Facet",
                        "base_name": base["name"],
                        "code": code,
                        "class_id": base["class_id"],
                        "category": categorize_unique(base["equiv_set"]),
                        "invfile": invfile,
                        "req_lvl": gic.parse_int_safe(row.get("lvl req"), base["req_lvl"]),
                        "min_dmg": base["min_dmg"],
                        "max_dmg": base["max_dmg"],
                        "min_ac": base["min_ac"],
                        "max_ac": base["max_ac"],
                        "durability": base["durability"],
                        "no_durability": base["no_durability"],
                        "mods": mods,
                    }
                    continue

            display_name = resolve_name(raw_name, "", raw_name, tbl)
            uniques.append({
                "file_index": cur_idx,
                "name": display_name,
                "base_name": base["name"],
                "code": code,
                "class_id": base["class_id"],
                "category": categorize_unique(base["equiv_set"]),
                "invfile": invfile,
                "req_lvl": gic.parse_int_safe(row.get("lvl req"), base["req_lvl"]),
                "min_dmg": base["min_dmg"],
                "max_dmg": base["max_dmg"],
                "min_ac": base["min_ac"],
                "max_ac": base["max_ac"],
                "durability": base["durability"],
                "no_durability": base["no_durability"],
                "mods": mods,
            })

    for elem in ("Cold", "Fire", "Lightning", "Poison"):
        variants = facets.get(elem)
        if not variants:
            continue
        primary = variants.get("die") or variants.get("levelup")
        secondary = variants.get("levelup") if "die" in variants else None
        if primary:
            if secondary:
                primary["alt_file_index"] = secondary["file_index"]
                primary["alt_mods"] = secondary["mods"]
            uniques.append(primary)

    uniques.sort(key=lambda u: (u["category"].lower(), u["name"].lower()))
    return uniques


def load_sets(
    by_code: dict[str, dict[str, Any]],
    tbl: dict[str, str],
    prop_ids: dict[str, int],
    prop_stat1: dict[str, str],
    stat_save_params: dict[str, tuple[int, int]],
    skill_id_to_name: dict[int, str],
    skill_name_to_id: dict[str, int],
) -> list[dict[str, Any]]:
    path = EXCEL_DIR / "SetItems.txt"
    sets: list[dict[str, Any]] = []
    file_index = 0
    with path.open("r", encoding="latin-1", errors="replace", newline="") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            raw_name = (row.get("index") or "").strip()
            if not raw_name or raw_name.lower() == "expansion":
                continue
            cur_idx = file_index
            file_index += 1
            code = (row.get("item") or "").strip()
            base = by_code.get(code)
            if not base:
                continue
            raw_set = (row.get("set") or "").strip() or "Other"
            set_name = resolve_name(raw_set, "", raw_set, tbl)
            display_name = resolve_name(raw_name, "", raw_name, tbl)

            mods: list[dict[str, Any]] = []
            for p_idx in range(1, 10):
                pcode = (row.get(f"prop{p_idx}") or "").strip()
                if not pcode:
                    continue
                mods.append(make_spawner_mod(
                    pcode,
                    row.get(f"min{p_idx}"),
                    row.get(f"max{p_idx}"),
                    row.get(f"par{p_idx}"),
                    prop_ids,
                    prop_stat1,
                    stat_save_params,
                    skill_id_to_name,
                    skill_name_to_id,
                ))

            invfile = (row.get("invfile") or "").strip() or base["invfile"]
            sets.append({
                "file_index": cur_idx,
                "name": display_name,
                "set_name": set_name,
                "base_name": base["name"],
                "code": code,
                "class_id": base["class_id"],
                "invfile": invfile,
                "req_lvl": gic.parse_int_safe(row.get("lvl req"), base["req_lvl"]),
                "min_dmg": base["min_dmg"],
                "max_dmg": base["max_dmg"],
                "min_ac": base["min_ac"],
                "max_ac": base["max_ac"],
                "durability": base["durability"],
                "no_durability": base["no_durability"],
                "mods": mods,
            })

    sets.sort(key=lambda s: (s["set_name"].lower(), s["name"].lower()))
    return sets


def main() -> None:
    tbl = load_patchstring_tbl()
    print(f"Loaded patchstring.tbl: {len(tbl)} strings")
    prop_ids = gic.load_property_ids()
    prop_stat1 = load_prop_stat1()
    stat_save_params = load_stat_save_params()
    skill_id_to_name, skill_name_to_id, _ = gic.load_skills()
    item_types = gic.load_item_types()
    by_code, misc_rows = load_all_items(item_types, tbl)

    utility_groups = build_utility_groups(misc_rows)
    uniques = load_uniques(by_code, tbl, prop_ids, prop_stat1, stat_save_params, skill_id_to_name, skill_name_to_id)
    sets = load_sets(by_code, tbl, prop_ids, prop_stat1, stat_save_params, skill_id_to_name, skill_name_to_id)

    doc = {
        "schema_version": 1,
        "pd2_season": "Season 14",
        "gems_infusions": utility_groups["gems_infusions"],
        "runes": utility_groups["runes"],
        "misc": utility_groups["misc"],
        "maps": utility_groups["maps"],
        "uber_mats": utility_groups["uber_mats"],
        "uniques": uniques,
        "sets": sets,
    }

    OUTPUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    with OUTPUT_PATH.open("w", encoding="utf-8", newline="\n") as f:
        json.dump(doc, f, separators=(",", ":"))

    print(f"Generated {OUTPUT_PATH} ({OUTPUT_PATH.stat().st_size:,} bytes)")
    for k in ("gems_infusions", "runes", "misc", "maps", "uber_mats"):
        print(f"  {k:16s}: {len(utility_groups[k])} items")
    print(f"  uniques         : {len(uniques)} items")
    print(f"  sets            : {len(sets)} items")


if __name__ == "__main__":
    main()
