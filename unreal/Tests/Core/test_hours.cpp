#include "OrbitCore/Hours.h"
#include "check.h"

using namespace orbit;

TEST(hours_a_shop_opens_and_closes_on_the_minute)
{
	const ShopHours h{8.5f, 19};
	CHECK(!isOpen(h, 2, 8.4f) && isOpen(h, 2, 8.5f) && isOpen(h, 2, 18.9f) && !isOpen(h, 2, 19));
	CHECK(!isOpen({0, 0}, 2, 0) && !isOpen({0, 0}, 2, 12));       // an empty shop
}

TEST(hours_of_holidays)
{
	CHECK(isSunday(4) && !isSunday(3) && !isSunday(5) && isSunday(361));       // 4 January and 27 December 2026
	CHECK(!isOpen({8, 20, true}, 361, 12) && isOpen({8, 20, false}, 361, 12) && isOpen({8, 20, true}, 359, 12));
	// The full moon days of the official calendar for 2026, as days of the year.
	int found = 0;
	for (int day = 1; day <= 365; ++day) { found += isPoya(day); }
	CHECK(found == 13);
	for (const int official : {3, 32, 61, 91, 121, 150, 180, 210, 239, 269, 298, 328, 357})
	{
		CHECK(isPoya(official - 1) || isPoya(official) || isPoya(official + 1));
	}
	CHECK(!isOpen({8, 20, false, true}, 3, 12));
}
