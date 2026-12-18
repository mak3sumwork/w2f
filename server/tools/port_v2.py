#!/usr/bin/env python3
"""Converts the Roblox build's rules data (w2f-roblox/tools/data_src/*.json, the CURRENT design) into server/data/v2/*.json.

Same rules as w2f-roblox/tools/convert_data.luau, so the C++ engine reads exactly what the Luau engine read:
  * seconds -> ticks (30 per second, halves round up): effect fields duration / waveInterval / overhealShield / stepDuration /
    maxDuration / delay / linger, an ability's `cast` (-> castTicks, default 15), a pilot's wreckStun, a module's duration,
    and every modifier key ending in `Seconds` (-> `...Ticks`).
  * finished items carry the sum of their components' stats; emblems none.
  * specials get cost 0 and no traits (they are never in the pool).
Champion ids become the C++ ids (models, rigs, art and the UE client key on them); every place that names a champion id
(effect allyStrike, mods allyTakedownFrom / allyCastFrom) is remapped too. Item ids stay as they are.

Usage: python3 tools/port_v2.py [path/to/w2f-roblox]   (run from server/)
"""
import json
import math
import os
import sys

ROBLOX = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser("~/W2F/w2f-roblox")
SRC = os.path.join(ROBLOX, "tools", "data_src")
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "v2")

# Design changes made after the port (the Roblox data_src still has the old version; tests/data/v2_parity/data keeps the
# data the Luau engine ran, so the parity fixture never changes):
#   * Najmi prototypes: ONE version each (user 2026-12-18): the old tier III numbers, ids 102/106/110/114/118/122.
PROTOTYPES_ONE_VERSION = True
#   * Najmi's sides (user 2026-12-17, ROSTER_V2 "Najmi"): which side's cash-out gives each prototype.
NAJMI_SIDES = {"Pulsar Core": "Win", "Nebula Veil": "Win", "Star Map": "Win",
               "Supernova Shard": "Lose", "Cosmic Loom": "Lose", "Gravity Lens": "Lose"}
#   * trait ids (the CombatEvent stream and the UE client name traits by id): the old data/traits.json ids where the name
#     exists there, new ids appended for the traits it never had.
TRAIT_IDS = {"Helios": 1, "Phaisa": 2, "Hexagon": 3, "Selini": 6, "Najmi": 7, "Coregons": 8, "Assassin": 9, "Bastion": 10,
             "Bruiser": 11, "Sorcerer": 12, "Marksman": 13, "Mystic": 14, "Duelist": 15, "Nature": 17, "Hexa": 18,
             "Omnilium": 20, "Blade Brothers": 21}

# Roblox id -> C++ id (TASKS.md A1). Specials: Stonebark, Blossom, Protector, Vyolith, Phaisa Queen.
IDS = {
    101: 9019, 102: 9017, 103: 9008, 104: 9025, 105: 9014, 106: 9018, 107: 9046, 108: 9047,
    201: 9049, 202: 9009, 203: 9048, 204: 9022, 205: 9016, 206: 9024, 207: 9020, 208: 9021,
    301: 9002, 302: 9003, 303: 9005, 304: 9015, 305: 9010, 306: 9050, 307: 9033,
    401: 9001, 402: 9029, 403: 9027, 404: 9011, 405: 9036, 406: 9052, 407: 9059, 408: 9007,
    501: 9038, 502: 9045, 503: 9006, 504: 9039, 505: 9012,
    901: 9110, 902: 9111, 903: 9112, 904: 9041, 905: 9043,
}
CHAMPION_ID_MODS = ("allyTakedownFrom", "allyCastFrom")
SECONDS_FIELDS = ("duration", "waveInterval", "overhealShield", "stepDuration", "maxDuration", "delay", "linger")
DEFAULT_CAST_TICKS = 15


def ticks(v):
    if isinstance(v, list):
        return [ticks(x) for x in v]
    return int(math.floor(v * 30 + 0.5))


def remap(cid):
    if cid not in IDS:
        raise SystemExit(f"port_v2: no C++ id for Roblox champion {cid}")
    return IDS[cid]


