"""Which recorded movements the player has and what is done to them. player.py turns them into files for Unreal.

A clip: (library, file, first second, last second, {options}). The library is one of movements.py, or ROCKET for the movements of the Rocketbox
people, which are on their own bones in game/assets/people/anim. Options:
  way     what happens to the path of the hips over the ground:
          "net"   the distance from the first to the last frame is taken out, so the body ends where it began (the usual)
          "path"  all of it is taken out and written to player.json as "travel": the game moves the body by it
          "loop"  as "net", and the last frame is made to fit the first one
          "keep"  nothing
  rise    (from, to) seconds: how high the hips get is taken out too, over this part of the clip, as OrbitCore/Climb does it: the game lifts the body
  ahead   (from, to) the same for the way forwards
  floor   "low" puts the lowest foot on the ground, "each" does so in every frame, None leaves the height as recorded
  turn    degrees to the left, after the hips were made to face ahead
  mirror  swaps left and right, after everything else
  seat    writes to player.json where the hips are, because the game puts them on the seat of a vehicle
  strike  the bone that hits, for the time and the place of the blow; the blow goes straight ahead
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from movements import ACCAD, CLIPS as SHARED, CMU, MESH  # noqa: E402

ROCKET = 3


def shared(name, **options):
    """The same cut as in the Godot game."""
    library, file, first, last, *more = SHARED[name]
    if more and more[0].get("floor") is False:
        options.setdefault("floor", None)
    return library, file, first, last, options


CLIPS = {
    # Moving. Jogging and running in eight directions, the jump and the fall are Epic's own. The first picture of a CMU recording has the arms
    # stretched out, so none starts at 0.
    "stroll": (ROCKET, "m_walk_stroll_01", 0, 9, {"way": "loop"}),
    "walk": (ROCKET, "m_walk_neutral_02", 0, 9, {"way": "loop"}),
    "limp": (ROCKET, "m_walk_bruised", 0, 9, {"way": "loop"}),
    "sprint": (MESH, "sprint", 0, 9, {"way": "loop"}),
    "run_start": (ACCAD, "Male1_C01_StandToRun", 0, 9, {"way": "path"}),
    "run_stop": (ACCAD, "Male1_C02_RunToStand", 1.0, 2.9, {"way": "path"}),
    "idle": (ROCKET, "m_idle_neutral_01", 0, 30, {"way": "loop"}),
    "idle_shift": (ROCKET, "m_idle_neutral_04", 0, 30, {}),
    "idle_look": (ROCKET, "m_idle_look_around_01", 0, 30, {}),
    "idle_arms": (ACCAD, "Male1_A3_SwingArms", 0, 6, {}),
    "stumble": (CMU, "104_13", 0.65, 2.3, {"way": "path"}),
    "land_hard": (MESH, "jump-land", 0, 1.5, {}),
    "land_three": (MESH, "land-three-point", 0.6, 1.3, {}),
    "roll": (CMU, "128_11", 0.4, 2.45, {"way": "path"}),
    # Climbing. What the rules in Climb.cpp lift and push is taken out.
    "vault": shared("vault", way="keep", rise=(0, 0.65), ahead=(0.25, 1)),
    "pull_up": (MESH, "ledge-climb-up", 0, 2.9, {"way": "keep", "floor": None, "rise": (0, 0.75), "ahead": (0.55, 1)}),
    "hang": shared("hang", way="keep"),
    "climb_wall": shared("climb_wall", way="keep"),
    # Fights.
    "guard": shared("guard", way="loop", turn=45, mirror=True),
    "jab": shared("jab", strike="hand_l"),
    "cross": shared("cross", strike="hand_r"),
    "hook": shared("hook", strike="hand_r"),
    "uppercut": shared("uppercut", strike="hand_r"),
    "push_kick": shared("push_kick", strike="foot_r"),
    "roundhouse": shared("roundhouse", strike="foot_r"),
    "block": shared("block", turn=45, mirror=True),
    "dodge_right": (ACCAD, "Male2_E19_DodgeLeft", 0.5, 1.9, {"turn": 45, "mirror": True}),
    "dodge_left": (ACCAD, "Male2_E20_DodgeRight", 0.55, 2.0, {"turn": 45, "mirror": True}),
    "hit_head": shared("hit_head"),
    "hit_chest": shared("hit_chest"),
    "get_up_back": shared("get_up_back", way="path", floor="low"),
    "get_up_front": shared("get_up_front", way="path", floor="low"),
    # Water.
    "swim": shared("swim", way="keep"),
    "tread_water": shared("tread_water", way="keep"),
    # Vehicles. The hips are put on the seat by the game, hands and feet follow what they hold.
    "drive": shared("drive", way="keep", seat=True),
    "open_door": (ROCKET, "m_try_door_outwards", 0, 9, {}),
    "sit_from_right": (ROCKET, "m_sit_down_chair_left", 0, 9, {"way": "keep", "seat": True}),
    "sit_from_left": (ROCKET, "m_sit_down_chair_right", 0, 9, {"way": "keep", "seat": True}),
    "stand_to_right": (ROCKET, "m_sit_stand_up_chair_right", 0, 9, {"way": "keep", "seat": True}),
    "stand_to_left": (ROCKET, "m_sit_stand_up_chair_left", 0, 9, {"way": "keep", "seat": True}),
    "drag_out": shared("drag_out", seat=True),
    "dragged_out": shared("dragged_out", seat=True),
    # Hands alone: two frames, of which the game takes the fingers.
    "hand_grip": (MESH, "ledge-hang", 0, 0.04, {}),
    "hand_fist": (MESH, "melee-hook", 0.3, 0.34, {}),
}

# Movements that come with Epic's mannequin, by the name the game uses. They stay in Unreal: only their timing is measured.
# What Epic calls walking goes at 3 m/s and what it calls jogging at 6 m/s, so here they are called jogging and running.
EPIC = {
    "stand": "MM_Idle", "jump": "MM_Jump", "fall": "MM_Fall_Loop", "land": "MM_Land",
    **{f"jog_{way}": f"MF_Unarmed_Walk_{long}" for way, long in
       {"f": "Fwd", "fr": "Fwd_Right", "r": "Right", "br": "Bwd_Right", "b": "Bwd", "bl": "Bwd_Left", "l": "Left", "fl": "Fwd_Left"}.items()},
    **{f"run_{way}": f"MF_Unarmed_Jog_{long}" for way, long in
       {"f": "Fwd", "fr": "Fwd_Right", "r": "Right", "br": "Bwd_Right", "b": "Bwd", "bl": "Bwd_Left", "l": "Left", "fl": "Fwd_Left"}.items()},
}
