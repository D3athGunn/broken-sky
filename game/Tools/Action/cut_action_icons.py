"""Cuts the icon sheets in assets/ui/action-icons (4 x 4 pictures each) into the 128 px pictures in assets/ui/kit/png.
A name that starts with p_ is a passive's. Run from the repository: python game/Tools/Action/cut_action_icons.py"""
from PIL import Image,ImageFilter,ImageChops
import os; ROOT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','..','assets','ui',''); O=ROOT+'kit/png/'
def sheet(h): return Image.open(ROOT+'action-icons/sheet_%s.jpg'%h).convert('RGB')
M=dict(
musket=('musket',"power_shot piercing_round steady_aim p_sitting_target powder_bomb butt_stroke p_quick_hands p_sharp_sight p_deadeye crippling_ball buckshot p_shoot_and_move p_long_barrel stunning_shot fall_back powder_flash"),
spear=('spear',"perforate p_run_through haft_sweep trip spear_throw cyclone piercing_thrust skewer hold_the_line p_sure_footing p_fine_point long_lunge p_held_fast p_finish_the_hunt p_keep_away javelins"),
greatsword=('greatsword',"iron_charge cleave steel_whirl ground_breaker crescent_wave p_follow_through blood_rage unstoppable executioner p_drink_deep p_wind_up p_storm_of_steel p_long_blade hamstring_cut p_mountain skull_splitter"),
fire_staff=('firestaff',"flame_jet fireball pillar_of_fire burning_circle p_molten_core p_melt_through p_kindle p_phoenix_eye meteor dread_flame eruption p_ember_step fire_whirl molten_shell burnout p_everburning"),
fists=('fists',"haymaker uppercut rapid_jabs ground_slam palm_wave p_roll_with_it flying_fist p_beat_them_down inner_calm p_counterpunch p_heavy_fists p_light_feet p_even_breath rib_breaker battle_trance turning_fist"))
names=[]
for w,(h,l) in M.items():
    im=sheet(h); l=l.split(); assert len(l)==16
    for i,n in enumerate(l):
        n=n.replace('p_','passive_',1) if n.startswith('p_') else n
        x,y=[26,276,526,775][i%4],[26,276,526,775][i//4]
        im.crop((x+2,y+2,x+221,y+221)).resize((128,128),Image.LANCZOS).filter(ImageFilter.UnsharpMask(.6,50,2)).save(O+'icon_act_%s.png'%n); names.append('icon_act_'+n)
assert len(set(names))==80
