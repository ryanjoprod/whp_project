#pragma once

#include <string>
#include <vector>

#include "gedcomx/fact.h"

namespace whp {
	// What a type dropdown show: the built-in values, then the saved custom ones, then a last
	// "Custom..." entry that means "type a new one".
	struct TypeChoices {
		std::vector<std::string> values;  // built-in + customs; does NOT include "Custom..."

		int customEntryIndex() const { return (int)values.size(); }  // the "Custom..."	row
		int count() const { return (int)values.size() + 1; }
	};

	// Built-ins first (in the order given), then customs. A custom that repeats a built-in or an
	// earlier custom (ignoring case) is dropped, so the list never shows the same word	twice.
	TypeChoices makeTypeChoices(const std::vector<std::string>& builtIn, const std::vector<std::string>& custom);

	// The index of `stored` in the list, or customEntryIndex() if it is not there (a value typed
	// once and never saved, or one from an imported file). Empty text also gives customEntryIndex().
	int indexOfType(const TypeChoices& choices, const std::string& stored);

	// Removes leading and trailing whitespace. A blank result means "nothing to save".
	std::string trimType(const std::string& text);

	// If `text` is a built-in written another way ("birth" for "http://gedcomx.org/Birth"), returns the
	// built-in's own value; otherwise "". Compares the full value and its short form, ignoring case.
	std::string findBuiltIn(const std::vector<std::string>& builtIn, const std::string& text);

	// The words a suggest box offers: the choices without the "http://gedcomx.org/" prefix.
	std::vector<std::string> typeLabels(const TypeChoices& choices);

	// The value to store for what is in a type box. `original` is what was stored before (empty for
	// a new one); a box that still shows it keeps it exactly.
	std::string typeFromText(const std::vector<std::string>& builtIn, const std::string& text, const std::string& original);

	// The categories the app uses for custom types, in the order the Custom Types list shows them.
	const std::vector<std::string>& customTypeCategories();

	// A readable heading for a category ("person_fact" -> "Person facts"). An unknown category is shown as it is
	std::string customTypeCategoryLabel(const std::string& category);
}