def mods(m):
    if m is None:
        return None
    out = {}
    for k, v in m.items():
        if k.endswith("Seconds"):
            out[k[: -len("Seconds")] + "Ticks"] = ticks(v)
        elif k in CHAMPION_ID_MODS:
            out[k] = remap(v)
        else:
            out[k] = v
    return out


def effect(e):
    out = dict(e)
    for f in SECONDS_FIELDS:
        if f in e:
            out[f] = ticks(e[f])
    for f in ("effects", "fallback"):
        if f in e:
            out[f] = [effect(x) for x in e[f]]
    if "allyStrike" in e:
        out["allyStrike"] = remap(e["allyStrike"])
    return out


def ability(a):
    if a is None:
        return None
    out = {"name": a["name"], "trigger": a["trigger"],
           "castTicks": ticks(a["cast"]) if "cast" in a else DEFAULT_CAST_TICKS,
           "effects": [effect(x) for x in a.get("effects", [])]}
    for k in ("recastOnKill", "channel", "interruptible"):
        if k in a:
            out[k] = a[k]
    if a.get("cycle"):
        out["cycle"] = [{"name": p["name"], "effects": [effect(x) for x in p["effects"]]} for p in a["cycle"]]
    return out


def champion(c, special=False):
    out = {"id": remap(c["id"]), "name": c["name"], "cost": 0 if special else c["cost"], "role": c.get("role"),
           "traits": [] if special else list(c["traits"]),
           "hp": c["hp"], "ad": c["ad"], "armor": c["armor"], "mr": c["mr"], "attackSpeed": c["attackSpeed"],
           "range": c["range"], "mana": c["mana"]}
    if c.get("ability"):
        out["ability"] = ability(c["ability"])
    if c.get("passive"):
        out["passive"] = mods(c["passive"])
    if c.get("pilot"):
        p = c["pilot"]
        out["pilot"] = {"healthPercent": p["healthPercent"], "classes": p["classes"], "wreckStun": ticks(p["wreckStun"])}
    if special:
        out["special"] = c["special"]
        if c.get("slots"):
            out["slots"] = c["slots"]
    if c.get("unsupported"):
        raise SystemExit(f"port_v2: {c['name']} still has unsupported parts: {c['unsupported']}")
    return out


