#include <doctest/doctest.h>

#include <vector>

#include "animation/easing.h"

namespace {
	const std::vector<anim::Easing>& allEasings() {
		static const std::vector<anim::Easing> list = {
			anim::easing::linear, anim::easing::easeOutCubic, anim::easing::easeInOutCubic
		};
		return list;
	}
}

TEST_CASE("Every easing starts at 0 and ends at 1") {
	for (anim::Easing fn : allEasings()) {
		CHECK(fn(0.0f) == doctest::Approx(0.0f));
		CHECK(fn(1.0f) == doctest::Approx(1.0f));
	}
}

TEST_CASE("Every easing only moves forward") {
	for (anim::Easing fn : allEasings()) {
		float previous = fn(0.0f);
		for (int i = 1; i <= 100; ++i) {
			const float current = fn(static_cast<float>(i) / 100.0f);
			CHECK(current >= previous);
			previous = current;
		}
	}
}

TEST_CASE("Every easing clamps progress outside 0 to 1") {
	for (anim::Easing fn : allEasings()) {
		CHECK(fn(-0.5f) == doctest::Approx(0.0f));
		CHECK(fn(1.5f) == doctest::Approx(1.0f));
	}
}

TEST_CASE("linear gives back the progress it was given") {
	CHECK(anim::easing::linear(0.25f) == doctest::Approx(0.25f));
}

TEST_CASE("The cubic easings have the shape they are named for") {
	CHECK(anim::easing::easeOutCubic(0.5f) > 0.5f);  // fast start
	CHECK(anim::easing::easeInOutCubic(0.1f) < 0.1f);  // slow start
	CHECK(anim::easing::easeInOutCubic(0.9f) > 0.9f);  // slow landing
	CHECK(anim::easing::easeInOutCubic(0.5f) == doctest::Approx(0.5f));
}