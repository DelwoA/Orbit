class_name Updates
extends Node
## Looks for a newer Orbit, and fetches it when the player agrees. The work is done by install.sh, which release.sh puts inside the app: it runs
## on its own, so it can put the new version in place after the game has quit. It writes how far it is into the file "status" in the folder below.
## A game started from Godot, or built without release.sh, has no install.sh and stays as it is.

signal changed

enum State { OFF, LOOKING, NEWEST, FOUND, LOADING, PREPARING, READY, FAILED }

const WORDS := {"newest": State.NEWEST, "found": State.FOUND, "downloading": State.LOADING, "preparing": State.PREPARING, "ready": State.READY, "failed": State.FAILED}
const AT_WORK := [State.LOADING, State.PREPARING, State.READY]     # install.sh is running, and writes every second
const SILENCE := 20.0                                             # seconds without a word before it counts as stopped
const PATIENCE := 90.0                                            # seconds for the first word: longer than install.sh waits for GitHub

var state := State.OFF
var version := ""                                                 # the newest one
var bytes_here := 0
var bytes_all := 0
var reason := ""                                                  # why it failed
var only_restart := false                                         # the new version starts with Restart, and not when the player quits
var beyond := ""                                                  # what a newer version needs that this Mac does not have
var _app: String
var _folder: String
var _command := ""
var _asked := false                                               # by the player: only then a failure is worth a message
var _since := 0.0
var _next := 0.0


func _init(app := OS.get_executable_path().get_base_dir().get_base_dir().get_base_dir(), folder := ProjectSettings.globalize_path("user://update")) -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	_app = app
	_folder = folder


func look(asked := false) -> void:
	if not FileAccess.file_exists(_script()):
		return
	var restarted := FileAccess.file_exists(_folder.path_join("reopen"))    # install.sh opened the game again, with the new version or without
	if restarted:
		DirAccess.remove_absolute(_folder.path_join("reopen"))
	if FileAccess.file_exists(_status()) and ((_age() < SILENCE and _word() in AT_WORK) or (restarted and _word() == State.FAILED)):
		_command = "--update"                                     # from before the last quit
		_asked = true
		_read()
		return
	_run("--check", State.LOOKING, asked)


## What the button does.
func act() -> void:
	if state in [State.NEWEST, State.FAILED] and FileAccess.file_exists(_folder.path_join("refused")):
		DirAccess.remove_absolute(_folder.path_join("refused"))    # versions that did not start: the player wants to try again
	match state:
		State.NEWEST:
			look(true)
		State.FOUND:
			_run("--update", State.LOADING, true)
		State.FAILED:
			if fetching():
				_run("--update", State.LOADING, true)
			else:
				look(true)
		State.READY:
			FileAccess.open(_folder.path_join("reopen"), FileAccess.WRITE)
			get_tree().quit()


## The player has asked for the update, so it matters when it fails.
func fetching() -> bool:
	return _command == "--update"


func can_act() -> bool:
	return state in [State.NEWEST, State.FOUND, State.FAILED, State.READY]


## The words on the button.
func offer() -> String:
	match state:
		State.LOOKING:
			return "Looking for a new version"
		State.FOUND:
			return "Update to %s (%d MB)" % [version, maxi(1, ceili((bytes_all - bytes_here) / 1e6))]
		State.LOADING:
			return "Downloading %s: %d%%" % [version, 100 * bytes_here / maxi(1, bytes_all)] if bytes_all else "Starting the download"
		State.PREPARING:
			return "Preparing %s" % version
		State.READY:
			return "Restart to get %s" % version
		State.FAILED when _asked:
			return "Try again"
	return "Check for updates"


## The line under the button.
func note() -> String:
	match state:
		State.NEWEST when beyond != "":
			return beyond
		State.NEWEST when _asked:
			return "Orbit %s is the newest version." % _own_version()
		State.FOUND when fetching():
			return "The small update does not fit your copy, so this is the whole game."
		State.LOADING, State.PREPARING:
			return "You can go on playing."
		State.READY when only_restart:
			return "If you quit instead, it is offered again the next time."
		State.READY:
			return "Or quit when you like. The next start is the new version."
		State.FAILED when _asked:
			return "That did not work: %s" % reason
	return "You have Orbit %s." % _own_version()


static func _own_version() -> String:
	return ProjectSettings.get_setting("application/config/version")


func _script() -> String:
	return _app.path_join("Contents/Resources/install.sh")


func _status() -> String:
	return _folder.path_join("status")


func _age() -> float:
	return Time.get_unix_time_from_system() - FileAccess.get_modified_time(_status())


func _word() -> State:
	return WORDS.get(FileAccess.get_file_as_string(_status()).get_slice(" ", 0).strip_edges(), State.FAILED)


func _run(command: String, meanwhile: State, asked: bool) -> void:
	_command = command
	_asked = asked
	_since = _seconds()
	state = meanwhile
	bytes_here = 0
	bytes_all = 0
	if FileAccess.file_exists(_status()):
		DirAccess.remove_absolute(_status())                      # so that the next word is a new one
	OS.create_process("/bin/bash", [_script(), command, _app, _folder])
	changed.emit()


func _process(_dt: float) -> void:
	if state == State.OFF or _seconds() < _next:
		return
	_next = _seconds() + 0.5
	if FileAccess.file_exists(_status()):
		_read()
	elif _seconds() - _since > PATIENCE:
		_fail("GitHub did not answer. Try again in a few minutes.")


func _read() -> void:
	var before := [state, bytes_here, reason]
	var text := FileAccess.get_file_as_string(_status()).strip_edges()
	state = _word()
	if state == State.FAILED:
		reason = text.trim_prefix("failed").strip_edges()
	else:
		var parts := text.split(" ")
		version = parts[1] if parts.size() > 1 else ""
		only_restart = parts.size() > 4 and parts[4] == "restart"
		beyond = _needs(parts.slice(2)) if state == State.NEWEST else ""
		bytes_here = parts[2].to_int() if parts.size() > 3 and state != State.NEWEST else 0
		bytes_all = parts[3].to_int() if parts.size() > 3 and state != State.NEWEST else 0
	if state in AT_WORK and _age() > SILENCE:
		_fail("the update stopped.")
	elif before != [state, bytes_here, reason]:
		changed.emit()


## install.sh says "newest 0.2.4 0.3.0 chip" or "newest 0.2.4 0.3.0 macos 15.0" when there is a version that is not for this Mac.
static func _needs(words: PackedStringArray) -> String:
	if words.size() < 2:
		return ""
	if words[1] == "chip":
		return "Orbit %s needs a Mac with an M2 chip or newer. You have the last version for this Mac." % words[0]
	return "Orbit %s needs macOS %s or newer." % [words[0], words[2] if words.size() > 2 else ""]


func _fail(why: String) -> void:
	if state == State.FAILED and reason == why:
		return
	state = State.FAILED
	reason = why
	changed.emit()


static func _seconds() -> float:
	return Time.get_ticks_msec() / 1000.0
