# Progress: Orbit in Unreal Engine

Orbit moves from Godot to Unreal Engine 5.9. The Godot game in `game/` stays the public version until the Unreal one in `unreal/` does everything it does. How it is built, and why, is in [docs/unreal.md](../unreal.md).

<!-- progress:summary:start -->
| Phase | Tasks done | Progress | Open must-fix | Open later |
|---|---|---|---|---|
| [Phase 1: Foundation](phase-1-foundation.md) | 7 of 8 | 87% | 0 | 0 |
| [Phase 2: One square kilometre of Piliyandala](phase-2-town-square.md) | 6 of 11 | 54% | 0 | 0 |
| [Phase 3: The player](phase-3-player.md) | 0 of 6 | 0% | 0 | 0 |
| [Phase 4: Vehicles](phase-4-vehicles.md) | 0 of 6 | 0% | 0 | 0 |
| [Phase 5: A living town](phase-5-life.md) | 0 of 7 | 0% | 0 | 0 |
| [Phase 6: The whole map](phase-6-whole-map.md) | 4 of 6 | 66% | 0 | 0 |
| [Phase 7: The rest of the game](phase-7-game.md) | 0 of 6 | 0% | 0 | 0 |
| [Phase 8: Checked and released](phase-8-release.md) | 1 of 5 | 20% | 0 | 0 |
| [Phase 9: The graphics pass](phase-9-graphics.md) | 0 of 10 | 0% | 0 | 0 |

Waiting on the owner: 2 open ([waiting-on-owner.md](waiting-on-owner.md)). Backlog: 0 must-fix, 0 later ([backlog.md](backlog.md)).
<!-- progress:summary:end -->

Being built right now: the open pull requests.

## How these files are kept

- Each pull request updates the lines for its own work, in the same diff: it ticks its task ("Done in #PR"), adds a `must:` line for a real problem it could not fix, and changes [waiting-on-owner.md](waiting-on-owner.md) when it needs Delwo or uses an answer.
- A task is ticked only when it was seen working in the running game or its test, with the picture, the log or the numbers in the pull request.
- `must:` is a real bug people will hit, or a licence or data-loss problem. A phase is complete only when every task is ticked and no `must:` is open. `later:` never blocks a phase.
- The numbers between the markers come from `sh .github/scripts/progress.sh --write` and are checked in CI. Never edit them by hand; after a rebase conflict in them, run the script again.

## Releases

None of the Unreal version yet. The Godot version is at 0.2.4, its last one: it only offers the Unreal version to Macs that can run it.
