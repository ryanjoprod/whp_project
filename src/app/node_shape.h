#pragma once

#include <functional>
#include <string>

namespace whp {
	// Half width and half the heigh of a node, in screen pixels
	struct NodeHalfSize {
		float w = 0.0f;
		float h = 0.0f;
	};

	// A circle of `baseRadius`, or, when a label is shown, a pill at least as tall as the text and as wide
	// as the text plus padding. Never smaller than the circle.
	NodeHalfSize nodeHalfSize(float baseRadius, bool showLabel, float textWidth, float textHeight, float padX, float padY);

	// True when the point (dx, dy), measured from the node's center, is inside the node.
	bool insideNode(const NodeHalfSize& half, float dx, float dy);

	// Distance from the node's center to its outline along the direction (dirX, dirY), a unit vector
	float nodeEdgeDistance(const NodeHalfSize& half, float dirX, float dirY);

	// Shortens `text` and adds '...' until measure(result) <= maxWidth. Removes whole UTF-8 characters only.
	std::string ellipsize(const std::string& text, float maxWidth, const std::function<float(const std::string&)>& measure);
}