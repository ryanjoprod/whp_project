#pragma once

#include <string>

#include "gedcomx/fact.h"

namespace whp {
	// What a fact form (Person editor and Relationship editor, Facts tab) saves. It starts from `base`
	// (the fact being edited, or an empty one) so the idand conclusion survive; the value comes from the
	// form. The date keeps its own original text; the Place box is the PLACE's text (issue #1).
	gedcomx::Fact factFromForm(const gedcomx::Fact& base, const std::string& type, const gedcomx::Date& date, const std::string& placeText, const std::string& placeId, const std::string& value);
}