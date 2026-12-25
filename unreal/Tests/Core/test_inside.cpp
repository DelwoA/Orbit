#include "OrbitCore/Inside.h"
#include "check.h"

#include <cstdlib>
#include <fstream>
#include <set>

using namespace orbit;

namespace
{
struct Shop
{
	BuildingInfo::Room room;
	InsideGround ground;
	ShopKind kind;
	uint32_t seed;
	Placed placed;
	InsideInfo info;
};

const InsideBounds& boundsOf(const Part& p) { return InsideSizes[p.id]; }

Vec3 inRoom(const BuildingInfo::Room& r, Vec3 w)
{
	const Vec3 v = w - r.at;
	const float c = std::cos(r.yaw), s = std::sin(r.yaw);
	return {v.x * c + v.z * s, v.y, v.z * c - v.x * s};
}

Shop shopOf(ShopKind kind, uint32_t seed, float wide, float deep, float high)
{
	Rng r(seed * 77 + 5);
	Shop s{{{100 + r.range(-50, 50), 12.5f, 80 + r.range(-50, 50)}, {wide / 2, high / 2, deep / 2}, r.range(-Pi, Pi), -1}, {}, kind, seed, {}, {}};
	const float at = r.chance(0.5f) ? 0.0f : r.range(-0.5f, 0.5f) * std::max(0.0f, wide - 1.9f);        // the way in is anywhere, but not in a corner
	s.ground.doors = {at};
	if (r.chance(0.7f)) { s.ground.backDoors = {wide / 2 - std::min(0.8f, wide / 2)}; }
	s.ground.lamps = r.chance(0.5f), s.ground.fans = s.ground.lamps;
	furnish(s.room, kind, seed, s.ground, s.placed, s.info);
	return s;
}

/** Every kind in rooms from the smallest to the largest. */
template <class Fn> void everywhere(Fn fn)
{
	for (size_t k = 0; k < ShopKindCount; ++k)
	{
		for (const float wide : {2.4f, 2.8f, 3.3f, 4.1f, 5.2f, 6.6f, 9.0f})
		{
			for (const float deep : {2.5f, 3.1f, 4.0f, 5.3f, 7.0f, 10.0f})
			{
				for (uint32_t seed = 0; seed < 4; ++seed) { fn(shopOf(static_cast<ShopKind>(k), seed * 131 + 7, wide, deep, seed % 2 ? 2.6f : 3.4f)); }
			}
		}
	}
}

void name(const Shop& s, const char* what)
{
	std::printf("  %s: %s %.1f x %.1f x %.1f seed %u, door %.2f\n", what, ShopKindNames[static_cast<size_t>(s.kind)], static_cast<double>(s.room.half.x * 2), static_cast<double>(s.room.half.z * 2),
		static_cast<double>(s.room.half.y * 2), s.seed, static_cast<double>(s.ground.doors[0]));
}

/** Two rectangles on the floor, each turned its own way: do they overlap by more than a hair? */
bool overlap(const Solid& a, const Solid& b)
{
	constexpr float Hair = 0.012f;
	if (std::abs(a.at.y - b.at.y) > a.half.y + b.half.y - Hair) { return false; }
	const Vec2 d = b.at.flat() - a.at.flat(), ax = turned(a.yaw), az{-ax.y, ax.x}, bx = turned(b.yaw), bz{-bx.y, bx.x};
	for (const Vec2 n : {ax, az, bx, bz})
	{
		const float reach = a.half.x * std::abs(dot(ax, n)) + a.half.z * std::abs(dot(az, n)) + b.half.x * std::abs(dot(bx, n)) + b.half.z * std::abs(dot(bz, n));
		if (std::abs(dot(d, n)) > reach - Hair) { return false; }
	}
	return true;
}

/** Where a person of 0.35 m can get to from the street, on a grid of 5 cm. */
struct Walk
{
	static constexpr float Step = 0.05f, Person = 0.35f;
	int nx, nz;
	std::vector<uint8_t> state;                               // 1 blocked, 2 reached
	const Shop& s;

