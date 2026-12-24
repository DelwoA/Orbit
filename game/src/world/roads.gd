class_name Roads
## The road network: lanes for traffic, street names, and routes.

static var nodes: PackedVector3Array
static var points: PackedVector3Array
static var edges: PackedInt32Array                                # 8 numbers each: node a, node b, first point, point count, rank, oneway, name, elevated
static var shape: PackedFloat32Array                              # 2 numbers each: width in metres, speed in km/h
static var length: PackedFloat32Array
static var lights: PackedFloat32Array                             # 4 numbers each: phase and stop line for both directions, see pipeline/roads.py
static var leaving: Array[PackedInt32Array] = []                  # per node: edge * 2 + (1 when driven backwards)
static var _grid: Dictionary[Vector2i, PackedInt32Array] = {}     # edges near each 64 m square
static var _star := AStar3D.new()

const CELL := 64.0


static func prepare() -> void:
	var f := BinFile.open("res://world/graph.bin")
	nodes = f.vec3s("nodes")
	points = f.vec3s("pts")
	edges = f.ints("edges")
	shape = f.floats("shape")
	lights = f.floats("lights")
	leaving.resize(nodes.size())
	for i in nodes.size():
		leaving[i] = PackedInt32Array()
		_star.add_point(i, nodes[i])
	var count := edges.size() / 8
	length.resize(count)
	for e in count:
		var a := edges[e * 8]
		var b := edges[e * 8 + 1]
		var first := edges[e * 8 + 2]
		var total := 0.0
		for i in range(first, first + edges[e * 8 + 3] - 1):
			total += points[i].distance_to(points[i + 1])
			var key := Vector2i(floori(points[i].x / CELL), floori(points[i].z / CELL))
			var end := Vector2i(floori(points[i + 1].x / CELL), floori(points[i + 1].z / CELL))
			for x in range(mini(key.x, end.x), maxi(key.x, end.x) + 1):
				for z in range(mini(key.y, end.y), maxi(key.y, end.y) + 1):
					var cell := Vector2i(x, z)
					if not _grid.has(cell):
						_grid[cell] = PackedInt32Array()
					if _grid[cell].is_empty() or _grid[cell][-1] != e:
						_grid[cell].append(e)
		length[e] = total
		leaving[a].append(e * 2)
		if edges[e * 8 + 5] == 0:
			leaving[b].append(e * 2 + 1)
		if a != b:
			_star.connect_points(a, b, edges[e * 8 + 5] == 0)
	for i in nodes.size():                                        # junctions of small lanes cost more, so routes prefer main roads
		var best := 0
		for way in leaving[i]:
			best = maxi(best, edges[(way >> 1) * 8 + 4])
		_star.set_point_weight_scale(i, lerpf(2.2, 1.0, clampf(best / 5.0, 0.0, 1.0)))


static func edges_near(p: Vector3, reach: float) -> PackedInt32Array:
	var out := PackedInt32Array()
	var seen := {}
	for x in range(floori((p.x - reach) / CELL), floori((p.x + reach) / CELL) + 1):
		for z in range(floori((p.z - reach) / CELL), floori((p.z + reach) / CELL) + 1):
			for e in _grid.get(Vector2i(x, z), PackedInt32Array()):
				if not seen.has(e):
					seen[e] = true
					out.append(e)
	return out


## The closest point on any road: {edge, at (metres from its start), point, distance}; empty when nothing is in reach.
static func nearest(p: Vector3, reach := 90.0, skip_elevated := false) -> Dictionary:
	var best := reach
	var out := {}
	for e in edges_near(p, reach):
		if skip_elevated and edges[e * 8 + 7] == 1:
			continue
		var first := edges[e * 8 + 2]
		var gone := 0.0
		for i in range(first, first + edges[e * 8 + 3] - 1):
			var a := points[i]
			var b := points[i + 1]
			var q := Geometry3D.get_closest_point_to_segment(Vector3(p.x, 0, p.z), Vector3(a.x, 0, a.z), Vector3(b.x, 0, b.z))
			var d := Vector2(q.x - p.x, q.z - p.z).length()
			var step := a.distance_to(b)
			if d < best:
				var run := Vector2(b.x - a.x, b.z - a.z).length()
				var u := Vector2(q.x - a.x, q.z - a.z).length() / maxf(run, 0.001)
				best = d
				out = {"edge": e, "at": gone + step * u, "point": a.lerp(b, u), "distance": d, "dir": (b - a).normalized()}
			gone += step
	return out


## Whether something that needs `room` metres on each side would stand in the road here.
static func in_lane(p: Vector3, room: float) -> bool:
	for e in edges_near(p, 20.0):
		var first := edges[e * 8 + 2]
		var reach := shape[e * 2] * 0.5 + room
		if edges[e * 8 + 7] == 1:                                 # on a bridge over this place
			continue
		for i in range(first, first + edges[e * 8 + 3] - 1):
			var q := Geometry2D.get_closest_point_to_segment(Vector2(p.x, p.z), Vector2(points[i].x, points[i].z), Vector2(points[i + 1].x, points[i + 1].z))
			if q.distance_to(Vector2(p.x, p.z)) < reach:
				return true
	return false