def main():
    os.makedirs(OUT, exist_ok=True)
    src = json.load(open(os.path.join(SRC, "champions.json")))
    champs = {"champions": [champion(c) for c in src["champions"]],
              "specials": [champion(c, True) for c in src.get("specials", [])]}

    traits_src = json.load(open(os.path.join(SRC, "traits.json")))["traits"]
    traits = []
    for t in traits_src:
        tiers = []
        for tier in t.get("tiers", []):
            o = {}
            for scope in ("members", "team", "others"):
                if tier.get(scope) is not None:
                    o[scope] = mods(tier[scope])
            if tier.get("roles"):
                o["roles"] = {role: mods(m) for role, m in tier["roles"].items()}
            tiers.append(o)
        o = {"id": TRAIT_IDS[t["name"]], "name": t["name"], "kind": t["kind"], "breakpoints": t["breakpoints"], "members": t["members"], "tiers": tiers}
        if t.get("unique"):
            o["unique"] = True
        if t.get("modules"):
            o["modules"] = [{k: (ticks(v) if k == "duration" else v) for k, v in m.items()} for m in t["modules"]]
        traits.append(o)

    isrc = json.load(open(os.path.join(SRC, "items.json")))
    stat_names = isrc["stats"]
    by_id = {}
    items = []

    def full(partial):
        partial = partial or {}
        for k in partial:
            if k not in stat_names:
                raise SystemExit(f"port_v2: unknown item stat {k}")
        return {s: partial.get(s, 0) for s in stat_names}

    for c in isrc["components"]:
        it = {"id": c["id"], "name": c["name"], "component": True, "stats": full(c.get("stats")), "kind": c.get("kind", "Component")}
        by_id[c["id"]] = it
        items.append(it)
    for i in isrc["items"]:
        stats = {s: sum(by_id[p]["stats"][s] for p in i["components"]) for s in stat_names}
        for p in i["components"]:
            if not by_id[p]["component"]:
                raise SystemExit(f"port_v2: item {i['id']} lists {p}, not a component")
        it = {"id": i["id"], "name": i["name"], "component": False, "components": i["components"], "stats": stats, "kind": "Item"}
        if i.get("effects"):
            it["effects"] = mods(i["effects"])
        items.append(it)
    for i in isrc.get("emblems", []):
        it = {"id": i["id"], "name": i["name"], "component": False, "components": i["components"], "stats": full({}), "kind": "Emblem"}
        if i.get("effects"):
            it["effects"] = mods(i["effects"])
        if i.get("trait"):
            it["trait"] = i["trait"]
        items.append(it)
    for i in isrc.get("prototypes", []):
        if PROTOTYPES_ONE_VERSION and i.get("tier") != 3:
            continue
        it = {"id": i["id"], "name": i["name"], "component": False, "stats": full(i.get("stats")), "kind": "Prototype"}
        if PROTOTYPES_ONE_VERSION:
            it["name"] = i["name"].removesuffix(" III")
        else:
            it["tier"] = i.get("tier")
        if it["name"] in NAJMI_SIDES:
            it["side"] = NAJMI_SIDES[it["name"]]
        if i.get("effects"):
            it["effects"] = mods(i["effects"])
        items.append(it)
    for i in isrc.get("consumables", []):
        items.append({"id": i["id"], "name": i["name"], "component": False, "stats": full(i.get("stats")), "kind": "Consumable"})
    items.sort(key=lambda x: x["id"])

    pve = json.load(open(os.path.join(SRC, "pve.json")))
    monsters = []
    for m in pve["monsters"]:
        o = {"id": m["id"], "name": m["name"], "cost": 0, "role": m.get("role"), "traits": [], "hp": m["hp"], "ad": m["ad"],
             "armor": m["armor"], "mr": m["mr"], "attackSpeed": m["attackSpeed"], "range": m["range"], "mana": m["mana"]}
        if m.get("ability"):
            o["ability"] = ability(m["ability"])
        monsters.append(o)

    def drops(lines):
        if lines is None:
            return None
        return [{k: v for k, v in {"type": d["type"], "weight": d.get("weight", 0), "count": d.get("count", 1),
                                    "minGold": d.get("minGold"), "maxGold": d.get("maxGold"), "costs": d.get("costs"),
                                    "items": d.get("items")}.items() if v is not None} for d in lines]

    encounters = []
    for e in pve["encounters"]:
        o = {"id": e["id"], "name": e["name"], "stage": e.get("stage", 0), "round": e.get("round", 0),
             "units": [{"monster": u["monster"], "star": u.get("star", 1), "x": u["x"], "y": u["y"]} for u in e["units"]],
             "guaranteedDrops": drops(e.get("guaranteedDrops", []))}
        if e.get("drops") is not None:
            o["drops"] = drops(e["drops"])
        encounters.append(o)

    header = "GENERATED by server/tools/port_v2.py from w2f-roblox/tools/data_src. Edit the source, then run it again."
    def write(name, obj):
        obj = {"_generated": header, **obj}
        with open(os.path.join(OUT, name), "w") as f:
            json.dump(obj, f, indent=1, sort_keys=False)
            f.write("\n")

    write("champions.json", champs)
    write("traits.json", {"traits": traits})
    write("items.json", {"stats": stat_names, "items": items})
    write("pve.json", {"monsters": monsters, "defaultDrops": drops(pve["defaultDrops"]), "encounters": encounters})
    write("ids.json", {"championIds": {str(k): v for k, v in sorted(IDS.items())}})
    print(f"port_v2: {len(champs['champions'])} champions + {len(champs['specials'])} specials, {len(traits)} traits, "
          f"{len(items)} items, {len(monsters)} monsters, {len(encounters)} encounters -> {os.path.normpath(OUT)}")


if __name__ == "__main__":
    main()
