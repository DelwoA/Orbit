#pragma once
// The road network as people use it: which way lanes run, how to turn at a junction, who gives way, how fast a stretch is driven, where one
// can walk, and the way from one place to another. Made once from graph.bin (class B); lanes, turns, speeds and most bus stops are worked out
// from it (class C). Reading is safe from every thread; readSquare() changes the network and must not run beside a reader.
//
// Places are metres in the world (see Math.h). Sri Lanka drives on the left. "Left" of a direction (x, z) is (z, -x).
#include "OrbitCore/Chunk.h"

#include <array>
#include <span>
#include <string>
#include <vector>

namespace orbit
{
constexpr Vec2 leftOf(Vec2 along) { return {along.y, -along.x}; }
inline float angleOf(Vec2 along) { return std::atan2(along.y, along.x); }
/** The same angle between -pi and pi. */
inline float wrapped(float a) { return a - 2 * Pi * std::floor((a + Pi) / (2 * Pi)); }

enum class RoadSurface : uint8_t { Asphalt, Concrete, Gravel };

class ORBITCORE_API RoadNet
{
public:
	struct Edge                                               // a road between two nodes of the map
	{
		int a, b, first, count, rank, name;                   // rank 6 motorway, 5 main road, 4 and 3 through roads, 2 minor, 1 lane; name as in world.json
		bool oneway, elevated;
		float width, length, step;                            // its points lie `step` metres apart
		RoadSurface surface = RoadSurface::Asphalt;
	};

	/**
	 * What a vehicle follows: ways (one direction of an edge) and the turns that join them, both called pieces. A piece is a row of points about
	 * the same distance apart on the line where a car would drive. `left` and `right` are the metres of its own half of the road beside this line.
	 */
	struct Point { Vec3 at; Vec2 along; float left, right, speed; };
	struct Piece { int first = 0, count = 0; float step = 1, length = 0; };

	/** Edge i has way 2i along its points and way 2i + 1 against them. A way runs from the end of one junction to the start of the next. */
	struct Way
	{
		int from = -1, to = -1;                               // junctions
		int firstTurn = 0, turns = 0;                         // the turns at its end
		int lanes = 0;                                        // side by side; 0 when nobody may drive this way
		float stop = 0;                                       // metres along it to the stop line
		float enter = 0;                                      // metres along the edge, in this direction, to its start
		float limit = 8;                                      // metres per second
		int turn = -1;                                        // signal group (0 or 1), -1 without a light
		float ahead = 0;                                      // of its light, seconds; see Signal in Street.h
		bool oncoming = false;                                // the other half of the road is for vehicles that come towards us
		bool major = false;                                   // goes before the others at its end when they have the same rank
	};

	enum class Bend : uint8_t { Straight, Left, Right, Back };
	struct Turn
	{
		int from, to, junction;
		Bend bend;
		float speed;                                          // metres per second that is comfortable in a car
		int firstClash, clashes;
	};
	/** Another turn that crosses or joins this one, from and to how many metres along each of the two. */
	enum class First : uint8_t { Mine, Theirs, Same };        // who goes first; the same: whoever comes first
	struct Clash { int turn; float from, to, theirFrom, theirTo; First first; };

	struct Junction { Vec3 at; float radius; int firstLeg, legs; bool lit; int rank; bool leaves = false; };       // the highest rank of its roads; whether the road leaves the map here
	/** The end of an edge at a junction. Legs go round the junction by their angle, x towards z. `trim`: metres along the edge that belong to the junction. */
	struct Leg { int edge; bool back; float angle, trim; };                                    // back: the edge ends here

	struct Spot { Vec3 at; Vec2 along; float left, right, speed; };

	/** A rectangle of the map. */
	struct Area { Vec2 lo, hi; };
	/** False when the tables are missing or damaged; then there are no roads. Roads end where they leave `within`: the file goes on past the edge of the map. */
	bool read(const Arrays& graph, const Area* within = nullptr);
	/** Takes what one square knows about its roads: surface, walls beside them, pavements, zebra crossings, mapped bus stops. Call it once for each square. */
	void readSquare(int cx, int cz, const Arrays& chunk);

	std::span<const Edge> edges() const { return edges_; }
	std::span<const Vec3> line(int edge) const { const Edge& e = edges_[static_cast<size_t>(edge)]; return {centre.data() + e.first, static_cast<size_t>(e.count)}; }
	std::span<const Way> ways() const { return ways_; }
	std::span<const Turn> turns() const { return turns_; }
	std::span<const Turn> turnsOf(int way) const { const Way& w = ways_[static_cast<size_t>(way)]; return {turns_.data() + w.firstTurn, static_cast<size_t>(w.turns)}; }
	std::span<const Clash> clashes(const Turn& t) const { return {clashes_.data() + t.firstClash, static_cast<size_t>(t.clashes)}; }
	std::span<const Junction> junctions() const { return junctions_; }
	std::span<const Leg> legs(int junction) const { const Junction& j = junctions_[static_cast<size_t>(junction)]; return {legs_.data() + j.firstLeg, static_cast<size_t>(j.legs)}; }

