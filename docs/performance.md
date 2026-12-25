# How fast it runs

Measured on 26 December 2026 in the packaged app, version 0.3.0, on a MacBook Pro 16 with M3 Pro (18 graphics cores) and 18 GB of memory, the only Mac it was tried on.
The window had 3456 x 2160 dots, nearly the whole screen. Other programs were open, as in everyday use. Pictures a second are the middle value; "slow" is the time that 1 of 20
pictures takes longer than.

## Standing still in the centre of Piliyandala, in the morning

| Preset | Pictures a second | Slow | Dots drawn along each side | Vehicles driving, parked, people | Memory |
|---|---|---|---|---|---|
| Low | 60 | 17 ms | 50% | 25, 15, 30 | 7.7 GB |
| Medium | 37 | 33 ms | 58% | 45, 25, 60 | 8.3 GB |
| High | 26 | 46 ms | 62% | 60, 35, 90 | 9.7 GB |
| Ultra | 14 | 80 ms | 70% | 120, 60, 150 | 12.4 GB |

Low waits for the screen, which shows 60 here. The graphics chip sets the pace in all of them: the rules of the game take 1 to 5 ms and the drawing commands 2 to 5 ms of each picture.
The rest of the screen's dots are filled in by Unreal's own upscaling.

Low has no shadows from the sun. It is meant for Macs that cannot do more.

## Driving

2.2 km through Piliyandala at 50 km/h, with traffic and people:

| Preset | Pictures a second | Slow | 1 of 100 takes longer than | Longest | Memory |
|---|---|---|---|---|---|
| Medium | 34 | 35 ms | 37 ms | 56 ms | 8.0 GB |
| High | 22 | 70 ms | 172 ms | 400 ms | 9.4 GB |

Medium drives without a stall. High stutters on this Mac: 66 of 3,127 pictures took longer than a tenth of a second. That is why it starts with Medium.

## What a new player starts with

| Mac | Preset | Measured? |
|---|---|---|
| Less than 16 GB of memory | Low | No. Low alone needs 7.7 GB at this size, so 8 GB is likely too little |
| M2 and newer, also Pro | Medium | On the M3 Pro only |
| Max and Ultra | High | No. They have about twice the graphics cores of a Pro |

The rule is `presetFor` in `unreal/Source/OrbitUi/Private/UiRules.h`. Each preset and each part of it can be changed in the options.

## Measure again

The numbers come from `-measure=<seconds>` of the [drives](unreal.md): `unreal/Tests/Tours/presets.json` stands still with each preset, and `unreal/Tests/Tours/preset_ride.json` drives. The app
writes `timings.json` beside the pictures when the whole drive is over. Do nothing else on the Mac while it runs: converting a few pictures at the same time doubled the time of each picture.
