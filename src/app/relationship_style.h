#pragma once

#include <string>
#include <vector>

#include "gedcomx/relationship.h"
#include "gedcomx/parent_child.h"

namespace whp {
	enum class LinePattern { Solid, Dashed, Dotted, DashDot, LongDashed };
	enum class LineColor { ParentChild, ParentChildLight, Couple, CoupleEnded };

	struct RelationshipStyle {
		LinePattern pattern = LinePattern::Solid;
		LineColor color = LineColor::Couple;

		bool operator==(const RelationshipStyle& other) const {
			return pattern == other.pattern && color == other.color;
		}
	};

	struct LegendEntry {
		std::string label;
		RelationshipStyle style;
	};

	// How one relationship is drawn. No ImGui here: the canvas maps LineColor to real colors.
	RelationshipStyle relationshipStyleFor(const gedcomx::Relationship& rel);

	// The legend rows for the styles that actually occur in `relationships` always in the same order.
	std::vector<LegendEntry> legendFor(const std::vector<gedcomx::Relationship>& relationships);
}