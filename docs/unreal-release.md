# Releases and updates of the Unreal version

The Unreal version reaches players the way the Godot version does: a zip on the releases page, and an updater inside the app. `unreal/Scripts/package.sh` makes the app,
`unreal/Scripts/release.sh` signs it, has Apple check it and tries the update out. Neither publishes anything. The Godot version is in [building.md](building.md#release).

## Make a release

1. Raise `ProjectVersion` in `unreal/Config/DefaultGame.ini`. That is the only place with the version. Commit it.
2. `ORBIT_COMMIT=HEAD unreal/Scripts/package.sh` compiles, cooks and packs in `/Volumes/T7-Shield/Orbit/package` (`PACKAGE` names another folder). It needs 60 GB.
   The content is made by scripts and is not in git, so it always comes from the working copy.
3. Quit Orbit. `unreal/Scripts/release.sh` needs the certificate and the login from [building.md](building.md#release).
4. Write notes. Their first sentence is what players read in the game, so it says in plain words what is new.
5. When the owner says so, run the command that `release.sh` prints. It publishes the zip and its table together.

`package.sh --dry-run` prepares the project and shows the command for Unreal. `package.sh --finish <app>` does the second half with an app that Unreal has made before.
`release.sh --dry-run` signs for this Mac only and leaves out Apple and GitHub.

What `package.sh` changes in the app that Unreal makes:

| Unreal gives | Orbit has | Why |
|---|---|---|
| A sandbox without network for Shipping apps | No sandbox and no entitlements, with the hardened runtime | In that sandbox nothing can be updated |
| `Orbit-Mac-Shipping.app` and a program of that name | `Orbit.app` and `Orbit` | Installed copies wait for a process called `Orbit` to end |
| macOS 14 as the oldest | macOS 15 | Unreal needs it for shader model 6 (`MetalRHI.cpp`) |
| Nothing about chips | `OrbitNotOn` in `Info.plist`: Apple M1 | The same file asks for the graphics of an M2 |
| Permission for pages without https, texts for camera and microphone, a privacy file that says data is collected | None of that | Orbit does none of it |
| Unreal's icon | `game/icon.png` | |

It stops when files for developers are in the app, or when the zip would reach 2 GiB, which GitHub does not take. It also stops when the path of the home folder is in a file of the
app, or in what goes into Unreal's containers as it is (`Config`, `Shaders`, `Content/World`). It cannot look into the containers themselves, because they are compressed. The app
carries the commit it was made from (`OrbitMadeFrom` in its `Info.plist`), and `release.sh` takes no other.

## What version 0.2.3 does with a new release

This is what players have. It was read from `game/src/updates.gd` and `install.sh`, and tried on a copy of the installed app.

1. At the start it asks GitHub for the newest release by date, test versions included, and compares the versions.
2. It looks for `Orbit-<new>-from-<old>.zip`, and otherwise takes `Orbit-<new>-macOS-arm64.zip`. It shows the size.
3. After a click it downloads. A download that broke off goes on where it stopped.
4. It compares the SHA-256 with GitHub's, unpacks with `ditto` and takes `Orbit/Orbit.app`.
5. The new app must meet the rule of the installed one: the identifier `io.github.delwoa.orbit` and a Developer ID of team FMS4W53T57. Its version must be the one of the release.
6. Only now it reads the oldest macOS from the new app.
7. It waits until no process called `Orbit` runs, moves the old app aside, puts the new one there, deletes the old one, and opens the new one if the player chose Restart.

What that means for an Unreal app:

| Point | What happens | Answer |
|---|---|---|
| Finding the app, signature, names | Works if nothing in [the list below](#what-may-never-change) changes | `release.sh` tries it with the real 0.2.3 |
| M1 Macs | **Get the new version, which cannot run there.** 0.2.3 never looks at the chip | Last Godot version. For those who skip it, the new app says at its start in plain words that it needs an M2, and opens the page with all versions |
| macOS 14 | Refused, but only after the whole download | Last Godot version |
| Download of up to 2 GB instead of 620 MB | Works and goes on after a break. There is no look at the free space first, so a full disk is found out at the end. Nothing is lost | Last Godot version |
| Files above 4 GB in the zip | Work: tried with one of 4.7 GB | |
| Unpacking for longer than before | Works: it says every second that it is at work | |
| A new app that does not start | **The old one is gone** | Last Godot version |
| Settings and saves | Unreal has its own folder. The one of Godot stays and is not read | The options start afresh |

No release can stop a 0.2.3 on an M1. So the last Godot version has to be out some weeks before the first Unreal version, and the notes have to name the M2.

## The last Godot version

It is pull request 9, version 0.2.4, and changes `install.sh`, `updates.gd`, their tests and `building.md`. (`data/work/unreal/orders/godot-last.patch` was its first draft.)

- It reads the table of a release first. Chips and macOS are known before anything is offered.
- It takes the newest version that runs on this Mac, not the newest by date. So Macs with an M1 can still get repairs of the Godot version after the first Unreal version.
- On an M1 the menu says that the new version needs an M2 and that this is the last version for this Mac.
- It looks for free space before the download.
- After Restart it keeps the old app until the new one writes that it is up. If the new one ends before that, the old one comes back. Without Restart it does not exchange them, because
  nobody would see whether the new one starts. So `release.sh` tries the download and the checks from 0.2.4, and the exchange has to be tried by hand.
- The line for the terminal in the README uses the same script, so a first install on an M1 takes the last version that runs there. This works as soon as `install.sh` is on `main`.

## How the Unreal version updates itself

The rules are in `OrbitCore/Update*.h`, in plain C++. A small program without Unreal, `Orbit.app/Contents/Helpers/OrbitUpdater`, does the work. The module `OrbitUpdate`
starts it and shows how far it is. It is a program of its own because somebody has to be there when the game has ended, and to see whether the new one starts.

1. **Look**: 5 seconds after the start, and every 4 hours. It asks GitHub for the list of releases. It sends no version, no system, no language and no name; GitHub sees the
   address of the Mac, as with any page. Without network nothing is shown.
2. It takes the newest release whose table fits this Mac, and says so if the app lies where it cannot be replaced: on a disk image, moved by macOS (translocated), in a folder of another account.
3. **Download**, after a click. First it looks for free space. Then it fetches only the parts of the zip that this Mac does not have. After a break it goes on, also after a restart.
4. It writes each file itself: no path or link may leave the app, and each file must have the size and SHA-256 of the table, whose own SHA-256 is GitHub's.
5. It checks the signature of the whole app with the Security framework: our identifier, our team, Developer ID, checked by Apple (notarised). Then the version, the oldest macOS
   and the chips, which it reads from the signed app and not only from the table.
6. **Install and restart**, after a second click. The new app goes to a hidden folder beside the old one and is checked again there. Then the game is asked to quit, which
   saves it. A game without a slot, or one that cannot be saved, is asked about before, as with Quit.
7. When the game has ended, the two apps are exchanged in one step of the file system. There is no moment without a whole app, not even in a power cut.
8. The new app is started. It is up after 20 seconds in the game, or when the player quits it normally, and says so in a file. If it ends before that, the two are exchanged back,
   the old one opens and tells what happened. The versions that failed are kept in a list. The menu then says so with "Try the update again", and only that click offers them again.
9. If the old one cannot go back, it is not deleted. It gets the name `Orbit <version>.app` beside the broken one, or stays in the hidden folder, opens from there, and the menu says where it is.

Nothing is downloaded or installed without a click. Quitting the game does not install anything, and the download is kept. When the player logs out in the middle of an installation, the old
version stays or comes back, and the new one is still ready the next time.

Its files are in `~/Library/Application Support/io.github.delwoa.orbit/Update`. `log.txt` there tells what it did.

For the menus: `IOrbitUpdates::Get()` in `OrbitUpdates.h`. The texts have the keys `update_why_no_answer`, `_bad_release`, `_not_this_chip`, `_not_this_system`, `_from_image`,
`_translocated`, `_not_allowed`, `_odd_disk`, `_no_room`, `_broke_off`, `_damaged`, `_not_ours`, `_wrong_version`, `_still_open`, `_not_replaced`, `_not_started`, `_not_put_back` and `_stopped`, all with
`update_why` in front. Sinhala and Tamil are in `OrbitUi/Texts/updates.csv`. The message for an M1 comes before any table is read, so it is in English.

## Smaller updates

A release has one zip, and beside it a table with the place, size and SHA-256 of each file in it. The updater asks for the parts of the zip that changed, and copies the rest from the
installed app. Both ways end with the same files, and the signature is checked over the whole app, so nothing about the trust changes. There are no extra files for each older
version, as Godot has. This is built and tested.

How much it saves is decided by how Unreal packs the content. In one container, one changed board changes the container, and nearly every update would be nearly the whole download. So
`package.sh` gives groups of folders a container of their own:

| Container | Folders of `Content` | Before cooking |
|---|---|---|
| 1 | `Land` | 0.7 GB |
| 2 | `Signs` | 0.5 GB |
| 3 | `People`, `Characters` | 0.6 GB |
| 4 | `Sound` | 0.1 GB |
| 5 | the models: `Kit`, `Street`, `Trees`, `Parts`, `Vehicles`, `Inside` | 0.4 GB |
| 0 | all the rest: the map, `Player`, `Ui`, the engine's own content, and `World` | 0.3 GB |

- It writes a list of package names for each container into the staged project, and adds `bGenerateChunks=True` and `PackageChunkListFiles` to the staged `DefaultGame.ini`. The groups are `CONTAINERS` at the top
  of the script. It stops when one of their folders is missing, empty, or not named in `DirectoriesToAlwaysCook`. A new folder that is in no group goes into container 0, and so does the engine's content.
- The numbers have to stay. A folder that moves to another container is downloaded again by everybody, once.
- `Content/World` is staged as plain files and not as packages. Those go into `pakchunk0-Mac.pak`, beside the container `pakchunk0-Mac.ucas`. So a change of the map data brings that one file.
- Each container has its own part of the shaders. A change to a material that many folders use changes all their containers.
- The updater, `release.sh` and the table know nothing of containers. They work with whatever files the app has, so groups can be added or changed later. A test updates to a version in which containers are new,
  gone and renumbered.
- An update of the code alone brings the program and whatever cooking changed. **My estimate is 100 to 300 MB, and it is only an estimate.** It needs a cook that gives the same bytes for the same content. Check
  that by packing twice and comparing the two tables: `diff` shows the files that differ.

It is worth doing before the first Unreal release: the first update after it already gains.

## What may never change

Installed copies look for these. A release without one of them ends the updates of everybody who has the game:

- the repository `DelwoA/Orbit`, and tags like `v0.4.0`
- `Orbit-<version>-macOS-arm64.zip` below 2 GiB, with `Orbit/Orbit.app` in it, and its table `Orbit-<version>-macOS-arm64.json`
- the form of the table: new names may be added, none may go
- the identifier `io.github.delwoa.orbit`, the program name `Orbit`, and the team FMS4W53T57
- `Contents/Helpers/OrbitUpdater`, and the word that a new version writes when it is up
- the zip is packed by `zip`, whole and without encryption

## Tests

```bash
ORBIT_ONLY=update unreal/Scripts/test_core.sh update_      # the rules: versions, tables, zips, what the player sees
unreal/Source/OrbitUpdate/Tests/run.sh                     # the program, with stand-ins for the app and for GitHub. About a minute
```

The second one breaks downloads, changes bytes, signs with other names, fills a disk, takes away rights, runs from a disk image and kills the program 30 times in the middle of the exchange.
It opens small apps without windows. Neither runs in CI yet.

## Not proven, and left out

- Unreal has never run `package.sh` for a whole game. The second half and `release.sh --dry-run` were tried with a stand-in for the app.
- The containers were read out of the engine's source and never packed: which file `World` goes to, and that each container brings its own shaders and Unreal opens them. `package.sh` says "Careful" at the end when
  the number of containers is not the expected one.
- Nothing was sent to Apple. The rule for the signature was tried with the installed 0.2.3, which is notarised.
- macOS may ask the player whether Orbit may change apps (App Management). An app that is replaced by one of the same team should not need that, but this was not tried in `/Applications`.
- Someone who quits the new version while it is still loading for the first time gets the old one back.
- If the Mac loses power between the exchange and the first start, and the new version is broken, the old one is not brought back by itself. It is still there, in the
  hidden folder `.orbit-update-...` beside the app, until a version in its place has said that it is up.
- An account that may not write to `/Applications` is told so. The updater does not ask for the password of an administrator.
