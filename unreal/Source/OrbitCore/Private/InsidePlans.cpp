// How each kind of shop is laid out. Three plans serve most: a counter across the room with the goods behind it, a hall with shelves and
// islands where people help themselves, and tables. The salon, the tyre shop, the greengrocer and the office have their own.
#include "InsideMaker.h"

namespace orbit::inside
{
namespace
{
using enum Inside;

constexpr float Behind = 0.62f;                               // where the shopkeeper stands
constexpr float Apron = 1.02f;                                // the ground inside the door, which Maker keeps free

float depth(const Bays& b)
{
	float d = 0;
	for (const std::vector<Inside>* list : {&b.narrow, &b.wide}) { for (const Inside id : *list) { d = std::max(d, sizeOf(id).hi.z); } }
	return d + 0.02f;
}

/** Bays along the back wall, on both sides of its doors. */
std::vector<size_t> backWall(Maker& m, const Bays& bays)
{
	std::vector<size_t> made;
	float from = m.x0;
	std::vector<float> doors = m.ground.backDoors;
	std::sort(doors.begin(), doors.end());
	for (const float d : doors)
	{
		for (const size_t k : m.row(m.back(from, d - 0.5f), bays)) { made.push_back(k); }
		from = d + 0.5f;
	}
	for (const size_t k : m.row(m.back(from, m.x1), bays)) { made.push_back(k); }
	return made;
}

/** The part of the room where customers walk: shelves along the sides and islands with aisles between them.
 *  `leftFrom` and `rightFrom` are where the shelves of each side may begin, `clear` where the islands must end. */
void hall(Maker& m, float from, float clear, float leftFrom, float rightFrom, float leftTo, float rightTo, const Bays& walls, const std::vector<Inside>& islands, float gap)
{
	const float deep = depth(walls), wide = m.x1 - m.x0;
	const bool two = wide - 2 * deep >= 1.25f, one = wide - deep >= 1.25f, leftOne = m.door > 0.05f || (m.door > -0.05f && m.r.chance(0.5f));
	const bool onLeft = two || (one && leftOne), onRight = two || (one && !leftOne);
	const float in0 = onLeft ? m.x0 + deep : m.x0, in1 = onRight ? m.x1 - deep : m.x1;
	m.way(leftFrom > from ? m.x0 : std::min(in0, m.door - Aisle / 2), from, rightFrom > from ? m.x1 : std::max(in1, m.door + Aisle / 2), from + Aisle);

	float broad = 0;
	for (const Inside id : islands) { broad = std::max(broad, sizeOf(id).hi.z - sizeOf(id).lo.z); }
	const float start = from + Aisle, end = clear - Aisle;
	const int columns = islands.empty() || end - start < 1.0f ? 0 : static_cast<int>((in1 - in0 - Aisle) / (broad + Aisle));
	// Islands may stand right before the door: the aisles lead round them.
	m.way(m.door - Aisle / 2, columns > 0 ? end : from, m.door + Aisle / 2, m.z1);
	if (columns > 0)
	{
		const float aisle = (in1 - in0 - broad * static_cast<float>(columns)) / static_cast<float>(columns + 1);
		m.way(std::min(in0 + aisle - Aisle, m.door - Aisle / 2), end, std::max(in1 - aisle + Aisle, m.door + Aisle / 2), clear);
		for (int k = 0; k <= columns; ++k)
		{
			// The outer aisles keep to the islands, so that sacks and coolers may stand along the walls.
			const float a = in0 + static_cast<float>(k) * (aisle + broad) + (k == 0 ? aisle - Aisle : 0.0f), b = k == 0 || k == columns ? a + Aisle : a + aisle;
			m.way(a, from, b, clear);
			if (m.r.chance(0.7f)) { m.customer((a + b) / 2, m.r.range(start, end), m.r.chance(0.5f) ? Pi / 2 : -Pi / 2); }
		}
	}
	else if (clear - from > 1.9f) { m.customer(m.door, m.r.range(from + 1.2f, clear - 0.6f), m.r.chance(0.5f) ? Pi / 2 : -Pi / 2); }
	if (onLeft && leftTo > leftFrom) { m.row(m.left(leftFrom, leftTo), walls); }
	if (onRight && rightTo > rightFrom) { m.row(m.right(rightFrom, rightTo), walls); }
	if (columns > 0)
	{
		const float aisle = (in1 - in0 - broad * static_cast<float>(columns)) / static_cast<float>(columns + 1);
		for (int k = 0; k < columns; ++k)
		{
			const float x = in0 + aisle * static_cast<float>(k + 1) + broad * (static_cast<float>(k) + 0.5f);
			for (float z = start;;)
			{
				const Inside id = m.r.pick(islands);
				const InsideBounds& b = sizeOf(id);
				const float w = b.hi.x - b.lo.x;
				if (z + w > end) { break; }
				const bool turn = m.r.chance(0.5f);
				m.put(id, x + (turn ? 1.0f : -1.0f) * (b.lo.z + b.hi.z) / 2, z + (turn ? -b.lo.x : b.hi.x), turn ? Pi / 2 : -Pi / 2);
				z += w + gap;
			}
		}
	}
}

/** A desk beside the door, along a side wall, with the shopkeeper between it and the wall. `tail` is where it ends towards the back.
 *  Nothing is changed when there is no room for it. */
bool deskByDoor(Maker& m, Inside desk, const std::vector<Inside>& top, bool& right, float& tail)
{
	const InsideBounds& b = sizeOf(desk);
	const float half = (b.hi.x - b.lo.x) / 2, front = b.hi.z, back = -b.lo.z, reach = 0.64f + back + front, leaf = std::clamp((m.x1 - m.x0) * 0.2f, 0.5f, 0.85f);
	const bool canRight = m.x1 - reach > m.door + leaf + 0.02f, canLeft = m.x0 + reach < m.door - leaf - 0.02f;
	if (!canRight && !canLeft) { return false; }
	right = canRight && (!canLeft || m.r.chance(0.5f));
	const float sign = right ? 1.0f : -1.0f, wall = right ? m.x1 : m.x0, x = wall - sign * (0.64f + back), z = m.z1 - 0.12f - half, yaw = right ? Pi / 2 : -Pi / 2;
	tail = z - half - 0.05f;
	m.way(wall, tail - 0.3f, wall - sign * 0.62f, m.z1);
	m.way(m.door, z - Aisle / 2, x - sign * front, z + Aisle / 2);
	if (m.put(desk, x, z, yaw) && b.hi.y < 1.1f)
	{
		const size_t on = m.last();
		float across = 0.2f;
		for (const Inside id : top) { if (across > -0.5f && m.onTop(on, id, across)) { across -= 0.5f; } }
	}
	m.keeper(wall - sign * 0.31f, z, yaw);
	m.customer(x - sign * (front + 0.42f), z, -yaw);
	return true;
}

/** What the counter shop left for the rest of the plan. */
struct Front { float from; float z; std::vector<size_t> counters; };

/** A shop too shallow for a counter across it: shelves at the back, a small counter beside the door or, in a narrow one, against the wall. */
Front kiosk(Maker& m, const Bays& counters, const Bays& walls, const std::vector<Inside>& top)
{
	const Inside desk = counters.narrow.empty() ? counters.wide.front() : counters.narrow.front();
	const float from = m.z0 + depth(walls) + 0.02f;
	bool right = false;
	float tail = 0;
	m.way(m.door - Aisle / 2, from, m.door + Aisle / 2, m.z1);
	if (!deskByDoor(m, desk, top, right, tail))
	{
		m.keeper(m.door >= 0 ? m.x0 + 0.36f : m.x1 - 0.36f, from + 0.36f, 0);
		m.along({desk}, 1, m.z0, m.z1);
		m.customer(m.door, m.z1 - 0.5f, Pi);
	}
	backWall(m, walls);
	return {from, from, {}};
}

/** A counter from wall to wall with a gap for the shopkeeper, shelves behind it. `behind` is how deep the shopkeeper's part would like to be. */
Front counterShop(Maker& m, const Bays& counters, const Bays& walls, const std::vector<Inside>& top, float behind, float least = Apron)
{
	const float all = m.z1 - m.z0, shelf = depth(walls);
	float half = 0;
	for (const std::vector<Inside>* list : {&counters.narrow, &counters.wide}) { for (const Inside id : *list) { half = std::max({half, sizeOf(id).hi.z, -sizeOf(id).lo.z}); } }
	const bool backShelves = all >= shelf + Behind + 2 * half + 0.05f + least;
	if (!backShelves) { return kiosk(m, counters, walls, top); }
	const float needs = shelf + Behind + 2 * half + 0.05f;
	behind = std::clamp(behind, needs, std::max(needs, all - least));
	const float z = m.z0 + behind - half;
	Front f{z + half, z, {}};
	const bool gapRight = m.r.chance(0.5f);
	const float a = gapRight ? m.x0 : m.x0 + 0.64f, b = gapRight ? m.x1 - 0.64f : m.x1;
	m.way(m.x0 + (behind > needs + 0.9f ? shelf : 0.0f), z - half - Behind, m.x1 - (behind > needs + 0.9f ? shelf : 0.0f), z - half);
	m.way(gapRight ? b + 0.02f : m.x0, z - half, gapRight ? m.x1 : a - 0.02f, z + half);

	f.counters = m.row({a, z, 0, b - a}, counters);
	backWall(m, walls);
	if (behind > needs + 0.9f)                                 // the shopkeeper's part is deep: shelves on its sides too
	{
		m.row(m.left(m.z0 + shelf + 0.02f, z - half - (gapRight ? 0.05f : Behind)), walls);
		m.row(m.right(m.z0 + shelf + 0.02f, z - half - (gapRight ? Behind : 0.05f)), walls);
	}
	int served = 0;
	size_t next = 0;
	for (const size_t c : f.counters)
	{
		const Vec3 at = m.local(m.part(c).at);
		if (served < 3 && (served == 0 || m.r.chance(0.5f))) { m.customer(std::clamp(at.x + m.r.range(-0.2f, 0.2f), m.x0 + 0.5f, m.x1 - 0.5f), z + half + 0.45f, Pi), ++served; }
		if (c == f.counters.front() || (f.counters.size() > 3 && c == f.counters.back())) { m.keeper(at.x, z - half - 0.32f, 0); }
		if (sizeOf(static_cast<Inside>(m.part(c).id)).hi.y > 1.1f) { continue; }
		for (const float along : {-0.34f, 0.30f}) { if (next < top.size() && m.onTop(c, top[next], along)) { ++next; } }
	}
	if (f.counters.empty()) { m.keeper(0, z - half - 0.32f, 0); }
	return f;
}

/** The hall before a counter: its shelves leave the shopkeeper a way out beside the counter. `loose` is what one side leaves for other things beside the door. */
void beforeCounter(Maker& m, const Front& f, const Bays& walls, const std::vector<Inside>& islands, float gap, float loose = 0.1f)
{
	const bool leftLoose = m.r.chance(0.5f);
	hall(m, f.from, m.z1 - 0.25f, f.from + 0.92f, f.from + 0.92f, m.z1 - (leftLoose ? loose : 0.1f), m.z1 - (leftLoose ? 0.1f : loose), walls, islands, gap);
}

/** Shelves all round, islands, and the till beside the door. False when the room is too small for that. */
bool walkIn(Maker& m, const Bays& walls, const std::vector<Inside>& islands, float gap, Inside desk, const std::vector<Inside>& onDesk)
{
	const float deep = depth(walls);
	bool right = false;
	float tail = 0;
	if (m.z1 - m.z0 < 3.9f || m.x1 - m.x0 < 2 * deep + 1.5f || !deskByDoor(m, desk, onDesk, right, tail)) { return false; }
	m.way(std::min(m.x0 + deep, m.door), tail - Aisle, std::max(m.x1 - deep, m.door), tail);
	backWall(m, walls);
	const float from = m.z0 + deep + 0.02f;
	hall(m, from, tail, from, from, right ? m.z1 - 0.1f : tail - 0.35f, right ? tail - 0.35f : m.z1 - 0.1f, walls, islands, gap);
	return true;
}

/** Tables with chairs on both sides of the way to the counter. */
void tables(Maker& m, float from, float to)
{
	const float wide = m.x1 - m.x0;
	m.way(m.x0, from, m.x1, from + Aisle), m.way(m.door - Aisle / 2, from, m.door + Aisle / 2, m.z1);
	for (const Inside id : {TableFour, TableTwo})
	{
		const InsideBounds& b = sizeOf(id);
		const float w = b.hi.x - b.lo.x + 0.04f, d = b.hi.z - b.lo.z + 0.06f;
		const int columns = std::max(1, static_cast<int>((wide - w) / (w + Aisle)) + 1);
		for (int k = 0; k < columns; ++k)
		{
			const float t = columns == 1 ? (m.door > 0 ? 0.0f : 1.0f) : static_cast<float>(k) / static_cast<float>(columns - 1);
			const float x = lerp(m.x0 + w / 2, m.x1 - w / 2, t) - (b.lo.x + b.hi.x) / 2;
			for (float z = from + Aisle - b.lo.z + 0.02f; z + b.hi.z < to; z += d)
			{
				if (!m.put(id, x, z, 0)) { continue; }
				// The guests come along the sides that are not at a wall, all the way from the counter.
				const bool wayLeft = x - w / 2 - m.x0 > 0.7f, wayRight = m.x1 - x - w / 2 > 0.7f;
				if (wayLeft) { m.way(x - w / 2 - Aisle + 0.04f, from, x - w / 2, z + b.hi.z); }
				if (wayRight) { m.way(x + w / 2, from, x + w / 2 + Aisle - 0.04f, z + b.hi.z); }
				for (const float side : {-1.0f, 1.0f})
				{
					if (!m.r.chance(0.4f)) { continue; }
					const bool rightChair = wayRight && (!wayLeft || m.r.chance(0.5f));
					m.customer(x + (id == TableTwo ? 0.0f : rightChair ? 0.24f : -0.24f), z + side * 0.47f, side < 0 ? 0.0f : Pi, true);
				}
			}
		}
	}
}

/** The small things most shops have. */
void dress(Maker& m, Few posters, int count)
{
	if (m.high > 2.75f && m.r.chance(0.6f)) { m.decorate({ShrineShelf}, 2.25f, 1); }
	m.decorate({m.r.chance(0.5f) ? CalendarA : CalendarB, Clock, Certificate}, 1.62f, 3);
	m.decorate(posters, 1.45f, count);
	if (m.r.chance(0.5f)) { m.decorate({FanWall}, 2.02f, 1); }
}

/** Things on wires and ropes over the counter. */
void overCounter(Maker& m, const Front& f)
{
	const float wire = std::min(m.high - 0.12f, 2.42f);
	for (const size_t c : f.counters)
	{
		if (!m.r.chance(0.75f)) { continue; }
		const Vec3 at = m.local(m.part(c).at);
		const bool wide = sizeOf(static_cast<Inside>(m.part(c).id)).hi.x > 0.5f;
		m.put(wide ? SachetStringLong : SachetString, at.x, f.z + 0.16f, 0, wire);
	}
}

void bananas(Maker& m, int count, float from)
{
	for (int k = 0; k < 24 && count > 0; ++k)
	{
		const float x = m.r.chance(0.5f) ? m.r.range(m.x0 + 0.2f, m.x0 + 0.6f) : m.r.range(m.x1 - 0.6f, m.x1 - 0.2f);
		count -= m.put(BananaHang, x, m.r.range(from, m.z1 - 0.2f), m.r.range(0, 2 * Pi), m.high);
	}
}

void grocery(Maker& m)
{
	const Bays walls{{ShelfGroceryA, ShelfGroceryB, ShelfGroceryC}, {ShelfGroceryWide, ShelfDrinksWide}};
	const std::vector<Inside> islands{GondolaFood, GondolaDrinks, GondolaHome};
	float from = m.z1 - 2.5f;
	if (m.z1 - m.z0 < 5.4f || !m.r.chance(0.5f) || !walkIn(m, walls, islands, 0.0f, CounterWood, {Till}))
	{
		const Front f = counterShop(m, {{CounterWoodShort}, {CounterGrocery, CounterGrocery, CounterWood}}, walls, {Scales, JarRow, Till, JarRowSmall}, (m.z1 - m.z0) * 0.42f);
		const float room = m.z1 - f.from;
		beforeCounter(m, f, walls, {GondolaFood, GondolaDrinks}, 0.0f, 1.9f);
		overCounter(m, f);
		from = f.from + (room > 2.4f ? 0.9f : 0.0f);
	}
	bananas(m, 1 + m.r.below(2), m.z1 - 1.2f);
	m.along({CoolerDrinks, SackRice, SackDhal, SackRedRice, SackOnion, FreezerChest, SackPotato, RiceBags, CrateOnions, SackGram, EggTrays, NewsStand, SackChilli, CartonStack, EmptyBottles, Broom}, 9, from, m.z1);
	dress(m, {NoticeCredit, PosterTea, PosterFood, NoticeSmoking}, 3);
}

void supermarket(Maker& m)
{
	const Bays walls{{ShelfMarketA, ShelfMarketB}, {ShelfMarketWide, ShelfMarketWideB}};
	const std::vector<Inside> islands{GondolaFood, GondolaHome, GondolaDrinks};
	if (!walkIn(m, walls, islands, 0.0f, CheckoutDesk, {})) { beforeCounter(m, counterShop(m, {{CounterWoodShort}, {CounterGrocery, CounterWood}}, walls, {Till, Scales}, 0), walls, {}, 0); }
	m.along({BasketStack, CoolerDrinks, CoolerWater, FreezerChest, StandFruit, StandVegA, RiceBags}, 5, m.z1 - 3.4f, m.z1);
	dress(m, {PosterFood, PosterCare, NoticeCards}, 3);
}

void pharmacy(Maker& m)
{
	const Bays walls{{ShelfMedicineA, ShelfMedicineB}, {ShelfMedicineWide}}, before{{ShelfMarketB}, {ShelfMarketWideB}};
	const Front f = counterShop(m, {{CounterWoodShort}, {CounterPharmacy}}, walls, {Computer, Till}, (m.z1 - m.z0) * 0.40f);
	beforeCounter(m, f, before, {GondolaHome}, 0.0f);
	m.decorate({CrossSign}, 2.15f, 1);
	m.along({BenchWait, CoolerWater, WaterDispenser, ChairPlastic, PlantPot, Dustbin}, 3, f.from, m.z1);
	dress(m, {NoticeCards, NoticeSmoking, PosterCare}, 3);
}

void textiles(Maker& m)
{
	const Bays walls{{ShelfCloth, ShelfCloth, RailWall}, {ShelfSaree, ShelfRolls, RailWallWide}};
	if (!walkIn(m, walls, {TableCloth, RailClothes, RailDresses}, 0.30f, CounterWood, {Till}))
	{
		beforeCounter(m, counterShop(m, {{CounterWoodShort}, {CounterWood}}, {{ShelfCloth}, {ShelfSaree, ShelfRolls}}, {Till}, 0), {{ShelfCloth}, {ShelfSaree}}, {RailClothes}, 0.3f);
	}
	m.along({MannequinSaree, MannequinDress, MirrorFloor, MannequinShirt, StoolPlastic, RailDresses}, 4, m.z1 - 3.0f, m.z1);
	if (m.high > 3.04f) { m.decorate({ShirtsHigh, ShirtsHighNarrow, ShirtsHigh}, 2.19f, 3); }
	dress(m, {NoticeCards, NoticePrices}, 2);
}

void phones(Maker& m)
{
	const Bays walls{{ShelfPhones, WallPhones}, {WallPhonesWide}};
	const Front f = counterShop(m, {{CounterWoodShort}, {CounterPhones}}, walls, {Computer, Till}, (m.z1 - m.z0) * 0.38f);
	beforeCounter(m, f, walls, {}, 0);
	m.along({StoolRound, StoolRound, PlantPot, BenchWait, Dustbin}, 3, f.from, m.z1);
	dress(m, {NoticeCards, NoticePrices, NoticeCredit}, 3);
}

void hardware(Maker& m)
{
	const Bays walls{{ShelfPaint, ShelfBolts, WallTools, PipeRack}, {ShelfTools}};
	const std::vector<Inside> islands{PaintStack, CementStack, WireRolls, BucketStack, CartonStack};
	const Front f = counterShop(m, {{CounterWoodShort}, {CounterWood}}, walls, {Till, Scales, Computer}, (m.z1 - m.z0) * 0.45f);
	beforeCounter(m, f, walls, islands, 0.12f, 1.5f);
	m.along({WireRolls, BucketStack, PaintStack, CementStack, CartonStack, Broom, Bucket}, 5, f.from, m.z1);
	dress(m, {NoticeCredit, NoticePrices}, 2);
}

void bakery(Maker& m)
{
	const Bays walls{{RackBread}, {ShelfBakery}};
	const Front f = counterShop(m, {{CounterWoodShort, CaseShortEats}, {CaseBakery, CaseBakeryB}}, walls, {Till, JarRowSmall}, 0);
	if (m.z1 - f.from > 3.6f) { tables(m, f.from, m.z1 - 0.9f); }
	else { beforeCounter(m, f, {{ShelfDrinks}, {ShelfDrinksWide}}, {}, 0); }
	m.along({CoolerDrinks, CoolerWater, Dustbin, StoolPlastic}, 3, f.from, m.z1);
	dress(m, {PosterFood, PosterTea, NoticePrices, NoticeSmoking}, 3);
}

void eatingHouse(Maker& m)
{
	// The urn has its place on the back wall before the shelves take it all.
	if (m.z1 - m.z0 > 2.75f) { m.put(TeaUrn, m.r.chance(0.5f) || !m.ground.backDoors.empty() ? m.x0 + 0.44f : m.x1 - 0.44f, m.z0 + 0.28f, 0); }
	const Front f = counterShop(m, {{CaseShortEats, CounterWoodShort}, {CaseRice}}, {{ShelfDrinks}, {ShelfDrinksWide}}, {Till, JarRowSmall}, 0, m.z1 - m.z0 > 4.2f ? 2.3f : Apron);
	tables(m, f.from, m.z1 - 0.15f);
	m.along({WashBasin, CoolerDrinks, Dustbin, StoolPlastic, ChairPlasticStack}, 4, f.from, m.z1);
	m.decorate({MenuBoard}, 1.35f, 1);
	dress(m, {NoticeSmoking, PosterFood, PosterTea, NoticeCredit}, 3);
}

constexpr Inside Stands[] = {StandVegA, StandVegB, StandVegC, StandFruit};
constexpr float StandDeep = 1.10f;

/** Stands side by side along a wall. A place that one kind does not fit is offered to the others. */
void stands(Maker& m, const Line& line, int& next)
{
	for (float s = 0; s < line.length;)
	{
		float used = 0.05f;
		for (int k = 0; k < 4; ++k)
		{
			const Inside id = Stands[(next + k) % 4];
			const InsideBounds& b = sizeOf(id);
			const float w = b.hi.x - b.lo.x, off = 0.01f - b.lo.z;
			if (s + w > line.length) { continue; }
			if (line.yaw == 0 ? m.put(id, line.x + s - b.lo.x, line.z + off, 0) : m.put(id, line.x + (line.yaw < 0 ? off : -off), line.z + s + (line.yaw < 0 ? b.hi.x : -b.lo.x), line.yaw))
			{
				used = w + 0.05f, next += k + 1;
				break;
			}
		}
		s += used;
	}
}

/** Things of the greengrocer that stand about. */
void vegetableRest(Maker& m)
{
	m.along({CrateOnions, SackPotato, PumpkinPile, CrateCoconuts, SackOnion, CoconutPile, CratePotatoes, MelonPile, EggTrays, SackChilli, Broom}, 8, m.z0, m.z1);
	bananas(m, 3, m.z0 + 1.0f);
	dress(m, {NoticePrices, NoticeCredit}, 2);
}

/** A greengrocer without room for a counter. */
void smallVegetables(Maker& m, bool narrow)
{
	int next = m.r.below(4);
	if (narrow)                                                // one row of stands, and the way beside it
	{
		const bool onLeft = !m.ground.backDoors.empty() || m.door >= 0;
		const float a = onLeft ? m.x0 + StandDeep : m.x0, b = onLeft ? m.x1 : m.x1 - StandDeep;
		m.way(a, m.z0, b, m.z1 - 1.0f), m.way(onLeft ? m.door - Aisle / 2 : m.x0, m.z1 - 1.0f, onLeft ? m.x1 : m.door + Aisle / 2, m.z1);
		stands(m, onLeft ? m.left(m.z0, m.z1) : m.right(m.z0, m.z1), next);
		m.keeper((a + b) / 2, m.z0 + 0.9f, 0), m.customer((a + b) / 2, m.z1 - 1.0f, onLeft ? Pi / 2 : -Pi / 2);
	}
	else                                                       // the stands at the back
	{
		const float from = m.z0 + StandDeep;
		m.way(m.x0, from, m.x1, from + Aisle), m.way(m.door - Aisle / 2, from, m.door + Aisle / 2, m.z1);
		stands(m, m.back(m.x0, m.x1), next);
		m.keeper(m.door > 0 ? m.x0 + 0.5f : m.x1 - 0.5f, from + 0.42f, 0), m.customer(m.door, from + 0.5f, Pi);
	}
	vegetableRest(m);
}

void vegetables(Maker& m)
{
	// Stands along one side, or both when there is a way between them; the scales on a small counter at the back.
	constexpr float Counter = 0.29f;
	const float deep = StandDeep, tail = m.z0 + 1.35f;
	const bool fitsLeft = m.door - Aisle / 2 - m.x0 >= deep, fitsRight = m.x1 - m.door - Aisle / 2 >= deep, narrow = !fitsLeft && !fitsRight;
	if (narrow || m.z1 - m.z0 < 2.85f) { return smallVegetables(m, narrow); }
	const bool two = fitsLeft && fitsRight, leftOne = fitsLeft;
	const float in0 = two || leftOne ? m.x0 + deep : m.x0, in1 = two || !leftOne ? m.x1 - deep : m.x1;
	m.way(std::min(in0, m.door - Aisle / 2), tail, std::max(in1, m.door + Aisle / 2), tail + Aisle), m.way(m.door - Aisle / 2, tail, m.door + Aisle / 2, m.z1);
	const float x = std::clamp((in0 + in1) / 2, m.x0 + 0.48f, m.x1 - 0.48f);
	m.way(m.x0, tail - 2 * Counter - Behind, m.x1, tail - 2 * Counter);
	if (m.put(CounterWoodShort, x, tail - Counter, 0)) { m.onTop(m.last(), Scales, -0.15f), m.onTop(m.last() - 1, Till, 0.24f); }
	m.keeper(x, tail - 2 * Counter - 0.32f, 0), m.customer(x, tail + 0.45f, Pi);
	int next = m.r.below(4);
	if (fitsLeft) { stands(m, m.left(tail + 0.02f, m.z1), next); }
	if (fitsRight) { stands(m, m.right(tail + 0.02f, m.z1), next); }
	if (tail + 2.4f < m.z1) { m.customer(m.door, m.r.range(tail + 1.3f, m.z1 - 0.8f), leftOne ? Pi / 2 : -Pi / 2); }
	vegetableRest(m);
}

void salon(Maker& m)
{
	// Mirrors along one side, with the chairs before them. A narrow room has them on the back wall.
	const float wide = m.x1 - m.x0, all = m.z1 - m.z0;
	const Bays stations{{BarberStationNarrow}, {BarberStation}};
	const float clear = 1.50f;
	const bool side = wide >= clear + Aisle && all >= 2.6f, two = side && wide >= 2 * clear + Aisle, leftOne = m.door >= 0;
	std::vector<size_t> made;
	if (side)
	{
		// The way from the door goes round the first chair when the shop is narrow.
		const float in0 = two || leftOne ? m.x0 + clear : std::max(m.x0, m.x1 - clear - 1.2f), in1 = two || !leftOne ? m.x1 - clear : std::min(m.x1, m.x0 + clear + 1.2f);
		const float end = m.z1 - (all > 4.0f ? 1.3f : Apron);
		m.way(in0, m.z0 + 0.7f, in1, m.z1 - 1.0f), m.way(std::min(in0, m.door - Aisle / 2), m.z1 - 1.0f, std::max(in1, m.door + Aisle / 2), m.z1);
		if (two || leftOne) { made = m.row(m.left(m.z0 + 0.05f, end), stations, 4); }
		if (two || !leftOne) { for (const size_t s : m.row(m.right(m.z0 + 0.05f, end), stations, 4)) { made.push_back(s); } }
	}
	else { made = backWall(m, stations); }
	bool first = true;
	for (const size_t s : made)
	{
		const Part p = m.part(s);
		const float yaw = p.yaw - m.yaw();
		Vec3 seat, stand;
		bool stands = false;
		for (const float far : {1.05f, 0.95f, 0.86f})
		{
			if (stands) { break; }
			seat = m.local(place(p, {0, 0, far})), stand = m.local(place(p, {0.62f, 0, far}));
			if (stand.x < m.x0 + 0.2f || stand.x > m.x1 - 0.2f || stand.z < m.z0 + 0.2f) { stand = m.local(place(p, {-0.62f, 0, far})); }     // on the side away from the wall
			stands = m.put(BarberChair, seat.x, seat.z, yaw);
		}
		if (!stands) { continue; }
		if (first || m.r.chance(0.5f)) { m.customer(seat.x, seat.z, yaw + Pi, true); }
		if (first) { m.keeper(stand.x, stand.z, yaw + Pi); }
		first = false;
	}
	if (first) { m.keeper(m.door, m.z1 - 1.2f, 0); }
	if (first || all > 3.4f) { m.customer(m.door, m.z1 - 0.55f, Pi); }
	if (side && all > 4.2f) { m.put(CounterWoodShort, leftOne ? m.x1 - 0.47f : m.x0 + 0.47f, m.z0 + 0.95f, 0) && m.onTop(m.last(), Till, 0); }
	m.along({BenchWait, WashBasin, StoolPlastic, ChairPlastic, Dustbin, PlantPot, Broom, FanStand}, 5, m.z0, m.z1);
	m.decorate({SalonPrices}, 1.40f, 1), m.decorate({TowelRail}, 1.05f, 1);
	if (wide > 3.2f) { m.row(leftOne ? m.right(m.z0 + 1.5f, m.z1 - 0.6f) : m.left(m.z0 + 1.5f, m.z1 - 0.6f), {{ShelfSalon}, {}}, 1); }
	dress(m, {PosterCare, NoticeSmoking}, 2);
}

void booksShop(Maker& m)
{
	const Bays walls{{ShelfBooksA, ShelfBooksB, ShelfStationery}, {ShelfBooksWide, ShelfStationeryWide}}, before{{ShelfBooksA, ShelfBooksB, BagsWall}, {ShelfBooksWide, ShelfStationeryWide}};
	const Front f = counterShop(m, {{CounterWoodShort}, {CounterStationery}}, walls, {Till, Computer}, (m.z1 - m.z0) * 0.36f);
	beforeCounter(m, f, before, {}, 0, 1.6f);
	m.along({RackMagazines, Photocopier, NewsStand, CartonStack}, 3, f.from, m.z1);
	dress(m, {NoticePrices, NoticeCards}, 2);
}

void electronics(Maker& m)
{
	const Bays walls{{ShelfElectronics}, {WallTv, WallTvB, ShelfElectronicsWide}};
	const bool walk = walkIn(m, walls, {CartonStackBig, Washer, SpeakerStack, FridgeTall}, 0.22f, CounterWood, {Computer, Till});
	if (!walk) { beforeCounter(m, counterShop(m, {{CounterWoodShort}, {CounterWood}}, walls, {Computer, Till}, 0), walls, {CartonStackBig}, 0.2f); }
	m.along({FridgeTall, Fridge, Washer, SpeakerStack, FanStand, CartonStackBig}, 5, m.z1 - 3.4f, m.z1);
	dress(m, {NoticeCards, NoticePrices}, 2);
}

void tyreShop(Maker& m)
{
	const Front f = kiosk(m, {{CounterWoodShort}, {}}, {{RackTyresSmall, ShelfOil}, {RackTyres}}, {Till});
	const float wide = m.x1 - m.x0;
	m.way(m.x0, f.from, m.x1, f.from + Aisle), m.way(m.door - Aisle / 2, f.from, m.door + Aisle / 2, m.z1);
	const bool rackLeft = m.door >= 0;
	const float from = f.from + 0.92f, to = m.z1 - 0.1f;
	m.row(rackLeft ? m.left(from, to) : m.right(from, to), {{RackTyresSmall}, {RackTyres}});
	if (wide > 3.6f)
	{
		const float x = rackLeft ? m.x1 - 0.52f : m.x0 + 0.52f;
		m.put(TyreChanger, x, m.z1 - 0.75f, rackLeft ? Pi / 2 : -Pi / 2);
	}
	m.along({TyreStack, Compressor, WaterTub, TyreStackSmall, StoolPlastic, TyreStack}, 6, from, m.z1);
	m.row(rackLeft ? m.right(from, to) : m.left(from, to), {{WallRims, ShelfOil}, {}});
	dress(m, {PosterTyre, NoticeCredit, NoticePrices}, 3);
}

void office(Maker& m)
{
	const Bays files{{ShelfFiles, CabinetFiles}, {ShelfFilesWide}};
	const float wide = m.x1 - m.x0, all = m.z1 - m.z0;
	const bool shelves = all > 3.3f;
	const float back = m.z0 + (shelves ? 0.72f : 0.0f);
	// Desks look at the street. Each has its worker at the back and a chair for a visitor before it.
	const int columns = wide >= 2 * 1.44f + Aisle + 0.1f ? 2 : 1;
	const float corridor = columns == 2 ? std::clamp(m.door, m.x0 + 1.50f + Aisle / 2, m.x1 - 1.50f - Aisle / 2) : m.door;
	m.way(std::min(corridor, m.door) - Aisle / 2, m.z1 - 1.0f, std::max(corridor, m.door) + Aisle / 2, m.z1);
	if (shelves) { backWall(m, files); }
	const bool narrow = columns == 1 && std::max(m.door - m.x0, m.x1 - m.door) - Aisle / 2 < 1.46f;
	bool any = false;
	if (narrow)                                                // narrow: one desk across the way in
	{
		// The worker's chair may not stand in the back door, so the desk moves aside when it must.
		for (const Inside desk : {DeskOffice, CounterWoodShort})
		{
			const InsideBounds& b = sizeOf(desk);
			const float half = b.hi.x + 0.02f, z = back + 0.60f - b.lo.z;
			for (const float x : {std::clamp(m.door, m.x0 + half, m.x1 - half), m.x0 + half, m.x1 - half})
			{
				if (any || !m.free({x - 0.31f, 0, z + b.lo.z - 0.58f, x + 0.31f, 1.1f, z + b.lo.z}) || !m.put(desk, x, z, 0)) { continue; }
				any = true;
				if (desk != DeskOffice) { m.onTop(m.last(), Computer, 0); }
				m.put(ChairOffice, x, z + b.lo.z - 0.25f, 0), m.keeper(x, z + b.lo.z - 0.22f, 0, true);
				m.way(m.x0, z + b.hi.z, m.x1, z + b.hi.z + Aisle), m.way(corridor - Aisle / 2, z + b.hi.z, corridor + Aisle / 2, m.z1);
			}
		}
	}
	else { m.way(corridor - Aisle / 2, back + 0.1f, corridor + Aisle / 2, m.z1); }
	for (float z = back + 1.10f; !narrow && z + 0.95f < m.z1; z += 2.25f)
	{
		for (int k = 0; k < columns; ++k)
		{
			const bool onLeft = columns == 2 ? k == 0 : m.door >= 0;
			Inside desk = DeskOffice;
			float x = onLeft ? m.x0 + 0.72f : m.x1 - 0.72f;
			if (!m.put(desk, x, z, 0))
			{
				desk = CounterWoodShort, x = onLeft ? m.x0 + 0.47f : m.x1 - 0.47f;        // a narrow room has room for a small one
				if (!m.put(desk, x, z, 0)) { continue; }
				m.onTop(m.last(), Computer, 0);
			}
			if (m.put(ChairOffice, x, z - 0.74f, m.r.range(-0.15f, 0.15f))) { m.keeper(x, z - 0.70f, 0, true); }
			else { m.keeper(x, z - 0.60f, 0); }
			if (m.put(ChairPlastic, x - 0.1f, z + 0.72f, Pi) && m.r.chance(0.5f)) { m.customer(x - 0.1f, z + 0.70f, Pi, true); }
			any = true;
		}
	}
	if (!any) { m.keeper(corridor, back + 0.5f, 0); }
	m.customer(m.door, m.z1 - 0.65f, Pi);
	m.along({BenchWait, WaterDispenser, PlantPot, Photocopier, Dustbin}, 5, back, m.z1);
	if (shelves) { m.row(m.left(back, m.z1 - 1.0f), files, 2), m.row(m.right(back, m.z1 - 1.0f), files, 2); }
	dress(m, {NoticeSmoking}, 1);
}

void shoes(Maker& m)
{
	const Bays walls{{ShelfShoesA, ShelfShoesB, ShelfShoeBoxes}, {ShelfShoesWide}};
	if (!walkIn(m, walls, {BenchTry, RackSlippers}, 0.55f, CounterWood, {Till})) { beforeCounter(m, counterShop(m, {{CounterWoodShort}, {CounterWood}}, walls, {Till}, 0), walls, {BenchTry}, 0.5f); }
	m.along({MirrorFloor, RackSlippers, BenchTry, StoolPlastic}, 3, m.z1 - 3.0f, m.z1);
	dress(m, {NoticeCards, NoticePrices}, 2);
}

void jeweller(Maker& m)
{
	const Bays walls{{WallJewel}, {WallJewelWide}};
	m.colour = {0.95f, 0.80f, 0.62f};
	const Front f = counterShop(m, {{}, {CounterJewel}}, walls, {Scales, Till}, (m.z1 - m.z0) * 0.36f);
	beforeCounter(m, f, walls, {}, 0);
	m.along({SafeBox}, 1, m.z0, f.from - 0.5f), m.along({StoolRound, StoolRound, PlantPot, BenchWait}, 4, f.from, m.z1);
	dress(m, {NoticeCards}, 1);
}
}

void plan(Maker& m, ShopKind kind)
{
	m.light();
	switch (kind)
	{
	case ShopKind::Grocery: return grocery(m);
	case ShopKind::Supermarket: return supermarket(m);
	case ShopKind::Pharmacy: return pharmacy(m);
	case ShopKind::Textiles: return textiles(m);
	case ShopKind::PhoneShop: return phones(m);
	case ShopKind::Hardware: return hardware(m);
	case ShopKind::Bakery: return bakery(m);
	case ShopKind::EatingHouse: return eatingHouse(m);
	case ShopKind::Salon: return salon(m);
	case ShopKind::Vegetables: return vegetables(m);
	case ShopKind::BooksShop: return booksShop(m);
	case ShopKind::Electronics: return electronics(m);
	case ShopKind::TyreShop: return tyreShop(m);
	case ShopKind::Office: return office(m);
	case ShopKind::Shoes: return shoes(m);
	case ShopKind::Jeweller: return jeweller(m);
	}
}
}
