extends Node
## Tests how the game shows and starts an update, with a stand-in for install.sh (tests/install.sh tests the real one). A few seconds:
##   godot --headless --path game res://tests/updates.tscn
## The exit code is the number of failed checks.

const State := Updates.State

var failed := 0
var checks := 0
var box := OS.get_cache_dir().path_join("orbit-updates-test-%d" % OS.get_process_id())
var app := box.path_join("My Apps/Orbit.app")
var folder := box.path_join("player data/update")
var updates: Updates


func _ready() -> void:
	DirAccess.make_dir_recursive_absolute(app.path_join("Contents/Resources"))
	DirAccess.make_dir_recursive_absolute(folder)
	await _no_script()
	await _whole_way()
	await _nobody_asked()
	await _not_for_this_mac()
	await _goes_silent()
	await _second_start()
	await _menu()
	OS.execute("/bin/rm", ["-r", box])
	print("%d checks, %d failed" % [checks, failed])
	get_tree().quit(mini(failed, 100))


func check(good: bool, what: String) -> void:
	checks += 1
	if not good:
		failed += 1
		print("     wrong: ", what)


## A script that writes what it was asked and then says these words.
func _script(says: String) -> void:
	_write(app.path_join("Contents/Resources/install.sh"), "printf '%%s\\n' \"$@\" > \"$3/asked\"\necho '%s' > \"$3/status\"\n" % says)


func _write(path: String, text: String) -> void:
	FileAccess.open(path, FileAccess.WRITE).store_string(text)


func _say(text: String) -> void:
	_write(folder.path_join("status"), text + "\n")


func _new_updates() -> void:
	if updates:
		updates.free()
	updates = Updates.new(app, folder)
	add_child(updates)


func _until(state: State) -> void:
	await _until_so(func() -> bool: return updates.state == state)
	check(updates.state == state, "the state is %s, not %s" % [State.find_key(updates.state), State.find_key(state)])


## Waits for the stand-in, which can take seconds on a busy Mac.
func _until_so(is_so: Callable) -> void:
	var limit := Time.get_ticks_msec() + 20000
	while not is_so.call() and Time.get_ticks_msec() < limit:
		await get_tree().process_frame


func _asked() -> PackedStringArray:
	return FileAccess.get_file_as_string(folder.path_join("asked")).strip_edges().split("\n")


func _no_script() -> void:
	_new_updates()
	updates.look()
	await get_tree().create_timer(0.7).timeout
	check(updates.state == State.OFF, "a game without install.sh looks for updates")


func _not_for_this_mac() -> void:
	for words: Array in [["newest 0.2.4 0.3.0 chip", "M2 chip"], ["newest 0.2.4 0.3.0 macos 15.0", "macOS 15.0"], ["newest 0.2.4", "You have Orbit"]]:
		_script(words[0])
		_new_updates()
		updates.look()
		await _until(State.NEWEST)
		check(updates.note().contains(words[1]), "after \"%s\" the note is: %s" % [words[0], updates.note()])
		check(updates.offer() == "Check for updates", "the button says: " + updates.offer())


func _whole_way() -> void:
	_script("found 0.3.0 0 26900000")
	_new_updates()
	updates.look()
	check(updates.state == State.LOOKING and not updates.can_act(), "it does not say that it is looking")
	await _until(State.FOUND)
	check(_asked() == PackedStringArray(["--check", app, folder]), "install.sh is started with %s" % _asked())
	check(updates.offer() == "Update to 0.3.0 (27 MB)", updates.offer())
	_script("downloading 0.3.0 13450000 26900000")
	updates.act()
	check(updates.state == State.LOADING, "the old answer is still shown after the click")
	check(updates.offer() == "Starting the download", updates.offer())
	await _until_so(func() -> bool: return updates.bytes_here > 0)
	check(_asked()[0] == "--update", "the click starts %s" % _asked()[0])
	check(updates.offer() == "Downloading 0.3.0: 50%", updates.offer())
	check(not updates.can_act(), "it can be started twice")
	_say("ready 0.3.0 26900000 26900000")
	await _until(State.READY)
	check(updates.offer() == "Restart to get 0.3.0" and updates.can_act(), updates.offer())
	check(updates.note() == "Or quit when you like. The next start is the new version.", updates.note())
	_say("ready 0.3.0 26900000 26900000 restart")
	await _until_so(func() -> bool: return updates.only_restart)
	check(updates.note() == "If you quit instead, it is offered again the next time.", updates.note())
	_say("failed the disk is full.")
	await _until(State.FAILED)
	check(updates.offer() == "Try again" and updates.note() == "That did not work: the disk is full.", "%s / %s" % [updates.offer(), updates.note()])
	_script("found 0.3.0 0 620000000")
	_write(folder.path_join("refused"), "0.3.0\n")
	updates.act()
	check(not FileAccess.file_exists(folder.path_join("refused")), "a version that did not start once can never be tried again")
	await _until(State.FOUND)
	check(_asked()[0] == "--update", "trying again starts %s" % _asked()[0])
	check(updates.offer() == "Update to 0.3.0 (620 MB)" and updates.note().begins_with("The small update does not fit"), "%s / %s" % [updates.offer(), updates.note()])


