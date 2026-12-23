"""Writes Tools/Tests/action_combat.txt (the first five weapons and all the rules) and one action_kit_<weapon>.txt for each of the
weapons added since, from action_weapons.json. The kits' files are short and may run side by side. Run: python Tools/Action/make_action_test.py"""
import json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2].as_posix()
d=json.load(open(ROOT+'/Content/BrokenSky/Data/action_weapons.json',encoding='utf8'))
T=1.0; out=[]
def at(dt,*cmds):
    global T
    T=round(T+dt,2)
    for c in cmds: out.append(f"{T} {c}")
def say(s): out.append(f"\n# ---- {s}")
def foe(dist,kind='cr_furrow_boar',side=0):
    at(.3,"BSCombatClear"); at(.3,"BSActReset",f"BSCombatSpawn {kind} {dist} {side}"); at(.5,"BSActAim"); at(.15,"BSActAim","BSActMark")
out.append("""# World Reborn Online, the action combat (Source/BrokenSky/Action): camera, light and heavy attacks, dodge, block, two
# weapons, roll, charged heavies, all ten skills of each, the keys, passives, the races, and the switch back to the old combat.
# Written by Tools/Action/make_action_test.py. Nothing uses the real mouse.
# Run: pwsh -File Tools/run_game.ps1 -Test Tools/Tests/action_combat.txt -TimeoutSeconds 540""")
at(0,"BSCombatLog 1","BSActExpect on 0","BSAction 1"); at(.2,"BSTeleport -3000 -3000 100 180","BSLook 215 -8")
at(.2,"BSCombatLevel 8","BSBody human m cl_knight"); at(.6,"BSActExpect on 1","BSActStatus","BSActExpect weapon wp_sword_shield","BSActExpect learned 2","BSActExpect points 1")
at(.8,"shot action_01_shoulder")
say("Light attacks land near, and cut the air when nobody is in reach")
foe(190); at(.1,"BSAct light"); at(.45,"BSActExpect foe_hurt 1","BSActExpect target 1","shot action_02_light")
foe(900); at(0,"BSAct light"); at(.4,"BSActExpect foe_whole","BSActExpect swings 1")
say("A heavy attack costs stamina")
foe(190); at(.1,"BSAct draw"); at(.6,"BSActExpect phase draw","BSActCheck pose SwordShieldHeavyUpper","shot action_02b_charge"); at(1.0,"BSActExpect phase draw","BSActExpect foe_whole","BSActCheck charge 1","shot action_02c_full"); at(.05,"BSAct loose"); at(.35,"BSActExpect foe_hurt 18","BSActExpect stamina_below 95")
foe(190); at(.1,"BSAct heavy"); at(1.4,"BSActExpect foe_hurt 18")
say("A dodge cannot be hit; standing still can")
foe(190); at(.1,"BSActStruck"); at(.1,"BSActExpect hurt"); at(.2,"BSActReset","BSActMark","BSAct dodge"); at(.12,"BSActExpect phase dodge","BSActCheck pose Roll","BSActStruck"); at(.05,"BSActExpect whole","BSActExpect stamina_below 75"); at(.07,"shot action_02d_roll")
for t in (.08,.2,.32,.45,.6):
    at(1.2,"BSActReset","BSAct dodge"); at(t,f"shot action_02e_roll_{int(t*100):02d}")
say("Block: at once is perfect and takes nothing; later takes less, for stamina; behind the guard it lands")
foe(190); at(.1,"BSAct block"); at(.1,"BSActMark","BSActStruck"); at(.05,"BSActExpect whole"); at(.6,"BSActMark","BSActStruck"); at(.05,"BSActExpect hurt","BSActExpect stamina_below 98","shot action_03_block"); at(.1,"BSAct down")
say("The swap, and an arrow: body, then head")
at(.9,"BSAct swap"); at(.5,"BSActExpect weapon wp_bow","BSActExpect class cl_archer")
foe(1200); at(.1,"BSAct light"); at(.7,"BSActExpect foe_hurt 1")
for _ in range(6):
    # Near enough that the arrow is there before he nods; the aim follows his head as a player's would.
    # He faces the archer: from behind, the arrow meets his back before his head, and that is rightly no headshot.
    foe(600); at(.1,"BSActFace","BSActAim 1"); at(.1,"BSActFace","BSActAim 1","BSAct light")
    for _ in range(18): at(.02,"BSActFace","BSActAim 1")
    at(.5,"BSActExpect foe_hurt 1","BSActCheck tally")
