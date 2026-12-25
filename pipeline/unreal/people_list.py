"""Everybody there is: which Rocketbox model lends the head, the body and the hands, and what is worn. people_dress.py makes them; OrbitPersonLook.cpp
names them and picks one by kind, dress and seed, so a new one here is added there too. Letters: M man, F woman, B business man, N nurse, P policeman.

The materials: <model>_head, <model>_body and <model>_hair have pictures; cloth_upper and cloth_lower are plain cloth in the first and second colour of
a person, cloth_robe is a monk's. A reflective vest is painted on by the material.
"""
import numpy as np

from people_dress import child, drape, join, metres_uv, model, nearest, puffed, skirt, take


def head(short):
    return take(short, "head", "hair")


def feet_in_sandals(man):
    """Sandals with toes. Men get the same ones, larger."""
    p = take("F10", "feet")
    if not man:
        return p
    _, _, female = model("F10")
    _, _, male = model("M08")
    from people_dress import at
    out = []
    for side, sign in (("L", 1), ("R", -1)):
        q = p.keep(np.sign(p.middle()[:, 0]) == sign)
        k = at(f"{side}_Foot")
        shift = male[k, :3, 3] - female[k, :3, 3] * 1.12
        shift[2] = 0
        out.append(q.moved(1.12, shift))
    return join(out)


def shins(man):
    if man:
        p, kind, _ = model("M01")
        legs = p.keep(kind == "legs")
        return legs.keep(legs.v[legs.tri][..., 2].max(1) < 0.56)
    p, kind, _ = model("F02")
    legs = p.keep(kind == "legs")
    return legs.keep((legs.v[legs.tri][..., 2].max(1) < 0.66) & (legs.v[legs.tri][..., 2].min(1) > 0.02))


def bare_legs(man, hem):
    """What shows below a skirt, and a hand's width under it."""
    legs = shins(man)
    return [legs.keep(legs.v[legs.tri][..., 2].min(1) < hem + 0.12), feet_in_sandals(man)]


def whole(short, face=None):
    p, kind, rest = model(short)
    body = p.keep(np.isin(kind, ("torso", "arms", "hands", "legs", "feet", "other")))      # not the policeman's pistol
    return join([body, head(face or short)]), rest


# How far down the shirts hang over a skirt; the others are tucked in.
HANGS = {"M11": 0.885, "M16": 0.885, "F01": 0.915, "F08": 0.915, "N01": 0.795}


def over_skirt(short, hem, man, **how):
    """The upper body of a model with a skirt: under a shirt that hangs, or over one that is tucked in."""
    p, kind, _ = model(short)
    top = p.keep(np.isin(kind, ("torso", "arms", "hands", "other")))
    legs = p.keep(np.isin(kind, ("legs", "torso")))
    if short in HANGS:
        lower = skirt(legs, HANGS[short] + 0.05, hem, "cloth_lower", below=HANGS[short], **how)
    else:
        trunk = np.abs(top.middle()[:, 0]) < 0.24
        top = top.keep(~(trunk & (top.v[top.tri][..., 2].max(1) < 1.015)))
        lower = skirt(legs, 1.03, hem, "cloth_lower", **{**how, "ease": 0.013})
    return [top, lower, *bare_legs(man, hem)]


def sarong(short, face, hem=0.13, seed=0):
    """A shirt over a sarong and sandals."""
    return join([*over_skirt(short, hem, True, ease=0.006, flare=0.012, seed=seed, wrap=0.010, knee=0.47, hips=0.90, tight=0.0015), head(face)]), model(short)[2]


def long_skirt(short, face, hem=0.16, seed=0, flare=0.055):
    return join([*over_skirt(short, hem, False, ease=0.008, flare=flare, seed=seed, knee=0.52, hips=0.95), head(face)]), model(short)[2]


# The fall of a saree: rows across it, from the right hip across the front, over the left shoulder and down the back. Left is +x.
FALL = [((-0.17, 0.07, 0.86), (-0.16, 0.08, 1.10)), ((-0.15, -0.10, 0.87), (-0.13, -0.10, 1.15)), ((-0.02, -0.17, 0.90), (-0.05, -0.17, 1.21)), ((0.10, -0.17, 1.02), (0.02, -0.17, 1.29)),
        ((0.165, -0.12, 1.20), (0.06, -0.13, 1.37)), ((0.175, -0.05, 1.37), (0.07, -0.05, 1.44)), ((0.17, 0.04, 1.42), (0.065, 0.04, 1.46)), ((0.17, 0.13, 1.32), (0.05, 0.13, 1.36)),
        ((0.17, 0.17, 1.12), (0.02, 0.17, 1.14)), ((0.17, 0.19, 0.88), (0.00, 0.20, 0.89)), ((0.17, 0.22, 0.62), (0.00, 0.23, 0.62))]


