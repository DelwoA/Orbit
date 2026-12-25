#include "../../Source/OrbitUi/Private/UiRules.h"
#include "check.h"

using namespace orbit;
using namespace orbit::ui;

TEST(a_place_under_the_pointer_stays_there_while_one_zooms)
{
	for (const float turn : {0.0f, 1.1f, -2.6f})
	{
		View v{{-2321, -540}, 0.4f, turn, {960, 540}};
		const Vec2 at{310, 820}, before = v.toMap(at);
		v.zoom(3.7f, at, 0.1f, 8);
		CHECK_NEAR(v.toMap(at).x, before.x, 0.02);
		CHECK_NEAR(v.toMap(at).y, before.y, 0.02);
		CHECK_NEAR(v.scale, 1.48, 1e-3);
		v.zoom(100, at, 0.1f, 8);
		CHECK_NEAR(v.scale, 8, 1e-6);
		CHECK_NEAR(v.toMap(at).x, before.x, 0.02);
	}
}

TEST(the_small_map_has_the_way_ahead_at_the_top)
{
	// Unreal's yaw 0 looks east, and 90 south. The map is turned by -90 degrees minus the yaw.
	View v{{0, 0}, 1, -Pi / 2 - 0, {100, 100}};
	CHECK_NEAR(v.toScreen({50, 0}).y, 50, 1e-3);                // east is ahead
	v.turn = -Pi / 2 - Pi / 2;
	CHECK_NEAR(v.toScreen({0, 50}).y, 50, 1e-3);                // south is ahead
	CHECK_NEAR(v.toScreen({-50, 0}).x, 150, 1e-3);              // and west is on the right hand
}

TEST(there_and_back_between_screen_and_map)
{
	const View v{{12, -7}, 2.5f, 0.7f, {400, 300}};
	const Vec2 p = v.toMap(v.toScreen({-133, 88}));
	CHECK_NEAR(p.x, -133, 1e-3);
	CHECK_NEAR(p.y, 88, 1e-3);
}

TEST(a_name_that_starts_with_the_letters_comes_before_one_that_only_has_them)
{
	CHECK(fits(u"kesbewa junction", u"kes") == 0);
	CHECK(fits(u"near kesbewa", u"kes") == 1);
	CHECK(fits(u"new sampath bank kesbewa", u"bank samp") == 2);
	CHECK(fits(u"makeshift", u"kes") == 3);
	CHECK(fits(u"people's bank", u"kes") == -1);
	CHECK(fits(u"people's bank", u"bank zz") == -1);
	CHECK(fits(u"anything", u"  ") == 0);
	CHECK(fits(u"moratuwa-piliyandala road", u"pil") == 1);
	CHECK(fits(u"රෑ කඩේ", u"කඩේ") == 1);
	CHECK(fits(u"", u"a") == -1);
}

TEST(the_map_does_not_leave_the_screen)
{
	const Box whole{{-100, -50}, {100, 50}};
	const Vec2 inside = kept({10, 5}, {20, 20}, whole), corner = kept({99, -80}, {20, 20}, whole), small = kept({70, 30}, {150, 20}, whole);
	CHECK(inside.x == 10 && inside.y == 5);
	CHECK(corner.x == 80 && corner.y == -30);
	CHECK(small.x == 0 && small.y == 30);                       // narrower than the screen: in the middle
}

TEST(names_on_the_map_do_not_cover_each_other)
{
	Taken t;
	CHECK(t.take({{0, 0}, {100, 20}}));
	CHECK(!t.take({{90, 10}, {150, 30}}));
	CHECK(t.take({{100, 0}, {150, 20}}));                       // touching is fine
}

TEST(a_mark_outside_the_small_map_sits_on_its_edge_in_the_right_direction)
{
	const Box frame{{0, 0}, {300, 200}};
	bool inside = false;
	Vec2 p = onEdge({150, 2000}, frame, {150, 130}, inside);
	CHECK(!inside);
	CHECK_NEAR(p.x, 150, 1e-3);
	CHECK_NEAR(p.y, 200, 1e-3);
	p = onEdge({-450, 130}, frame, {150, 130}, inside);
	CHECK_NEAR(p.x, 0, 1e-3);
	p = onEdge({40, 40}, frame, {150, 130}, inside);
	CHECK(inside && p.x == 40);
}