at(.1,"BSActCheck heads 6")
say("The bow stays drawn, the arrow on the string, for as long as the button is held")
foe(1500); at(.1,"BSAct draw"); at(.35,"BSActExpect phase draw","BSActCheck pose ShootHeld","shot action_04a_nocked"); at(3,"BSActExpect phase draw","BSActCheck pose ShootHeld","BSActExpect swings 0","BSActCheck charge 1","shot action_04b_still"); at(.1,"BSActAim"); at(.1,"BSAct loose"); at(.6,"BSActExpect swings 1","BSActExpect foe_hurt 1")
foe(1200); at(.1,"BSAct draw"); at(.05,"BSAct loose"); at(.8,"BSActExpect swings 1","BSActExpect foe_hurt 1")
say("Aiming, and a full draw")
foe(1500); at(.1,"BSAct aim","BSAct draw"); at(.6,"BSActAim"); at(.6,"BSActExpect phase draw","shot action_04_draw","BSActAim"); at(.05,"BSAct loose"); at(.6,"BSActExpect foe_hurt 1","BSActExpect stamina_below 90","BSAct down")
say("Aimed past him, an arrow misses")
foe(1500); at(.05,"BSActTurn 25"); at(.1,"BSAct light"); at(.7,"BSActExpect foe_whole")
n=5
dist={'rush':450,'arc':180,'ring':180,'flurry':180,'shot':1200,'fan':700,'ground':900,'burst':900,'line':500}
still={'sk_quiet_ground','sk_first_light','wa_renewing_pool','sk_slip_step','wa_heavy_air'}   # they mend, or hurt too little to ask
holds={'sk_stonehold','wa_crippling_throw'}
def ten_skills(w):
    global n
    say(w['name']+": its ten skills")
    at(.3,"BSCombatClear"); at(6.6,f"BSWeapon 1 {w['id']}")
    at(.2,"BSActSlot 1"); at(1.0,f"BSActExpect weapon {w['id']}","BSMastery 14","BSLearn none","BSActSkills","BSActExpect learned 10","BSActExpect points 7")
    order=[x['id'] for x in w['nodes'] if x['kind']=='active']
    at(.1,*[f"BSActCheck on_key {x}" for x in order[:5]],*[f"BSActCheck off_key {x}" for x in order[5:]])
    for i,s in enumerate(order):
        how=w['skills'][s]['how']
        foe(200 if how in('self','friend') else 250 if s=='wa_lunging_cut' else dist[how])
        key=i%5+1
        at(.05,f"BSActKey {key} {s}",f"BSActCheck on_key {s}",f"BSAct skill {key}")
        at(.35 if s!="sk_mending_light" else 1.6,f"BSActExpect cooling {s}")
        late=1.3 if how not in('flurry','ground') else 2.4
        if s in holds: at(.7,"BSActCheck held"); late-=.7
        at(late)
        if how not in('self','friend') and s not in still and s!='sk_stonehold': at(0,"BSActExpect foe_hurt 1")
        if i in(0,3,6): at(0,f"shot action_{n:02d}_{w['id'][3:]}_{i+1}"); n+=1
for w in d['weapons'][:5]: ten_skills(w)
say("A passive is felt: the learned tree makes a light attack stronger than none (Power)")
at(.3,"BSCombatClear"); at(6.6,"BSWeapon 1 wp_fists","BSMastery 14","BSCombatSpawn cr_furrow_boar 3000 0"); at(.2,"BSLearn none","BSActExpect learned 0","BSActExpect points 17")
at(.2,"BSActPower none"); at(.1,"BSLearn ps_fists_b_1","BSLearn all","BSActExpect learned 17","BSActExpect points 0"); at(.2,"BSActPower more")
say("Any passive first, with nothing learned before it")
at(.2,"BSLearn none"); at(.1,"BSLearn ps_fists_b_8","BSActExpect learned 1","BSActCheck skill ps_fists_b_8")
say("The six races keep their own ability, on key 6")
for r in ['human','light_elf','dark_elf','orc','draconid','warpig']:
    at(.4,f"BSBody {r} m cl_knight"); at(.4,f"BSActExpect race {r}","BSActReset","BSActMark","BSAct skill 6"); at(.8,"BSActCheck key 6","BSActStatus")
