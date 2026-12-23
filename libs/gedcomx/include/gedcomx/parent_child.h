#pragma once

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "gedcomx/relationship.h"

namespace gedcomx {
	inline constexpr const char* kParentChildType = "http://gedcomx.org/ParentChild";
	inline constexpr const char* kBiologicalParent = "http://gedcomx.org/BiologicalParent";
	inline constexpr const char* kAdoptiveParent = "http://gedcomx.org/AdoptiveParent";
	inline constexpr const char* kStepParent = "http://gedcomx.org/StepParent";
	inline constexpr const char* kFosterParent = "http://gedcomx.org/FosterParent";
	inline constexpr const char* kGuardianParent = "http://gedcomx.org/GuardianParent";

	inline constexpr std::array<const char*, 5> kParentageTypes = {
		kBiologicalParent, kAdoptiveParent, kStepParent, kFosterParent, kGuardianParent
	};

	// The parentage fact's type on a ParentChild link ("" if it has none).
	std::string parentageTypeOf(const Relationship& link);
	bool isParentageType(const std::string& type);
}
