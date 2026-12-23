"""Writes Content/BrokenSky/Data/action_weapons.json: the eleven weapons of the action combat, each with ten active
skills (five a branch; he carries five of them on his keys) and sixteen passives. A passive's words are made here from its own numbers, so the two cannot differ.

    python Tools/Action/make_action_weapons.py          (from game/)

The kits (names, words, damage, cooldowns, clips and timing, passives) are read from kits.json; what a kit leaves alone
is the game's own, from classes.json and skill_trees.json. Nothing in a tree has to be learned before anything else.
Stats, conditions and events are read by Source/BrokenSky/Action/BSActionData.cpp, which refuses a word it does not know.
"""
import json, os, re

STATS = {
    "damage": "damage", "light": "light attack damage", "heavy": "heavy attack damage", "skill": "skill damage",
    "crit": "critical chance", "crit_damage": "critical damage", "speed": "attack speed", "stamina": "maximum stamina",
    "stamina_regen": "stamina recovery", "dodge_cost": "dodge stamina cost", "block_cost": "stamina lost when blocking",
    "block": "damage blocked", "health": "maximum health", "move": "movement speed", "steal": "of damage dealt returned as health",
    "cooldown": "skill cooldowns", "head": "headshot damage", "back": "damage from behind", "taken": "damage taken",
    "heal": "healing done", "reach": "attack reach", "draw": "charge speed",
}
WHEN = {
    "": "", "held": " against slowed, rooted or stunned foes", "low": " against foes below 35% health", "full": " against foes above 95% health",
    "far": " beyond 15 m", "near": " within 5 m", "self_low": " while you are below 40% health", "dodged": " for 3 s after a dodge",
    "swapped": " for 5 s after a weapon swap", "fresh": " while above 80% stamina", "blocking": " while blocking",
}
EVENTS = {
    "light": "Light attack hits", "heavy": "Heavy attack hits", "skill": "Skill hits", "crit": "Critical hits", "head": "Headshots",
    "back": "Hits from behind", "kill": "Kills", "dodge": "Dodging", "block": "Blocking a hit", "parry": "A perfect block", "swap": "Swapping to this weapon",
    "heal": "Healing",
}
NAMES = {}
# How heavily a melee weapon's blows bite: the pause and the camera's shake as they land, a sword's being 1.
WEIGHT = {"wp_greatsword": 1.3, "wp_twin_blades": 0.75, "wp_fists": 0.85, "wp_katana": 0.95}

def pct(v):
    return "%+g%%" % round(v * 100, 1)

def words(p):
    out = []
    for m in p.get("mods", []):
        of = (" of " + NAMES[m["skill"]]) if m.get("skill") else ""
        if m["stat"] == "steal":
            out.append("%g%% %s%s%s." % (round(m["add"] * 100, 1), STATS["steal"], of, WHEN[m.get("when", "")]))
        elif m["stat"] == "cooldown" and of:
            out.append("%s cooldown%s." % (pct(m["add"]), of))
        elif m["stat"] == "skill" and of:
            out.append("%s damage%s%s." % (pct(m["add"]), of, WHEN[m.get("when", "")]))
        else:
            out.append("%s %s%s%s." % (pct(m["add"]), STATS[m["stat"]], of, WHEN[m.get("when", "")]))
    for r in p.get("on", []):
        gives = []
        if r.get("heal"): gives.append("restore %g%% health" % round(r["heal"] * 100, 1))
        if r.get("stamina"): gives.append("restore %g stamina" % r["stamina"])
        if r.get("cooldown"): gives.append("cut your skill cooldowns by %g s" % r["cooldown"])
        if r.get("slow"): gives.append("slow the foe by %g%% for %g s" % (round((1 - r["slow"]) * 100), r["slow_s"]))
        if r.get("buff"): gives.append("give %s %s for %g s" % (pct(r["add"]), STATS[r["buff"]], r["seconds"]))
        if r["event"] in ("parry", "block", "dodge", "swap", "heal"):   # one thing does it, not many
            gives = [g.replace(" ", "s ", 1) for g in gives]
        wait = " (once every %g s)" % r["every"] if r.get("every") else ""
        out.append("%s%s %s%s." % (EVENTS[r["event"]], " with " + NAMES[r["skill"]] if r.get("skill") else "", " and ".join(gives), wait))
    for s in p.get("set", []):
        out.append(s["words"])
    return " ".join(out)

