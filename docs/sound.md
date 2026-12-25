# Sound

Everything one hears in the Unreal game: how it is made, how to change it, and whose recordings are in it.

## Where things are

| What | Where |
|---|---|
| Engines, tyres, horns, brakes, wind: made sample by sample | `unreal/Source/OrbitCore/**/Sound{Vehicle,Engine,Parts}.*` |
| Which layers, calls, thunder and echo belong to a place and a moment | `unreal/Source/OrbitCore/**/SoundPlaces.*` |
| What plays in the game, and how loud | `unreal/Source/OrbitSound` |
| Recordings, cut and cleaned; everything else that is a file | `pipeline/unreal/sound*.py` |
| Import into Unreal | `unreal/Scripts/content/sound.py` |
| Tests | `unreal/Tests/Core/test_sound_*.cpp` |

## Making it

```
cd pipeline
uv run python unreal/sound_sources.py          # once: fetches the recordings into data/raw/sound
cd ../unreal
ORBIT_ONLY="sound vehicle building kit" ORBIT_TEST_OUT=Intermediate/CoreTests/sound Scripts/test_core.sh sound
ORBIT_SOUND_OUT=../data/work/unreal/sound/models Intermediate/CoreTests/sound/run sound_render
cd ../pipeline
uv run python unreal/sound.py                  # about a minute: waves, sound.json, credits.json and the table below
../unreal/Scripts/python.sh sound.py           # imports what has changed
```

The third step renders the generator and the murmur of far traffic with the engine model of the game. It also writes a drive of each vehicle, for looking at:
`uv run python unreal/sound_look.py picture.png file.wav ...` draws the wave and the spectrum.

## How it works

**Vehicles.** No engine is a recording. Each explosion pushes gas through a pipe and a silencer, each suction stroke pulls air through a filter box, and
the timing follows the crank. So the sound follows the revs and the load without steps, also through a change of gears. Every kind of vehicle has its own
numbers; one three-wheeler in six is an old two-stroke. Intake and exhaust are at different ends of the vehicle, and one hears which end is nearer.
Tyres, skids, spray, wind, starter, reverse whine, squealing brakes, air brakes and horns have small models of their own. The time the sound needs to arrive is
part of the model, and that alone gives the change of pitch when something drives past.

The vehicle the player drives has its own voice at 48 kHz. The nine loudest others share nine voices at 24 kHz; the engine of a traffic vehicle is worked out from
its speed. All the rest is the layer `Murmur`. Horns sound when the traffic rules say so. The bread three-wheeler plays Für Elise (Beethoven, 1810, free of rights), in our own
arrangement for a cheap loudspeaker.

**Places.** Fourteen long layers in stereo (town, far traffic, garden, insects, crickets, frogs, lake, palms, six kinds of rain) become louder and quieter with the buildings,
trees, paddy, water, roofs, hour and weather round the listener. Each starts at a random place and has another length, so they never come round together. Seventeen animals
call one by one, from somewhere, at their own hours. Shops may have a radio (own music) and, in a storm, a generator. The school yard is full before half past seven and in the
interval. The temple bell rings in the evening and on poya days, and the clock tower strikes the hour.

**Space.** One trace tells whether a wall stands between the listener and a sound: three of these a frame, in turn. Behind a wall a sound is quieter and duller. One more trace a frame feels
for walls and a roof round the listener, and sets the echo.

**Loudness.** `orbit::sound::gainOf` puts the sliders of the options menu together: the console variables `orbit.Volume.Master`, `.Effects`, `.Vehicles`, `.Surroundings`,
`.Music` and `.Voices`. While the game is paused, vehicles and steps stop; layers go on at an eighth of their loudness, and music goes on as it is.

There are at most 40 sources: 10 voices, 12 layers, 12 short sounds and 3 things with a fixed place.

## Trying things

| Console command | |
|---|---|
| `orbit.Sound.Report 1` | every five seconds: time for a frame, the slowest part, sources, layers, what is round the listener |
| `orbit.Sound.Sky 19.3 rain` | sets hour and weather at once |
| `orbit.Sound.Record 20 name` | writes what one hears to `Saved/BouncedWavFiles/name.wav` |
| `orbit.Sound.At 12 command` | runs a console command twelve seconds later |

