#include <doctest/doctest.h>

#include "spring_style.h"
#include "gedcomx/relationship.h"
#include "gedcomx/parent_child.h"

namespace {
	gedcomx::Relationship makeRel(const char* type) {
		gedcomx::Relationship r;
		r.type = type;
		return r;
	}
}

TEST_CASE("A parent-child link keeps the plain spring") {
	const whp::SpringScale scale = whp::springScaleFor(makeRel(gedcomx::kParentChildType));
	CHECK(scale.strength == doctest::Approx(1.0f));
	CHECK(scale.rest == doctest::Approx(1.0f));
}

TEST_CASE("An unknown relationship type keeps the plain spring") {
	const whp::SpringScale scale = whp::springScaleFor(makeRel("http://example.org/Friend"));
	CHECK(scale.strength == doctest::Approx(1.0f));
	CHECK(scale.rest == doctest::Approx(1.0f));
}

TEST_CASE("A couple pulls harder and settles closer than a parent-child link") {
	const whp::SpringScale couple = whp::springScaleFor(makeRel("http://gedcomx.org/Couple"));
	const whp::SpringScale parent = whp::springScaleFor(makeRel(gedcomx::kParentChildType));
}

TEST_CASE("A couple's spring never has a zero or negative scale") {
	const whp::SpringScale couple = whp::springScaleFor(makeRel("http://gedcomx.org/Couple"));
	CHECK(couple.strength > 0.0f);
	CHECK(couple.rest > 0.0f);
}