def m(stat, add, when="", skill=None):
    d = {"stat": stat, "add": add}
    if when: d["when"] = when
    if skill: d["skill"] = skill
    return d

def on(event, **k):
    return dict(event=event, **k)

# What a passive's picture says: the thing it changes.
ICONS = {"damage": "icon_blessing_might", "crit": "icon_skill_keen_eye", "crit_damage": "icon_skill_six_cuts", "heavy": "icon_skill_ringing_blow",
         "light": "icon_skill_strike", "speed": "icon_item_whetstone", "draw": "icon_skill_drawn_shot", "head": "icon_skill_aimed_shot",
         "back": "icon_item_nightrose_daggers", "steal": "icon_item_potion_red", "taken": "icon_item_breastplate", "health": "icon_blessing_vigour",
         "block": "icon_item_shield", "block_cost": "icon_item_shield", "dodge_cost": "icon_skill_swift_step", "move": "icon_item_couriers_boots",
         "stamina_regen": "icon_skill_rest", "heal": "icon_skill_mend", "cooldown": "icon_item_hourglass_lyre_staff", "skill": "icon_blessing_dreamer_power",
         "reach": "icon_skill_attack", "kill": "icon_item_tusk", "parry": "icon_skill_shield_bash", "ward": "icon_skill_ward"}

def p(name, *what, icon=None):
    first = what[0]
    icon = icon if icon and icon.startswith("icon_act_") else ICONS.get(first.get("stat") or first.get("event") or "ward", icon or "icon_skill_attack")
    d = {"name": name, "icon": icon}
    for w in what:
        d.setdefault("mods" if "stat" in w else "on" if "event" in w else "set", []).append(w)
    return d

def change(skill, words_, **fields):
    return {"skill": skill, "words": words_, "fields": fields}

G, S, B, A = "icon_skill_guard", "icon_item_sword", "icon_item_bow", "icon_skill_aimed_shot"

def made(like, name, icon, does, how, cooldown_s, fields, looks=None, **move):
    """A skill of this file's own: like is the game's skill whose clip, effect and sound it has (looks: another row's effect and sound)."""
    return dict(like=like, looks=looks or like, name=name, icon=icon, does=does, fields=dict(fields, cooldown_s=cooldown_s), move=dict(how=how, **move))

def picture_of(q, pieces, pictures):
    """A passive's picture: its own if it has one, then its skill's, then what the thing it changes has."""
    own = X + "passive_" + "".join(c if c.isalnum() else "_" for c in q["name"].lower())
    skill = next((w["skill"] for w in q.get("mods", []) + q.get("set", []) if w.get("skill")), None)
    if own in pieces: return own
    if skill and pictures.get(skill, "").startswith(X): return pictures[skill]
    return q["icon"] if q["icon"] in pieces else WAITING

