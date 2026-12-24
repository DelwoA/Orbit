class_name BinFile
## Reads the array files written by pipeline/binfile.py.

const TYPES := {"float32": TYPE_FLOAT, "int32": TYPE_INT, "uint8": TYPE_NIL}

var _head: Dictionary
var _data: PackedByteArray
var _start := 0


## Returns null when the file is missing or damaged.
static func open(path: String) -> BinFile:
	var packed := FileAccess.get_file_as_bytes(path)
	if packed.size() < 8:
		return null
	var out := BinFile.new()
	out._data = packed.slice(4).decompress(packed.decode_u32(0), FileAccess.COMPRESSION_DEFLATE)
	if out._data.size() < 4:
		push_error("Damaged data file: %s" % path)
		return null
	var n := out._data.decode_u32(0)
	out._start = 4 + n
	out._head = JSON.parse_string(out._data.slice(4, 4 + n).get_string_from_utf8())
	return out


func has(name: String) -> bool:
	return _head.has(name)


func names() -> Array:
	return _head.keys()


func bytes(name: String) -> PackedByteArray:
	if not _head.has(name):
		return PackedByteArray()
	var h: Dictionary = _head[name]
	return _data.slice(_start + int(h.at), _start + int(h.at) + int(h.size))


func floats(name: String) -> PackedFloat32Array:
	return bytes(name).to_float32_array()


func ints(name: String) -> PackedInt32Array:
	return bytes(name).to_int32_array()


func vec3s(name: String) -> PackedVector3Array:
	return bytes(name).to_vector3_array()
