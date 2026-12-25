#include <doctest/doctest.h>

#include <cmath>

#include "camera.h"

using whp::Camera;

namespace {
	Camera makeCamera(float zoom, ImVec2 offset) {
		Camera camera;
		camera.setViewport(ImVec2(100.0f, 50.0f), ImVec2(800.0f, 600.0f));
		camera.setState(offset, zoom);
		return camera;
	}

	bool near(float a, float b) {
		return std::abs(a - b) < 0.01f;
	}
}

TEST_CASE("Zooming keeps the world point under the cursor in place") {
	Camera camera = makeCamera(0.5f, ImVec2(300.0f, 200.0f));
	const ImVec2 cursor(180.0f, 480.0f);
	const ImVec2 world = camera.screenToWorld(cursor);

	camera.zoomAt(cursor, 1.1f);

	const ImVec2 back = camera.worldToScreen(world);
	CHECK(near(back.x, cursor.x));
	CHECK(near(back.y, cursor.y));
	CHECK(camera.zoom() == doctest::Approx(0.55f));
}

TEST_CASE("The point under the cursor stays put over many zoom steps, in and out") {
	Camera camera = makeCamera(1.0f, ImVec2(-250.0f, 900.0f));
	const ImVec2 cursor(700.0f, 120.0f);
	const ImVec2 world = camera.screenToWorld(cursor);

	for (int i = 0; i < 10; ++i) {
		camera.zoomAt(cursor, 1.1f);
		const ImVec2 back = camera.worldToScreen(world);
		CHECK(near(back.x, cursor.x));
		CHECK(near(back.y, cursor.y));
	}
	for (int i = 0; i < 20; ++i) {
		camera.zoomAt(cursor, 1.0f / 1.1f);
		const ImVec2 back = camera.worldToScreen(world);
		CHECK(near(back.x, cursor.x));
		CHECK(near(back.y, cursor.y));
	}
}

TEST_CASE("Zooming at the center of the view does not move the view") {
	Camera camera = makeCamera(0.8f, ImVec2(300.0f, 200.0f));
	const ImVec2 center(500.0f, 350.0f);  // origin + half the size

	camera.zoomAt(center, 1.1f);

	CHECK(near(camera.offset().x, 300.0f));
	CHECK(near(camera.offset().y, 200.0f));
}

TEST_CASE("Zoom stops at its limits and the point under the cursor still stays put") {
	Camera camera = makeCamera(1.0f, ImVec2(300.0f, 200.0f));
	const ImVec2 cursor(150.0f, 100.0f);
	const ImVec2 world = camera.screenToWorld(cursor);

	camera.zoomAt(cursor, 1000.0f);
	CHECK(camera.zoom() == doctest::Approx(5.0f));
	CHECK(near(camera.worldToScreen(world).x, cursor.x));
	CHECK(near(camera.worldToScreen(world).y, cursor.y));

	camera.zoomAt(cursor, 0.00001f);
	CHECK(camera.zoom() == doctest::Approx(0.05f));
	CHECK(near(camera.worldToScreen(world).x, cursor.x));
	CHECK(near(camera.worldToScreen(world).y, cursor.y));
}