I, K, X = "icon_item_", "icon_skill_", "icon_act_"   # X: pictures still to come; until ui_kit.json has one, WAITING stands in for it
WAITING = "icon_skill_attack"
# The New World kits (kits.json) bring their own skills; these are the ones that have not been made over yet.
MADE = {
 # Musket
 "wa_butt_stroke": made("sk_shield_rush", "Butt Stroke", X + "butt_stroke", "The heavy end of the musket to the head. Stuns for a second and a half.", "arc", 13,
    dict(damage=[11, 14], stun_s=1.5, max_targets=1), windup_s=0.24, total_s=0.65, clip="GreatSwing", arc=80, reach=240),
 "wa_fall_back": made("sk_leap_back", "Fall Back", X + "fall_back", "Leaps six metres back, out of any hold.", "self", 12,
    dict(move_cm=-600, frees_holds=True), windup_s=0.0, total_s=0.5, clip="LeapBack"),
 # Fists
 "wa_haymaker": made("sk_ringing_blow", "Haymaker", X + "haymaker", "A punch with the whole body behind it. Throws the enemy back.", "arc", 10,
    dict(damage=[27, 33], knockback_cm=350, max_targets=1), windup_s=0.36, total_s=0.85, clip="HookPunch", arc=60, reach=230, step_cm=130),
 "wa_rapid_jabs": made("sk_low_cut", "Rapid Jabs", X + "rapid_jabs", "Six fast jabs.", "flurry", 12,
    dict(damage=[6, 8], hits=6, max_targets=2), windup_s=0.12, total_s=1.05, clip="PunchLeft", clips=["PunchLeft", "PunchRight"], arc=70, reach=220),
 "wa_uppercut": made("sk_low_cut", "Uppercut", X + "uppercut", "Up under the chin. Stuns for a second and a half.", "arc", 14,
    dict(damage=[14, 18], stun_s=1.5, max_targets=1), windup_s=0.26, total_s=0.6, clip="PunchRight", arc=60, reach=220),
 "wa_ground_slam": made("sk_shield_toll", "Ground Slam", X + "ground_slam", "Both fists into the ground: everyone within 4.5 m is hurt and slowed for 3 seconds.", "ring", 16,
    dict(damage=[17, 21], radius_cm=450, slow=0.55, slow_s=3), windup_s=0.42, total_s=0.9, clip="GreatChop"),
 "wa_rib_breaker": made("sk_low_cut", "Rib Breaker", X + "rib_breaker", "A hook to the side that slows by 40% for 5 seconds.", "arc", 9,
    dict(damage=[16, 20], slow=0.6, slow_s=5, max_targets=1), windup_s=0.28, total_s=0.6, clip="PunchLeft", arc=70, reach=220),
 "wa_flying_fist": made("sk_shield_rush", "Flying Fist", X + "flying_fist", "Leaps nine metres ahead, fist first.", "rush", 10,
    dict(damage=[15, 19]), windup_s=0.06, total_s=0.4, clip="PunchRight", rush_cm=900),
 "wa_palm_wave": made("sk_dawn_spark", "Palm Wave", X + "palm_wave", "A blow of the open hand that flies 20 m.", "shot", 8,
    dict(damage=[17, 21], range_cm=2000), windup_s=0.26, total_s=0.6, clip="PunchLeft", speed=4200, range=2200),
 "wa_inner_calm": made("sk_stand_fast", "Inner Calm", X + "inner_calm", "A shell that soaks up damage worth a fifth of your health, for 8 seconds.", "self", 24,
    dict(absorb_share_of_max=0.2, duration_s=8), windup_s=0.12, total_s=0.4, clip="StandFast"),
 "wa_battle_trance": made("sk_stand_fast", "Battle Trance", X + "battle_trance", "For 8 seconds everything you do hurts 20% more.", "self", 25,
    dict(damage_done_multiplier=1.2, duration_s=8), windup_s=0.1, total_s=0.35, clip="StandFast"),
 "wa_turning_fist": made("sk_shield_toll", "Turning Fist", X + "turning_fist", "Turns with both arms out: everyone within 3.5 m is hit and thrown back.", "ring", 13,
    dict(damage=[14, 18], radius_cm=350, knockback_cm=300), windup_s=0.26, total_s=0.65, clip="GreatSpin"),
}
# The game's own skills that would share a picture with another get one of their own here.
OWN_ICONS = {"sk_anchor_shot": I + "bowstring", "sk_high_volley": I + "whitestag_bow", "sk_rune_ring": I + "runestone", "sk_first_light": I + "lantern",
             "sk_low_cut": I + "ringhook_knives", "sk_turning_blades": I + "starsickle_knives", "sk_thrown_pair": I + "knives"}

