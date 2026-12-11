#include "spring_style.h"
#include "gedcomx/parent_child.h"

namespace whp {
	namespace {
		// Tuned by eye on the fake data. Change them here, in one place.
		constexpr float kCoupleStrength = 3.0f;
		constexpr float kCoupleRest = 0.5f;
	}

	SpringScale springScaleFor(const gedcomx::Relationship& rel) {
		if (rel.type == "http://gedcomx.org/Couple")
			return { kCoupleStrength, kCoupleRest };

		// Parent-child links and anything else keep the plain spring
		return {};
	}
}