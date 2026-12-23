"""Makes A_Hero_Roll, the dodge's forward roll, on the heroes' skeleton: he crouches, goes over his shoulders in a ball and
comes up in a crouch. The pose is worked out from A_Hero_Idle; the lowest part of the body is kept on the ground.

Run in Unreal's own Python (from game/):
    UnrealEditor-Cmd.exe BrokenSky.uproject -run=pythonscript -script="Tools/Action/make_roll_clip.py" -unattended -nullrhi
The length and the moment he stands again are in Content/BrokenSky/Data/hero_clips.json ("Roll").
"""
import math

FOLDER = "/Game/BrokenSky/Characters/Hero/Animations"
FPS = 30
FRAMES = 24          # 0.8 s

PARENT = {"Hips": "root", "Spine": "Hips", "Spine1": "Spine", "Spine2": "Spine1", "Neck": "Spine2", "Head": "Neck",
          "LeftShoulder": "Spine2", "LeftArm": "LeftShoulder", "LeftForeArm": "LeftArm", "LeftHand": "LeftForeArm",
          "RightShoulder": "Spine2", "RightArm": "RightShoulder", "RightForeArm": "RightArm", "RightHand": "RightForeArm",
          "LeftUpLeg": "Hips", "LeftLeg": "LeftUpLeg", "LeftFoot": "LeftLeg", "LeftToeBase": "LeftFoot",
          "RightUpLeg": "Hips", "RightLeg": "RightUpLeg", "RightFoot": "RightLeg", "RightToeBase": "RightFoot"}
BONES = ["root"] + list(PARENT)
# How far the body reaches round each joint, in cm.
ROUND = {"Hips": 13, "Spine": 12, "Spine1": 12, "Spine2": 13, "Neck": 8, "Head": 11, "LeftArm": 6, "RightArm": 6, "LeftForeArm": 4, "RightForeArm": 4,
         "LeftHand": 3, "RightHand": 3, "LeftLeg": 6, "RightLeg": 6, "LeftFoot": 7, "RightFoot": 7, "LeftToeBase": 0.9, "RightToeBase": 0.9}

# Degrees at each time: turn (the whole body, forward), back and head (each joint), thigh, knee, foot, arm, elbow.
KEYS = [
    #  t     turn back head thigh knee foot arm elbow
    (0.00,    8,   8,   5,   42,  70,  28,   25,  30),
    (0.10,   48,  20,  22,   82, 100,  20,   95,  35),
    (0.20,  120,  27,  36,  112, 132,   0,   88,  75),
    (0.30,  200,  28,  36,  122, 142,  -8,   70,  85),
    (0.40,  275,  27,  26,  120, 140,   0,   62,  80),
    (0.50,  332,  22,   8,  106, 128,  18,   58,  60),
    (0.60,  357,  14,   0,   80, 108,  30,   40,  45),
    (0.70,  361,   8,   0,   45,  68,  24,   20,  30),
    (0.80,  360,   3,   0,   18,  30,  12,    8,  15),
]


def mul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def inv(q): return (-q[0], -q[1], -q[2], q[3])


def turn(q, v):
    r = mul(mul(q, (v[0], v[1], v[2], 0.0)), inv(q))
    return (r[0], r[1], r[2])


def about_x(degrees):
    half = math.radians(degrees) * 0.5
    return (math.sin(half), 0.0, 0.0, math.cos(half))


def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def at_time(t):
    """The keys, eased through each with a Catmull-Rom curve."""
    last = len(KEYS) - 1
    i = min(max(sum(1 for k in KEYS if k[0] <= t + 1e-6) - 1, 0), last - 1)
    a, b = KEYS[i], KEYS[i + 1]
    before, after = KEYS[max(i - 1, 0)], KEYS[min(i + 2, last)]
    s = (t - a[0]) / (b[0] - a[0])
    out = []
    for c in range(1, len(a)):
        m0, m1 = (b[c] - before[c]) * 0.5, (after[c] - a[c]) * 0.5
        out.append((2 * s**3 - 3 * s**2 + 1) * a[c] + (s**3 - 2 * s**2 + s) * m0 + (-2 * s**3 + 3 * s**2) * b[c] + (s**3 - s**2) * m1)
    return out