def saree(short, face, seed=0):
    """Blouse, a skirt with pleats in front, a frill at the waist and the fall over the left shoulder."""
    p, kind, rest = model(short)
    top = p.keep(np.isin(kind, ("torso", "arms", "hands", "other")))
    top = top.keep(~((top.middle()[:, 2] < 0.97) & (np.abs(top.middle()[:, 0]) < 0.25)))
    full = p.keep(np.isin(kind, ("legs", "torso")))
    lower = skirt(full, 1.06, 0.06, "cloth_lower", ease=0.006, flare=0.035, seed=seed, knee=0.52, hips=0.95, tight=0.0008)
    # Pleats at the front, from the waist to the ground.
    front = np.exp(-((lower.v[:, 0] + 0.02) / 0.075) ** 2) * (lower.v[:, 1] < 0)
    lower.v[:, 1] -= front * (0.012 + 0.010 * np.abs(((lower.v[:, 0] * 38) % 1.0) * 2 - 1)) * np.clip((1.06 - lower.v[:, 2]) / 0.3, 0, 1)
    frill = skirt(join([full, lower]), 1.065, 0.90, "cloth_lower", ease=0.008, flare=0.020, pleats=26, deep=0.012, seed=seed + 1, hips=0.95)
    body = join([p.keep(kind == "torso"), lower])
    fall = drape(body, FALL, "cloth_lower", off=0.017, folds=4, deep=0.005, loose=[0] * 8 + [0.3, 0.8, 1.0], seed=seed)
    # The end that hangs down the back moves with the back, not with the leg behind it.
    hang = fall.v[:, 2] < 1.05
    back = (fall.v[:, 1] > 0.08) & hang
    fall.w[back] = nearest(p.keep(kind == "torso"), np.column_stack([fall.v[back, :2], np.full(back.sum(), 1.08)]))
    return join([top, lower, frill, fall, *bare_legs(False, 0.06), head(face)]), rest


def robe(face):
    """A monk outside his temple: both shoulders covered, the robe rolled up at the neck, sandals."""
    p, kind, rest = model("M15")
    top = p.keep(np.isin(kind, ("torso", "arms", "other")))
    top = metres_uv(top.keep(top.middle()[:, 2] > 0.90))
    top = puffed(top, 0.012)
    top.mat[:] = "cloth_robe"
    full = p.keep(np.isin(kind, ("legs", "torso")))
    lower = skirt(full, 1.12, 0.17, "cloth_robe", ease=0.006, flare=0.010, seed=4, knee=0.47, hips=0.90)
    outer = skirt(join([full, lower]), 1.18, 0.30, "cloth_robe", ease=0.008, flare=0.016, seed=9, knee=0.47, hips=0.90, wrap=0.02)
    body = join([top, outer])
    wrap = [((-0.20, 0.10, 0.80), (-0.20, 0.08, 1.22)), ((-0.19, -0.10, 0.84), (-0.17, -0.10, 1.30)), ((-0.03, -0.20, 0.92), (-0.09, -0.16, 1.40)), ((0.13, -0.19, 1.05), (0.02, -0.15, 1.46)),
            ((0.24, -0.08, 1.18), (0.08, -0.09, 1.50)), ((0.27, 0.03, 1.22), (0.09, 0.03, 1.53)), ((0.24, 0.13, 1.15), (0.08, 0.12, 1.50)), ((0.13, 0.20, 1.00), (0.02, 0.15, 1.49)),
            ((-0.05, 0.22, 0.90), (-0.09, 0.13, 1.47)), ((-0.20, 0.16, 0.82), (-0.17, 0.09, 1.42)), ((-0.25, 0.02, 0.86), (-0.20, 0.00, 1.44)), ((-0.21, -0.12, 0.90), (-0.12, -0.12, 1.42))]
    over = drape(body, wrap, "cloth_robe", off=0.014, folds=7, deep=0.007, along=84, across=25, seed=3)
    hands = take("M15", "hands")
    return join([top, lower, outer, over, hands, *bare_legs(True, 0.17), head(face)]), rest


