#include "RoadNetMaker.h"

#include <algorithm>
#include <limits>

namespace orbit
{
namespace
{
constexpr float WayStep = 5.0f, TurnStep = 1.2f;              // metres between the points of ways and turns
constexpr float SideGrip = 2.4f;                              // m/s2 to the side that people find comfortable
constexpr float Touching = 2.3f;                              // metres between the lines of two turns that cannot be driven at the same time

size_t at_(int i) { return static_cast<size_t>(i); }

float bendSpeed(float turned, float over)                     // radians in so many metres
{
	return std::sqrt(SideGrip * over / std::max(std::abs(turned), 1e-4f));
}
}

// ---- Making it ---------------------------------------------------------------------------------------------------------------------------

bool RoadNet::read(const Arrays& graph, const Area* within)
{
	*this = RoadNet();
	if (RoadNetMaker(*this, within).make(graph)) { return true; }
	*this = RoadNet();
	return false;
}

bool RoadNetMaker::make(const Arrays& graph)
{
	if (!readTables(graph)) { return false; }
	makeGrid();
	closeDoubles();
	joinNodes();
	makeJunctions();
	trimLegs();
	makeWays();
	makeTurns();
	setLights(graph);
	clearLines();
	makeClashes();
	openVerges();
	placeCrossings();
	placeStops();
	placeRanks();
	net.sortStops();
	net.sortCrossings();
	return true;
}

bool RoadNetMaker::readTables(const Arrays& graph)
{
	const std::span<const float> ns = graph.floats("nodes"), ps = graph.floats("pts"), shape = graph.floats("shape"), lights = graph.floats("lights");
	const std::span<const int32_t> rows = graph.ints("edges");
	const size_t count = rows.size() / 8;
	const int nodeCount = static_cast<int>(ns.size() / 3), pointCount = static_cast<int>(ps.size() / 3);
	if (!count || rows.size() % 8 || shape.size() != count * 2 || (!lights.empty() && lights.size() != count * 4)) { return false; }
	for (const float v : ps) { if (!std::isfinite(v)) { return false; } }
	for (size_t i = 0; i + 2 < ns.size(); i += 3) { nodes.push_back({ns[i], ns[i + 1], ns[i + 2]}); }
	mapped = nodes.size();
	net.centre.reserve(at_(pointCount));
	std::vector<Vec3> own;
	for (size_t i = 0; i < count; ++i)
	{
		const int32_t* r = &rows[i * 8];
		if (r[0] < 0 || r[1] < 0 || r[0] >= nodeCount || r[1] >= nodeCount || r[2] < 0 || r[3] < 2 || r[2] > pointCount - r[3]) { return false; }
		own.clear();
		for (int k = 0; k < r[3]; ++k)
		{
			const size_t q = at_(r[2] + k) * 3;
			own.push_back({ps[q], ps[q + 1], ps[q + 2]});
		}
		Edge e{};
		e.rank = std::clamp(r[4], 0, 6); e.name = r[6];
		e.oneway = r[5] != 0; e.elevated = r[7] != 0;
		e.width = std::clamp(shape[i * 2], 2.5f, 30.0f);
		for (const Stretch& s : clip(own))
		{
			e.a = r[0]; e.b = r[1];
			if (s.cutStart) { e.a = static_cast<int>(nodes.size()); nodes.push_back(s.line.front()); }
			if (s.cutEnd) { e.b = static_cast<int>(nodes.size()); nodes.push_back(s.line.back()); }
			addEdge(e, s.line);
			speeds.push_back(std::clamp(shape[i * 2 + 1], 5.0f, 110.0f));
			open_.push_back(1);
			open_.push_back(e.oneway ? 0 : 1);
			// The light for this direction stands at its end, which may lie outside.
			for (size_t k = 0; k < 4; ++k) { light.push_back(lights.empty() || (k < 2 ? s.cutEnd : s.cutStart) ? 0.0f : lights[i * 4 + k]); }
		}
	}
	inner.assign(net.edges_.size(), 0);
	at.resize(nodes.size());
	return !net.edges_.empty();
}

std::vector<RoadNetMaker::Stretch> RoadNetMaker::clip(const std::vector<Vec3>& line) const
{
	if (!area) { return {{line, false, false}}; }
	const auto isIn = [this](Vec3 p) { return p.x >= area->lo.x && p.x <= area->hi.x && p.z >= area->lo.y && p.z <= area->hi.y; };
	const auto edgeAt = [this](Vec3 in, Vec3 out)
	{
		float t = 1;
		const auto cut = [&t](float from, float to, float lo, float hi) { if (to < lo) { t = std::min(t, (lo - from) / (to - from)); } if (to > hi) { t = std::min(t, (hi - from) / (to - from)); } };
		cut(in.x, out.x, area->lo.x, area->hi.x);
		cut(in.z, out.z, area->lo.y, area->hi.y);
		return lerp(in, out, t);
	};
	constexpr float Least = 8;                                // metres: a shorter bit of road at the edge is no use to anybody
	std::vector<Stretch> found;
	for (size_t i = 0; i < line.size(); ++i)
	{
		if (!isIn(line[i])) { continue; }
		Stretch s;
		s.cutStart = i > 0;
		if (s.cutStart) { s.line.push_back(edgeAt(line[i], line[i - 1])); }
		while (i < line.size() && isIn(line[i])) { s.line.push_back(line[i++]); }
		s.cutEnd = i < line.size();
		if (s.cutEnd) { s.line.push_back(edgeAt(line[i - 1], line[i])); }
		float l = 0;
		for (size_t k = 1; k < s.line.size(); ++k) { l += length((s.line[k] - s.line[k - 1]).flat()); }
		if ((s.cutStart || s.cutEnd) && l < Least) { continue; }
		found.push_back(std::move(s));
	}
	return found;
}

void RoadNetMaker::addEdge(const Edge& like, const std::vector<Vec3>& line)
{
	std::vector<float> run{0};
	for (size_t k = 1; k < line.size(); ++k) { run.push_back(run.back() + length((line[k] - line[k - 1]).flat())); }
	Edge e = like;
	e.length = std::max(run.back(), 0.1f);
	e.first = static_cast<int>(net.centre.size());
	// The points must lie the same distance apart, so that a place is found without a search.
	const int pieces = std::max(1, static_cast<int>(std::lround(e.length / 6)));
	e.step = e.length / static_cast<float>(pieces);
	e.count = pieces + 1;
	size_t k = 0;
	for (int j = 0; j <= pieces; ++j)
	{
		const float s = std::min(e.step * static_cast<float>(j), run.back());
		while (k + 2 < run.size() && run[k + 1] < s) { ++k; }
		net.centre.push_back(lerp(line[k], line[k + 1], clamp01((s - run[k]) / std::max(run[k + 1] - run[k], 1e-6f))));
	}
	net.edges_.push_back(e);
}

Vec3 RoadNetMaker::on(const Edge& e, float s) const
{
	const float f = std::clamp(s / e.step, 0.0f, static_cast<float>(e.count - 1));
	const int i = std::min(static_cast<int>(f), e.count - 2);
	return lerp(net.centre[at_(e.first + i)], net.centre[at_(e.first + i + 1)], f - static_cast<float>(i));
}

Vec2 RoadNetMaker::along(const Edge& e, float s) const { return normal((on(e, s + 1.5f) - on(e, s - 1.5f)).flat()); }

void RoadNetMaker::makeGrid()
{
	const auto cell = [](float v) { return static_cast<int>(std::floor(v / RoadNet::CellSize)); };
	int x0 = std::numeric_limits<int>::max(), z0 = x0, x1 = std::numeric_limits<int>::min(), z1 = x1;
	for (const Vec3& p : net.centre) { x0 = std::min(x0, cell(p.x)); x1 = std::max(x1, cell(p.x)); z0 = std::min(z0, cell(p.z)); z1 = std::max(z1, cell(p.z)); }
	net.cx0 = x0; net.cz0 = z0; net.across = x1 - x0 + 1; net.down = z1 - z0 + 1;
	const auto each = [&](auto&& visit)
	{
		for (int e = 0; e < static_cast<int>(net.edges_.size()); ++e)
		{
			const Edge& d = edge(e);
			for (int k = 0; k + 1 < d.count; ++k)
			{
				const Vec3 a = net.centre[at_(d.first + k)], b = net.centre[at_(d.first + k + 1)];
				for (int z = cell(std::min(a.z, b.z)); z <= cell(std::max(a.z, b.z)); ++z)
				{
					for (int x = cell(std::min(a.x, b.x)); x <= cell(std::max(a.x, b.x)); ++x) { visit(at_((z - z0) * net.across + x - x0), RoadNet::Segment{e, d.first + k}); }
				}
			}
		}
	};
	net.cellStart.assign(at_(net.across) * at_(net.down) + 1, 0);
	each([&](size_t c, RoadNet::Segment) { ++net.cellStart[c + 1]; });
	for (size_t i = 1; i < net.cellStart.size(); ++i) { net.cellStart[i] += net.cellStart[i - 1]; }
	net.cellItems.resize(at_(net.cellStart.back()));
	std::vector<int> next(net.cellStart.begin(), net.cellStart.end() - 1);
	each([&](size_t c, RoadNet::Segment s) { net.cellItems[at_(next[c]++)] = s; });
}

/**
 * The map has a few carriageways twice: two halves of one main road that are both marked for both directions, and lanes drawn inside a wider
 * road. Vehicles would meet head on there. The halves become one-way, each for the traffic that keeps left; a lane inside a road is closed.
 */
void RoadNetMaker::closeDoubles()
{
	struct Beside { int other = -1, hits = 0; float side = 0; };
	const int count = static_cast<int>(net.edges_.size());
	std::vector<Beside> found;
	for (int i = 0; i < count; ++i)
	{
		const Edge& e = edge(i);
		if (e.elevated) { continue; }
		found.clear();
		int inside = 0;
		for (int k = 0; k < e.count; ++k)
		{
			const float s = e.step * static_cast<float>(k);
			const Vec2 p = net.centre[at_(e.first + k)].flat(), u = along(e, s);
			bool in = false;
			net.segmentsNear(p, 12, [&](RoadNet::Segment g)
			{
				const Edge& o = edge(g.edge);
				if (g.edge == i || o.elevated) { return; }
				const Vec2 a = net.centre[at_(g.point)].flat(), b = net.centre[at_(g.point + 1)].flat();
				float t = 0;
				const float d = toSegment(p, a, b, t);
				if (std::abs(dot(normal(b - a), u)) < 0.9f || t <= 0 || t >= 1) { return; }
				if (o.rank > e.rank && o.rank >= 3 && d < o.width / 2) { in = true; }
				if (e.oneway || o.oneway || e.rank < 3 || o.rank < 3 || d > (e.width + o.width) * 0.4f) { return; }
				Beside* b2 = nullptr;
				for (Beside& f : found) { if (f.other == g.edge) { b2 = &f; } }
				if (!b2) { found.push_back({g.edge, 0, 0}); b2 = &found.back(); }
				++b2->hits;
				b2->side += dot(a + (b - a) * t - p, leftOf(u));
			});
			inside += in;
		}
		if (e.rank < 3 && inside * 2 > e.count) { open_[at_(i * 2)] = open_[at_(i * 2 + 1)] = 0; continue; }
		for (const Beside& f : found)
		{
			const int shorter = std::min(e.count, edge(f.other).count);
			if (f.hits < 3 || f.hits * 2 < shorter) { continue; }
			open_[at_(i * 2 + (f.side > 0 ? 0 : 1))] = 0;          // the other half lies to our left: that one carries our direction
		}
	}
	for (int i = 0; i < count; ++i) { edge(i).oneway = open(i * 2) != open(i * 2 + 1); }
}

/** Nodes with no room for a vehicle between them are one junction, for example the four where two dual carriageways cross. */
void RoadNetMaker::joinNodes()
{
	const int count = static_cast<int>(net.edges_.size());
	std::vector<int> all(nodes.size(), 0), big(nodes.size(), 0);
	for (int i = 0; i < count; ++i)
	{
		const Edge& e = edge(i);
		for (const int n : {e.a, e.b}) { ++all[at_(n)]; big[at_(n)] += e.rank >= 3 && !e.elevated; }
		if (open(i * 2)) { at[at_(e.a)].push_back(i * 2); }
		if (open(i * 2 + 1)) { at[at_(e.b)].push_back(i * 2 + 1); }
	}
	struct Box { Vec2 lo, hi; };
	std::vector<Box> box;
	parent.resize(nodes.size());
	for (size_t i = 0; i < nodes.size(); ++i) { parent[i] = static_cast<int>(i); box.push_back({nodes[i].flat(), nodes[i].flat()}); }
	std::vector<int> shorts;
	for (int i = 0; i < count; ++i)
	{
		const Edge& e = edge(i);
		const bool close = e.length < 7 && all[at_(e.a)] >= 3 && all[at_(e.b)] >= 3;
		const bool crossing = e.length < 14 && e.rank >= 3 && big[at_(e.a)] >= 3 && big[at_(e.b)] >= 3;
		if (e.a != e.b && !e.elevated && (close || crossing)) { shorts.push_back(i); }
	}
	std::stable_sort(shorts.begin(), shorts.end(), [&](int a, int b) { return edge(a).length < edge(b).length; });
	for (const int i : shorts)
	{
		const int a = root(edge(i).a), b = root(edge(i).b);
		const Box u{{std::min(box[at_(a)].lo.x, box[at_(b)].lo.x), std::min(box[at_(a)].lo.y, box[at_(b)].lo.y)},
		            {std::max(box[at_(a)].hi.x, box[at_(b)].hi.x), std::max(box[at_(a)].hi.y, box[at_(b)].hi.y)}};
		if (length(u.hi - u.lo) > 30) { continue; }
		inner[at_(i)] = 1;
		parent[at_(b)] = a;
		box[at_(a)] = u;
	}
}

void RoadNetMaker::makeJunctions()
{
	const int count = static_cast<int>(net.edges_.size());
	junctionOf.assign(nodes.size(), -1);
	std::vector<int> members;
	for (int n = 0; n < static_cast<int>(nodes.size()); ++n)
	{
		const int r = root(n);
		if (junctionOf[at_(r)] < 0)
		{
			junctionOf[at_(r)] = static_cast<int>(net.junctions_.size());
			net.junctions_.push_back({{}, 0, 0, 0, false, 0});
			members.push_back(0);
		}
		const int j = junctionOf[at_(n)] = junctionOf[at_(r)];
		net.junctions_[at_(j)].at += nodes[at_(n)];
		++members[at_(j)];
	}
	for (size_t j = 0; j < members.size(); ++j) { net.junctions_[j].at = net.junctions_[j].at * (1 / static_cast<float>(members[j])); }
	for (size_t n = 0; n < nodes.size(); ++n)
	{
		RoadNet::Junction& j = net.junctions_[at_(junctionOf[n])];
		j.radius = std::max(j.radius, length((nodes[n] - j.at).flat()));
		j.leaves |= n >= mapped;
	}
	std::vector<std::vector<RoadNet::Leg>> legs(net.junctions_.size());
	for (int i = 0; i < count; ++i)
	{
		const Edge& e = edge(i);
		if (inner[at_(i)]) { continue; }
		for (const bool back : {false, true})
		{
			const int j = junctionOf[at_(back ? e.b : e.a)];
			const float out = std::min(net.junctions_[at_(j)].radius + 8, e.length / 2);
			const Vec2 p = on(e, back ? e.length - out : out).flat() - net.junctions_[at_(j)].at.flat();
			legs[at_(j)].push_back({i, back, angleOf(p), 0});
			net.junctions_[at_(j)].rank = std::max(net.junctions_[at_(j)].rank, e.rank);
		}
	}
	for (size_t j = 0; j < legs.size(); ++j)
	{
		std::stable_sort(legs[j].begin(), legs[j].end(), [](const RoadNet::Leg& a, const RoadNet::Leg& b) { return a.angle < b.angle; });
		net.junctions_[j].firstLeg = static_cast<int>(net.legs_.size());
		net.junctions_[j].legs = static_cast<int>(legs[j].size());
		net.legs_.insert(net.legs_.end(), legs[j].begin(), legs[j].end());
	}
}

/** A leg leaves the junction where both its borders are clear of all the other roads there. */
void RoadNetMaker::trimLegs()
{
	struct Line { std::vector<Vec2> p; float half; int edge; bool back; };
	std::vector<std::vector<int>> within(net.junctions_.size());
	for (int i = 0; i < static_cast<int>(net.edges_.size()); ++i) { if (inner[at_(i)]) { within[at_(junctionOf[at_(edge(i).a)])].push_back(i); } }
	std::vector<Line> lines;
	for (size_t j = 0; j < net.junctions_.size(); ++j)
	{
		const RoadNet::Junction& J = net.junctions_[j];
		lines.clear();
		const auto add = [&](int i, bool back)
		{
			const Edge& e = edge(i);
			Line l{{}, e.width / 2, i, back};
			for (int k = 0; k < std::min(e.count, 6); ++k) { l.p.push_back(net.centre[at_(e.first + (back ? e.count - 1 - k : k))].flat()); }
			lines.push_back(std::move(l));
		};
		for (int k = 0; k < J.legs; ++k) { const RoadNet::Leg& l = net.legs_[at_(J.firstLeg + k)]; add(l.edge, l.back); }
		for (const int i : within[j]) { add(i, false); }
		for (int k = 0; k < J.legs; ++k)
		{
			RoadNet::Leg& l = net.legs_[at_(J.firstLeg + k)];
			const Edge& e = edge(l.edge);
			const float most = std::min(e.length * 0.45f, e.rank >= 3 ? 16.0f : 9.0f);
			float s = 0;
			for (; s < most && J.legs + static_cast<int>(within[j].size()) > 1; s += 0.5f)
			{
				const Vec2 p = on(e, l.back ? e.length - s : s).flat(), n = leftOf(along(e, l.back ? e.length - s : s)) * (e.width / 2);
				bool clear = true;
				for (const Line& o : lines)
				{
					if (o.edge == l.edge && o.back == l.back) { continue; }
					for (size_t q = 0; q + 1 < o.p.size() && clear; ++q)
					{
						float u = 0;
						clear = toSegment(p + n, o.p[q], o.p[q + 1], u) > o.half + 0.1f && toSegment(p - n, o.p[q], o.p[q + 1], u) > o.half + 0.1f;
					}
				}
				if (clear) { break; }
			}
			l.trim = J.legs == 1 ? 0 : std::min(s + (J.legs > 2 ? 1.0f : 0.5f), e.length * 0.45f);
		}
	}
}

RoadNet::Piece RoadNetMaker::add(const std::vector<Point>& line, float step)
{
	// The same line again with even steps.
	std::vector<float> run{0};
	for (size_t i = 1; i < line.size(); ++i) { run.push_back(run.back() + length((line[i].at - line[i - 1].at).flat())); }
	RoadNet::Piece p;
	p.first = static_cast<int>(net.points.size());
	p.length = std::max(run.back(), 0.05f);
	const int n = std::max(1, static_cast<int>(std::lround(p.length / step)));
	p.step = p.length / static_cast<float>(n);
	p.count = n + 1;
	size_t k = 0;
	for (int j = 0; j <= n; ++j)
	{
		const float s = p.step * static_cast<float>(j);
		while (k + 2 < run.size() && run[k + 1] < s) { ++k; }
		const float u = clamp01((s - run[k]) / std::max(run[k + 1] - run[k], 1e-6f));
		const Point &a = line[k], &b = line[k + 1];
		net.points.push_back({lerp(a.at, b.at, u), normal(a.along * (1 - u) + b.along * u), lerp(a.left, b.left, u), lerp(a.right, b.right, u), std::min(a.speed, b.speed)});
	}
	return p;
}

void RoadNetMaker::makeWays()
{
	const int count = static_cast<int>(net.edges_.size());
	net.ways_.resize(at_(count) * 2);
	net.pieces.resize(at_(count) * 2);
	net.points.reserve(net.centre.size() * 3);
	std::vector<float> trims(at_(count) * 2, 0);              // at the start and the end of each edge
	for (const RoadNet::Leg& l : net.legs_) { trims[at_(l.edge * 2 + (l.back ? 1 : 0))] = l.trim; }
	std::vector<Point> line;
	for (int i = 0; i < count; ++i)
	{
		const Edge& e = edge(i);
		for (int back = 0; back < 2; ++back)
		{
			RoadNet::Way& w = net.ways_[at_(i * 2 + back)];
			w.from = junctionOf[at_(back ? e.b : e.a)];
			w.to = junctionOf[at_(back ? e.a : e.b)];
			w.limit = speeds[at_(i)] / 3.6f;
			w.oncoming = !e.oneway;
			if (inner[at_(i)] || !open(i * 2 + back)) { continue; }
			w.enter = trims[at_(i * 2 + back)];
			const float leave = e.length - trims[at_(i * 2 + 1 - back)];
			const int n = std::max(2, static_cast<int>(std::ceil((leave - w.enter) / 3)));
			line.clear();
			float room = 99;
			for (int k = 0; k <= n; ++k)
			{
				const float s = lerp(w.enter, leave, static_cast<float>(k) / static_cast<float>(n)), t = back ? e.length - s : s;
				const Vec3 p = on(e, t);
				const Vec2 u = along(e, t) * (back ? -1.0f : 1.0f), l = leftOf(u);
				float left = e.width / 2, right = e.oneway ? -e.width / 2 : 0;           // the half that is ours, metres to the left of the centre line
				if (e.oneway && e.rank >= 3 && !e.elevated)
				{
					// Where the other carriageway is close, the space between the two lines is shared.
					net.segmentsNear(p.flat(), 9, [&](RoadNet::Segment g)
					{
						const Edge& o = edge(g.edge);
						if (g.edge == i || o.elevated || o.rank < 3 || !o.oneway || inner[at_(g.edge)]) { return; }
						const Vec2 a = net.centre[at_(g.point)].flat(), b = net.centre[at_(g.point + 1)].flat();
						const Vec2 v = normal(b - a) * (open(g.edge * 2) ? 1.0f : -1.0f);
						float q = 0;
						const float d = toSegment(p.flat(), a, b, q);
						if (dot(v, u) > -0.6f || dot(a + (b - a) * q - p.flat(), l) > 0.5f) { return; }
						right = std::max(right, -d / 2);
					});
				}
				const float home = e.oneway ? (left + right) / 2 : std::max(e.width / 4, 1.05f);
				room = std::min(room, left - right);
				line.push_back({p + Vec3{l.x, 0, l.y} * home, u, left - home, home - right, 99});
			}
			w.lanes = room >= 5.8f ? 2 : 1;
			net.pieces[at_(i * 2 + back)] = add(line, WayStep);
			w.stop = net.pieces[at_(i * 2 + back)].length;
			Point* p = &net.points[at_(net.pieces[at_(i * 2 + back)].first)];
			const RoadNet::Piece& piece = net.pieces[at_(i * 2 + back)];
			for (int k = 0; k < piece.count; ++k)               // the direction of the line itself, which is not that of the centre line where the road widens
			{
				p[k].along = normal((p[std::min(k + 1, piece.count - 1)].at - p[std::max(k - 1, 0)].at).flat());
			}
			for (int k = 1; k + 1 < piece.count; ++k)
			{
				const float bent = wrapped(angleOf(p[k + 1].along) - angleOf(p[k - 1].along));
				p[k].speed = std::max(bendSpeed(bent, piece.step * 2), 2.5f);
			}
			if (piece.count > 2) { p[0].speed = p[1].speed; p[piece.count - 1].speed = p[piece.count - 2].speed; }
		}
	}
}

void RoadNetMaker::makeTurns()
{
	for (int w = 0; w < static_cast<int>(net.ways_.size()); ++w)
	{
		net.ways_[at_(w)].firstTurn = static_cast<int>(net.turns_.size());
		if (net.ways_[at_(w)].lanes) { turnsOf(w); }
		net.ways_[at_(w)].turns = static_cast<int>(net.turns_.size()) - net.ways_[at_(w)].firstTurn;
	}
	for (int t = 0; t < static_cast<int>(net.turns_.size()); ++t) { curve(net.turns_[at_(t)]); }
	// Among roads of the same rank the two that go on in the straightest line go first.
	for (int j = 0; j < static_cast<int>(net.junctions_.size()); ++j)
	{
		const std::span<const RoadNet::Leg> legs = net.legs(j);
		if (legs.size() < 3) { continue; }
		size_t a = 0, b = 1;
		float best = -9;
		for (size_t p = 0; p < legs.size(); ++p)
		{
			for (size_t q = p + 1; q < legs.size(); ++q)
			{
				const Vec2 u = along(edge(legs[p].edge), legs[p].back ? edge(legs[p].edge).length : 0) * (legs[p].back ? -1.0f : 1.0f);
				const Vec2 v = along(edge(legs[q].edge), legs[q].back ? edge(legs[q].edge).length : 0) * (legs[q].back ? -1.0f : 1.0f);
				const float how = static_cast<float>(edge(legs[p].edge).rank + edge(legs[q].edge).rank) * 1.5f - dot(u, v);
				if (how > best) { best = how; a = p; b = q; }
			}
		}
		for (const size_t k : {a, b}) { net.ways_[at_(legs[k].edge * 2 + (legs[k].back ? 0 : 1))].major = true; }      // the way that arrives
	}
}

void RoadNetMaker::turnsOf(int way)
{
	const int i = way >> 1;
	const Edge& e = edge(i);
	const int start = way & 1 ? e.a : e.b, j = net.ways_[at_(way)].to;
	if (net.junctions_[at_(j)].leaves) { return; }                 // it goes on outside the map
	// Everything that can be reached inside the junction.
	std::vector<int> seen{start}, outs;
	for (size_t k = 0; k < seen.size(); ++k)
	{
		for (const int o : at[at_(seen[k])])
		{
			if (inner[at_(o >> 1)])
			{
				const int n = o & 1 ? edge(o >> 1).a : edge(o >> 1).b;
				if (std::find(seen.begin(), seen.end(), n) == seen.end()) { seen.push_back(n); }
			}
			else if (o >> 1 != i && net.ways_[at_(o)].lanes) { outs.push_back(o); }
		}
	}
	const std::span<const Point> in = net.pointsOf(way);
	const auto turned = [&](int o) { return wrapped(angleOf(net.pointsOf(o).front().along) - angleOf(in.back().along)); };
	const bool other = std::any_of(outs.begin(), outs.end(), [&](int o) { return std::abs(turned(o)) < 2.6f; });
	for (const int o : outs)
	{
		const float a = turned(o);
		if (other && std::abs(a) >= 2.6f) { continue; }        // nobody turns round where there is another way on
		const RoadNet::Bend bend = std::abs(a) >= 2.6f ? RoadNet::Bend::Back : a < -0.6f ? RoadNet::Bend::Left : a > 0.6f ? RoadNet::Bend::Right : RoadNet::Bend::Straight;
		net.turns_.push_back({way, o, j, bend, 0, 0, 0});
	}
	if (outs.empty() && net.ways_[at_(way ^ 1)].lanes) { net.turns_.push_back({way, way ^ 1, j, RoadNet::Bend::Back, 0, 0, 0}); }
}

/** The line of a turn: a curve that leaves one way and joins the other in their directions. */
void RoadNetMaker::curve(RoadNet::Turn t)
{
	const Point a = net.pointsOf(t.from).back(), b = net.pointsOf(t.to).front();
	const Vec3 gap = b.at - a.at;
	const float chord = length(gap.flat());
	std::vector<Point> line;
	const float bent = std::abs(wrapped(angleOf(b.along) - angleOf(a.along)));
	// With this length of the handles a quarter turn is close to a part of a circle.
	const float handle = bent < 0.02f ? chord / 3 : std::min(chord * (4.0f / 3) * std::tan(bent / 4) / (2 * std::sin(bent / 2)), chord * 1.3f);
	const float out = t.bend == RoadNet::Bend::Back && chord < 6 ? 5.0f : handle;       // the end of a lane: a loop that shows where one turns round
	const Vec3 p1 = a.at + Vec3{a.along.x, 0, a.along.y} * out + Vec3{0, gap.y / 3, 0}, p2 = b.at - Vec3{b.along.x, 0, b.along.y} * out - Vec3{0, gap.y / 3, 0};
	const int n = std::clamp(static_cast<int>(std::ceil(chord)) + 6, 8, 48);
	for (int k = 0; k <= n; ++k)
	{
		const float u = static_cast<float>(k) / static_cast<float>(n), v = 1 - u;
		const Vec3 p = a.at * (v * v * v) + p1 * (3 * v * v * u) + p2 * (3 * v * u * u) + b.at * (u * u * u);
		const Vec2 d = ((p1 - a.at) * (v * v) + (p2 - p1) * (2 * v * u) + (b.at - p2) * (u * u)).flat();
		line.push_back({p, length(d) > 1e-4f ? normal(d) : a.along, lerp(a.left, b.left, u), lerp(a.right, b.right, u), 99});
	}
	const RoadNet::Piece piece = add(line, TurnStep);
	Point* p = &net.points[at_(piece.first)];
	float slowest = 40;
	for (int k = 0; k < piece.count; ++k)
	{
		const int lo = std::max(k - 2, 0), hi = std::min(k + 2, piece.count - 1);
		const float turned = wrapped(angleOf(p[hi].along) - angleOf(p[lo].along));
		p[k].speed = t.bend == RoadNet::Bend::Back ? 2.0f : std::max(bendSpeed(turned, piece.step * static_cast<float>(hi - lo)), 2.2f);
		slowest = std::min(slowest, p[k].speed);
	}
	net.turns_[net.pieces.size() - net.ways_.size()].speed = slowest;
	net.pieces.push_back(piece);
}

/** `lights` holds for each edge, forwards and backwards: 1 + turn + 2 * junction, and the metres from the stop line to the end of the edge. */
void RoadNetMaker::setLights(const Arrays&)
{
	const int count = static_cast<int>(net.edges_.size());
	for (int i = 0; i < count; ++i)
	{
		for (int back = 0; back < 2; ++back)
		{
			const float code = light[at_(i * 4 + back * 2)], left = light[at_(i * 4 + back * 2 + 1)];
			if (code < 1) { continue; }
			const int c = static_cast<int>(code) - 1;
			const auto set = [&](int way, float before)
			{
				RoadNet::Way& w = net.ways_[at_(way)];
				if (!w.lanes) { return; }
				const RoadNet::Piece& p = net.pieces[at_(way)];
				w.turn = c % 2;
				w.ahead = std::fmod(static_cast<float>(c / 2) * 17.0f, 60.0f);
				w.stop = std::clamp(edge(way >> 1).length - before - w.enter, std::min(2.0f, p.length), p.length);
				net.junctions_[at_(w.to)].lit = true;
			};
			if (!inner[at_(i)]) { set(i * 2 + back, left); continue; }
			// The light stands inside the junction: it is for everybody who comes in at the node where this edge starts.
			const int node = back ? edge(i).b : edge(i).a;
			for (int k = 0; k < count; ++k)
			{
				if (inner[at_(k)] || (edge(k).a != node && edge(k).b != node)) { continue; }
				const int w = edge(k).b == node ? k * 2 : k * 2 + 1;
				if (net.ways_[at_(w)].turn < 0) { set(w, 0); }
			}
		}
	}
}

/** Moves a stop line back when others drive through the place where one would wait there, as where a lane joins at a sharp angle. */
void RoadNetMaker::clearLines()
{
	constexpr float Wide = 2.1f, Most = 10;                    // half of the one who waits, half of the one who turns, and a little
	for (const RoadNet::Turn& t : net.turns_)
	{
		const RoadNet::Junction& j = net.junctions_[at_(t.junction)];
		for (const RoadNet::Leg& l : net.legs(static_cast<int>(&j - net.junctions_.data())))
		{
			const int in = l.edge * 2 + (l.back ? 0 : 1);
			RoadNet::Way& w = net.ways_[at_(in)];
			if (in == t.from || !w.lanes) { continue; }
			const RoadNet::Piece& p = net.pieces[at_(in)];
			const Point& end = net.points[at_(p.first + p.count - 1)];
			for (const Point& q : net.pointsOf(net.pieceOfTurn(static_cast<int>(&t - net.turns_.data()))))
			{
				const Vec2 g = q.at.flat() - end.at.flat();
				const float before = -dot(g, end.along), aside = std::abs(dot(g, leftOf(end.along)));
				if (before < 0.3f || before > Most || aside > Wide) { continue; }
				w.stop = std::min(w.stop, std::max(p.length - before - 0.7f, std::min(2.0f, p.length)));
			}
		}
	}
}

void RoadNetMaker::makeClashes()
{
	std::vector<std::vector<int>> of(net.junctions_.size());
	for (int t = 0; t < static_cast<int>(net.turns_.size()); ++t) { of[at_(net.turns_[at_(t)].junction)].push_back(t); }
	for (int t = 0; t < static_cast<int>(net.turns_.size()); ++t)
	{
		net.turns_[at_(t)].firstClash = static_cast<int>(net.clashes_.size());
		for (const int o : of[at_(net.turns_[at_(t)].junction)]) { if (net.turns_[at_(o)].from != net.turns_[at_(t)].from) { clash(t, o); } }
		net.turns_[at_(t)].clashes = static_cast<int>(net.clashes_.size()) - net.turns_[at_(t)].firstClash;
	}
}

void RoadNetMaker::clash(int a, int b)
{
	const RoadNet::Turn &A = net.turns_[at_(a)], &B = net.turns_[at_(b)];
	const std::span<const Point> p = net.pointsOf(net.pieceOfTurn(a)), q = net.pointsOf(net.pieceOfTurn(b));
	int p0 = -1, p1 = -1, q0 = 999, q1 = -1;
	for (int i = 0; i < static_cast<int>(p.size()); ++i)
	{
		for (int k = 0; k < static_cast<int>(q.size()); ++k)
		{
			const Vec2 d = p[at_(i)].at.flat() - q[at_(k)].at.flat();
			if (dot(d, d) > Touching * Touching) { continue; }
			if (p0 < 0) { p0 = i; }
			p1 = i;
			q0 = std::min(q0, k);
			q1 = std::max(q1, k);
		}
	}
	if (p0 < 0) { return; }
	const RoadNet::Way &from = net.ways_[at_(A.from)], &their = net.ways_[at_(B.from)];
	const int rankA = edge(A.from >> 1).rank, rankB = edge(B.from >> 1).rank;
	RoadNet::First first = RoadNet::First::Same;
	const auto across = [](const RoadNet::Turn& t) { return t.bend == RoadNet::Bend::Right || t.bend == RoadNet::Bend::Back; };       // over the oncoming lane
	const auto mine = [&](bool yes) { first = yes ? RoadNet::First::Mine : RoadNet::First::Theirs; };
	if ((from.turn >= 0) != (their.turn >= 0)) { mine(from.turn >= 0); }
	else if (from.turn < 0 && (rankA != rankB || from.major != their.major)) { mine(rankA != rankB ? rankA > rankB : from.major); }
	else if (across(A) != across(B)) { mine(across(B)); }
	const RoadNet::Piece &pa = net.pieces[at_(net.pieceOfTurn(a))], &pb = net.pieces[at_(net.pieceOfTurn(b))];
	net.clashes_.push_back({b, pa.step * static_cast<float>(p0), pa.step * static_cast<float>(p1), pb.step * static_cast<float>(q0), pb.step * static_cast<float>(q1), first});
}

/** Beside a road one can walk, unless another road, a carriageway next to it or a bridge is there. Walls come later, with the squares. */
void RoadNetMaker::openVerges()
{
	net.sides.resize(net.centre.size());
	for (int i = 0; i < static_cast<int>(net.edges_.size()); ++i)
	{
		const Edge& e = edge(i);
		if (e.elevated || e.rank >= 6) { continue; }
		const float off = e.rank >= 3 ? 0.70f : 0.40f;
		for (int k = 0; k < e.count; ++k)
		{
			const float s = e.step * static_cast<float>(k);
			const Vec2 p = net.centre[at_(e.first + k)].flat(), l = leftOf(along(e, s));
			for (int side = 0; side < 2; ++side)
			{
				const Vec2 q = p + l * ((e.width / 2 + off) * (side ? -1.0f : 1.0f));
				bool free = true;
				net.segmentsNear(q, 10, [&](RoadNet::Segment g)
				{
					const Edge& o = edge(g.edge);
					if (g.edge == i || o.elevated) { return; }
					float u = 0;
					const Vec2 a = net.centre[at_(g.point)].flat(), b = net.centre[at_(g.point + 1)].flat();
					// Nobody walks on the strip between two carriageways.
					const bool strip = e.oneway && o.oneway && e.rank >= 3 && o.rank >= 3 && std::abs(dot(normal(b - a), along(e, s))) > 0.8f;
					free &= toSegment(q, a, b, u) > o.width / 2 + (strip ? 5.0f : 0.15f);
				});
				net.sides[at_(e.first + k)][at_(side)] = {static_cast<uint8_t>(off * 20 + 0.5f), static_cast<uint8_t>(free ? 1 : 0)};
			}
		}
	}
}

void RoadNetMaker::placeCrossings()
{
	for (size_t j = 0; j < net.junctions_.size(); ++j)
	{
		if (!net.junctions_[j].lit) { continue; }
		for (const RoadNet::Leg& l : net.legs(static_cast<int>(j)))
		{
			const Edge& e = edge(l.edge);
			if (e.elevated || e.length < l.trim + 6) { continue; }
			// The way that arrives has its stop line a little further out.
			const int in = l.edge * 2 + (l.back ? 0 : 1);
			const RoadNet::Way& w = net.ways_[at_(in)];
			float out = l.trim + 2;
			if (w.lanes) { out = std::clamp(net.pieces[at_(in)].length - w.stop + l.trim - 2.5f, l.trim + 0.5f, l.trim + 9); }
			const float s = l.back ? e.length - out : out;
			net.crossings_.push_back({l.edge, s, on(e, s), along(e, s), false});
		}
	}
}

/** The map knows only a few of the bus stops. Along the through roads there is one about every 350 m in each direction, mostly just after a junction. */
void RoadNetMaker::placeStops()
{
	std::vector<int> order;
	for (int w = 0; w < static_cast<int>(net.ways_.size()); ++w)
	{
		const Edge& e = edge(w >> 1);
		if (e.rank >= 3 && e.rank <= 5 && !e.elevated && e.width >= 6.5f && net.ways_[at_(w)].lanes && net.pieces[at_(w)].length > 48) { order.push_back(w); }
	}
	std::stable_sort(order.begin(), order.end(), [&](int a, int b)
	{
		return edge(a >> 1).rank != edge(b >> 1).rank ? edge(a >> 1).rank > edge(b >> 1).rank : net.pieces[at_(a)].length > net.pieces[at_(b)].length;
	});
	for (const int w : order)
	{
		const RoadNet::Piece& p = net.pieces[at_(w)];
		for (float s = std::min(26.0f, p.length * 0.6f); s < p.length - 18; s += 350)
		{
			const RoadNet::Spot q = net.spot(w, s);
			bool room = true;
			for (const RoadNet::Stop& o : net.stops_) { room &= length((o.at - q.at).flat()) > 260 || dot(net.spot(o.way, o.s).along, q.along) < 0.3f; }
			if (!room) { continue; }
			const Vec2 l = leftOf(q.along);
			net.stops_.push_back({w, s, q.at + Vec3{l.x, 0, l.y} * (q.left + 1.2f), angleOf(l * -1.0f), false});
		}
	}
}

/** Three-wheelers wait for passengers where a lane leaves a through road, on the left just after the junction. */
void RoadNetMaker::placeRanks()
{
	for (int w = 0; w < static_cast<int>(net.ways_.size()); ++w)
	{
		const RoadNet::Way& way = net.ways_[at_(w)];
		const Edge& e = edge(w >> 1);
		if (!way.lanes || e.elevated || e.rank < 1 || e.rank > 5 || net.pieces[at_(w)].length < 34) { continue; }
		const RoadNet::Junction& j = net.junctions_[at_(way.from)];
		if (j.legs < 3 || j.rank < 3) { continue; }
		Rng r(at_(w) * 7919 + 5);
		if (!r.chance(e.rank <= 2 ? 0.30f : 0.10f)) { continue; }
		const Vec3 start = net.pointsOf(w).front().at;
		bool room = true;
		for (const RoadNet::Rank& o : net.ranks_) { room &= length((net.pointsOf(o.way).front().at - start).flat()) > 140; }
		for (const RoadNet::Stop& o : net.stops_) { room &= o.way != w || o.s > 50; }
		if (room) { const int n = 3 + r.below(4); net.ranks_.push_back({w, std::min(6.0f + static_cast<float>(n) * 3.1f, net.pieces[at_(w)].length - 4), n}); }
	}
}

void RoadNet::sortStops()
{
	stopsByWay.start.assign(ways_.size() + 1, 0);
	stopsByWay.items.resize(stops_.size());
	for (size_t i = 0; i < stops_.size(); ++i) { stopsByWay.items[i] = static_cast<int>(i); ++stopsByWay.start[at_(stops_[i].way) + 1]; }
	for (size_t i = 1; i < stopsByWay.start.size(); ++i) { stopsByWay.start[i] += stopsByWay.start[i - 1]; }
	std::sort(stopsByWay.items.begin(), stopsByWay.items.end(), [&](int a, int b)
	{
		const Stop &p = stops_[at_(a)], &q = stops_[at_(b)];
		return p.way != q.way ? p.way < q.way : p.s != q.s ? p.s < q.s : a < b;
	});
}

void RoadNet::sortCrossings()
{
	crossingsByEdge.start.assign(edges_.size() + 1, 0);
	crossingsByEdge.items.resize(crossings_.size());
	for (size_t i = 0; i < crossings_.size(); ++i) { crossingsByEdge.items[i] = static_cast<int>(i); ++crossingsByEdge.start[at_(crossings_[i].edge) + 1]; }
	for (size_t i = 1; i < crossingsByEdge.start.size(); ++i) { crossingsByEdge.start[i] += crossingsByEdge.start[i - 1]; }
	std::sort(crossingsByEdge.items.begin(), crossingsByEdge.items.end(), [&](int a, int b)
	{
		const Crossing &p = crossings_[at_(a)], &q = crossings_[at_(b)];
		return p.edge != q.edge ? p.edge < q.edge : p.s != q.s ? p.s < q.s : a < b;
	});
}

// ---- Asking it ----------------------------------------------------------------------------------------------------------------------------

RoadNet::Spot RoadNet::spot(int i, float s, float off) const
{
	const Piece& p = pieces[at_(i)];
	if (p.count < 2) { return {}; }
	const float f = std::clamp(s / p.step, 0.0f, static_cast<float>(p.count - 1));
	const int k = std::min(static_cast<int>(f), p.count - 2);
	const float u = f - static_cast<float>(k), v = 1 - u;
	const Point &a = points[at_(p.first + k)], &b = points[at_(p.first + k + 1)];
	// A curve through both points in their directions.
	const float h1 = u * v * v * p.step, h2 = -u * u * v * p.step, w = u * u * (3 - 2 * u);
	Spot o;
	o.at = lerp(a.at, b.at, w);
	o.at.y = lerp(a.at.y, b.at.y, u);
	o.at.x += a.along.x * h1 + b.along.x * h2;
	o.at.z += a.along.y * h1 + b.along.y * h2;
	o.along = normal(a.along * v + b.along * u);
	o.left = lerp(a.left, b.left, u) - off;
	o.right = lerp(a.right, b.right, u) + off;
	o.speed = std::min(a.speed, b.speed);
	if (!isTurn(i)) { o.speed = std::min(o.speed, ways_[at_(i)].limit); }
	const Vec2 l = leftOf(o.along);
	o.at.x += l.x * off;
	o.at.z += l.y * off;
	return o;
}

int RoadNet::light(int turn, float ahead, float clock)
{
	const float t = clock + ahead - 30 * static_cast<float>(turn), r = t - 60 * std::floor(t / 60);
	return r < 24 ? 2 : r < 27 ? 1 : 0;
}

template <class Accept> RoadNet::Near RoadNet::nearestOf(Vec2 p, float reach, Accept&& accept) const
{
	Near best;
	best.distance = reach;
	// Look close by first: most askers stand beside a road.
	for (const float look : {std::min(reach, 16.0f), reach})
	{
		segmentsNear(p, look, [&](Segment g)
		{
			const Edge& e = edges_[at_(g.edge)];
			if (!accept(g.edge)) { return; }
			const Vec3 a = centre[at_(g.point)], b = centre[at_(g.point + 1)];
			float u = 0;
			const float d = toSegment(p, a.flat(), b.flat(), u);
			if (d < best.distance)
			{
				best.edge = g.edge;
				best.distance = d;
				best.s = (static_cast<float>(g.point - e.first) + u) * e.step;
				best.at = lerp(a, b, u);
				best.along = normal((b - a).flat());
			}
		});
		if (best.edge >= 0 && best.distance <= look) { break; }
	}
	if (best.edge >= 0) { best.off = dot(p - best.at.flat(), leftOf(best.along)); }
	return best;
}

RoadNet::Near RoadNet::nearest(Vec2 p, float reach, bool elevatedToo, int leastRank) const
{
	return nearestOf(p, reach, [&](int e) { return (elevatedToo || !edges_[at_(e)].elevated) && edges_[at_(e)].rank >= leastRank; });
}

RoadNet::Near RoadNet::nearestDriven(Vec2 p, float reach) const
{
	return nearestOf(p, reach, [&](int e) { return !edges_[at_(e)].elevated && ways_[at_(e * 2)].lanes + ways_[at_(e * 2 + 1)].lanes > 0; });
}

bool RoadNet::nearestWay(Vec2 p, float heading, int& way, float& s, float& off) const
{
	const Vec2 nose = turned(heading);
	float best = 1e9f;
	int found = -1;
	segmentsNear(p, 14, [&](Segment g)
	{
		const Edge& e = edges_[at_(g.edge)];
		const Vec2 a = centre[at_(g.point)].flat(), b = centre[at_(g.point + 1)].flat();
		float u = 0;
		const float d = toSegment(p, a, b, u), with = dot(normal(b - a), nose);
		if (d > e.width / 2 + 1.5f) { return; }
		for (int back = 0; back < 2; ++back)
		{
			const float fits = back ? -with : with, cost = d + (1 - fits) * 4;
			if (ways_[at_(g.edge * 2 + back)].lanes && fits > 0.5f && cost < best) { best = cost; found = g.edge * 2 + back; }
		}
	});
	if (found < 0) { return false; }
	const std::span<const Point> line = pointsOf(found);
	const Piece& piece = pieces[at_(found)];
	float nearest = 1e9f;
	for (size_t k = 0; k + 1 < line.size(); ++k)
	{
		float u = 0;
		const Vec2 a = line[k].at.flat(), b = line[k + 1].at.flat();
		const float d = toSegment(p, a, b, u);
		if (d < nearest) { nearest = d; s = (static_cast<float>(k) + u) * piece.step; off = dot(p - (a + (b - a) * u), leftOf(normal(b - a))); }
	}
	way = found;
	return nearest < edges_[at_(found >> 1)].width + 2;
}

float RoadNet::gap(Vec2 p, float reach) const
{
	float best = reach;
	segmentsNear(p, reach + 6, [&](Segment g)
	{
		const Edge& e = edges_[at_(g.edge)];
		if (e.elevated) { return; }
		float u = 0;
		best = std::min(best, toSegment(p, centre[at_(g.point)].flat(), centre[at_(g.point + 1)].flat(), u) - e.width / 2);
	});
	return best;
}

void RoadNet::edgesNear(Vec2 p, float reach, std::vector<int>& out) const
{
	out.clear();
	segmentsNear(p, reach, [&](Segment g)
	{
		if (!out.empty() && out.back() == g.edge) { return; }
		float u = 0;
		if (toSegment(p, centre[at_(g.point)].flat(), centre[at_(g.point + 1)].flat(), u) < reach) { out.push_back(g.edge); }
	});
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
}

int RoadNet::junctionNear(Vec2 p, float reach) const
{
	std::vector<int> near;
	edgesNear(p, reach, near);
	int best = -1;
	for (const int e : near)
	{
		for (const int j : {ways_[at_(e * 2)].from, ways_[at_(e * 2)].to})
		{
			const float d = length(junctions_[at_(j)].at.flat() - p);
			if (d < reach) { reach = d; best = j; }
		}
	}
	return best;
}

RoadNet::Verge RoadNet::verge(int i, float s, bool left) const
{
	const Edge& e = edges_[at_(i)];
	const float f = std::clamp(s / e.step, 0.0f, static_cast<float>(e.count - 1));
	const int k = std::min(static_cast<int>(f), e.count - 2);
	const Side a = sides[at_(e.first + k)][left ? 0 : 1], b = sides[at_(e.first + k + 1)][left ? 0 : 1];
	return {e.width / 2 + lerp(static_cast<float>(a.off), static_cast<float>(b.off), f - static_cast<float>(k)) * 0.05f, a.state && b.state, a.state == 2 && b.state == 2};
}

Vec3 RoadNet::beside(int i, float s, bool left, float further) const
{
	const Edge& e = edges_[at_(i)];
	const float f = std::clamp(s / e.step, 0.0f, static_cast<float>(e.count - 1));
	const int k = std::min(static_cast<int>(f), e.count - 2);
	const Vec3* p = &centre[at_(e.first)];
	const auto direction = [&](int n) { return normal((p[std::min(n + 1, e.count - 1)] - p[std::max(n - 1, 0)]).flat()); };
	const float u = f - static_cast<float>(k);
	const Vec2 l = leftOf(normal(direction(k) * (1 - u) + direction(k + 1) * u)) * ((verge(i, s, left).off + further) * (left ? 1.0f : -1.0f));
	return lerp(p[k], p[k + 1], u) + Vec3{l.x, 0, l.y};
}
}
