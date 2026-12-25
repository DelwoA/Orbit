#include "OrbitCore/RoadNet.h"

#include <algorithm>
#include <limits>
#include <queue>

namespace orbit
{
namespace
{
constexpr float Fastest = 28;                                 // metres per second: no way is quicker than this
constexpr float TurnRound = 25;                               // seconds

size_t at_(int i) { return static_cast<size_t>(i); }
}

/** A* over ways. What a way costs is its time, a little more for lanes, because one meets others there, and a little for each turn. */
RoadNet::Route RoadNet::route(Vec2 from, Vec2 to, const float* heading) const
{
	Route out;
	struct End { int way; float s; };
	const auto ends = [&](Vec2 p)
	{
		std::vector<End> found;
		const Near n = nearestDriven(p, 400);
		if (n.edge < 0) { return found; }
		for (int back = 0; back < 2; ++back)
		{
			const int w = n.edge * 2 + back;
			if (!ways_[at_(w)].lanes) { continue; }
			const float s = (back ? edges_[at_(n.edge)].length - n.s : n.s) - ways_[at_(w)].enter;
			found.push_back({w, std::clamp(s, 0.0f, pieces[at_(w)].length)});
		}
		return found;
	};
	const std::vector<End> starts = ends(from), goals = ends(to);
	if (starts.empty() || goals.empty()) { return out; }
	const auto pace = [&](int w)
	{
		const int r = edges_[at_(w >> 1)].rank;
		return ways_[at_(w)].limit * (r >= 3 ? 0.85f : r == 2 ? 0.75f : 0.6f);
	};

	constexpr float Never = std::numeric_limits<float>::max();
	std::vector<float> cost(ways_.size(), Never);             // until the end of the way
	std::vector<int> before(ways_.size(), -1);                // the turn that led here
	struct Open { float guess; int way; };
	const auto later = [](const Open& a, const Open& b) { return a.guess != b.guess ? a.guess > b.guess : a.way > b.way; };
	std::priority_queue<Open, std::vector<Open>, decltype(later)> open(later);
	// To the place on the road, not to `to`: that may lie far beside it, and a guess that is too long hides the best way.
	const auto guess = [&](int w)
	{
		float least = Never;
		for (const End& b : goals) { least = std::min(least, length(pointsOf(w).back().at.flat() - spot(b.way, b.s).at.flat())); }
		return least / Fastest;
	};

	float best = Never;
	int lastTurn = -1;
	End goal{-1, 0};
	End start{-1, 0};
	std::vector<float> penalty;
	for (const End& a : starts)
	{
		const float wrong = heading && dot(turned(*heading), spot(a.way, a.s).along) < -0.2f ? TurnRound : 0;
		penalty.push_back(wrong);
		for (const End& b : goals)
		{
			const float c = wrong + (b.s - a.s) / pace(a.way);
			if (b.way == a.way && b.s >= a.s && c < best) { best = c; goal = b; start = a; lastTurn = -1; }
		}
		cost[at_(a.way)] = wrong + (pieces[at_(a.way)].length - a.s) / pace(a.way);
		open.push({cost[at_(a.way)] + guess(a.way), a.way});
	}
	while (!open.empty())
	{
		const Open o = open.top();
		open.pop();
		if (o.guess >= best) { break; }
		if (o.guess > cost[at_(o.way)] + guess(o.way) + 1e-3f) { continue; }
		const Way& w = ways_[at_(o.way)];
		for (int t = w.firstTurn; t < w.firstTurn + w.turns; ++t)
		{
			const Turn& turn = turns_[at_(t)];
			const float bend = turn.bend == Bend::Right ? 6.0f : turn.bend == Bend::Left ? 3.0f : turn.bend == Bend::Back ? TurnRound : 0.0f;
			const float in = cost[at_(o.way)] + bend + piece(pieceOfTurn(t)).length / std::max(turn.speed, 2.0f);
			for (const End& b : goals)
			{
				const float c = in + b.s / pace(b.way);
				if (b.way == turn.to && c < best) { best = c; goal = b; lastTurn = t; start = {-1, 0}; }
			}
			const float c = in + pieces[at_(turn.to)].length / pace(turn.to);
			if (c < cost[at_(turn.to)]) { cost[at_(turn.to)] = c; before[at_(turn.to)] = t; open.push({c + guess(turn.to), turn.to}); }
		}
	}
	if (goal.way < 0) { return out; }

	// Back along the turns to where we stand.
	std::vector<int> back{goal.way};
	for (int t = lastTurn; t >= 0;)
	{
		back.push_back(pieceOfTurn(t));
		const int w = turns_[at_(t)].from;
		back.push_back(w);
		t = before[at_(w)];
		if (back.size() > ways_.size() * 2) { return out; }
	}
	out.pieces.assign(back.rbegin(), back.rend());
	for (const End& a : starts) { if (a.way == out.pieces.front()) { start = a; } }
	out.found = true;
	out.seconds = best;
	for (size_t k = 0; k < out.pieces.size(); ++k)
	{
		const int p = out.pieces[k];
		const Piece& piece = pieces[at_(p)];
		const float a = k == 0 ? start.s : 0, b = k + 1 == out.pieces.size() ? goal.s : piece.length;
		if (isTurn(p))
		{
			const Turn& t = turns_[at_(turnOf(p))];
			const int name = edges_[at_(t.to >> 1)].name;
			if (t.bend != Bend::Straight || name != edges_[at_(t.from >> 1)].name) { out.steps.push_back({pointsOf(p).front().at, t.bend, name, out.length}); }
		}
		out.line.push_back(spot(p, a).at);
		for (int i = 0; i < piece.count; ++i)
		{
			const float s = piece.step * static_cast<float>(i);
			if (s > a + 0.3f && s < b - 0.3f) { out.line.push_back(points[at_(piece.first + i)].at); }
		}
		out.length += std::max(b - a, 0.0f);
		if (k + 1 == out.pieces.size()) { out.line.push_back(spot(p, b).at); }
	}
	return out;
}
}
