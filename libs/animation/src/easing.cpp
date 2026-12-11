#include <algorithm>

#include "animation/easing.h"

namespace anim::easing {
	namespace {
		float clamp01(float t) {
			return std::clamp(t, 0.0f, 1.0f);
		}
	}

	float linear(float t) {
		return clamp01(t);
	}

	float easeOutCubic(float t) {
		const float u = 1.0f - clamp01(t);
		return 1.0f - u * u * u;
	}

	float easeInOutCubic(float t) {
		t = clamp01(t);
		if (t < 0.5f)
			return 4.0f * t * t * t;
		const float u = -2.0f * t + 2.0f;
		return 1.0f - u * u * u / 2.0f;
	}
}