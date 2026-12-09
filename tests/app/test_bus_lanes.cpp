#include <doctest/doctest.h>

#include <vector>

#include "bus_lanes.h"

TEST_CASE("assignBusLanes: no spans means no lanes") {
	const whp::BusLanes lanes = whp::assignBusLanes({}, 0.1f);
	CHECK(lanes.laneCount == 0);
	CHECK(lanes.laneOf.empty());
}

TEST_CASE("assignBusLanes: a single span uses lane 0") {
	const whp::BusLanes lanes = whp::assignBusLanes({ { 0.0f, 2.0f } }, 0.1f);
	CHECK(lanes.laneCount == 1);
	CHECK(lanes.laneOf[0] == 0);
}

TEST_CASE("assignBusLanes: spans that don't overlap share lane 0") {
	const whp::BusLanes lanes = whp::assignBusLanes({ { 0.0f, 1.0f },{ 2.0f, 3.0f } }, 0.1f);
	CHECK(lanes.laneCount == 1);
	CHECK(lanes.laneOf[0] == 0);
	CHECK(lanes.laneOf[1] == 0);
}

TEST_CASE("assignBusLanes: overlapping spans get different lanes") {
	const whp::BusLanes lanes = whp::assignBusLanes({ { 0.0f, 3.0f },{ 1.0f, 4.0f } }, 0.1f);
	CHECK(lanes.laneCount == 2);
	CHECK(lanes.laneOf[0] != lanes.laneOf[1]);
}

TEST_CASE("assignBusLanes: spans closer than the gap count as overlapping") {
	const whp::BusLanes tooClose = whp::assignBusLanes({ { 0.0f, 1.0f },{ 1.05f, 2.0f } }, 0.1f);
	CHECK(tooClose.laneCount == 2);

	const whp::BusLanes farEnough = whp::assignBusLanes({ { 0.0f, 1.0f },{ 1.5f, 2.0f } }, 0.1f);
	CHECK(farEnough.laneCount == 1);
}

TEST_CASE("assignBusLanes: results keep the input order, not the sorted order") {
	// The wide span is listed second, but starts first.
	const whp::BusLanes lanes = whp::assignBusLanes({ { 2.0f, 3.0f },{ 0.0f, 5.0f } }, 0.1f);
	CHECK(lanes.laneCount == 2);
	CHECK(lanes.laneOf[1] == 0);  // starts first, so it takes lane 0
	CHECK(lanes.laneOf[0] == 1);
}

TEST_CASE("assignBusLanes: a feed lane is reused") {
	// Span 2 overlaps span 0 only, so it can drop back to lane 0 after spane 0
	const whp::BusLanes lanes = whp::assignBusLanes({ { 0.0f, 2.0f },{ 1.0f, 6.0f },{ 3.0f, 4.0f } }, 0.1f);
	CHECK(lanes.laneCount == 2);
	CHECK(lanes.laneOf[0] == 0);
	CHECK(lanes.laneOf[1] == 1);
	CHECK(lanes.laneOf[2] == 0);
}

TEST_CASE("assignBusLanes: three mutually overlapping spans need three lanes") {
	const whp::BusLanes lanes = whp::assignBusLanes({ { 0.0f, 5.0f },{ 1.0f, 5.0f },{ 2.0f, 5.0f } }, 0.1f);
	CHECK(lanes.laneCount == 3);
}