	explicit Walk(const Shop& shop) : nx(static_cast<int>(shop.room.half.x * 2 / Step) + 1), nz(static_cast<int>(shop.room.half.z * 2 / Step) + 1), state(static_cast<size_t>(nx * nz)), s(shop)
	{
		std::vector<Solid> own;
		for (const Solid& b : s.placed.solids) { Solid o = b; o.at = inRoom(s.room, b.at), o.yaw = b.yaw - s.room.yaw; if (o.at.y - o.half.y < 1.8f) { own.push_back(o); } }
		for (int k = 0; k < nz; ++k)
		{
			for (int i = 0; i < nx; ++i)
			{
				const Vec2 p{static_cast<float>(i) * Step - s.room.half.x, static_cast<float>(k) * Step - s.room.half.z};
				bool shut = std::abs(p.x) > s.room.half.x - Person || p.y < -s.room.half.z + Person;
				for (const Solid& o : own)
				{
					const Vec2 v = p - o.at.flat(), ax = turned(o.yaw);
					const float dx = std::max(0.0f, std::abs(dot(v, ax)) - o.half.x), dz = std::max(0.0f, std::abs(dot(v, {-ax.y, ax.x})) - o.half.z);
					shut |= dx * dx + dz * dz < Person * Person;
				}
				state[static_cast<size_t>(k * nx + i)] = shut;
			}
		}
		std::vector<int> open;
		const int start = (nz - 1) * nx + std::clamp(static_cast<int>(std::lround((s.ground.doors[0] + s.room.half.x) / Step)), 0, nx - 1);
		if (state[static_cast<size_t>(start)] == 0) { open.push_back(start), state[static_cast<size_t>(start)] = 2; }
		while (!open.empty())
		{
			const int at = open.back();
			open.pop_back();
			for (const auto [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
			{
				const int i = at % nx + dx, k = at / nx + dz;
				if (i < 0 || k < 0 || i >= nx || k >= nz || state[static_cast<size_t>(k * nx + i)]) { continue; }
				state[static_cast<size_t>(k * nx + i)] = 2, open.push_back(k * nx + i);
			}
		}
	}

	/** Whether somebody can stand within `near` metres of a place. */
	bool reaches(Vec3 at, float near) const
	{
		const Vec3 p = inRoom(s.room, at);
		for (int k = 0; k < nz; ++k)
		{
			for (int i = 0; i < nx; ++i)
			{
				if (state[static_cast<size_t>(k * nx + i)] == 2 && std::hypot(static_cast<float>(i) * Step - s.room.half.x - p.x, static_cast<float>(k) * Step - s.room.half.z - p.z) <= near) { return true; }
			}
		}
		return false;
	}
};
}

// Bug: a shelf that sticks through the wall into the next shop, or a fan above the ceiling.
TEST(inside_parts_stay_within_the_room)
{
	everywhere([](const Shop& s)
	{
		for (const Part& p : s.placed.parts)
		{
			const InsideBounds& b = boundsOf(p);
			bool in = p.set == PartSet::Inside && p.range == Range::Near && p.id < InsideCount;
			for (int c = 0; c < 8; ++c)
			{
				const Vec3 v = inRoom(s.room, place(p, {c & 1 ? b.hi.x : b.lo.x, c & 2 ? b.hi.y : b.lo.y, c & 4 ? b.hi.z : b.lo.z}));
				in = in && std::abs(v.x) <= s.room.half.x + 0.001f && v.z >= -s.room.half.z - 0.001f && v.z <= s.room.half.z - 0.15f && v.y >= -0.11f && v.y <= s.room.half.y * 2 + 0.005f;
			}
			if (!in) { name(s, InsideNames[p.id]); }
			CHECK(in);
		}
	});
}

// Bug: two shelves in one corner, a table in a counter: goods seen through goods, and flicker where faces meet.
TEST(inside_floor_parts_do_not_stand_in_each_other)
{
	everywhere([](const Shop& s)
	{
		for (size_t i = 0; i < s.placed.solids.size(); ++i)
		{
			for (size_t k = i + 1; k < s.placed.solids.size(); ++k)
			{
				const bool bad = overlap(s.placed.solids[i], s.placed.solids[k]);
				if (bad) { name(s, "overlap"); }
				CHECK(!bad);
			}
		}
	});
}

// Bug: a shop one can look into but not walk through, a shopper who stands in a shelf, a shopkeeper walled in by nothing at all.
TEST(inside_every_customer_can_be_reached_from_the_door)
{
	everywhere([](const Shop& s)
	{
		const Walk walk(s);
		const bool people = !s.info.customers.empty() && !s.info.keepers.empty();
		if (!people) { name(s, "nobody"); }
		CHECK(people);
		for (const InsideInfo::Spot& c : s.info.customers)
		{
			const bool well = walk.reaches(c.at, c.sits ? 1.0f : 0.08f);
			if (!well) { name(s, c.sits ? "cannot reach a seat" : "cannot reach a customer"); const Vec3 v = inRoom(s.room, c.at); std::printf("    at %.2f %.2f\n", static_cast<double>(v.x), static_cast<double>(v.z)); }
			CHECK(well);
		}
		for (const InsideInfo::Spot& c : s.info.keepers)
		{
			const Vec3 v = inRoom(s.room, c.at);
			const bool within = std::abs(v.x) < s.room.half.x && std::abs(v.z) < s.room.half.z;
			if (!within) { name(s, "shopkeeper in the wall"); }
			CHECK(within);
			for (const Solid& o : s.placed.solids)
			{
				const Vec2 d = c.at.flat() - o.at.flat(), ax = turned(o.yaw);
				const bool in = !c.sits && std::abs(dot(d, ax)) < o.half.x - 0.01f && std::abs(dot(d, {-ax.y, ax.x})) < o.half.z - 0.01f;
				if (in) { name(s, "shopkeeper stands in a part"); }
				CHECK(!in);
			}
		}
	});
}

// Bug: goods in the doorway: the player cannot get in, or the leaf of the glass door cuts through a sack.
TEST(inside_the_doors_stay_free)
{
	everywhere([](const Shop& s)
	{
		for (const Solid& o : s.placed.solids)
		{
			const Solid own{inRoom(s.room, o.at), o.half, o.yaw - s.room.yaw, 0};
			CHECK(!overlap(own, {{s.ground.doors[0], 1, s.room.half.z - 0.4f}, {0.45f, 1, 0.4f}, 0, 0}));
			for (const float d : s.ground.backDoors) { CHECK(!overlap(own, {{d, 1, -s.room.half.z + 0.3f}, {0.42f, 1, 0.3f}, 0, 0})); }
		}
	});
}

// Bug: only the first of several shutters is kept free, so that sacks or a till stand in the others.
TEST(inside_every_street_door_stays_free)
{
	int more = 0;
	for (size_t k = 0; k < ShopKindCount; ++k)
	{
		for (const float wide : {4.8f, 6.6f, 9.0f})
		{
			for (const float deep : {2.5f, 4.0f, 7.0f})
			{
				for (uint32_t seed = 0; seed < 4; ++seed)
				{
					Shop s = shopOf(static_cast<ShopKind>(k), seed * 57 + 3, wide, deep, 3);
					s.placed = {}, s.info = {};
					s.ground.doors = {-wide * 0.28f, wide * 0.28f};
					furnish(s.room, s.kind, s.seed, s.ground, s.placed, s.info);
					more += s.placed.parts.size() > 5;
					for (const Solid& o : s.placed.solids)
					{
						const Solid own{inRoom(s.room, o.at), o.half, o.yaw - s.room.yaw, 0};
						for (const float d : s.ground.doors)
						{
							const bool stands = overlap(own, {{d, 1, s.room.half.z - 0.4f}, {0.45f, 1, 0.4f}, 0, 0});
							if (stands) { name(s, "a part in a street door"); }
							CHECK(!stands);
						}
					}
					for (const float d : s.ground.doors)       // from each door one gets to the customers
					{
						Shop from = s;
						from.ground.doors = {d};
						const Walk walk(from);
						for (const InsideInfo::Spot& c : s.info.customers)
						{
							const bool well = walk.reaches(c.at, c.sits ? 1.0f : 0.08f);
							if (!well) { name(from, "a door leads nowhere"); }
							CHECK(well);
						}
					}
				}
			}
		}
	}
	CHECK(more == static_cast<int>(ShopKindCount) * 36);
}

// Bug: a room with hundreds of parts, which costs frames on a whole street of open shops, or one that is still empty.
TEST(inside_number_of_parts_fits_the_room)
{
	everywhere([](const Shop& s)
	{
		const float area = s.room.half.x * s.room.half.z * 4;
		const size_t most = area <= 35 ? 45 : 90, n = s.placed.parts.size();
		if (n > most || n < 6) { name(s, "number of parts"); std::printf("    %zu\n", n); }
		CHECK(n <= most && n >= 6);
		CHECK(area < 20 || n >= 12);
	});
}

// Bug: goods that change place when one comes back, or that take their dice from the shop before.
TEST(inside_the_same_room_is_furnished_the_same_way_twice)
{
	everywhere([](const Shop& s)
	{
		Placed again;
		again.parts.resize(3), again.solids.resize(2);        // what stood in the list before must not matter
		InsideInfo info;
		furnish(s.room, s.kind, s.seed, s.ground, again, info);
		bool same = again.parts.size() == s.placed.parts.size() + 3 && again.solids.size() == s.placed.solids.size() + 2 && info.customers.size() == s.info.customers.size();
		for (size_t i = 0; same && i < s.placed.parts.size(); ++i)
		{
			const Part &a = s.placed.parts[i], &b = again.parts[i + 3];
			same = a.id == b.id && a.at == b.at && a.yaw == b.yaw && a.size == b.size && a.colour == b.colour && a.seed == b.seed;
		}
		CHECK(same);
	});
	const Shop a = shopOf(ShopKind::Grocery, 1, 4.5f, 6, 3), b = shopOf(ShopKind::Grocery, 2, 4.5f, 6, 3);
	CHECK(a.placed.parts.size() != b.placed.parts.size() || a.placed.parts[5].id != b.placed.parts[5].id || !(a.placed.parts[5].colour == b.placed.parts[5].colour));
}

// Bug: a mistake in the order of ShopKind that gives the chemist tyres, or a plan that finds no room for what the shop sells.
TEST(inside_each_kind_has_its_own_goods)
{
	using enum Inside;
	const std::set<Inside> own[ShopKindCount] = {
		{ShelfGroceryA, ShelfGroceryB, ShelfGroceryC, ShelfGroceryWide, CounterGrocery}, {ShelfMarketA, ShelfMarketB, ShelfMarketWide, ShelfMarketWideB}, {ShelfMedicineA, ShelfMedicineB, ShelfMedicineWide, CounterPharmacy},
		{ShelfCloth, ShelfSaree, ShelfRolls, RailWall, RailWallWide}, {CounterPhones, WallPhones, WallPhonesWide, ShelfPhones}, {ShelfPaint, ShelfBolts, WallTools, PipeRack, ShelfTools}, {CaseBakery, CaseBakeryB, RackBread, ShelfBakery},
		{CaseShortEats, CaseRice, TableFour, TableTwo}, {BarberStation, BarberStationNarrow}, {StandVegA, StandVegB, StandVegC, StandFruit}, {ShelfBooksA, ShelfBooksB, ShelfBooksWide, CounterStationery},
		{WallTv, WallTvB, ShelfElectronics, ShelfElectronicsWide}, {RackTyres, RackTyresSmall, TyreStack, TyreStackSmall}, {DeskOffice, ShelfFiles, CabinetFiles, ShelfFilesWide, Computer}, {ShelfShoesA, ShelfShoesB, ShelfShoesWide, ShelfShoeBoxes},
		{CounterJewel, WallJewel, WallJewelWide}};
	everywhere([&](const Shop& s)
	{
		int mine = 0;
		for (const Part& p : s.placed.parts) { mine += static_cast<int>(own[static_cast<size_t>(s.kind)].count(static_cast<Inside>(p.id))); }
		if (mine == 0) { name(s, "nothing of its own"); }
		CHECK(mine > 0);
	});
	CHECK(std::string(ShopKindNames[static_cast<size_t>(ShopKind::TyreShop)]) == "tyre_shop" && std::string(InsideNames[static_cast<size_t>(EmptyBottles)]) == "EmptyBottles");
}

// Bug: a bay refused because its neighbour's trim is 4 mm too wide, which leaves a hole of a metre in the counter.
TEST(inside_counters_have_no_holes)
{
	using enum Inside;
	const std::set<Inside> counters{CounterGrocery, CounterWood, CounterWoodShort, CounterPharmacy, CounterStationery, CounterPhones, CounterJewel, CaseShortEats, CaseRice, CaseBakery, CaseBakeryB};
	int rows = 0;
	everywhere([&](const Shop& s)
	{
		if (s.kind == ShopKind::Office) { return; }           // its desks stand apart
		std::vector<std::pair<float, float>> row;             // from and to, of the counters that look at the street
		for (const Part& p : s.placed.parts)
		{
			if (!counters.count(static_cast<Inside>(p.id)) || std::abs(p.yaw - s.room.yaw) > 0.01f) { continue; }
			const float x = inRoom(s.room, p.at).x;
			row.emplace_back(x + boundsOf(p).lo.x * p.size.x, x + boundsOf(p).hi.x * p.size.x);
		}
		std::sort(row.begin(), row.end());
		rows += row.size() > 1;
		for (size_t i = 1; i < row.size(); ++i)
		{
			const bool whole = row[i].first - row[i - 1].second < 0.05f;
			if (!whole) { name(s, "hole in the counter"); }
			CHECK(whole);
		}
	});
	CHECK(rows > 500);
}

// Bug: a poster or a clock on the wall behind a shelf, which costs a part and is never seen, or on the leaf of the back door.
TEST(inside_nothing_hangs_behind_a_shelf_or_on_the_door)
{
	using enum Inside;
	const std::set<Inside> hung{CalendarA, CalendarB, Clock, Certificate, NoticeCredit, NoticeSmoking, NoticeCards, NoticePrices, PosterFood, PosterCare, PosterTea, PosterTyre, MenuBoard, SalonPrices};
	everywhere([&](const Shop& s)
	{
		for (const Part& p : s.placed.parts)
		{
			if (!hung.count(static_cast<Inside>(p.id))) { continue; }
			const InsideBounds& b = boundsOf(p);
			const Vec3 before = place(p, {(b.lo.x + b.hi.x) / 2, (b.lo.y + b.hi.y) / 2, 0.2f}), own = inRoom(s.room, before);
			for (const float d : s.ground.backDoors) { CHECK(std::abs(own.x - d) > 0.45f || own.z > -s.room.half.z + 0.25f || before.y - s.room.at.y > 2.1f); }
			for (const Solid& o : s.placed.solids)
			{
				const Vec2 d = before.flat() - o.at.flat(), ax = turned(o.yaw);
				CHECK(!(std::abs(dot(d, ax)) < o.half.x && std::abs(dot(d, {-ax.y, ax.x})) < o.half.z && std::abs(before.y - o.at.y) < o.half.y));
			}
		}
	});
}

// Bug: bays pulled so far that the packets on them look wrong.
TEST(inside_bays_are_hardly_stretched)
{
	everywhere([](const Shop& s) { for (const Part& p : s.placed.parts) { CHECK(std::abs(p.size.x - 1) <= 0.0601f && p.size.y == 1 && p.size.z == 1); } });
}

// Bug: a broken building gives a room of no size, and the game stops in an endless loop or a division by zero.
TEST(inside_rooms_of_no_size_are_left_alone)
{
	for (size_t k = 0; k < ShopKindCount; ++k)
	{
		for (const float size : {0.0f, 0.4f, 1.0f, 1.6f, 2.0f})
		{
			const Shop s = shopOf(static_cast<ShopKind>(k), 3, size, size * 1.2f, 2.6f);
			for (const Part& p : s.placed.parts) { CHECK(std::isfinite(p.at.x) && std::isfinite(p.at.y) && std::isfinite(p.at.z)); }
			CHECK(s.placed.parts.size() <= 45);
		}
	}
}

// Bug: lamps asked for that do not hang from the ceiling, or a dark shop because none are reported.
TEST(inside_lamps_hang_below_the_ceiling)
{
	everywhere([](const Shop& s)
	{
		CHECK(!s.info.lamps.empty());
		for (const Vec3 l : s.info.lamps) { const Vec3 v = inRoom(s.room, l); CHECK(v.y > s.room.half.y * 2 - 0.3f && v.y < s.room.half.y * 2 && std::abs(v.x) < s.room.half.x && std::abs(v.z) < s.room.half.z); }
		size_t hung = 0;
		for (const Part& p : s.placed.parts) { hung += p.id == static_cast<uint16_t>(Inside::LampTube) || p.id == static_cast<uint16_t>(Inside::LampLed); }
		CHECK(hung == (s.ground.lamps ? s.info.lamps.size() : 0));
	});
}

// Bug: the doors of the building read in the wrong axes, so that goods stand behind the real door.
TEST(inside_ground_finds_the_doors_of_a_turned_room)
{
	BuildingInfo::Room room{{40, 3, 60}, {2, 1.4f, 3}, 0.7f, -1};
	const auto world = [&](float x, float z) { return room.at + Vec3{x * std::cos(0.7f) - z * std::sin(0.7f), 0, x * std::sin(0.7f) + z * std::cos(0.7f)}; };
	BuildingInfo info;
	info.doors = {{world(0.6f, 3.22f), 0.7f, true}, {world(1.2f, -3.0f), 0.7f, false}, {world(5.0f, 3.22f), 0.7f, true}, {world(0.6f, 3.22f) + Vec3{0, 3.2f, 0}, 0.7f, true}};
	const InsideGround g = insideGround(info, room);
	CHECK(g.doors.size() == 1 && g.backDoors.size() == 1);
	CHECK_NEAR(g.doors[0], 0.6, 0.001);
	CHECK_NEAR(g.backDoors[0], 1.2, 0.001);
	CHECK(insideGround({}, room).doors.size() == 1);          // a room without a known door still gets a way in
}

// Writes furnished rooms for pipeline/unreal/inside_preview.py: ORBIT_INSIDE_SCENE="file kind:wide:deep:high:seed ..."
TEST(inside_preview)
{
	const char* wish = std::getenv("ORBIT_INSIDE_SCENE");
	if (!wish) { return; }
	std::string text(wish);
	const auto word = [&](char end) { const size_t at = text.find(end); std::string w = text.substr(0, at); text = at == std::string::npos ? "" : text.substr(at + 1); return w; };
	std::ofstream f(word(' '));
	CHECK(f.good());
	f << "[";
	for (bool first = true; !text.empty(); first = false)
	{
		const std::string kind = word(':');
		size_t k = 0;
		while (k < ShopKindCount && kind != ShopKindNames[k]) { ++k; }
		CHECK(k < ShopKindCount);
		if (k == ShopKindCount) { break; }
		const float wide = std::stof(word(':')), deep = std::stof(word(':')), high = std::stof(word(':'));
		const uint32_t seed = static_cast<uint32_t>(std::stoul(word(' ')));
		Placed out;
		InsideInfo info;
		InsideGround g;
		g.lamps = g.fans = true;
		if (wide > 1.6f) { g.backDoors = {wide / 2 - std::min(0.8f, wide / 2)}; }
		furnish({{0, 0, 0}, {wide / 2, high / 2, deep / 2}, 0, -1}, static_cast<ShopKind>(k), seed, g, out, info);
		f << (first ? "\n" : ",\n") << "{\"kind\": \"" << kind << "\", \"wide\": " << wide << ", \"deep\": " << deep << ", \"high\": " << high << ", \"seed\": " << seed << ", \"backDoor\": " << (g.backDoors.empty() ? 99.0f : g.backDoors[0]) << ", \"parts\": [";
		for (size_t i = 0; i < out.parts.size(); ++i)
		{
			const Part& p = out.parts[i];
			f << (i ? ", " : "") << "[\"" << InsideNames[p.id] << "\", " << p.at.x << ", " << p.at.y << ", " << p.at.z << ", " << p.yaw << ", " << p.size.x << ", " << p.colour.r << ", " << p.colour.g << ", " << p.colour.b << "]";
		}
		f << "], \"lamps\": [";
		for (size_t i = 0; i < info.lamps.size(); ++i) { f << (i ? ", " : "") << "[" << info.lamps[i].x << ", " << info.lamps[i].y << ", " << info.lamps[i].z << "]"; }
		f << "], \"people\": [";
		const auto spots = [&](const std::vector<InsideInfo::Spot>& list, const char* what, bool more) { for (size_t i = 0; i < list.size(); ++i) { f << (i || more ? ", " : "") << "[\"" << what << "\", " << list[i].at.x << ", " << list[i].at.y << ", " << list[i].at.z << ", " << list[i].yaw << "]"; } };
		spots(info.keepers, "keeper", false), spots(info.customers, "customer", !info.keepers.empty());
		f << "]}";
	}
	f << "\n]\n";
}
