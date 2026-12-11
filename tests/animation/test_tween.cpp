#include <doctest/doctest.h>

#include <string>

#include "animation/tween.h"

using anim::Tween;
using anim::TweenGroup;
using anim::Vec2;

namespace {
	constexpr anim::Easing kLinear = anim::easing::linear;

	Vec2 valueOf(const TweenGroup<std::string, Vec2>& group, const std::string& key) {
		const auto value = group.value(key);
		REQUIRE(value.has_value());
		return *value;
	}
}

TEST_CASE("A default Tween is idle") {
	Tween<float> tween;
	CHECK(tween.finished());
	CHECK(tween.value() == doctest::Approx(0.0f));
}

TEST_CASE("A Tween starts at its from value") {
	Tween<float> tween(2.0f, 10.0f, 1.0f, kLinear);
	CHECK_FALSE(tween.finished());
	CHECK(tween.value() == doctest::Approx(2.0f));
}

TEST_CASE("A Tween is halfway after half its time") {
	Tween<float> tween(0.0f, 10.0f, 1.0f, kLinear);
	tween.update(0.5f);
	CHECK(tween.value() == doctest::Approx(5.0f));
	CHECK_FALSE(tween.finished());
}

TEST_CASE("A Tween ends exactly on its target, even when time overshoots") {
	Tween<float> tween(0.0f, 10.0f, 1.0f, kLinear);
	tween.update(5.0f);
	CHECK(tween.value() == 10.0f);
	CHECK(tween.finished());
}

TEST_CASE("A Tween with no duration finished at once") {
	Tween<float> none(0.0f, 10.0f, 0.0f, kLinear);
	CHECK(none.finished());
	CHECK(none.value() == 10.0f);

	Tween<float> negative(0.0f, 10.0f, -1.0f, kLinear);
	CHECK(negative.finished());
	CHECK(negative.value() == 10.0f);
}

TEST_CASE("Zero or negative time changes nothing") {
	Tween<float> tween(0.0f, 10.0f, 1.0f, kLinear);
	tween.update(0.0f);
	tween.update(-3.0f);
	CHECK(tween.value() == doctest::Approx(0.0f));
	CHECK_FALSE(tween.finished());
}

TEST_CASE("Updating a finished Tween changes nothing") {
	Tween<float> tween(0.0f, 10.0f, 1.0f, kLinear);
	tween.update(2.0f);
	tween.update(2.0f);
	CHECK(tween.value() == 10.0f);
}

TEST_CASE("retarget continues from where the value is now") {
	Tween<float> tween(0.0f, 10.0f, 1.0f, kLinear);
	tween.update(0.5f);
	REQUIRE(tween.value() == doctest::Approx(5.0f));

	tween.retarget(0.0f);
	CHECK(tween.value() == doctest::Approx(5.0f));; // no jump
	CHECK_FALSE(tween.finished());

	tween.update(0.5f);
	CHECK(tween.value() == doctest::Approx(2.5f));
	tween.update(0.5f);
	CHECK(tween.value() == 0.0f);
	CHECK(tween.finished());
}

TEST_CASE("retarget restarts a finished Tween from where it ended") {
	Tween<float> tween(0.0f, 10.0f, 1.0f, kLinear);
	tween.update(1.0f);
	tween.retarget(0.0f);
	CHECK(tween.value() == 10.0f);
	CHECK_FALSE(tween.finished());
}

TEST_CASE("cancel freezes the value") {
	Tween<float> tween(0.0f, 10.0f, 1.0f, kLinear);
	tween.update(0.5f);
	tween.cancel();
	tween.update(1.0f);
	CHECK(tween.value() == doctest::Approx(5.0f));
	CHECK(tween.finished());
}

TEST_CASE("A Vec2 Tween moves both coordinates") {
	Tween<Vec2> tween(Vec2{ 0.0f, 0.0f }, Vec2{ 10.0f, 20.0f }, 1.0f, kLinear);
	tween.update(0.5f);
	CHECK(tween.value().x == doctest::Approx(5.0f));
	CHECK(tween.value().y == doctest::Approx(10.0f));
}

TEST_CASE("TweenGroup moves several key independently") {
	TweenGroup<std::string, Vec2> group(1.0f, kLinear);
	group.moveTo("a", Vec2{ 0.0f, 0.0f }, Vec2{ 10.0f, 0.0f });
	group.moveTo("b", Vec2{ 0.0f, 0.0f }, Vec2{ 0.0f, 10.0f });
	group.update(0.5f);
	CHECK(valueOf(group, "a").x == doctest::Approx(5.0f));
	CHECK(valueOf(group, "b").y == doctest::Approx(5.0f));
}

TEST_CASE("moveTo on a moving key retargets it and ignores the new start") {
	TweenGroup<std::string, Vec2> group(1.0f, kLinear);
	group.moveTo("a", Vec2{ 0.0f, 0.0f }, Vec2{ 10.0f, 0.0f });
	group.update(0.5f);

	group.moveTo("a", Vec2{ 99.0f, 99.0f }, Vec2{ 0.0f, 0.0f });
	CHECK(valueOf(group, "a").x == doctest::Approx(5.0f));
	CHECK(valueOf(group, "a").y == doctest::Approx(0.0f));
}

TEST_CASE("The value of an unknown key is empty") {
	TweenGroup<std::string, Vec2> group(1.0f, kLinear);
	CHECK_FALSE(group.value("nobody").has_value());
}

TEST_CASE("active is true while something moves and false when all are done") {
	TweenGroup<std::string, Vec2> group(1.0f, kLinear);
	CHECK_FALSE(group.active());

	group.moveTo("a", Vec2{ 0.0f, 0.0f }, Vec2{ 1.0f, 1.0f });
	CHECK(group.active());
	group.update(2.0f);
	CHECK_FALSE(group.active());
}

TEST_CASE("Finished tweens keep their final value unti clear") {
	TweenGroup<std::string, Vec2> group(1.0f, kLinear);
	group.moveTo("a", Vec2{ 0.0f, 0.0f }, Vec2{ 10.0f, 0.0f });
	group.update(2.0f);
	CHECK(valueOf(group, "a").x == 10.0f);

	group.clear();
	CHECK_FALSE(group.value("a").has_value());
}

TEST_CASE("setDuration only affects tweens started afterwards") {
	TweenGroup<std::string, Vec2> group(1.0f, kLinear);
	group.moveTo("a", Vec2{ 0.0f, 0.0f }, Vec2{ 10.0f, 0.0f });
	group.setDuration(2.0f);
	group.moveTo("b", Vec2{ 0.0f, 0.0f }, Vec2{ 10.0f, 0.0f });
	group.update(1.0f);

	CHECK(valueOf(group, "a").x == 10.0f);  // the old duration: done
	CHECK(valueOf(group, "b").x == doctest::Approx(5.0f));  // the new old: halfway
}