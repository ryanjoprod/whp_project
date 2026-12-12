#include <doctest/doctest.h>

#include "camera_move.h"

using anim::Vec2;
using whp::CameraMove;

TEST_CASE("A camera ove starts where the camera is") {
	CameraMove move(Vec2{ 10.0f, 20.0f }, 0.5f, Vec2{ 300.0f, 400.0f }, 1.0f, 0.4f);

	CHECK(move.offset().x == doctest::Approx(10.0f));
	CHECK(move.offset().y == doctest::Approx(20.0f));
	CHECK(move.zoom() == doctest::Approx(0.5f));
	CHECK_FALSE(move.finished());
}

TEST_CASE("A camera move ends exactly on the target") {
	CameraMove move(Vec2{ 10.0f, 20.0f }, 0.5f, Vec2{ 300.0f, 400.0f }, 1.0f, 0.4f);

	move.update(0.4f);

	CHECK(move.finished());
	CHECK(move.offset() == Vec2{ 300.0f, 400.0f });
	CHECK(move.zoom() == 1.0f);
}

TEST_CASE("A camera move with no duration lands at once") {
	CameraMove move(Vec2{ 0.0f, 0.0f }, 0.5f, Vec2{ 5.0f, 6.0f }, 1.2f, 0.0f);

	CHECK(move.finished());
	CHECK(move.offset() == Vec2{ 5.0f, 6.0f });
	CHECK(move.zoom() == 1.2f);
}

TEST_CASE("Half way through, the zoom is the geometric mean and the offset is the middle") {
	CameraMove move(Vec2{ 0.0f, 0.0f }, 0.5f, Vec2{ 100.0f, 200.0f }, 2.0f, 1.0f);

	move.update(0.5f);

	CHECK(move.zoom() == doctest::Approx(1.0f));  // sqrt(0.5 * 2.0)
	CHECK(move.offset().x == doctest::Approx(50.0f));
	CHECK(move.offset().y == doctest::Approx(100.0f));
}

TEST_CASE("The zoom never overshoots on the way in") {
	CameraMove move(Vec2{ 0.0f, 0.0f }, 0.3f, Vec2{ 0.0f, 0.0f }, 1.0f, 0.4f);

	float previous = move.zoom();
	for (int i = 0; i < 50; ++i) {
		move.update(0.01f);
		const float now = move.zoom();
		CHECK(now >= previous - 0.00001f);
		CHECK(now <= 1.0f + 0.00001f);
		previous = now;
	}
}

TEST_CASE("Changing the target mid-move changes where it lands") {
	CameraMove move(Vec2{ 0.0f, 0.0f }, 1.0f, Vec2{ 100.0f, 100.0f }, 1.0f, 0.4f);

	move.update(0.1f);
	move.setTarget(Vec2{ 500.0f, 600.0f }, 1.5f);
	move.update(1.0f);

	CHECK(move.finished());
	CHECK(move.offset() == Vec2{ 500.0f, 600.0f });
	CHECK(move.zoom() == 1.5f);
}

TEST_CASE("Going to a person keeps a readable zoom, and raises a small one") {
	CHECK(whp::zoomForFocus(1.5f) == 1.5f);
	CHECK(whp::zoomForFocus(0.8f) == 0.8f);
	CHECK(whp::zoomForFocus(0.3f) == whp::kFocusMinZoom);
}