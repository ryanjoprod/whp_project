#include <initializer_list>

#include "relationship_style.h"
#include "gedcomx/parent_child.h"

namespace whp {
	namespace {
		bool hasFact(const gedcomx::Relationship& rel, std::initializer_list<const char*> types) {
			for (const auto& f : rel.facts)
				for (const char* t : types)
					if (f.type == t)
						return true;
			return false;
		}

		const std::vector<LegendEntry>& allLegendEntries() {
			static const std::vector<LegendEntry> entries = {
				{ "Parent",{ LinePattern::Solid,      LineColor::ParentChild } },
				{ "Adoptive parent",{ LinePattern::Dashed,     LineColor::ParentChild } },
				{ "Step parent",{ LinePattern::Dotted,     LineColor::ParentChild } },
				{ "Foster parent",{ LinePattern::DashDot,    LineColor::ParentChild } },
				{ "Guardian",{ LinePattern::LongDashed, LineColor::ParentChildLight } },
				{ "Couple",{ LinePattern::Solid,      LineColor::Couple } },
				{ "Partners",{ LinePattern::Dashed,     LineColor::Couple } },
				{ "Ended couple",{ LinePattern::Dotted,     LineColor::CoupleEnded } },
			};
			return entries;
		}
	}

	RelationshipStyle relationshipStyleFor(const gedcomx::Relationship& rel) {
		RelationshipStyle style;

		if (rel.type == gedcomx::kParentChildType) {
			style.color = LineColor::ParentChild;
			const std::string parentage = gedcomx::parentageTypeOf(rel);
			if (parentage == gedcomx::kAdoptiveParent) style.pattern = LinePattern::Dashed;
			else if (parentage == gedcomx::kStepParent) style.pattern = LinePattern::Dotted;
			else if (parentage == gedcomx::kFosterParent) style.pattern = LinePattern::DashDot;
			else if (parentage == gedcomx::kGuardianParent) {
				style.pattern = LinePattern::LongDashed;
				style.color = LineColor::ParentChildLight;
			}
			return style;
		}

		style.color = LineColor::Couple;
		if (rel.type == "http://gedcomx.org/Couple") {
			if (hasFact(rel, { "http://gedcomx.org/Divorce", "http://gedcomx.org/Annulment", "http://gedcomx.org/Separation" })) {
				style.pattern = LinePattern::Dotted;
				style.color = LineColor::CoupleEnded;
			}
			else if (hasFact(rel, { "http://gedcomx.org/Marriage", "http://gedcomx.org/CivilUnion" })) {
				style.pattern = LinePattern::Solid;
			}
			else if (hasFact(rel, { "http://gedcomx.org/CommonLawMarriage", "http://gedcomx.org/DomesticPartnership" })) {
				style.pattern = LinePattern::Dashed;
			}
		}
		return style;
	}

	std::vector<LegendEntry> legendFor(const std::vector<gedcomx::Relationship>& relationships) {
		const auto& all = allLegendEntries();
		std::vector<bool> used(all.size(), false);

		for (const auto& rel : relationships) {
			const RelationshipStyle style = relationshipStyleFor(rel);
			for (size_t i = 0; i < all.size(); ++i)
				if (all[i].style == style) {
					used[i] = true;
					break;
				}
		}

		std::vector<LegendEntry> result;
		for (size_t i = 0; i < all.size(); ++i)
			if (used[i]) result.push_back(all[i]);
		return result;
	}
}