## No internet at the start of the game is not worth a message.
func _nobody_asked() -> void:
	_script("failed GitHub did not answer. Try again in a few minutes.")
	_new_updates()
	updates.look()
	await _until(State.FAILED)
	check(updates.offer() == "Check for updates" and not "GitHub" in updates.note(), "%s / %s" % [updates.offer(), updates.note()])
	updates.act()
	await _until_so(func() -> bool: return "GitHub" in updates.note())
	check(_asked()[0] == "--check" and "GitHub did not answer" in updates.note(), updates.note())
	_script("newest 0.2.2")
	updates.act()
	await _until(State.NEWEST)
	check("is the newest version" in updates.note(), updates.note())


## install.sh was killed: the player can start it again.
func _goes_silent() -> void:
	_script("downloading 0.3.0 100 26900000")
	_new_updates()
	updates.act()
	updates._run("--update", State.LOADING, true)
	await _until_so(func() -> bool: return updates.bytes_here > 0)
	check(updates.state == State.LOADING, "a download that goes on counts as stopped")
	OS.execute("/usr/bin/touch", ["-t", "202601010000", folder.path_join("status")])
	await _until(State.FAILED)
	check(updates.offer() == "Try again" and updates.can_act(), updates.offer())
	_say("downloading 0.3.0 200 26900000")                        # the Mac was only asleep
	await _until(State.LOADING)


## The player quit during the download, which goes on, and starts the game again.
func _second_start() -> void:
	_say("downloading 0.3.0 100 26900000")
	_script("found 0.3.0 0 26900000")
	DirAccess.remove_absolute(folder.path_join("asked"))
	_new_updates()
	updates.look()
	await get_tree().create_timer(0.8).timeout
	check(updates.state == State.LOADING and not FileAccess.file_exists(folder.path_join("asked")), "a second download is started beside the first")
	OS.execute("/usr/bin/touch", ["-t", "202601010000", folder.path_join("status")])
	_new_updates()
	updates.look()
	await _until(State.FOUND)
	_say("ready 0.3.0 1 1")
	_new_updates()
	updates.look()
	_say("failed the disk is full.")
	await _until(State.FAILED)
	check(updates.note() == "That did not work: the disk is full." and updates.offer() == "Try again", "an update from before the last quit fails without a word: %s" % updates.note())
	_say("failed another Orbit is still open.")                  # install.sh gave up after Restart, and opened the game again
	_write(folder.path_join("reopen"), "")
	_new_updates()
	updates.look()
	check(updates.state == State.FAILED and "another Orbit" in updates.note(), "nobody says why the restart did not bring the new version: %s" % updates.note())
	check(not FileAccess.file_exists(folder.path_join("reopen")), "the next start would show the same again")
	_script("found 0.3.0 0 26900000")
	_new_updates()
	updates.look()                                                # an old failure is no news
	await _until(State.FOUND)


func _menu() -> void:
	var menu := Menu.new()
	menu.updates = updates
	add_child(menu)
	check(menu._update.visible and menu._update.text == "Update to 0.3.0 (27 MB)", "the pause menu shows: %s" % menu._update.text)
	check(not menu._offer.visible, "the title offers the update before the map is there")
	menu.ready_to_start()
	check(menu._offer.visible, "the title does not offer the update")
	var begun := [false]
	menu.started.connect(func() -> void: begun[0] = true)
	_script("downloading 0.3.0 0 26900000")
	_press(KEY_U)
	check(updates.state == State.LOADING and not begun[0], "U does not start the update, or starts the game")
	while not FileAccess.file_exists(folder.path_join("status")):
		await get_tree().process_frame
	_say("failed the disk is full.")
	await _until(State.FAILED)
	check(menu._offer.is_visible_in_tree() and "disk is full" in menu._offer.get_child(2).text, "the title says nothing about the failed update")
	_say("downloading 0.3.0 0 26900000")
	await _until(State.LOADING)
	_press(KEY_U)
	check(begun[0], "U is dead while the update is loading")
	menu.free()


func _press(key: Key) -> void:
	var event := InputEventKey.new()
	event.physical_keycode = key
	event.keycode = key
	event.pressed = true
	Input.parse_input_event(event)
	Input.flush_buffered_events()