TEST(a_way_that_crosses_itself_is_followed_in_order)
{
	// A loop that comes back over its start after 400 m.
	const std::vector<Vec3> line{{0, 0, 0}, {100, 0, 0}, {100, 0, 100}, {0, 0, 100}, {0, 0, -100}};
	Progress p = follow(line, {}, {2, 1});
	CHECK(p.at == 0);
	p = follow(line, p, {60, 3});
	CHECK_NEAR(p.along, 60, 0.1);
	CHECK_NEAR(p.off, 3, 0.1);
	p = follow(line, p, {99, 60});
	p = follow(line, p, {40, 100});
	p = follow(line, p, {0, 60});
	CHECK(p.at == 3);
	p = follow(line, p, {1, 0});
	CHECK(p.at == 3);
	CHECK_NEAR(p.along, 400, 0.5);
}

TEST(somebody_who_leaves_the_way_is_seen_to_be_off_it)
{
	const std::vector<Vec3> line{{0, 0, 0}, {100, 0, 0}, {300, 0, 0}};
	CHECK(follow(line, {}, {50, 80}).off > 79);
	CHECK(follow({}, {}, {50, 80}).off > 1e6f);                 // no way at all
}

TEST(distances_are_said_in_round_numbers)
{
	CHECK(said(3).number == 10);
	CHECK(said(62).number == 60);
	CHECK(said(340).number == 350);
	CHECK(!said(960).kilometres);
	CHECK(said(980).kilometres);
	CHECK_NEAR(said(1240).number, 1.2, 1e-4);
	CHECK(said(999).number == 1);
}

TEST(a_held_arrow_repeats_but_a_short_press_counts_once)
{
	Held h;
	int n = 0;
	for (int i = 0; i < 20; ++i) { n += h.step(true, 1 / 60.0f); }      // a third of a second
	CHECK(n == 1);
	for (int i = 0; i < 60; ++i) { n += h.step(true, 1 / 60.0f); }
	CHECK(n > 5 && n < 14);
	CHECK(h.step(false, 1 / 60.0f) == 0);
	CHECK(h.step(true, 1 / 60.0f) == 1);
}

TEST(what_fades_never_leaves_nought_to_one)
{
	Shown s;
	s.step(true, 5);
	CHECK(s.alpha() == 1);
	s.step(false, 0.3f);
	CHECK(s.alpha() > 0.2f && s.alpha() < 0.8f);
	s.step(false, 50);
	CHECK(s.alpha() == 0);
}

TEST(each_mac_starts_with_a_preset_that_it_can_show)
{
	CHECK(presetFor("Apple M2", 8) == 0);                       // Medium alone takes more memory than this
	CHECK(presetFor("Apple M2", 16) == 1);
	CHECK(presetFor("Apple M3 Pro", 18) == 1);                  // High has 25 pictures a second there
	CHECK(presetFor("Apple M4 Max", 36) == 2);
	CHECK(presetFor("Apple M2 Ultra", 64) == 2);
	CHECK(presetFor("Intel(R) Core(TM) i7-9750H CPU @ 2.60GHz", 32) == 0);
	CHECK(presetFor("", 16) == 0);
	CHECK(presetFor("Apple M2 Pro", 0) == 0);
}

// The numbers come from to_lonlat in pipeline/config.py. A millionth of a degree is 11 cm.
TEST(ui_a_table_that_does_not_fit_the_map_is_found_out)
{
	const auto fits = [](std::vector<int32_t> starts, size_t lists, size_t size) { return orbit::ui::followed(starts, lists, 6, size); };
	CHECK(fits({0, 2, 2, 5}, 3, 30));
	CHECK(!fits({0, 2, 2, 5}, 3, 29));                        // the last list ends behind what there is
	CHECK(!fits({0, 2, 2, 5}, 4, 30) && !fits({0, 2, 2, 5}, 2, 30) && !fits({}, 0, 30));      // made for another number of squares, or not there
	CHECK(!fits({0, 9, 2, 5}, 3, 30) && !fits({-1, 2, 2, 5}, 3, 30));
}

TEST(ui_a_place_on_the_map_is_the_same_place_on_the_earth)
{
	const struct { Vec2 at; double north, east; } Real[] = {{{0, 0}, 6.7965, 79.944}, {{-2321.1309f, -544.806f}, 6.8014259, 79.9230021}, {{5000, 3000}, 6.7693706, 79.9892290}, {{-5100, -2900}, 6.8227208, 79.8978614}, {{1200, -2500}, 6.8191059, 79.9548561}};
	for (const auto& R : Real)
	{
		const Degrees d = onEarth(R.at);
		CHECK_NEAR(d.north, R.north, 1e-6);
		CHECK_NEAR(d.east, R.east, 1e-6);
	}
	CHECK(earthPage({-2321.1309f, -544.806f}, true) == "https://www.google.com/maps/@?api=1&map_action=pano&viewpoint=6.801426%2C79.923002");
	CHECK(earthPage({-2321.1309f, -544.806f}, false) == "https://www.google.com/maps/search/?api=1&query=6.801426%2C79.923002");
}