With `-NonRealtimeAudio` the game renders the sound without playing it, so it can be recorded on a Mac that is in use.

## For other parts of the game

- Nothing has to be spawned or called: `UOrbitSound` starts with the world.
- What the player does arrives through `AOrbitPlayer::OnNoise`. People's shouts and steps and the barks of dogs come from `CrowdPerson` (`shouts`, `act`, `phase`).
- `GetWorld()->GetSubsystem<UOrbitSound>()->Play(Name, At, Level, Group, Near)` plays any family of `sound.json`; `Cry(At, bWoman, bHurt, Level)` lets a person shout or groan.

## What is not real

Where which bird sings, how often dogs bark, which shop has a radio and how the roofs sound in the rain is invented (class D), from what the map says about a place.
None of the recordings was made in Piliyandala: they are from Kerala, Java, Taiwan, Singapore and Marrakesh, chosen because a free recording from Sri Lanka
could not be found. The animals are the species that live there. There is no pirith: no free recording was found, and we do not imitate one.

## Whose recordings these are

Everything not in this table is our own synthesis. The list is written by `sound.py`, which also writes `data/work/unreal/sound/credits.json`. CC BY asks that the names are shown in the game's credits,
and that changes are named: all of these were cut, filtered and freed of background noise, and some were mixed.