## Position and direction at a distance along a way (edge * 2 + backwards).
static func along(way: int, metres: float) -> Array[Vector3]:
	var e := way >> 1
	var first := edges[e * 8 + 2]
	var last := first + edges[e * 8 + 3] - 1
	var left := clampf(metres if way & 1 == 0 else length[e] - metres, 0.0, length[e])
	var dir := Vector3.FORWARD
	for i in range(first, last):
		var step := points[i].distance_to(points[i + 1])
		if step < 1e-4:
			continue
		dir = (points[i + 1] - points[i]) / step
		if left <= step or i == last - 1:
			var p := points[i].lerp(points[i + 1], clampf(left / step, 0.0, 1.0))
			return [p, dir if way & 1 == 0 else -dir]
		left -= step
	return [points[first], dir]


## Metres before the end of a way where its stop line is, or -1 where no light stands.
static func stop_line(way: int) -> float:
	var i := (way >> 1) * 4 + (way & 1) * 2
	return lights[i + 1] if lights[i] > 0.0 else -1.0


## Whether vehicles on this way have to stop at its light. `clock` counts seconds.
static func is_red(way: int, clock: float) -> bool:
	var code := int(lights[(way >> 1) * 4 + (way & 1) * 2]) - 1
	return code >= 0 and light(code % 2, (code / 2) * 17.0, clock) != 2


## Colour of a light: 0 red, 1 amber, 2 green. The two turns of a junction take 30 seconds each. signal.gdshader does the same.
static func light(turn: int, ahead: float, clock: float) -> int:
	var t := fposmod(clock + ahead - 30.0 * turn, 60.0)
	return 2 if t < 24.0 else (1 if t < 27.0 else 0)


static func end_node(way: int) -> int:
	return edges[(way >> 1) * 8 + (1 if way & 1 == 0 else 0)]


static func rank(way: int) -> int:
	return edges[(way >> 1) * 8 + 4]


static func street_name(e: int) -> String:
	return Land.info.roads[edges[e * 8 + 6]]


## The points of one road between two distances along it, both ends included. Runs backwards when `to` is the smaller one.
static func piece(e: int, from: float, to: float) -> PackedVector3Array:
	var low := minf(from, to)
	var high := maxf(from, to)
	var first := edges[e * 8 + 2]
	var out := PackedVector3Array([along(e * 2, low)[0]])
	var gone := 0.0
	for i in range(first, first + edges[e * 8 + 3] - 1):
		gone += points[i].distance_to(points[i + 1])
		if gone > low and gone < high:
			out.append(points[i + 1])
	out.append(along(e * 2, high)[0])
	if from > to:
		out.reverse()
	return out


## Points of the way by road from one place to another. Empty when there is no connection.
static func route(from: Vector3, to: Vector3) -> PackedVector3Array:
	const WRONG_WAY := 100000.0                                   # added when more than 5 m of the first or last road would be driven against its direction
	var a := nearest(from, 400.0)
	var b := nearest(to, 400.0)
	if a.is_empty() or b.is_empty():
		return PackedVector3Array()
	var a_one_way := edges[a.edge * 8 + 5] == 1
	var b_one_way := edges[b.edge * 8 + 5] == 1
	if a.edge == b.edge and (b.at >= a.at or not a_one_way):
		return piece(a.edge, a.at, b.at)
	var best := PackedInt64Array()
	var least := INF
	var leave_at := 0.0                                           # where the way leaves the first road and joins the last one, in metres along them
	var join_at := 0.0
	for i in 2:                                                    # either end of the first and last road may be the right one
		for k in 2:
			var ids := _star.get_id_path(edges[a.edge * 8 + i], edges[b.edge * 8 + k])
			if ids.is_empty():
				continue
			var out_at := length[a.edge] * i
			var in_at := length[b.edge] * k
			var cost := absf(out_at - a.at) + absf(in_at - b.at)
			if (i == 0 and a_one_way and a.at > 5.0) or (k == 1 and b_one_way and length[b.edge] - b.at > 5.0):
				cost += WRONG_WAY
			for n in ids.size() - 1:
				cost += nodes[ids[n]].distance_to(nodes[ids[n + 1]])
			if cost < least:
				least = cost
				best = ids
				leave_at = out_at
				join_at = in_at
	if best.is_empty():
		return PackedVector3Array()
	var out := piece(a.edge, a.at, leave_at)
	for n in best.size() - 1:
		var pick := -1
		for way in leaving[best[n]]:
			if end_node(way) == best[n + 1] and (pick < 0 or length[way >> 1] < length[pick >> 1]):
				pick = way
		if pick < 0:
			out.append(nodes[best[n]])
			continue
		var e := pick >> 1
		out.append_array(piece(e, 0.0, length[e]) if pick & 1 == 0 else piece(e, length[e], 0.0))
	out.append_array(piece(b.edge, join_at, b.at))
	return out
