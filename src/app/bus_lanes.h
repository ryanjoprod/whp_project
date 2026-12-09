#pragma once

#include <vector>

namespace whp {
	// The horizontal extent of one family's elbow bar, in layout units 9person-widths)
	struct BarSpan {
		float left = 0.0f;
		float right = 0.0f;
	};

	struct BusLanes {
		std::vector<int> laneOf;  // one lane per input span, in the same order as the input
		int laneCount = 0;
	};

	// Gives each span the lowest-numbered land in which it does not overlap another span.
	// Spans closer than `gap` count as overlapping, so bars never visually touch
	BusLanes assignBusLanes(const std::vector<BarSpan>& spans, float gap);
}