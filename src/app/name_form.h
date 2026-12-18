#pragma once

#include <string>

#include "gedcomx/person.h"

namespace whp {
	// What the name boxes show and edit
	struct NameValues {
		std::string given, surname, title, nickName, callName;
	};

	// What a form shows for a name: the title, nickname and call name, and the LAST Given and the LAST Surname
	// part of the first name form (the same values the Person editor has always shown).
	NameValues nameValuesOf(const gedcomx::Name& name);

	// What Save stores. Starts from `base` (the loaded name, or an empty one) and rewrites only what the boxes
	// changed: title, nickname and call name always follow the boxes; the Given and Surname parts and the full
	// text change only if the Given or Surname box differs from what the base shows. Other parts, other Given
	// parts, and every name form after the first stay as they were (issue #43).
	gedcomx::Name nameFromForm(const gedcomx::Name& base, const NameValues& values);

	// True when the name holds noting at all (no title, nickname, call name, full text or parts).
	bool nameIsEmpty(const gedcomx::Name& name);
}