WEAPONS = [
 dict(id="wp_sword_shield", weapon_class="cl_knight", name="Sword and Shield", icon="icon_item_sword", basic="sk_hew", right="block",
  light=dict(clip="Attack1H", hit_s=0.27, total_s=0.58, factor=0.75, arc=100, reach=240, chain=[
    dict(clip="SwordCutA", hit_s=0.23, total_s=0.52, factor=0.75, step_cm=50),
    dict(clip="SwordCutB", hit_s=0.23, total_s=0.52, factor=0.72, arc=120, step_cm=50),
    dict(clip="SwordCutC", hit_s=0.42, total_s=0.95, factor=1.35, arc=100, reach=260, step_cm=100, knockback=90)]), heavy=dict(clip="Attack2H", hold_at_s=0.34, raise_s=0.22, draw_s=0.7, hit_s=0.16, total_s=0.6, factor=2.4, arc=120, reach=270, knockback=60),
  block=dict(share=0.75, cost=0.9, angle=150)),
 dict(id="wp_bow", weapon_class="cl_archer", name="Longbow", icon="icon_item_bow", basic="sk_quick_shot", right="aim",
  light=dict(clip="Shoot", hit_s=0.24, total_s=0.58, factor=0.8, range=5000, speed=6500), heavy=dict(clip="ShootHeld", from_press=True, hold_at_s=1.42, raise_s=0.24, draw_s=0.85, hit_s=0.06, total_s=0.36, factor=2.2, range=6500, speed=9000)),
 dict(id="wp_rune_staff", weapon_class="cl_mage", name="Rune Staff", icon="icon_item_staff", basic="sk_rune_bolt", right="aim",
  light=dict(clip="Cast", hit_s=0.28, total_s=0.6, factor=0.5, range=4000, speed=4200), heavy=dict(clip="Cast", hold_at_s=0.5, raise_s=0.25, draw_s=0.75, hit_s=0.14, total_s=0.55, factor=1.5, range=4500, speed=4800, burst=180)),
 dict(id="wp_light_crook", weapon_class="cl_mender", name="Light Crook", icon="icon_item_curlwood_crook", basic="sk_dawn_spark", right="aim",
  light=dict(clip="Cast", hit_s=0.26, total_s=0.56, factor=0.85, range=3500, speed=4500), heavy=dict(clip="Cast", hold_at_s=0.5, raise_s=0.25, draw_s=0.7, hit_s=0.14, total_s=0.55, factor=2.5, range=4000, speed=5000, burst=150)),
 dict(id="wp_twin_blades", weapon_class="cl_skirmisher", name="Twin Blades", icon="icon_item_knives", basic="sk_twin_cut", right="block",
  light=dict(clip="Attack1HTwin", hit_s=0.2, total_s=0.42, factor=0.6, arc=90, reach=210, chain=[
    dict(hit_s=0.2, total_s=0.38, factor=0.58, step_cm=35),
    dict(clip="TwinLeft", hit_s=0.18, total_s=0.38, factor=0.58, step_cm=35),
    dict(clip="TwinCross", hit_s=0.34, total_s=0.68, factor=1.0, arc=150, reach=240, step_cm=110, knockback=60)]), heavy=dict(clip="Attack1HTwin", hold_at_s=0.22, raise_s=0.15, draw_s=0.5, hit_s=0.13, total_s=0.48, factor=1.9, arc=110, reach=240),
  block=dict(share=0.45, cost=1.2, angle=120)),
 # The four below stand on classes of their own, each a copy of the game's class "class_like" with one basic skill (basic_like by another name).
 dict(id="wp_spear", weapon_class="cl_lancer", class_like="cl_knight", name="Spear", icon="icon_item_ashwood_spear", basic="sk_spear_jab", basic_like="sk_hew", basic_name="Spear Thrust", right="block",
  light=dict(clip="SpearThrust", hit_s=0.27, total_s=0.6, factor=0.72, arc=55, reach=350, chain=[
    dict(hit_s=0.25, total_s=0.54, factor=0.7, step_cm=30),
    dict(clip="GreatSwing", hit_s=0.34, total_s=0.64, factor=0.7, arc=150, reach=310),
    dict(hit_s=0.32, total_s=0.8, factor=1.25, arc=50, reach=390, step_cm=130, knockback=110)]), heavy=dict(clip="SpearThrust", hold_at_s=0.24, raise_s=0.2, draw_s=0.7, hit_s=0.14, total_s=0.6, factor=2.3, arc=50, reach=400, knockback=80),
  block=dict(share=0.6, cost=1.0, angle=130)),
 dict(id="wp_greatsword", weapon_class="cl_greatblade", class_like="cl_knight", name="Greatsword", icon="icon_item_wayfarers_greatsword", basic="sk_great_cut", basic_like="sk_hew", basic_name="Great Cut", right="block",
  hold_clip="GreatHold", hold_left_cm=-16, light=dict(clip="GreatSwing", hit_s=0.4, total_s=0.86, factor=1.15, arc=130, reach=320, chain=[
    dict(hit_s=0.38, total_s=0.78, factor=1.1, step_cm=50),
    dict(clip="GreatSpin", hit_s=0.3, total_s=0.74, factor=1.0, arc=200, step_cm=30),
    dict(clip="GreatChop", hit_s=0.44, total_s=1.05, factor=1.9, arc=80, reach=340, step_cm=100, knockback=150)]), heavy=dict(clip="GreatChop", hold_at_s=0.13, raise_s=0.25, draw_s=0.9, hit_s=0.2, total_s=0.8, factor=3.1, arc=100, reach=340, knockback=120),
  block=dict(share=0.65, cost=1.0, angle=130)),
 dict(id="wp_musket", weapon_class="cl_musketeer", class_like="cl_archer", name="Musket", icon="icon_item_rimwatch_musket", basic="sk_musket_shot", basic_like="sk_quick_shot", basic_name="Musket Shot", basic_looks="sk_musket_shot", right="aim", aim_clip="MusketAim",
  hold_clip="MusketHold", hold_left_cm=28, zoom_most=3, light=dict(clip="MusketShoot", hit_s=0.07, total_s=1.35, factor=1.7, range=7000, speed=14000, after="MusketReload", after_s=0.4), heavy=dict(clip="MusketAim", from_press=True, hold_at_s=0.1, raise_s=0.14, draw_s=0.9, hit_s=0.04, total_s=1.45, factor=3.3, range=8000, speed=16000, loose="MusketShoot", after="MusketReload", after_s=0.4)),
 dict(id="wp_katana", weapon_class="cl_ronin", class_like="cl_knight", name="Katana", icon="icon_item_ronins_katana", basic="sk_katana_cut", basic_like="sk_hew", basic_name="Katana Cut", right="block",
  hold_clip="KatanaStance", hold_sheathed=True, light=dict(clip="KatanaChain1", hit_s=0.26, total_s=0.56, factor=0.8, arc=115, reach=290, chain=[
    dict(factor=0.8),
    dict(factor=0.8),
    dict(factor=1.45, arc=75, reach=310, knockback=90)]), heavy=dict(raise_s=0.2, draw_s=0.65, factor=2.6, arc=55, reach=370, knockback=60),
  block=dict(share=0.6, cost=1.0, angle=130)),
 dict(id="wp_fists", weapon_class="cl_brawler", class_like="cl_skirmisher", name="Fists", icon="icon_item_watchmans_gloves", basic="sk_fist_jab", basic_like="sk_twin_cut", basic_name="Jab", right="block",
  light=dict(clip="PunchRight", hit_s=0.19, total_s=0.4, factor=0.58, arc=80, reach=200, chain=[
    dict(hit_s=0.19, total_s=0.36, factor=0.55, step_cm=30),
    dict(clip="PunchLeft", hit_s=0.17, total_s=0.35, factor=0.55, step_cm=30),
    dict(clip="HookPunch", hit_s=0.26, total_s=0.62, factor=1.0, arc=100, reach=220, step_cm=90, knockback=90)]), heavy=dict(clip="PunchRight", hold_at_s=0.36, raise_s=0.16, draw_s=0.5, hit_s=0.12, total_s=0.5, factor=2.0, arc=80, reach=220, knockback=80),
  block=dict(share=0.5, cost=1.1, angle=130),
  skills={}, a=("Iron Knuckles", ["wa_haymaker", "wa_rapid_jabs", "wa_uppercut", "wa_ground_slam", "wa_rib_breaker"], [
    p("Hard Hands", m("light", 0.12)), p("Fast Hands", m("speed", 0.08)),
    p("Knockout", m("skill", 0.20, skill="wa_haymaker")), p("Seven, Eight", change("wa_rapid_jabs", "Rapid Jabs lands eight blows instead of six.", hits=8)),
    p("Beat Them Down", m("damage", 0.12, "held")), p("Heavy Fists", m("heavy", 0.15)),
    p("Down and Out", m("damage", 0.15, "low")), p("Prizefighter", on("crit", stamina=12, every=1), m("crit", 0.06))]),
  b=("Flowing Water", ["wa_flying_fist", "wa_palm_wave", "wa_inner_calm", "wa_battle_trance", "wa_turning_fist"], [
    p("Light Feet", m("move", 0.04)), p("Weave", m("dodge_cost", -0.20)),
    p("Roll With It", m("taken", -0.06)), p("Open Palm", m("skill", 0.20, skill="wa_palm_wave")),
    p("Even Breath", m("stamina_regen", 0.15)), p("Counterpunch", on("parry", buff="damage", add=0.25, seconds=4)),
    p("Slip and Strike", m("damage", 0.20, "dodged")), p("Second Heart", m("steal", 0.03), on("kill", heal=0.06))])),
 dict(id="wp_fire_staff", weapon_class="cl_pyromancer", class_like="cl_mage", name="Fire Staff", icon="icon_item_cinder_staff", basic="sk_fire_bolt", basic_like="sk_rune_bolt", basic_name="Fire Bolt", basic_looks="sk_fire_bolt", right="aim",
  light=dict(clip="Cast", hit_s=0.28, total_s=0.62, factor=0.55, range=4000, speed=4000), heavy=dict(clip="Cast", hold_at_s=0.5, raise_s=0.25, draw_s=0.85, hit_s=0.14, total_s=0.6, factor=1.6, range=4500, speed=3600, burst=260)),
]

