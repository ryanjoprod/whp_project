#include <cmath>
#include <algorithm>

#include "node_shape.h"

namespace whp {
	NodeHalfSize nodeHalfSize(float baseRadius, bool showLabel, float textWidth, float textHeight, float padX, float padY) {
		NodeHalfSize half{ baseRadius, baseRadius };
		if (!showLabel) return half;

		half.h = std::max(baseRadius, textHeight * 0.5f + padY);
		half.w = std::max(half.h, textWidth * 0.5f + padX);
		return half;
	}

	bool insideNode(const NodeHalfSize& half, float dx, float dy) {
		const float core = std::max(half.w - half.h, 0.0f);  // half the length of the straight part
		const float beyond = std::max(std::fabs(dx) - core, 0.0f);  // how far into a round end
		return beyond * beyond + dy * dy <= half.h * half.h;
	}

	float nodeEdgeDistance(const NodeHalfSize& half, float dirX, float dirY) {
		const float core = std::max(half.w - half.h, 0.0f);
		const float ax = std::fabs(dirX);
		const float ay = std::fabs(dirY);

		// Out through the flat top or bottom, when the ray gets there before the round end begins
		if (ay > 1e-6f) {
			const float tFlat = half.h / ay;
			if (tFlat * ax <= core) return tFlat;
		}
		// Otherwise out through the round end: a circle of radius h whose center is `core` away along x.
		return core * ax + std::sqrt(std::max(half.h * half.h - core * core * ay * ay, 0.0f));
	}

	std::string ellipsize(const std::string& text, float maxWidth, const std::function<float(const std::string&)>& measure) {
		if (measure(text) <= maxWidth) return text;

		std::string cut = text;
		while (!cut.empty()) {
			// Drop one whole character: its continuation bytes (10xxxxxx), then its first byte
			while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) cut.pop_back();
			if (!cut.empty()) cut.pop_back();

			const std::string candidate = cut + "...";
			if (measure(candidate) <= maxWidth) return candidate;
		}
		return "...";
	}
}