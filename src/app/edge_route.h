#pragma once

#include <optional>
#include <vector>

namespace whp {
	// The x-range one person ocupies in a row, in world units
	struct Slot {
		float left = 0.0f;
		float right = 0.0f;
	};

	// Finds an x where a vertical line can run down through every given row without coming within
	// `margin` of any slot, staying BETWEEN the people: it never returns an x beyond the outermost
	// people of these rows. Returns `preferred` when it is already clear, the nearest clear x between
	// people otherwise (one a tie, the left one), and nothing when no such x exists.
	std::optional<float> findStreet(const std::vector<std::vector<Slot>>& rows, float preferred, float margin);
}