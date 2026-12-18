#include "name_form.h"
#include "text_format.h"

namespace {
	const std::string kGiven = "http://gedcomx.org/Given";
	const std::string kSurname = "http://gedcomx.org/Surname";

	int lastPartIndex(const std::vector<gedcomx::NamePart>& parts, const std::string& type) {
		for (int i = (int)parts.size() - 1; i >= 0; --i)
			if (parts[i].type == type) return i;
		return -1;
	}

	// Sets the LAST part of this type. An empty value removes it; a missing part is added ( a new Give goes
	// before the first Surname, anything else at the end).
	void setLastPart(std::vector<gedcomx::NamePart>& parts, const std::string& type, const std::string& value) {
		const int at = lastPartIndex(parts, type);
		if (at >= 0) {
			if (value.empty())
				parts.erase(parts.begin() + at);
			else
				parts[at].value = value;
		}
		else if (!value.empty()) {
			int insertAt = (int)parts.size();
			if (type == kGiven) {
				for (int i = 0; i < (int)parts.size(); ++i) {
					if (parts[i].type == kSurname) {
						insertAt = i;
						break;
					}
				}
			}
			parts.insert(parts.begin() + insertAt, gedcomx::NamePart{ value, type });
		}
	}
}

namespace whp {
	NameValues nameValuesOf(const gedcomx::Name& name) {
		NameValues values;
		values.title = name.title;
		values.nickName = name.nickName;
		values.callName = name.callName;
		if (!name.nameForms.empty()) {
			for (const auto& part : name.nameForms[0].parts) {
				if (part.type == kGiven)
					values.given = part.value;  // the last one wins
				else if (part.type == kSurname)
					values.surname = part.value;
			}
		}
		return values;
	}

	gedcomx::Name nameFromForm(const gedcomx::Name& base, const NameValues& values) {
		gedcomx::Name result = base;
		result.title = values.title;
		result.nickName = values.nickName;
		result.callName = values.callName;

		const NameValues shown = nameValuesOf(base);
		const bool changed = values.given != shown.given || values.surname != shown.surname;
		if (!changed) return result;  // keep every part and the full text exactly as loaded

		if (result.nameForms.empty())
			result.nameForms.emplace_back();
		gedcomx::NameForm& form = result.nameForms[0];
		setLastPart(form.parts, kGiven, values.given);
		setLastPart(form.parts, kSurname, values.surname);

		std::vector<std::string> words;
		for (const auto& part : form.parts)
			words.push_back(part.value);
		form.fullText = joinNonEmpty(words, " ");
		return result;
	}

	bool nameIsEmpty(const gedcomx::Name& name) {
		if (!name.title.empty() || !name.nickName.empty() || !name.callName.empty()) return false;
		for (const auto& form : name.nameForms) {
			if (!form.fullText.empty() || !form.parts.empty()) return false;
		}
		return true;
	}
}