say("The tree's window: learned with a click")
at(.5,"BSBody human m cl_knight"); at(.3,"BSWeapon 1 wp_sword_shield","BSMastery 12","BSLearn none","BSActSlot 1","BSUIWindow skills"); at(.6,"BSActSkills"); at(.3,"BSUIHover tree 0.36 0.19"); at(.4,"shot action_20_tree")
say("Back to the old combat")
at(.5,"BSUIWindow skills 0"); at(.3,"BSAction 0"); at(.5,"BSActExpect on 0"); at(.6,"shot action_21_old"); at(.5,"quit")
open(ROOT+'/Tools/Tests/action_combat.txt','w',newline='\n').write('\n'.join(out)+'\n'); print(T)

for w in d['weapons'][5:]:
    short=w['id'][3:]; ranged=w['light'].get('range',0)>0; far=1200 if ranged else 190
    T=1.0; n=5
    out=[f"""# World Reborn Online, the {w['name']} of the action combat: how it is held, its light and heavy attacks and its ten skills.
# Written by Tools/Action/make_action_test.py. Nothing uses the real mouse.
# Run: pwsh -File Tools/run_game.ps1 -Test Tools/Tests/action_kit_{short}.txt -TimeoutSeconds 180"""]
    at(0,"BSCombatLog 1","BSAction 1"); at(.2,"BSTeleport -3000 -3000 100 180","BSLook 215 -8"); at(.2,"BSCombatLevel 8","BSBody human m cl_knight")
    at(.8,f"BSWeapon 1 {w['id']}"); at(.2,"BSActSlot 1"); at(1.2,f"BSActExpect weapon {w['id']}",f"BSActExpect class {w['weapon_class']}",f"shot kit_{short}_held")
    say("Light attacks, a row of them")
    foe(far)
    for k in range(3):
        blow=(w['light'].get('chain') or [w['light']]*3)[k]
        at(.05,*(["BSActAim"] if k==0 or not ranged else [])); at(.05,"BSAct light"); at(blow['hit_s']*.9,f"shot kit_{short}_light{k+1}"); at(max(blow['total_s']-blow['hit_s']*.9,.1)*.5+.1,f"shot kit_{short}_light{k+1}b"); at(blow['total_s']*.5)
    at(.3,"BSActExpect foe_hurt 1","BSActExpect swings 3")
    say("The heavy attack is held as long as the button is")
    foe(far); at(.1,"BSAct draw"); at(1.6,"BSActExpect phase draw","BSActCheck pose "+w['heavy']['clip']+'Upper',"BSActCheck charge 1","BSActExpect foe_whole",f"shot kit_{short}_heavy"); at(.1,"BSActAim"); at(.05,"BSAct loose"); at(.1,f"shot kit_{short}_heavy2"); at(1.0,"BSActExpect foe_hurt 10")
    if w.get('aim_clip'):
        at(.8,"BSAct aim"); at(.4,"BSActCheck pose "+w['aim_clip']+'Upper',f"shot kit_{short}_aim"); at(.2,"BSAct down")
    elif w['right']=='block':
        foe(190); at(.1,"BSAct block"); at(.1,"BSActMark","BSActStruck"); at(.05,"BSActExpect whole"); at(.4,f"shot kit_{short}_block"); at(.1,"BSAct down")
    ten_skills(w)
    say("Put away, and its tree")
    at(.3,"BSCombatClear"); at(.3,"BSActReset","BSActSlot 0"); at(1.2,"BSLook 40 -8"); at(.4,f"shot kit_{short}_away")
    at(.2,"BSActSlot 1"); at(1.0,"BSUIWindow skills"); at(.8,f"shot kit_{short}_tree"); at(.5,"quit")
    open(ROOT+f'/Tools/Tests/action_kit_{short}.txt','w',newline='\n').write('\n'.join(out)+'\n'); print(short,T)

