#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "name_form.h"

namespace {
	const char* kPrefix = "http://gedcomx.org/Prefix";
	const char* kGiven = "http://gedcomx.org/Given";
	const char* kSurname = "http://gedcomx.org/Surname";
	const char* kSuffix = "http://gedcomx.org/Suffix";

	gedcomx::Name richName() {
		gedcomx::Name n;
		n.title = "Dr";
		n.nickName = "Molly";
		n.callName = "Mary";
		gedcomx::NameForm first;
		first.fullText = "Dr Mary Ann Smith Jr";
		first.parts = { { "Dr", kPrefix },{ "Mary", kGiven },{ "Ann", kGiven },{ "Smith", kSurname },{ "Jr", kSuffix } };
		gedcomx::NameForm second;
		second.fullText = "Mary Smyth (other form)";
		n.nameForms = { first, second };
		return n;
	}

	std::vector<std::string> partValues(const gedcomx::Name& n) {
		std::vector<std::string> out;
		for (const auto& p : n.nameForms[0].parts)
			out.push_back(p.value);
		return out;
	}
}

TEST_CASE("nameValuesOf shows the last Given and the last Surname") {
	const auto v = whp::nameValuesOf(richName());
	CHECK(v.given == "Ann");
	CHECK(v.surname == "Smith");
	CHECK(v.title == "Dr");
	CHECK(v.nickName == "Molly");
	CHECK(v.callName == "Mary");
}

TEST_CASE("A new name gets a Given then a Surname part and a full text") {
	const auto n = whp::nameFromForm(gedcomx::Name{}, { "Mary", "Smith", "", "", "" });
	REQUIRE(n.nameForms.size() == 1);
	CHECK(partValues(n) == std::vector<std::string>{ "Mary", "Smith" });
	CHECK(n.nameForms[0].parts[0].type == kGiven);
	CHECK(n.nameForms[0].parts[1].type == kSurname);
	CHECK(n.nameForms[0].fullText == "Mary Smith");
}

TEST_CASE("An untouched form keeps every part, form and the full text") {
	const auto base = richName();
	const auto n = whp::nameFromForm(base, whp::nameValuesOf(base));
	REQUIRE(n.nameForms.size() == 2);
	CHECK(partValues(n) == std::vector<std::string>{ "Dr", "Mary", "Ann", "Smith", "Jr" });
	CHECK(n.nameForms[0].fullText == "Dr Mary Ann Smith Jr");
	CHECK(n.nameForms[1].fullText == "Mary Smyth (other form)");
}

TEST_CASE("Changing the Given box changes only the last Given part") {
	auto values = whp::nameValuesOf(richName());
	values.given = "Anna";
	const auto n = whp::nameFromForm(richName(), values);
	REQUIRE(n.nameForms.size() == 2);
	CHECK(partValues(n) == std::vector<std::string>{ "Dr", "Mary", "Anna", "Smith", "Jr" });
	CHECK(n.nameForms[0].fullText == "Dr Mary Anna Smith Jr");
	CHECK(n.nameForms[1].fullText == "Mary Smyth (other form)");
}

TEST_CASE("Clearing the Surname box removes only the last Surname part") {
	auto values = whp::nameValuesOf(richName());
	values.surname = "";
	const auto n = whp::nameFromForm(richName(), values);
	CHECK(partValues(n) == std::vector<std::string>{ "Dr", "Mary", "Ann", "Jr" });
}

TEST_CASE("Title, nickname and call name follow the boxes, including when cleared") {
	auto values = whp::nameValuesOf(richName());
	values.title = "";
	values.nickName = "Polly";
	values.callName = "";
	const auto n = whp::nameFromForm(richName(), values);
	CHECK(n.title.empty());
	CHECK(n.nickName == "Polly");
	CHECK(n.callName.empty());
	CHECK(partValues(n).size() == 5);  // the parts did not change
}

TEST_CASE("A name with only a full text keeps it until a box is typed in") {
	gedcomx::Name base;
	gedcomx::NameForm form;
	form.fullText = "Mary the Elder";
	base.nameForms.push_back(form);

	const auto kept = whp::nameFromForm(base, whp::nameValuesOf(base));
	CHECK(kept.nameForms[0].fullText == "Mary the Elder");
	CHECK(kept.nameForms[0].parts.empty());

	const auto typed = whp::nameFromForm(base, { "Mary", "", "", "", "" });
	CHECK(typed.nameForms[0].fullText == "Mary");
	CHECK(typed.nameForms[0].parts.size() == 1);
}

TEST_CASE("nameIsEmpty") {
	CHECK(whp::nameIsEmpty(gedcomx::Name{}));
	gedcomx::Name titled;
	titled.title = "Dr";
	CHECK_FALSE(whp::nameIsEmpty(titled));
	CHECK_FALSE(whp::nameIsEmpty(richName()));
	gedcomx::Name textOnly;
	textOnly.nameForms.push_back(gedcomx::NameForm{ "Mary the Elder",{} });
	CHECK_FALSE(whp::nameIsEmpty(textOnly));
}