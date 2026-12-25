#pragma once
// Builds a RoadNet from the tables of graph.bin. Only RoadNet.cpp uses it.
#include "OrbitCore/RoadNet.h"

namespace orbit
{
/** Distance from a point to a piece of a line, and how far along it (0 to 1) the nearest point is. */
inline float toSegment(Vec2 p, Vec2 a, Vec2 b, float& u)
{
	const Vec2 d = b - a;
	const float l = dot(d, d);
	u = l > 1e-9f ? clamp01(dot(p - a, d) / l) : 0;
	return length(p - (a + d * u));
}

/** Pieces of centre lines that may come within `reach`; some come twice. */
template <class Visit> void RoadNet::segmentsNear(Vec2 p, float reach, Visit&& visit) const
{
	if (cellStart.empty()) { return; }
	const auto cell = [](float v) { return static_cast<int>(std::floor(v / CellSize)); };
	const int x0 = std::max(cell(p.x - reach), cx0), x1 = std::min(cell(p.x + reach), cx0 + across - 1);
	const int z0 = std::max(cell(p.y - reach), cz0), z1 = std::min(cell(p.y + reach), cz0 + down - 1);
	for (int z = z0; z <= z1; ++z)
	{
		for (int x = x0; x <= x1; ++x)
		{
			const size_t c = static_cast<size_t>((z - cz0) * across + x - cx0);
			for (int i = cellStart[c]; i < cellStart[c + 1]; ++i) { visit(cellItems[static_cast<size_t>(i)]); }
		}
	}
}

class RoadNetMaker
{
public:
	explicit RoadNetMaker(RoadNet& n, const RoadNet::Area* map) : net(n), area(map) {}
	bool make(const Arrays& graph);

private:
	using Edge = RoadNet::Edge;
	using Point = RoadNet::Point;

	bool readTables(const Arrays& graph);
	/** The stretches of a line that lie inside the map, and which of their ends are where the edge cuts the road. */
	struct Stretch { std::vector<Vec3> line; bool cutStart = false, cutEnd = false; };
	std::vector<Stretch> clip(const std::vector<Vec3>& line) const;
	void addEdge(const Edge& like, const std::vector<Vec3>& line);
	void makeGrid();
	void closeDoubles();
	void joinNodes();
	void makeJunctions();
	void trimLegs();
	void makeWays();
	void makeTurns();
	void turnsOf(int way);
	void curve(RoadNet::Turn t);
	void makeClashes();
	void clash(int a, int b);
	void setLights(const Arrays& graph);
	void clearLines();
	void placeCrossings();
	void placeStops();
	void placeRanks();
	void openVerges();

	Edge& edge(int i) { return net.edges_[static_cast<size_t>(i)]; }
	Vec3 on(const Edge& e, float s) const;                    // s along its points
	Vec2 along(const Edge& e, float s) const;
	int root(int node) { while (parent[static_cast<size_t>(node)] != node) { node = parent[static_cast<size_t>(node)]; } return node; }
	bool open(int way) const { return open_[static_cast<size_t>(way)] != 0; }
	RoadNet::Piece add(const std::vector<Point>& line, float step);

	RoadNet& net;
	const RoadNet::Area* area;
	std::vector<Vec3> nodes;
	size_t mapped = 0;                                        // nodes of the file; those after them lie on the edge of the map
	std::vector<uint8_t> open_;                               // by way
	std::vector<uint8_t> inner;                               // by edge: it lies inside a junction of several nodes
	std::vector<float> speeds;                                // km/h of each edge
	std::vector<float> light;                                 // from the file, four numbers for each edge
	std::vector<int> parent, junctionOf;                      // by node
	std::vector<std::vector<int>> at;                         // ways that leave each node
	std::vector<int> pickedStops;
};
}