# The three blows of every melee weapon: a short file each, so they may run side by side.
for w in d['weapons']:
    chain=w['light'].get('chain')
    if not chain: continue
    short=w['id'][3:]; T=1.0; out=[f"""# World Reborn Online, the light attacks of the {w['name']}: three blows of their own in a row, the third the strongest.
# Written by Tools/Action/make_action_test.py. Nothing uses the real mouse.
# Run: pwsh -File Tools/run_game.ps1 -Test Tools/Tests/action_chain_{short}.txt -TimeoutSeconds 120"""]
    at(0,"BSCombatLog 1","BSAction 1"); at(.2,"BSTeleport -3000 -3000 100 180","BSLook 215 -8"); at(.2,"BSCombatLevel 8","BSBody human m cl_knight")
    at(.8,f"BSWeapon 1 {w['id']}"); at(.2,"BSActSlot 1"); at(1.2,f"BSActExpect weapon {w['id']}","BSActExpect blow 0")
    foe(230,'cr_furrow_boar')
    for k,b in enumerate(chain):
        at(.02,"BSActReset","BSActAim","BSActMark"); at(.03,"BSAct light"); at(b['hit_s']*.95,f"BSActExpect blow {k+1}",f"BSActCheck pose {b.get('clip',w['light']['clip'])}",f"shot chain_{short}_{k+1}"); at(.12,f"shot chain_{short}_{k+1}b","BSActExpect foe_hurt 1"); at(max(b['total_s']-b['hit_s']*.95-.12,.02)+(.3 if k==0 else .06))   # (the first picture of a run costs a moment)
    say("Left alone, the row runs out; a click too early waits its turn; nobody near, he steps in")
    at(1.1,"BSActExpect blow 0"); at(.1,"BSCombatClear"); at(.4,"BSWhere","BSActMark","BSAct light"); at(max(chain[0]['total_s']-.2,.1),"BSAct light"); at(.55,"BSActExpect swings 2","BSActExpect blow 2","BSWhere")
    if w.get('hold_clip'):
        say("Carried in both hands as he stands and walks")
        at(4,"BSLook 215 -8",f"shot chain_{short}_stand"); at(.2,"BSLook 40 -5"); at(.6,f"shot chain_{short}_stand_front"); at(.2,"BSDrive .4 0 0 1.6"); at(.8,f"shot chain_{short}_walk","BSActCheck drawn"); at(1.2,"BSDrive 1 0 0 1.6"); at(.9,f"shot chain_{short}_run"); at(1.2,"BSLook 130 -5"); at(.5,f"shot chain_{short}_side")
        say("On his back while he rides, in his hands again after")
        at(.5,"BSMount"); at(3.5,f"shot chain_{short}_ride"); at(.2,"BSDismount"); at(3.5,"BSActCheck drawn",f"shot chain_{short}_down")
    at(.5,"quit")
    open(ROOT+f'/Tools/Tests/action_chain_{short}.txt','w',newline='\n').write('\n'.join(out)+'\n'); print('chain',short,T)

# The rules for a hundred against a hundred, and the kits' own new tricks: what strikes a place strikes five at most, holds wear
# off, grit, the counter, the trap, the leap that shoots.
T=1.0; out=["""# World Reborn Online: the rules for great fights, and what the New World kits brought (counter, grit, trap, a leap that shoots).
# Written by Tools/Action/make_action_test.py. Nothing uses the real mouse.
# Run: pwsh -File Tools/run_game.ps1 -Test Tools/Tests/action_rules.txt -TimeoutSeconds 200"""]
at(0,"BSCombatLog 1","BSAction 1"); at(.2,"BSTeleport -3000 -3000 100 180","BSLook 215 -8"); at(.2,"BSCombatLevel 8","BSBody human m cl_knight")
def hand(w,*keys):
    at(.6,"BSCombatClear"); at(6.6,f"BSWeapon 1 {w}"); at(.2,"BSActSlot 1"); at(1.2,f"BSActExpect weapon {w}","BSMastery 14","BSLearn none","BSActSkills",*[f"BSActKey {i+1} {s}" for i,s in enumerate(keys)])
