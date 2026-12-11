#pragma once

namespace anim {
	// Maps progress 0..1 to eased progress 0..1. Input outside 0..1 is clamped.
	using Easing = float (*)(float t);

	namespace easing {
		float linear(float t);
		float easeOutCubic(float t);  // starts fast, lands softly
		float easeInOutCubic(float t);  // slow at both ends; the default
	}
}