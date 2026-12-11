#pragma once

#include "gedcomx/relationship.h"

namespace whp {
	// How a relationship pulls its two people together in the graph layout.
	// Both values are multipliers on the global settings (springStrength and restLength).
	struct SpringScale {
		float strength = 1.0f;  // bigger = pulls harder
		float rest = 1.0f;  // smaller = the teo people settle closer together
	};

	SpringScale springScaleFor(const gedcomx::Relationship& rel);
}