def crowd(dist=190):
    at(.3,"BSCombatClear"); at(.3,"BSActReset"); at(0,*[f"BSCombatSpawn cr_furrow_boar {dist+(i%2)*60} {(i-4)*45}" for i in range(9)]); at(.5,"BSActAim"); at(.15,"BSActAim","BSActMark")
say("Nine stand together: what strikes a place strikes five")
hand('wp_greatsword','wa_ground_breaker','wa_steel_whirl','wa_unstoppable')
crowd(); at(.05,"BSAct skill 1"); at(.7,"shot rules_ground_breaker"); at(.6,"BSActRule whole 4")
hand('wp_fire_staff','wa_meteor','wa_fire_whirl','wa_burnout','wa_burning_circle')
crowd(600); at(.05,"BSAct skill 1"); at(1.0,"shot rules_meteor"); at(1.4,"BSActRule whole 4")
crowd(); at(.05,"BSAct skill 3"); at(.3,"shot rules_burnout"); at(1.0,"BSActRule whole 4")
say("Holds wear off; grit is not staggered")
at(.5,"BSActRule holds")
hand('wp_greatsword','wa_unstoppable'); foe(190); at(.05,"BSActRule grit 0","BSAct skill 1"); at(.7,"BSActRule grit 1"); at(6.5,"BSActRule grit 0")
say("The Katana's scabbard waits: the next blow from the front does nothing and is answered")
hand('wp_katana','wa_empty_scabbard','wa_iai_draw','wa_flash_step','wa_petal_guard')
foe(190); at(.05,"BSActFace","BSAct skill 1"); at(.45,"BSActMark","BSActFace","BSActStruck"); at(.1,"BSActExpect whole","shot rules_counter"); at(.3,"BSActExpect foe_hurt 10"); at(1.6,"BSActMark","BSActFace","BSActStruck"); at(.05,"BSActExpect hurt")
say("The trap waits for a foe; the leap back shoots")
hand('wp_musket','wa_powder_flash'); foe(700); at(.05,"BSAct skill 1"); at(1.3,"shot rules_trap","BSActExpect foe_hurt 5")
hand('wp_bow','sk_leap_back'); foe(500); at(.05,"BSAct skill 1"); at(.6,"shot rules_leap"); at(.9,"BSActExpect foe_hurt 5")
at(.5,"quit"); open(ROOT+'/Tools/Tests/action_rules.txt','w',newline='\n').write(('\n'.join(out)+'\n').replace('54.3 BSCombatSpawn','54.55 BSCombatSpawn')); print('rules',round(T,1))

# All five in one run, each out of its fight before the next weapon.
off=0; out=["# The five action_chain files in one run. Written by Tools/Action/make_action_test.py. Run it in one window only: -TimeoutSeconds 240"]
for w in d['weapons']:
    if not w['light'].get('chain'): continue
    for l in open(ROOT+f"/Tools/Tests/action_chain_{w['id'][3:]}.txt"):
        l=l.strip()
        if not l or l[0]=='#': continue
        t,c=l.split(' ',1); last=float(t)
        if c!='quit': out.append(f'{last+off:.2f} {c}')
    out.append(f'{last+off+.1:.2f} BSCombatClear'); off+=last+6.5
out.append(f'{off:.2f} quit'); open(ROOT+'/Tools/Tests/action_chain_all.txt','w',newline='\n').write('\n'.join(out)+'\n'); print('chain all',round(off,1))

