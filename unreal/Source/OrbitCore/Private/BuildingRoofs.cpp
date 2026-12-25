#include "BuildingMaker.h"

namespace orbit::building
{
namespace
{
/** The models of one kind of roof. The numbers are those of pipeline/unreal/kit.py; a test compares them with the models. */
struct Family
{
	Kit first;                                                // the model for the smallest size
	int stride;                                               // how many models one size has: with a hip 4, without 3
	std::span<const float> halves;                            // half the depth of the walls that each size was made for
	float pitch;
};
constexpr float TileHalves[] = {2.0f, 2.5f, 3.1f, 3.85f, 4.8f, 6.0f, 7.4f}, OldHalves[] = {2.0f, 2.6f, 3.4f, 4.4f}, SheetHalves[] = {2.0f, 3.0f, 4.5f, 6.7f},
	MetalHalves[] = {2.0f, 3.0f, 4.5f, 6.7f, 10.0f}, IronHalves[] = {1.3f, 2.0f, 3.1f};
constexpr float Degree = Pi / 180, Long = 4.3f, Short = 1.075f;
const Family Tile{Kit::TileHip0, 4, TileHalves, 25 * Degree}, Old{Kit::OldHip0, 4, OldHalves, 28 * Degree}, Cement{Kit::CementLong0, 3, SheetHalves, 13 * Degree},
	Metal{Kit::MetalLong0, 3, MetalHalves, 9 * Degree}, Iron{Kit::IronLong0, 3, IronHalves, 12 * Degree};

const Family& familyOf(const Maker& m)
{
	switch (m.b.roof)
	{
	case BuildingRoof::Asbestos: return Cement;
	case BuildingRoof::Metal: return m.b.kind == BuildingKind::Shed ? Iron : Metal;
	case BuildingRoof::ClayHip: case BuildingRoof::ClayGable: return m.s.oldTiles ? Old : Tile;
	default: return Metal;                                    // a light roof on posts over a flat one
	}
}
Kit prismOf(Kit wall) { return wall == Kit::Wall || wall == Kit::Panel ? Kit::Gable : wall == Kit::WallBlock ? Kit::GableBlock : Kit::GableCement; }
}

float Maker::ridge(const Frame& f, float halfLong, float halfDeep, End left, End right, float leftMore, float rightMore, bool gable)
{
	const Family& family = familyOf(*this);
	size_t size = 0;
	for (size_t i = 1; i < family.halves.size(); ++i)
	{
		if (std::abs(std::log(halfDeep / family.halves[i])) < std::abs(std::log(halfDeep / family.halves[size]))) { size = i; }
	}
	const float k = halfDeep / family.halves[size];
	const Kit first = next(family.first, static_cast<int>(size) * family.stride);
	const bool hips = family.stride == 4;
	const Kit hip = first, long_ = next(first, hips), short_ = next(first, hips + 1), verge = next(first, hips + 2);
	if (!hips || (far && count > 2) || 2 * halfLong + leftMore + rightMore < halfDeep * static_cast<float>((left == End::Hip) + (right == End::Hip)) - 0.01f)
	{
		left = left == End::Hip ? End::Verge : left;
		right = right == End::Hip ? End::Verge : right;
	}
	float a = -halfLong - leftMore + (left == End::Hip ? halfDeep : 0), z = halfLong + rightMore - (right == End::Hip ? halfDeep : 0);
	float stretch = k;
	if (left == End::Hip && right == End::Hip && z - a < 0.55f)      // nearly square: the two hips meet
	{
		stretch = k * halfLong / halfDeep;
		a = z = (a + z) / 2;
	}
	if (left == End::Hip) { put(hip, f, {a, 0, 0}, {stretch, k, k}, s.tiles, Range::Far, 0, Pi); }
	if (right == End::Hip) { put(hip, f, {z, 0, 0}, {stretch, k, k}, s.tiles, Range::Far); }
	const float wide = z - a;
	if (wide > 0.02f)
	{
		int many = static_cast<int>(wide / Long + 0.12f), few = std::max(0, static_cast<int>(std::lround((wide - static_cast<float>(many) * Long) / Short)));
		if (far) { many = 1, few = 0; }
		if (many + few == 0) { few = 1; }
		const float fit = wide / (static_cast<float>(many) * Long + static_cast<float>(few) * Short);
		float at = a;
		for (int i = 0; i < many + few; ++i)
		{
			const float each = (i < many ? Long : Short) * fit;
			put(i < many ? long_ : short_, f, {at + each / 2, 0, 0}, {fit, k, k}, s.tiles, Range::Far);
			at += each;
		}
	}
	if (!far)
	{
		if (left == End::Verge) { put(verge, f, {a, 0, 0}, {1, k, k}, s.tiles, Range::Far, 0, Pi); }
		if (right == End::Verge) { put(verge, f, {z, 0, 0}, {1, k, k}, s.tiles, Range::Far); }
	}
	const float high = halfDeep * std::tan(family.pitch);
	if (gable && wide > 0.1f && (left != End::Hip || right != End::Hip))
	{
		const float from = std::max(a, -halfLong), to = std::min(z, halfLong);
		put(prismOf(s.side), f, {(from + to) / 2, -0.02f, 0}, {to - from, high * 0.985f, halfDeep}, s.sidePaint, Range::Far, 0.8f);
	}
	if (!far && s.gutters)
	{
		const KitBounds& eaves = sizeOf(long_);
		for (const float side : {0.0f, Pi})
		{
			run(Kit::Gutter, Frame(f.at, f.yaw + side), -halfLong, halfLong, k * eaves.lo.y + 0.03f, k * eaves.hi.z - 0.04f, 6.0f, s.trim, Range::Near);
		}
	}
	if (!far)
	{
		const float half = std::max(0.3f, halfLong - 0.25f * halfDeep * static_cast<float>((left == End::Hip) + (right == End::Hip)));
		for (const float side : {-1.0f, 1.0f})
		{
			const Vec3 mid = f.point(0, high / 2 + 0.1f, side * halfDeep / 2);
			out.solids.push_back({mid, {half, 0.1f, halfDeep / 2 / std::cos(family.pitch) + 0.25f}, f.yaw, side * family.pitch});
		}
	}
	return high;
}

void Maker::pitched(int index)
{
	const Box& x = boxes[static_cast<size_t>(index)];
	if (std::min(x.hx, x.hz) > OldHalves[3] * 1.08f) { s.oldTiles = false; }      // no old roof spans that far
	const Family& family = familyOf(*this);
	bool alongX = x.hx >= x.hz;
	End left = b.roof == BuildingRoof::ClayHip ? End::Hip : End::Verge, right = left;
	float leftMore = 0, rightMore = 0;
	// A wing turns its ridge to the box it touches and runs into its roof.
	int main = -1;
	float touch = 1.0f;
	bool across = false, positive = false;
	for (int j = 0; j < index; ++j)
	{
		const Box& o = boxes[static_cast<size_t>(j)];
		const float px = x.hx + o.hx - std::abs(x.x - o.x), pz = x.hz + o.hz - std::abs(x.z - o.z);
		if (px < -0.6f || pz < -0.6f) { continue; }
		const bool byX = px < pz;
		const float shared = byX ? std::min(pz, 2 * std::min(x.hz, o.hz)) : std::min(px, 2 * std::min(x.hx, o.hx));
		if (shared > touch) { touch = shared, main = j, across = byX, positive = byX ? o.x > x.x : o.z > x.z; }
	}
	if (main >= 0)
	{
		const Box& o = boxes[static_cast<size_t>(main)];
		const float away = across ? x.hx : x.hz, side = across ? x.hz : x.hx;
		if (side < away * 1.7f && side < family.halves.back() * 1.1f)
		{
			alongX = across;
			float more = 0;
			if (std::abs(o.top - x.top) < 0.3f)                  // up to where the ridge of the wing meets the slope of the main roof
			{
				const bool slope = ridgeAlongX[static_cast<size_t>(main)] != across || b.roof == BuildingRoof::ClayHip;
				more = slope ? std::min(side, across ? o.hx : o.hz) : 0.2f;
				more += std::max(0.0f, -(across ? x.hx + o.hx - std::abs(x.x - o.x) : x.hz + o.hz - std::abs(x.z - o.z)));
			}
			// On a frame whose x axis is that of the ridge: with the ridge along z the frame is turned by a quarter.
			if (positive) { right = End::Joined, rightMore = more; }
			else { left = End::Joined, leftMore = more; }
		}
	}
	ridgeAlongX[static_cast<size_t>(index)] = alongX;
	const float halfLong = alongX ? x.hx : x.hz, halfDeep = alongX ? x.hz : x.hx;
	const Frame f(home.point(x.x, x.top, x.z), home.yaw + (alongX ? 0 : Pi / 2));
	const float most = family.halves.back() * 1.08f;
	const int bays = std::max(1, static_cast<int>(std::ceil(halfDeep / most)));      // very deep halls have several roofs side by side
	const float half = halfDeep / static_cast<float>(bays);
	if (bays > 1) { left = left == End::Hip ? End::Verge : left, right = right == End::Hip ? End::Verge : right; }
	float high = 0;
	for (int i = 0; i < bays && !full(); ++i)
	{
		const float z = -halfDeep + half * (2 * static_cast<float>(i) + 1);
		high = ridge(Frame(f.point(0, 0, z), f.yaw), halfLong, half, left, right, leftMore, rightMore, true);
	}
	if (far || index || bays > 1) { return; }
	const bool south = f.out.y >= 0;                            // z of the world runs to the south
	if (b.kind == BuildingKind::House && halfDeep > 3.2f && halfLong > 3.6f && roofs.chance(0.07f))
	{
		const float side = south ? 1.0f : -1.0f;
		Part& p = put(Kit::SolarPanels, f, {0, high / 2 + 0.22f, side * halfDeep / 2}, {1, 1, std::min(1.0f, halfDeep / std::cos(family.pitch) / 3.9f)}, s.trim, Range::Middle, 0, south ? 0 : Pi);
		p.pitch = family.pitch - 8 * Degree;
	}
	else if (b.kind == BuildingKind::House && roofs.chance(0.38f)) { put(Kit::Antenna, f, {(halfLong - 0.6f) * (left == End::Hip ? 0.2f : 0.8f), high + 0.1f, 0}, {1, 1, 1}, s.trim, Range::Middle); }
	if (b.kind == BuildingKind::Warehouse)
	{
		for (float u = -halfLong + 4; u < halfLong - 3; u += 8) { put(Kit::RoofVent, f, {u, high + 0.12f, 0}, {1.3f, 1.3f, 1.3f}, s.trim, Range::Middle); }
	}
}

void Maker::flat(int index, bool unfinished)
{
	const Box& x = boxes[static_cast<size_t>(index)];
	const Frame f(home.point(x.x, x.top, x.z), home.yaw);
	const bool house = b.kind == BuildingKind::House, tall = b.kind == BuildingKind::Shop || b.kind == BuildingKind::Office || b.kind == BuildingKind::Supermarket;
	const float edge = house ? (roofs.chance(0.6f) ? 0.45f : 0.1f) : unfinished ? 0.25f : 0.08f;
	const Color deck = mix(paint(0.62f, 0.60f, 0.55f), paint(0.42f, 0.41f, 0.38f), s.wear);
	box(Kit::RoofDeck, f, {-x.hx - edge, 0, -x.hz - edge}, {x.hx + edge, 0.15f, x.hz + edge}, deck, Range::Far, 0);
	solid(f, {-x.hx - edge, 0, -x.hz - edge}, {x.hx + edge, 0.15f, x.hz + edge});
	if (far) { return; }
	if (unfinished)
	{
		const int nx = std::clamp(static_cast<int>(std::lround(x.hx * 2 / 3.6f)), 1, 5), nz = std::clamp(static_cast<int>(std::lround(x.hz * 2 / 3.6f)), 1, 5);
		for (int i = 0; i <= nx; ++i)
		{
			for (int j = 0; j <= nz; ++j)
			{
				if ((i > 0 && i < nx && j > 0 && j < nz) || roofs.chance(0.12f)) { continue; }
				put(Kit::PillarStub, f, {lerp(-x.hx + 0.14f, x.hx - 0.14f, static_cast<float>(i) / static_cast<float>(nx)), 0.15f, lerp(-x.hz + 0.14f, x.hz - 0.14f, static_cast<float>(j) / static_cast<float>(nz))},
					{1, roofs.range(0.55f, 1.35f), 1}, paint(0.56f, 0.54f, 0.50f), Range::Middle, 0, static_cast<float>(roofs.below(4)) * Pi / 2);
			}
		}
	}
	const float high = unfinished ? 0.0f : house ? (roofs.chance(0.45f) ? 0.85f : roofs.chance(0.5f) ? 0.3f : 0.0f) : roofs.range(0.5f, 1.05f);
	const float show = tall && !unfinished ? high + (roofs.chance(0.4f) ? roofs.range(0.3f, 0.8f) : 0.0f) : high;      // the street side is often higher
	for (int side = 0; side < 4 && high > 0; ++side)
	{
		const Face w = face(index, side);
		const float up = isRoad(w) ? show : high;
		for (const Range1& r : freeOf(w, x.top + 0.1f))
		{
			const float y0 = x.top + 0.15f, out_ = house ? edge : 0;
			const float u0 = r.from - (r.from < 0.01f ? out_ : 0), u1 = r.to + (r.to > w.wide - 0.01f ? out_ : 0);
			box(isRoad(w) ? s.wall : s.side, w, {u0, y0, out_ - 0.13f}, {u1, y0 + up, out_}, isRoad(w) ? s.paint : s.sidePaint, Range::Far, 0);
			put(Kit::Coping, w, {(u0 + u1) / 2, y0 + up, out_ - 0.065f}, {u1 - u0, 1, 0.75f}, s.trim, Range::Middle);
			solid(w, {u0, y0, out_ - 0.13f}, {u1, y0 + up, out_});
		}
	}
	if (tall && !unfinished && index == 0 && roofs.chance(0.35f))
	{
		const Face w = face(0, b.front);
		put(Kit::Cornice, w, {w.wide / 2, x.top + 0.02f, 0}, {w.wide, 1, 1}, s.trim, Range::Middle);
	}
	if (index == 0) { roofThings(index, x.top + 0.15f); }
}

/** What stands on a flat roof: the head of the stairs, the water tank, panels, a dish, a light roof on posts, a hoarding. */
void Maker::roofThings(int index, float y)
{
	const Box& x = boxes[static_cast<size_t>(index)];
	const Face front = face(index, b.front);
	const Frame f(home.point(x.x, y, x.z), front.yaw);           // z looks at the street
	const float hx = front.wide / 2, hz = front.deep / 2;
	if (hx < 1.6f || hz < 1.6f) { return; }
	const bool trade = b.kind != BuildingKind::House;
	const float corner = roofs.chance(0.5f) ? 1.0f : -1.0f;
	if (b.floors >= 4) { put(Kit::LightningRod, f, {-corner * (hx - 1.2f), 0, -(hz - 1.0f)}, {1, 1, 1}, s.trim, Range::Middle); }
	const Color tanks[] = {paint(0.09f, 0.09f, 0.10f), paint(0.09f, 0.09f, 0.10f), paint(0.10f, 0.24f, 0.50f), paint(0.16f, 0.34f, 0.26f), paint(0.80f, 0.80f, 0.77f)};

	if (b.floors > 1 && hx > 2 && hz > 2.5f && hz < 9 && b.roof == BuildingRoof::Unfinished && roofs.chance(trade ? 0.22f : 0.1f))
	{
		const int n = std::max(1, static_cast<int>(std::lround(hx * 2 / 3)));
		for (int i = 0; i < n; ++i) { put(Kit::RoofFrame, f, {-hx + hx * 2 * (static_cast<float>(i) + 0.5f) / static_cast<float>(n), 0, 0}, {hx * 2 / static_cast<float>(n) / 3, 1, (hz - 0.1f) / 3}, paint(0.45f, 0.30f, 0.26f), Range::Middle); }
		ridge(Frame(f.point(0, 2.3f, 0), f.yaw), hx, hz, End::Verge, End::Verge, 0, 0, false);
		return;
	}
	bool head = false;
	if (b.floors > 1 && hx > 3 && hz > 3.4f && roofs.chance(0.5f))
	{
		head = true;
		const float w = 1.35f, d = 1.7f, u = corner * (hx - w - 0.35f), z = -hz + d + 0.35f, high = 2.45f;
		box(s.side, f, {u - w, 0, z - d}, {u + w, high, z + d}, s.sidePaint, Range::Far, 0);
		box(Kit::RoofDeck, f, {u - w - 0.2f, high, z - d - 0.2f}, {u + w + 0.2f, high + 0.12f, z + d + 0.2f}, s.trim, Range::Far, 0);
		put(Kit::DoorSteel, f, {u, 0, z + d}, {0.9f, 0.95f, 1}, s.door, Range::Middle);
		solid(f, {u - w, 0, z - d}, {u + w, high + 0.12f, z + d});
		if (roofs.chance(0.6f)) { put(Kit::TankLarge, f, {u, high + 0.12f, z}, {1, 1, 1}, roofs.pick(tanks), Range::Middle, 0, roofs.unit() * 6); return; }
	}
	if (roofs.chance(trade ? 0.75f : 0.6f))
	{
		const float u = (head ? -corner : corner) * (hx - 1.1f) * roofs.range(0.6f, 1.0f), z = -(hz - 1.1f) * roofs.range(0.3f, 1.0f);
		const bool steel = roofs.chance(0.35f);
		const float up = steel ? 2.63f : 1.42f;
		put(steel ? Kit::StandSteel : Kit::StandConcrete, f, {u, 0, z}, {1, 1, 1}, steel ? paint(0.42f, 0.43f, 0.43f) : paint(0.60f, 0.58f, 0.54f), Range::Middle);
		put(roofs.chance(0.8f) ? Kit::TankLarge : Kit::TankSmall, f, {u, up, z}, {1, 1, 1}, roofs.pick(tanks), Range::Middle, 0, roofs.unit() * 6);
		solid(f, {u - 0.65f, 0, z - 0.65f}, {u + 0.65f, up + 1.2f, z + 0.65f});
	}
	if (hx > 3.6f && hz > 4 && b.roof == BuildingRoof::Flat && roofs.chance(0.16f))
	{
		const float sun = std::cos(f.yaw) >= 0 ? 0.0f : Pi;      // tilted to the south
		put(Kit::SolarPanels, f, {-corner * (hx - 2.2f), 0, hz - 2.5f}, {1, 1, 1}, s.trim, Range::Middle, 0, sun);
	}
	if (roofs.chance(0.4f))                                    // all dishes look at the same satellite, high in the west
	{
		put(Kit::Dish, f, {corner * (hx - 0.5f) * roofs.range(0.2f, 0.9f), 0, -hz * roofs.range(-0.6f, 0.8f)}, {1, 1, 1}, s.trim, Range::Near, 0, Pi / 2 - f.yaw);
	}
	if (b.kind == BuildingKind::Shop && b.rank >= 4 && hx > 2.4f && roofs.chance(0.12f))
	{
		const float w = std::min(hx * 2 - 0.4f, 6.5f);
		put(Kit::SignRoof, f, {0, 0, hz - 0.35f}, {w / 4, 1.15f, 1}, paint(0.4f, 0.4f, 0.4f), Range::Far, 0);
		info.boards.push_back({f.point(0, 0.7f * 1.15f, hz - 0.28f), f.yaw, w, 1.6f * 1.15f, -1, BuildingInfo::Board::Kind::Roof, false});
	}
}

void Maker::roofOver(int index)
{
	if (b.roof >= BuildingRoof::Flat) { flat(index, b.roof == BuildingRoof::Unfinished); }
	else { pitched(index); }
}
}