<!-- credits -->
| Recording | Author | Licence | Address | Used for |
|---|---|---|---|---|
| iNaturalist observation 258792465 | Aurelijus Narbutas | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/258792465> | BedGarden, CallBabbler1, CallBabbler2 |
| iNaturalist observation 79258798 | Firos AK | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/79258798> | BedGarden, CallBabbler0, CallBabbler3 |
| iNaturalist observation 260513149 | Aurelijus Narbutas | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/260513149> | BedGarden, CallBarbet0 |
| iNaturalist observation 302483737 | Ram Dayal Vaishnav | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/302483737> | BedGarden, CallBulbul0, CallBulbul1 |
| iNaturalist observation 121069614 | Peggy Newman | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/121069614> | CallCoucal0 |
| iNaturalist observation 67843806 | Navaneeth Sini George | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/67843806> | BedGarden, CallCrow3 |
| iNaturalist observation 296223205 | Nandan Sreejith | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/296223205> | BedGarden, CallCrow0 |
| iNaturalist observation 247889837 | Ashwin A | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/247889837> | BedGarden, CallCrow2 |
| iNaturalist observation 211424283 | Ashwin | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/211424283> | BedGarden, CallCrow1 |
| iNaturalist observation 248369496 | a contributor of iNaturalist | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | <https://www.inaturalist.org/observations/248369496> | CallDog1, CallDog4 |
| iNaturalist observation 92663106 | Ramnarayan K | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/92663106> | CallDog0, CallDog3 |
| iNaturalist observation 86198175 | a contributor of iNaturalist | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | <https://www.inaturalist.org/observations/86198175> | CallDog2 |
| Dogs barking, Magong City | Wu, Tsan-Cheng | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_26274_30363> | Bark0, Bark1, Bark2, Bark3, Bark4 |
| iNaturalist observation 72247095 | Stuart Fisher | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/72247095> | CallFrog0 |
| iNaturalist observation 258836409 | Aurelijus Narbutas | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/258836409> | CallFrog1, CallFrog2 |
| iNaturalist observation 273943213 | Wich'yanan (Jay) Limparungpatthanakij | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/273943213> | CallGecko0 |
| iNaturalist observation 211453422 | Ashwin | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/211453422> | CallKingfisher1 |
| iNaturalist observation 258702900 | Aurelijus Narbutas | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/258702900> | CallKingfisher0, CallKingfisher2 |
| iNaturalist observation 326637710 | Ram Dayal Vaishnav | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/326637710> | BedGarden, CallKoel0 |
| iNaturalist observation 191528570 | Ana Ka'ahanui | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/191528570> | BedGarden, CallKoel2 |
| iNaturalist observation 146038004 | Donald Davesne | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/146038004> | BedGarden, CallKoel1 |
| Liyu Lake, Lake Sound | Wu, Tsan-Cheng | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_24826_28807> | BedLake |
| iNaturalist observation 223322419 | Ashwin | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/223322419> | CallLapwing1, CallLapwing2 |
| iNaturalist observation 276585943 | Ashwin A | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/276585943> | CallLapwing0 |
| iNaturalist observation 296223293 | Nandan Sreejith | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/296223293> | BedGarden, CallMyna0 |
| Frogs in a rice field, Java | Eric Desjeux | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_71995_84079> | BedFrogs, BedGarden, BedInsects |
| Frogs in a rice field (the lonely frog), Java | Eric Desjeux | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_71996_84080> | BedCrickets |
| Night in the rice fields, Bade | Wu, Tsan-Cheng | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_37561_43005> | BedCrickets |
| Wind in palm trees, Marrakesh | udo noll | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_21778_25315> | BedGarden, BedPalms |
| Children Playground, Banqiao | Wu, Tsan-Cheng | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_29096_33491> | School |
| ADM monsoon Thunder and Rain, Singapore | rossadrian | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_30633_35239> | ThunderNear0, ThunderNear1, ThunderNear2, ThunderNear3, ThunderNear4, ThunderNear5 |
| Rain, Jinfeng | Wu, Tsan-Cheng | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_39377_45721> | BedRainRoad |
| iNaturalist observation 210159179 | Ashwin | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/210159179> | BedGarden, CallRobin2 |
| iNaturalist observation 252137076 | Ashwin | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/252137076> | BedGarden, CallRobin1, CallRobin4 |
| iNaturalist observation 349474295 | Arbor Chetia | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/349474295> | BedGarden, CallRobin0, CallRobin3 |
| iNaturalist observation 261891862 | a contributor of iNaturalist | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | <https://www.inaturalist.org/observations/261891862> | CallRooster1 |
| iNaturalist observation 40129075 | srsvivos | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/40129075> | CallRooster0 |
| Fuh-Hsing Primary School, Standing under a big tree | Wu, Tsan-Cheng | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_18595_21598> | School |
| iNaturalist observation 296693749 | P Jeganathan | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/296693749> | BedGarden, CallSquirrel0, CallSquirrel2 |
| iNaturalist observation 257225120 | P Jeganathan | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/257225120> | BedGarden, CallSquirrel1 |
| iNaturalist observation 253239426 | Ashwin | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/253239426> | BedGarden, CallTailorbird0, CallTailorbird1 |
| Thunder, Bade | Wu, Tsan-Cheng | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_37020_42653> | ThunderFar3 |
| Thunder sound, Puli | Wu, Tsan-Cheng | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_31628_37116> | ThunderFar0, ThunderFar1, ThunderFar2 |
| iNaturalist observation 96372359 | P Jeganathan | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/96372359> | CallToad0 |
| iNaturalist observation 372115844 | lunarjade | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | <https://www.inaturalist.org/observations/372115844> | CallToad1, CallToad2 |
| Alleppey Traffic, Kerala | Stuart Fisher | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | <https://archive.org/details/aporee_63708_73349> | BedTown |
| 37 hits/punches | Independent.nu | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | <https://opengameart.org/content/37-hitspunches> | Punch0, Punch1, Punch2, Punch3 |
| 15 vocal male strain/hurt/pain/jump sounds | qubodup | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | <https://opengameart.org/content/15-vocal-male-strainhurtpainjump-sounds> | HurtMan0, HurtMan1, HurtMan2, HurtMan3, HurtMan4 |
| Male Grunt/Yelling sounds | HaelDB | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | <https://opengameart.org/content/male-gruntyelling-sounds> | ShoutMan0, ShoutMan1, ShoutMan2 |
| Female Hurt Grunts & Groans | Nocturnal_Vanguard | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | <https://opengameart.org/content/female-hurt-grunts-groans> | HurtWoman0, HurtWoman1, HurtWoman2 |
| Female Scream 1 | Nocturnal_Vanguard | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) | <https://opengameart.org/content/female-scream-1> | ShoutWoman0 |
<!-- end of credits -->