# Struck on the run, and the circle on the ground.
T=1.0; out=["""# World Reborn Online: blows struck on the run take the whole body; skills for a place on the ground show a circle first.
# Written by Tools/Action/make_action_test.py. Nothing uses the real mouse.
# Run: pwsh -File Tools/run_game.ps1 -Test Tools/Tests/action_moving.txt -TimeoutSeconds 200"""]
at(0,"BSCombatLog 1","BSAction 1"); at(.2,"BSTeleport -3000 -3000 100 180","BSLook 215 -8"); at(.2,"BSCombatLevel 8","BSBody human m cl_knight")
for w in d['weapons']:
    chain=w['light'].get('chain')
    if not chain: continue
    short=w['id'][3:]
    say(w['name']+": three blows with the run key down, then he runs out of the last")
    at(.8,f"BSWeapon 1 {w['id']}"); at(.2,"BSActSlot 1"); at(1.2,f"BSActExpect weapon {w['id']}","BSActReset","BSActMark"); at(.1,"BSDrive 1 0 0 4.2"); at(.7,"BSWhere")
    for k,b in enumerate(chain):
        at(.03,"BSAct light"); at(b['hit_s']*.95,f"BSActExpect blow {k+1}",f"BSActCheck pose {b.get('clip',w['light']['clip'])}","BSActCheck planted 1",f"shot moving_{short}_{k+1}"); at(max(b['total_s']-b['hit_s']*.95,.1)*(.8 if k<2 else .9),*(["BSActCheck planted 0"] if k==2 else []))
    at(.3,"BSActExpect swings 3","BSActCheck planted 0","BSWhere",f"shot moving_{short}_out"); at(2.2,"BSWhere")
SW=[('wp_sword_shield',('wa_judgement','sk_wide_sweep','wa_blade_storm','wa_lunging_cut'))]
for wid,skills in SW:
    at(.8,f"BSWeapon 1 {wid}"); at(.2,"BSActSlot 1"); at(1.2,"BSMastery 14","BSActSkills")
    for k,s in enumerate(skills):
        mv=next(w for w in d['weapons'] if w['id']==wid)['skills'][s]
        at(.2,f"BSActKey {k+1} {s}"); at(.1,"BSActReset","BSDrive 1 0 0 1.4"); at(.5,f"BSAct skill {k+1}"); at(mv.get('windup_s',.3)*.5,f"shot moving_{s}_a","BSActCheck planted 1","BSActCheck pose "+mv["clip"]); at(mv.get('windup_s',.3)*.5+.04,f"shot moving_{s}_b"); at(2.2,"BSActExpect phase idle")
say("The circle: its key shows it and spends nothing, a click casts, the right button puts it away")
at(.5,"BSWeapon 1 wp_fire_staff"); at(.2,"BSActSlot 1"); at(1.2,"BSMastery 14","BSActSkills","BSActKey 1 wa_meteor","BSActKey 2 wa_burning_circle","BSActKey 3 wa_fireball")
foe(900); at(.1,"BSAct key 1"); at(.4,"BSActCheck placing 1","BSActExpect swings 0","BSActExpect phase idle","shot place_meteor"); at(.1,"BSActTurn 25"); at(.3,"BSActCheck placing 1","shot place_turned"); at(.1,"BSActAim"); at(.2,"BSActAim"); at(.2,"BSAct draw"); at(.05,"BSAct loose"); at(.1,"BSActCheck placing 0","BSActExpect phase windup","BSActTurn 60"); at(1.6,"shot place_landed","BSActExpect foe_hurt 1","BSActExpect swings 1")
foe(900); at(.1,"BSAct key 2"); at(.3,"BSActCheck placing 1"); at(.1,"BSAct aim"); at(.1,"BSActCheck placing 0","BSActExpect swings 0","BSAct down"); at(.3,"BSActCheck placing 0"); at(.1,"BSAct key 2"); at(.2,"BSActCheck placing 1"); at(.1,"BSAct key 2"); at(1.0,"BSActCheck placing 0","BSActExpect swings 1","shot place_circle")
at(1.2,"BSActReset"); at(.1,"BSAct key 1"); at(.3,"BSActCheck placing 1"); at(.1,"BSAct key 3"); at(.1,"BSActCheck placing 0"); at(1.5,"BSActReset"); at(.1,"BSAct key 1"); at(.3,"BSActCheck placing 1","BSAct dodge"); at(.1,"BSActCheck placing 0")
at(1.5,"quit")
open(ROOT+'/Tools/Tests/action_moving.txt','w',newline='\n').write('\n'.join(out)+'\n'); print('moving',round(T,1))
