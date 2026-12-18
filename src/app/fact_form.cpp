#include "fact_form.h"

namespace whp {
	gedcomx::Fact factFromForm(const gedcomx::Fact& base, const std::string& type, const gedcomx::Date& date, const std::string& placeText, const std::string& placeId, const std::string& value) {
		gedcomx::Fact fact = base;
		fact.type = type;
		fact.date = date;
		fact.place.original = placeText;
		fact.place.descriptionId = placeId;
		fact.value = value;
		return fact;
	}
}