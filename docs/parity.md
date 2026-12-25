# What the Unreal version has to do before it replaces the Godot one

Taken on 25 December 2026 from the README, the options and the 63 tests of the Godot game (version 0.2.3). "Yes" means seen in the running Unreal game, not only written.

| | What the Godot game does | In Unreal |
|---|---|---|
| | **Moving** | |
| 1 | Walk, stroll (Alt), sprint (Shift) and jump; the feet match the ground they pass | yes |
| 2 | A camera that stays out of walls, nearer and further with the mouse wheel, first person with C | yes |
| 3 | Climb garden walls, cars and roofs; hand over hand up a house; get down to a lower roof; let go | yes |
| 4 | A fall of 2 m does nothing, one of 9 m hurts; the body falls loosely and gets up; strength comes back later | yes |
| 5 | Swim in deep water; a jump into water does not hurt | yes |
| 6 | Punch, kick and guard; a blow lands when the fist arrives, and only on somebody in front | yes |
| 7 | Nobody and nothing leaves the map; what is searched, driven or walked stays inside it | yes |
| | **Vehicles** | |
| 8 | Take any of the vehicles: walk round to the driver's door, open it, pull the driver out, get in; break it off half way | yes |
| 9 | Drivers differ: some run, some fight back; people near see a theft | yes |
| 10 | Get out; jump out of a moving vehicle and roll | yes |
| 11 | Each kind reaches its own speed, stops, stands level and does not tip over in a normal bend | yes |
| 12 | A push moves a parked vehicle a little and never throws it; two vehicles are never inside each other | yes |
| 13 | Horn (H), back on its wheels (R), lights at night, handbrake | yes |
| 14 | An engine under water stops, and runs again after travelling to dry land | yes |
| | **The town** | |
| 15 | Traffic keeps left, waits before the line at red, goes on green, brakes for the player, never gets stuck for good | yes |
| 16 | Shops have customers and parked vehicles in front, none of them in the road | yes |
| 17 | People walk, notice, flee, cower, fight back, fall and get up; nobody stays lying in the road | yes |
| 18 | A vehicle at speed, or a run into somebody, knocks people over; a walking pace does not | yes |
| 19 | Dogs and cows near their home; the bread van with its tune | dogs and cows yes; the bread van drives its round, but it is in none of the test pictures, and its tune was only measured |
| 20 | Clock towers that show the time of the game | yes |
| 21 | Boards beside the road, never in it; shops one can look into | yes |
| | **Sky and weather** | |
| 22 | Sun, moon and lamps by the time of day; lit windows; haze in the evening | yes |
| 23 | Clear, cloudy and monsoon (T), with rain, wet roads, puddles and thunder; the clock moves on with Y | yes |
| | **Map and menus** | |
| 24 | Title screen; loading behind a cover, never a view of half a town | yes |
| 25 | Minimap, map, search over almost 2,000 places, a route along real roads (one-way roads kept) | yes |
| 26 | Fast travel that arrives beside the road, on the ground, with room, also from a vehicle or half way into one | yes |
| 27 | Pause; graphics presets, weather, time of day, traffic, volume and mouse speed; all kept after quitting | yes |
| 28 | A photo with P; gamepads | the photo yes; the buttons of gamepads are set up as before, but nobody has held one |
| 29 | Sounds of engines, street, weather, voices, blows and steps, none too loud | yes, measured; nobody has listened to it yet |
| | **Updates** | |
| 30 | Asks GitHub at the start, shows a new version, downloads while one plays, installs at the next start, survives a full disk or an interruption | yes in 48 tests with stand-ins for the app and for GitHub; from one Unreal version to the next it can only be tried with 0.3.1 |
| 31 | An installed Godot version 0.2.2 or 0.2.3 finds the Unreal version by itself; a Mac with an M1 is not offered it | yes: 0.2.3 and 0.2.4 were updated to the finished 0.3.0. On an M1, 0.2.4 does not offer it; 0.2.2 and 0.2.3 do, and there 0.3.0 says at its start that it needs an M2 |

## Different on purpose

- **Boards.** The Godot game shows 1,110 boards read from street photos (CC BY-SA). Unreal's licence does not allow them, so boards come from open map data until there are own photos.
- **Macs.** M2 or newer, because Nanite needs it. The Godot version stays available for M1.
- **Vehicles.** 13 instead of 12: a scooter is new.
- **Trees, houses, streets.** Not the same ones at each address: both games make up what the map does not say, by different rules.