def swapped(top, legs, face):
    """The upper body of one with the trousers of another of the same build."""
    a, ka, rest = model(top)
    b, kb, _ = model(legs)
    return join([a.keep(np.isin(ka, ("torso", "arms", "hands", "other"))), b.keep(np.isin(kb, ("legs", "feet"))), head(face)]), rest


def school_dress(face, hem=0.50):
    """White, with a belt and pleats to the knee, and a tie."""
    p, kind, rest = model("N01")
    top = p.keep(np.isin(kind, ("torso", "arms", "hands", "other")))
    top = top.keep(~((top.middle()[:, 2] < 0.98) & (np.abs(top.middle()[:, 0]) < 0.25)))
    full = p.keep(np.isin(kind, ("legs", "torso")))
    lower = skirt(full, 1.03, hem, "cloth_upper", ease=0.010, flare=0.06, pleats=22, deep=0.016, seed=2, knee=0.52, hips=0.95)
    belt = skirt(join([full, lower]), 1.045, 1.005, "cloth_upper", ease=0.012, flare=0, seed=3)
    tie = drape(join([top, lower]), [((0.022, -0.12, 1.39), (-0.022, -0.12, 1.39)), ((0.026, -0.16, 1.28), (-0.026, -0.16, 1.28)), ((0.034, -0.17, 1.10), (-0.034, -0.17, 1.10)), ((0.004, -0.17, 1.05), (-0.004, -0.17, 1.05))],
                "cloth_lower", off=0.008, folds=0, deep=0.001, along=16, across=5)
    p2, k2, _ = model("F02")
    legs = shins(False)
    return child(join([top, lower, belt, tie, legs, p2.keep(k2 == "feet"), head(face)]), rest)


LOOKS = {
    "m_shirt_a": lambda: whole("M08"), "m_shirt_b": lambda: whole("M08", "M02"), "m_shirt_c": lambda: swapped("M11", "B06", "M11"), "m_shirt_d": lambda: swapped("M11", "M16", "M10"),
    "m_tee_a": lambda: whole("M09"), "m_tee_b": lambda: whole("M16"), "m_tee_c": lambda: swapped("M16", "M09", "M02"), "m_polo": lambda: whole("M01"),
    "m_office_a": lambda: whole("B06"), "m_office_b": lambda: swapped("B07", "B06", "M08"), "m_office_c": lambda: swapped("B06", "M14", "M11"), "m_old_a": lambda: whole("M14"),
    "m_kufi": lambda: whole("M15"), "m_police": lambda: whole("P01"),
    "m_sarong_a": lambda: sarong("M11", "M10", seed=1), "m_sarong_b": lambda: sarong("M16", "M02", seed=2), "m_sarong_c": lambda: sarong("M14", "M14", seed=3), "m_sarong_d": lambda: sarong("B06", "B07", seed=4),
    "m_monk": lambda: robe("B07"),
    "m_worker_a": lambda: whole("M16", "M11"), "m_worker_b": lambda: whole("M09", "M08"),
    "b_school_a": lambda: child(*whole("M01", "M01")), "b_school_b": lambda: child(*whole("M01", "M16")), "b_tee": lambda: child(*whole("M09", "M09")),
    "f_blouse": lambda: whole("F01"), "f_tee": lambda: whole("F08"), "f_wrap": lambda: whole("F14"), "f_tunic": lambda: whole("F03"), "f_skirt": lambda: whole("F02"),
    "f_office": lambda: whole("F15"), "f_salwar": lambda: whole("F06"), "f_abaya": lambda: whole("F10"), "f_nurse": lambda: whole("N01"),
    "f_long_a": lambda: long_skirt("F01", "F02", seed=1), "f_long_b": lambda: long_skirt("F08", "F15", seed=2), "f_long_c": lambda: long_skirt("N01", "N01", seed=3, hem=0.12, flare=0.03),
    "f_saree_a": lambda: saree("N01", "F02", seed=1), "f_saree_b": lambda: saree("N01", "N01", seed=2), "f_saree_c": lambda: saree("N01", "F05", seed=3),
    "g_school_a": lambda: school_dress("F01"), "g_school_b": lambda: school_dress("F02"), "g_tee": lambda: child(*whole("F08", "F01")),
}