	/** Pieces are ways first and then turns. */
	int pieceOfTurn(int turn) const { return static_cast<int>(ways_.size()) + turn; }
	bool isTurn(int piece) const { return piece >= static_cast<int>(ways_.size()); }
	int turnOf(int piece) const { return piece - static_cast<int>(ways_.size()); }
	const Piece& piece(int i) const { return pieces[static_cast<size_t>(i)]; }
	std::span<const Point> pointsOf(int i) const { const Piece& p = pieces[static_cast<size_t>(i)]; return {points.data() + p.first, static_cast<size_t>(p.count)}; }
	/** A place on a piece, `off` metres to the left of its line. */
	Spot spot(int piece, float s, float off = 0) const;
	const Edge& edgeOf(int way) const { return edges_[static_cast<size_t>(way >> 1)]; }

	/** 0 red, 1 amber, 2 green at this second, as Signal in Street.h says. */
	static int light(int turn, float ahead, float clock);

	// ---- Finding things ---------------------------------------------------------------------------------------------------------------

	struct Near { int edge = -1; float s = 0; float off = 0; float distance = 0; Vec3 at; Vec2 along; };      // s along the edge; off to the left of its points
	/** The nearest road; edge -1 when there is none in reach. */
	Near nearest(Vec2 p, float reach = 90, bool elevatedToo = false, int leastRank = 0) const;
	/** The nearest road that vehicles drive on. */
	Near nearestDriven(Vec2 p, float reach = 90) const;
	/** The way that a vehicle at this place with this heading is on. False when it is not on a road. */
	bool nearestWay(Vec2 p, float heading, int& way, float& s, float& off) const;
	/** Metres to the edge of the nearest road on the ground, negative on it; `reach` when there is none nearer. */
	float gap(Vec2 p, float reach = 12) const;
	/** Edges that come within `reach` of a place, each once, in order. */
	void edgesNear(Vec2 p, float reach, std::vector<int>& out) const;
	int junctionNear(Vec2 p, float reach) const;

	// ---- Beside the road --------------------------------------------------------------------------------------------------------------

	/** Where one walks beside an edge: metres from the centre line, and whether there is room at all (a wall, another road or a bridge can take it). */
	struct Verge { float off = 0; bool open = false, paved = false; };
	Verge verge(int edge, float s, bool left) const;
	/** A point of the verge. */
	Vec3 beside(int edge, float s, bool left, float further = 0) const;

	/** Where people cross. Zebras are painted; at traffic lights they cross between the stop line and the junction. */
	struct Crossing { int edge; float s; Vec3 at; Vec2 along; bool zebra; };                   // along the road
	struct Stop { int way; float s; Vec3 at; float heading; bool mapped; };                    // s along the way; heading looks at the road; others are worked out
	struct Rank { int way; float s; int places; };                                             // three-wheeler park; s of its front
	std::span<const Crossing> crossings() const { return crossings_; }
	std::span<const Stop> stops() const { return stops_; }
	std::span<const Rank> ranks() const { return ranks_; }
	/** Their numbers, by way, sorted along it. */
	std::span<const int> stopsOf(int way) const { return listOf(stopsByWay, way); }
	/** By edge. */
	std::span<const int> crossingsOf(int edge) const { return listOf(crossingsByEdge, edge); }

	// ---- Routes -----------------------------------------------------------------------------------------------------------------------

	struct Step { Vec3 at; Bend bend; int name; float along; };                               // turn here into this street, metres from the start
	struct Route
	{
		std::vector<int> pieces;
		std::vector<Vec3> line;                               // to draw on the map or the road
		std::vector<Step> steps;
		float length = 0, seconds = 0;
		bool found = false;
	};
	/** The fastest way by road. With a heading, starting against it costs the time to turn round. */
	Route route(Vec2 from, Vec2 to, const float* heading = nullptr) const;

private:
	friend class RoadNetMaker;
	struct List { std::vector<int> start, items; };
	static std::span<const int> listOf(const List& l, int i)
	{
		const size_t k = static_cast<size_t>(i);
		if (i < 0 || k + 1 >= l.start.size()) { return {}; }
		return {l.items.data() + l.start[k], static_cast<size_t>(l.start[k + 1] - l.start[k])};
	}
	void sortStops();
	void sortCrossings();
	template <class Visit> void segmentsNear(Vec2 p, float reach, Visit&& visit) const;
	template <class Accept> Near nearestOf(Vec2 p, float reach, Accept&& accept) const;

	std::vector<Edge> edges_;
	std::vector<Vec3> centre;                                 // of the edges, as in the file
	std::vector<Way> ways_;
	std::vector<Turn> turns_;
	std::vector<Clash> clashes_;
	std::vector<Junction> junctions_;
	std::vector<Leg> legs_;
	std::vector<Piece> pieces;
	std::vector<Point> points;
	struct Side { uint8_t off = 0, state = 0; };              // off from the road edge in 5 cm; state 1 open, 2 paved
	std::vector<std::array<Side, 2>> sides;                   // for each point of the centre lines: left, right
	std::vector<Crossing> crossings_;
	std::vector<Stop> stops_;
	std::vector<Rank> ranks_;
	List stopsByWay, crossingsByEdge;

	static constexpr float CellSize = 32;
	struct Segment { int edge, point; };
	std::vector<int> cellStart;
	std::vector<Segment> cellItems;
	int cx0 = 0, cz0 = 0, across = 0, down = 0;
};
}