def pose(rest, t):
    """rest: bone -> (local place, local turn) of the standing hero. Gives bone -> (local place, local turn), and the places in the mesh's space."""
    whole, back, head, thigh, knee, foot, arm, elbow = at_time(t)
    bend = {"Hips": -whole, "Spine": -back, "Spine1": -back, "Spine2": -back, "Neck": -head * 0.5, "Head": -head * 0.5}
    for side in ("Left", "Right"):
        # One leg and one arm a little ahead of the other: a body, not a hinge.
        off = 7.0 if side == "Left" else -7.0
        loose = min(1.0, t / 0.1, (0.8 - t) / 0.1)
        bend[side + "UpLeg"] = thigh + off * loose
        bend[side + "Leg"] = -knee + off * loose
        bend[side + "Foot"] = foot
        bend[side + "Arm"] = arm - off * loose
        bend[side + "ForeArm"] = elbow
    # Where each stood (rest) and where it goes: a bend is laid on in the mesh's space, on the bone and all that hangs on it.
    stood, laid, place = {"root": rest["root"][1]}, {"root": (0.0, 0.0, 0.0, 1.0)}, {"root": rest["root"][0]}
    for bone, up in PARENT.items():
        stood[bone] = mul(stood[up], rest[bone][1])
        laid[bone] = mul(laid[up], about_x(bend.get(bone, 0.0)))
        spot = turn(mul(laid[up], stood[up]), rest[bone][0])
        place[bone] = add(place[up], spot)
    now = {bone: mul(laid[bone], stood[bone]) for bone in BONES}
    # Down onto the ground, and the middle of the body over the capsule's middle.
    low = min(place[b][2] - r for b, r in ROUND.items())
    crown = add(place["Head"], turn(now["Head"], (0.0, -13.0, 0.0)))
    low = min(low, crown[2] - 8.0)
    middle = sum(place[b][1] for b in ROUND) / len(ROUND)
    settle = min(1.0, max(0.0, (t - 0.6) / 0.2))
    shift = (0.0, -middle * (1.0 - settle), -low)
    local = {"root": rest["root"]}
    for bone, up in PARENT.items():
        spot = add(rest[bone][0], shift) if bone == "Hips" else rest[bone][0]
        local[bone] = (spot, mul(inv(now[up]), now[bone]))
    return local, {b: add(place[b], shift) for b in BONES if b != "root"}


def make():
    import unreal
    idle = unreal.load_asset(FOLDER + "/A_Hero_Idle")
    options = unreal.AnimPoseEvaluationOptions()
    options.set_editor_property("evaluation_type", unreal.AnimDataEvalType.SOURCE)
    first = unreal.AnimPoseExtensions.get_anim_pose_at_time(idle, 0.0, options)
    rest, scale = {}, {}
    names = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(first)]
    for name in names:
        x = unreal.AnimPoseExtensions.get_bone_pose(first, name, unreal.AnimPoseSpaces.LOCAL)
        rest[name] = ((x.translation.x, x.translation.y, x.translation.z), (x.rotation.x, x.rotation.y, x.rotation.z, x.rotation.w))
        scale[name] = x.scale3d
    path = FOLDER + "/A_Hero_Roll"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        clip = unreal.load_asset(path)
    else:
        clip = unreal.EditorAssetLibrary.duplicate_asset(FOLDER + "/A_Hero_LeapBack", path)
    frames = [pose(rest, i / FPS)[0] for i in range(FRAMES + 1)]
    control = clip.get_editor_property("controller") if hasattr(clip, "controller") else unreal.AnimationLibrary.get_animation_data_controller(clip)
    control.open_bracket("The dodge roll")
    control.set_frame_rate(unreal.FrameRate(FPS, 1))
    control.set_number_of_frames(unreal.FrameNumber(FRAMES))
    for name in names:
        control.add_bone_curve(name)
        places, turns = [], []
        for frame in frames:
            spot, q = frame.get(name, rest[name])
            places.append(unreal.Vector(*spot))
            turns.append(unreal.Quat(*q))
        assert control.set_bone_track_keys(name, places, turns, [scale[name]] * len(frames)), name
    control.close_bracket()
    assert unreal.EditorAssetLibrary.save_loaded_asset(clip, False)
    unreal.log("ROLL saved %s, %.3f s, %d bones" % (path, clip.get_play_length(), len(names)))


if __name__ == "__main__":
    make()