# Where each stands in its branch: (row, column). The skills above, the passives under them; any may be learned at any time.
SKILL_AT = [(0, 0), (0, 1), (0, 2), (1, 0.5), (1, 1.5)]
PASSIVE_AT = [(2, 0), (2, 1), (2, 2), (3, 0), (3, 1), (3, 2), (4, 0.5), (4, 1.5)]

def put_kit(w, kit):
    """A weapon's New World kit laid over its base: its own clips and times for the row and the heavy attack, its skills and passives."""
    for blow, new in zip(w["light"].get("chain", []), kit.get("chain", [])): blow.update(new)
    if kit.get("chain"): w["light"].update(clip=kit["chain"][0]["clip"], hit_s=kit["chain"][0]["hit_s"], total_s=kit["chain"][0]["total_s"])
    w["heavy"].update(kit.get("heavy", {}))
    for k, v in kit["skills"].items():
        MADE[k] = dict(v, plain=True)
    w["skills"] = {}
    w["a"], w["b"] = [(kit["branches"][i], kit["order"][i * 5:i * 5 + 5], kit["passives"][i]) for i in (0, 1)]

def main():
    kits = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "kits.json"), encoding="utf-8"))["kits"]
    for w in WEAPONS:
        if w["id"] in kits: put_kit(w, kits[w["id"]])
    for v in MADE.values():   # no skill strikes a whole crowd, stuns or holds longer than this: a hundred against a hundred
        f = v["fields"]
        if v["move"]["how"] in ("ring", "arc", "flurry", "line", "ground", "burst"): f["max_targets"] = min(f.get("max_targets", 5), 3 if f.get("stun_s") or f.get("root_s") else 8 if f.get("damage_per_s", 99) < 5 else 5)
        for k, most in (("stun_s", 1.5), ("root_s", 2.0)):
            if k in f: f[k] = min(f[k], most)
    here = os.path.dirname(os.path.abspath(__file__))
    data = os.path.join(here, "..", "..", "Content", "BrokenSky", "Data")
    known = {}
    for c in json.load(open(os.path.join(data, "classes.json"), encoding="utf-8"))["classes"]:
        for s in c["skills"]: known[s["id"]] = s["name"]
    for c in json.load(open(os.path.join(data, "skill_trees.json"), encoding="utf-8"))["classes"]:
        for n in c["nodes"]:
            if n["kind"] == "skill": known[n["id"]] = n["name"]
    known.update({k: v["name"] for k, v in MADE.items()})
    NAMES.update(known)
    config = open(os.path.join(here, "..", "..", "Source", "BrokenSky", "UI", "BSUISettings.cpp"), encoding="utf-8").read()
    pictures = dict(re.findall(r'SkillIcons\.Add\(TEXT\("(\w+)"\), TEXT\("(\w+)"\)\)', config))   # the last word counts, as in the game
    pictures.update(OWN_ICONS)
    pictures.update({k: v["icon"] for k, v in MADE.items()})
    pieces = {x["id"] for x in json.load(open(os.path.join(data, "ui_kit.json"), encoding="utf-8"))["pieces"]}
    out, used, waiting = [], {}, []
    for w in WEAPONS:
        nodes, moves, own = [], dict(w["skills"]), {}
        for branch, (title, skills, passives) in enumerate((w["a"], w["b"])):
            assert len(passives) == 8 and len(skills) == 5
            short = w["id"][3:] + "_" + "ab"[branch]
            for s, (row, col) in zip(skills, SKILL_AT):
                if pictures[s].startswith(X) and pictures[s] not in pieces:
                    waiting.append(pictures[s])
                    pictures[s] = WAITING
                else:
                    assert pictures[s] in pieces and pictures[s] not in used, (s, pictures[s], used.get(pictures[s]))
                    used[pictures[s]] = s
                nodes.append({"id": s, "kind": "active", "icon": pictures[s], "branch": branch, "row": row, "column": col})
                if s in MADE:
                    moves[s] = MADE[s]["move"]
                    own[s] = {k: MADE[s][k] for k in ("like", "looks", "name", "does", "fields")}
            for i, (q, (row, col)) in enumerate(zip(passives, PASSIVE_AT)):
                n = {"id": "ps_%s_%d" % (short, i + 1), "kind": "passive", "name": q["name"], "does": q.get("does") or words(q), "icon": q["icon"] if q.get("does") and q["icon"] in pieces else picture_of(q, pieces, pictures), "branch": branch, "row": row, "column": col}
                for k in ("mods", "on"):
                    if k in q: n[k] = q[k]
                if "set" in q: n["set"] = [{"skill": x["skill"], "fields": x["fields"]} for x in q["set"]]
                nodes.append(n)
        assert len([n for n in nodes if n["kind"] == "active"]) == 10 and len([n for n in nodes if n["kind"] == "passive"]) == 16
        assert set(moves) == {n["id"] for n in nodes if n["kind"] == "active"}
        w["weight"] = WEIGHT.get(w["id"], 1.0)
        out.append({k: w[k] for k in ("id", "weapon_class", "class_like", "name", "icon", "basic", "basic_like", "basic_name", "basic_looks", "right", "weight", "aim_clip", "hold_clip", "hold_left_cm", "hold_sheathed", "zoom_most", "light", "heavy", "block") if k in w}
                   | {"skills": moves, "made": own, "branches": [w["a"][0], w["b"][0]], "nodes": nodes})
    doc = {"what": "World Reborn Online: the weapons of the action combat. Written by Tools/Action/make_action_weapons.py; change it there.",
           "rules": {"start_points": 3, "max_mastery": 14, "first_xp": 150, "xp_growth": 1.2, "xp_per_damage": 1.0, "xp_per_kill": 30,
                     "stamina": 100, "stamina_regen": 26, "stamina_wait_s": 0.8, "dodge_cost": 30, "dodge_s": 0.6, "dodge_cm": 600, "dodge_safe_from_s": 0.03, "dodge_safe_to_s": 0.42,
                     "sprint_share": 1.5, "sprint_cost": 12,
                     "heavy_cost": 15, "heavy_hold_s": 0.22, "buffer_s": 0.3, "swap_s": 0.35, "swap_wait_s": 0.8, "perfect_block_s": 0.25, "parry_stun_s": 1.2,
                     "head_multiplier": 1.5, "back_multiplier": 1.2, "combo": [1.0, 1.1, 1.35], "combo_keep_s": 0.9},
           "weapons": out}
    path = os.path.normpath(os.path.join(data, "action_weapons.json"))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(doc, f, ensure_ascii=False, indent=1)
    print("pictures still to come:", len(waiting), " ".join(waiting))
    print(path, sum(len(w["nodes"]) for w in out), "nodes")
    for w in out:
        for n in w["nodes"]:
            if n["kind"] == "passive": print("  %-18s %-22s %s" % (w["name"], n["name"], n["does"]))

main()
