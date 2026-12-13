#include <doctest/doctest.h>

#include <algorithm>
#include <vector>

#include "edge_route.h"

using whp::Slot;
using Rows = std::vector<std::vector<Slot>>;

TEST_CASE("With nobody in the way the preferred x is kept") {
	const auto none = whp::findStreet({}, 3.0f, 5.0f);
	REQUIRE(none.has_value());
	CHECK(*none == 3.0f);

	const Rows empty = { {},{} };
	const auto emptyRows = whp::findStreet(empty, 3.0f, 5.0f);
	REQUIRE(emptyRows.has_value());
	CHECK(*emptyRows == 3.0f);
}

TEST_CASE("A clear preferred x is kept, in a gap or beyond everyone") {
	const Rows rows = { { { 0.0f, 2.0f },{ 8.0f, 10.0f } } };

	const auto inGap = whp::findStreet(rows, 5.0f, 0.5f);
	REQUIRE(inGap.has_value());
	CHECK(*inGap == 5.0f);

	const auto beyond = whp::findStreet(rows, 20.0f, 0.5f);
	REQUIRE(beyond.has_value());
	CHECK(*beyond == 20.0f);
}

TEST_CASE("A blocked x moves to the nearest street between people") {
	// blocked ranges (-0.5, 2.5) (3.5, 6.5) (7.5, 10.5)
	const Rows rows = { { { 0.0f, 2.0f },{ 4.0f, 6.0f },{ 8.0f, 10.0f } } };

	const auto tie = whp::findStreet(rows, 5.0f, 0.5f);
	REQUIRE(tie.has_value());
	CHECK(*tie == doctest::Approx(3.5f));  // a tie goes left

	const auto right = whp::findStreet(rows, 5.4f, 0.5f);
	REQUIRE(right.has_value());
	CHECK(*right == doctest::Approx(6.5f));
}

TEST_CASE("The outside of the rows is never a street") {
	// blocked ranges (3.5, 6.5) and (9.5, 12.5); 3.5 is nearer to 5 but it is the outside
	const Rows rows = { { { 4.0f, 6.0f },{ 10.0f, 12.0f } } };

	const auto first = whp::findStreet(rows, 5.0f, 0.5f);
	REQUIRE(first.has_value());
	CHECK(*first == doctest::Approx(6.5f));

	const auto last = whp::findStreet(rows, 11.0f, 0.5f);
	REQUIRE(last.has_value());
	CHECK(*last == doctest::Approx(9.5f));

	// a single person has no street at all
	const Rows lone = { { { 4.0f, 6.0f } } };
	CHECK_FALSE(whp::findStreet(lone, 5.0f, 0.5f).has_value());
}

TEST_CASE("Blocks in different rows are all avoided") {
	// row 1: (-0.5, 2.5) (3.5, 6.5)	row 2: (5.7, 8.5) (11.5, 14.5)	merged: (3.5, 8.5) in the middle
	const Rows rows = { { { 0.0f, 2.0f }, { 4.0f, 6.0f } }, { { 6.2f, 8.0f }, { 12.0f, 14.5f } } };

	// stepping only past row 1's block (to 6.5) would land inside row 2's block
	const auto left = whp::findStreet(rows, 5.0f, 0.5f);
	REQUIRE(left.has_value());
	CHECK(*left == doctest::Approx(3.5f));

	const auto right = whp::findStreet(rows, 7.5f, 0.5f);
	REQUIRE(right.has_value());
	CHECK(*right == doctest::Approx(8.5f));
}

TEST_CASE("A smaller margin finds a street a larger one cannot") {
	// two people with a gap 1.0 between them
	const Rows rows = { { { 0.0f, 2.0f },{ 3.0f, 5.0f } } };

	const auto tight = whp::findStreet(rows, 1.0f, 0.4f);
	REQUIRE(tight.has_value());
	CHECK(*tight == doctest::Approx(2.4f));

	// the margins meet exactly: still a street, with exactly the margin on both sides
	const auto exact = whp::findStreet(rows, 1.0f, 0.5f);
	REQUIRE(exact.has_value());
	CHECK(*exact == doctest::Approx(2.5f));

	// the margin overlap: no street
	CHECK_FALSE(whp::findStreet(rows, 1.0f, 0.6f).has_value());
}

TEST_CASE("Any answer is clear of every slot and between the people") {
	unsigned seed = 12345;
	auto next = [&seed]() {
		seed = seed * 1664525u + 1013904223u;
		return (seed >> 8) % 1000u;
	};

	for (int round = 0; round < 200; ++round) {
		Rows rows(3);
		float lowest = 1e9f;
		float highest = -1e9f;
		for (auto& row : rows) {
			float x = static_cast<float>(next() % 5);
			for (int i = 0; i < 8; ++i) {
				const float width = 0.8f + static_cast<float>(next() % 10) * 0.05f;
				row.push_back({ x, x + width });
				lowest = std::min(lowest, x);
				highest = std::max(highest, x + width);
				x += width + static_cast<float>(next() % 20) * 0.1f;
			}
		}
		const float margin = 0.15f;
		const float preferred = static_cast<float>(next() % 4000) * 0.01f;
		const auto street = whp::findStreet(rows, preferred, margin);
		if (!street.has_value()) continue;

		bool clear = true;
		for (const auto& row : rows) {
			for (const Slot& slot : row) {
				if (*street > slot.left - margin + 0.001f && *street < slot.right + margin - 0.001f) clear = false;
			}
		}
		CHECK(clear);

		// either the child's open own x, or a street between the outermost people
		const bool kept = (*street == preferred);
		const bool between = (*street > lowest) && (*street < highest);
		CHECK((kept || between));
	}
}