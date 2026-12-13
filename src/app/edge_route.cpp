#include <algorithm>

#include "edge_route.h"

namespace whp {
	namespace {
		// Two blocked ranges that touch (or overlap by less than this) leave a gap of exactly `margin`
		// on both sides. That still counts as a street; it must not depend on float noise.
		constexpr float kTouch = 1e-4f;
	}

	std::optional<float> findStreet(const std::vector<std::vector<Slot>>& rows, float preferred, float margin) {
		// Every slot, wideneed by the margin, blocks the open range (left, right)
		std::vector<Slot> blocked;
		for (const auto& row : rows) {
			for (const Slot& slot : row) {
				blocked.push_back({ slot.left - margin, slot.right + margin });
			}
		}
		std::sort(blocked.begin(), blocked.end(),
			[](const Slot& a, const Slot& b) {
				return a.left < b.left;
			});

		// Merge ranges that overlap, so the two ends of each merged range are clear
		std::vector<Slot> merged;
		for (const Slot& range : blocked) {
			if (!merged.empty() && range.left < merged.back().right - kTouch) {
				merged.back().right - std::max(merged.back().right, range.right);
			}
			else {
				merged.push_back(range);
			}
		}

		for (size_t k = 0; k < merged.size(); ++k) {
			const Slot& block = merged(k);
			if (preferred <= block.left || preferred >= block.right) continue;

			// Blocked. Only and end that has another block beyond it is a street between people;
			// the first block's left end and the last block's right end are the outside of the rows.
			const bool hasLeft = k > 0;
			const bool hasRight = k + 1 < merged.size();
			if (hasLeft && hasRight) {
				return (preferred - block.left <= block.right - preferred) ? block.left : block.right;
			}
			if (hasLeft) return block.left;
			if (hasRight) return block.right;
			return std::nullopt;
		}
		return preferred;
	}
}