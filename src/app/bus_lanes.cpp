#include <algorithm>
#include <numeric>

#include "bus_lanes.h"

namespace whp {
	BusLanes assignBusLanes(const std::vector<BarSpan>& spans, float gap) {
		BusLanes result;
		result.laneOf.assign(spans.size(), 0);

		// Visit the spans left and right, but remember each one's original index
		std::vector<size_t> order(spans.size());
		std::iota(order.begin(), order.end(), size_t{ 0 });
		std::stable_sort(order.begin(), order.end(),
			[&](size_t a, size_t b) {
				return spans[a].left < spans[b].left;
		});

		// laneEnd[i] = right edge of the last span placed in lane 1
		std::vector<float> laneEnd;
		for (size_t index : order) {
			const BarSpan& span = spans[index];
			size_t lane = 0;
			while (lane < laneEnd.size() && laneEnd[lane] + gap > span.left) {
				++lane;
			}
			if (lane == laneEnd.size()) {
				laneEnd.push_back(span.right);
			}
			else {
				laneEnd[lane] = span.right;
			}
			result.laneOf[index] = static_cast<int>(lane);
		}
		result.laneCount = static_cast<int>(laneEnd.size());
		return result;
	}
}