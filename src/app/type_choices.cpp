#include <algorithm>
#include <cctype>

#include "type_choices.h"

namespace {
	std::string lowered(std::string s) {
		std::transform(s.begin(), s.end(), s.begin(),
			[](unsigned char c) {
				return (char)std::tolower(c);
			});
		return s;
	}
}

namespace whp {
	TypeChoices makeTypeChoices(const std::vector<std::string>& builtIn, const std::vector<std::string>& custom) {
		TypeChoices choices;
		std::vector<std::string> seen;  // lowered copies, for the duplicate check

		auto add = [&](const std::string& value) {
			const std::string key = lowered(gedcomx::formatTypeUri(value));
			if (key.empty() || std::find(seen.begin(), seen.end(), key) != seen.end()) return;
			seen.push_back(key);
			choices.values.push_back(value);
		};

		for (const auto& v : builtIn) add(v);
		for (const auto& v : custom) add(v);
		return choices;
	}

	int indexOfType(const TypeChoices& choices, const std::string& stored) {
		for (int i = 0; i < (int)choices.values.size(); ++i) {
			if (choices.values[i] == stored) return i;
		}
		return choices.customEntryIndex();
	}

	std::string trimType(const std::string& text) {
		const auto first = text.find_first_not_of(" \t\r\n");
		if (first == std::string::npos) return "";
		const auto last = text.find_last_not_of(" \t\r\n");
		return text.substr(first, last - first + 1);
	}

	std::string findBuiltIn(const std::vector<std::string>& builtIn, const std::string& text) {
		const std::string key = lowered(text);
		if (key.empty()) return "";
		for (const auto& b : builtIn)
			if (lowered(b) == key || lowered(gedcomx::formatTypeUri(b)) == key) return b;
		return "";
	}

	std::vector<std::string> typeLabels(const TypeChoices& choices) {
		std::vector<std::string> labels;
		for (const auto& v : choices.values)
			labels.push_back(gedcomx::formatTypeUri(v));

		return labels;
	}

	std::string typeFromText(const std::vector<std::string>& builtIn, const std::string& text, const std::string& original) {
		const std::string typed = trimType(text);
		if (!original.empty() && typed == gedcomx::formatTypeUri(original)) return original;
		const std::string found = findBuiltIn(builtIn, typed);
		return found.empty() ? typed : found;
}

	const std::vector<std::string>& customTypeCategories() {
		static const std::vector<std::string> v = { "person_fact", "relationship_fact", "event", "event_role", "place" };
		return v;
	}

	std::string customTypeCategoryLabel(const std::string& category) {
		if (category == "person_fact") return "Person facts";
		if (category == "relationship_fact") return "Relationship facts";
		if (category == "event") return "Events";
		if (category == "event_role") return "Event roles";
		if (category == "place") return "Places";
		return category;
	}
}
