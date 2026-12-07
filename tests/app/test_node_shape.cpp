#include <doctest/doctest.h>

#include <cmath>
#include <string>

#include "node_shape.h"

namespace {
	float tenPerByte(const std::string& s) {
		return static_cast<float>(s.size()) * 10.0f;
	}
}

TEST_CASE("Without a label a node is a circle of the base radius") {
	const auto half = whp::nodeHalfSize(10.0f, false, 200.0f, 14.0f, 6.0f, 4.0f);
	CHECK(half.w == doctest::Approx(10.0f));
	CHECK(half.h == doctest::Approx(10.0f));
}

TEST_CASE("A short label never makes the node smaller than the circle") {
	const auto half = whp::nodeHalfSize(10.0f, true, 20.0f, 14.0f, 6.0f, 4.0f);
	CHECK(half.h == doctest::Approx(11.0f));  // text height 14 / 2 + pad 4
	CHECK(half.w == doctest::Approx(16.0f));  // text width 20 / 2 + pad 6
	const auto tiny = whp::nodeHalfSize(30.0f, true, 4.0f, 14.0f, 6.0f, 4.0f);
	CHECK(tiny.h == doctest::Approx(30.0f));
	CHECK(tiny.w == doctest::Approx(30.0f));
}

TEST_CASE("A long label makes the node wide") {
	const auto half = whp::nodeHalfSize(10.0f, true, 100.0f, 14.0f, 6.0f, 4.0f);
	CHECK(half.w == doctest::Approx(56.0f));
	CHECK(half.h == doctest::Approx(11.0f));
}

TEST_CASE("insideNode treats a circle as a circle") {
	const whp::NodeHalfSize circle{ 10.0f, 10.0f };
	CHECK(whp::insideNode(circle, 5.0f, 0.0f));
	CHECK(whp::insideNode(circle, 10.0f, 0.0f));
	CHECK_FALSE(whp::insideNode(circle, 11.0f, 0.0f));
	CHECK_FALSE(whp::insideNode(circle, 8.0f, 8.0f));
}

TEST_CASE("insideNode follows the pill: straight sides, round ends") {
	const whp::NodeHalfSize pill{ 30.0f, 10.0f };
	CHECK(whp::insideNode(pill, 29.0f, 0.0f));
	CHECK_FALSE(whp::insideNode(pill, 31.0f, 0.0f));
	CHECK(whp::insideNode(pill, 0.0f, 10.0f));
	CHECK_FALSE(whp::insideNode(pill, 0.0f, 11.0f));
	CHECK(whp::insideNode(pill, 15.0f, 9.0f));  // along the straight part, near the top edge
	CHECK_FALSE(whp::insideNode(pill, 29.0f, 9.0f));  // the square corner a rectangle would have
}

TEST_CASE("nodeEdgeDistance gives the half sizes along the axes and the radius for a circle") {
	const whp::NodeHalfSize pill{ 30.0f, 10.0f };
	CHECK(whp::nodeEdgeDistance(pill, 1.0f, 0.0f) == doctest::Approx(30.0f));
	CHECK(whp::nodeEdgeDistance(pill, 0.0f, 1.0f) == doctest::Approx(10.0f));
	CHECK(whp::nodeEdgeDistance(pill, 0.6f, 0.8f) == doctest::Approx(12.5f));  // leaves through the flat top
	const whp::NodeHalfSize circle{ 10.0f, 10.0f };
	CHECK(whp::nodeEdgeDistance(circle, 0.6f, 0.8f) == doctest::Approx(10.0f));
}

TEST_CASE("The edge distance always lands on the outline") {
	const whp::NodeHalfSize shapes[] = { { 10.0f, 10.0f },{ 30.0f, 10.0f },{ 55.0f, 12.0f } };
	for (const auto& half : shapes) {
		for (int deg = 0; deg <= 90; deg += 5) {
			const float rad = static_cast<float>(deg) * 3.14159265f / 180.0f;
			const float dx = std::cos(rad);
			const float dy = std::sin(rad);
			const float t = whp::nodeEdgeDistance(half, dx, dy);
			CHECK(whp::insideNode(half, dx * t * 0.999f, dy * t * 0.999f));
			CHECK_FALSE(whp::insideNode(half, dx * t * 1.001f, dy * t * 1.001f));
		}
	}
}

TEST_CASE("ellipsize leaves a text that fits and shortens one that does not") {
	CHECK(whp::ellipsize("Anna", 100.0f, tenPerByte) == "Anna");
	CHECK(whp::ellipsize("Alexander", 60.0f, tenPerByte) == "Ale...");
	CHECK(whp::ellipsize("Alexander", 10.0f, tenPerByte) == "...");
}

TEST_CASE("ellipsize never cuts a UTF-8 character in half") {
	const std::string text = "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9";  // six two-byte characters
	const std::string expected = std::string("\xC3\xA9") + "...";
	CHECK(whp::ellipsize(text, 50.0f, tenPerByte) == expected);}