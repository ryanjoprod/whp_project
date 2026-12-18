#include <algorithm>

#include "window.h"
#include "id_generator.h"
#include "fact_form.h"
#include "text_format.h"
#include "name_form.h"

#include "gedcomx/type_choices.h"

namespace {
	const char* kFactTypes[] = {
		"http://gedcomx.org/Birth",
		"http://gedcomx.org/Death",
		"http://gedcomx.org/Marriage",
		"http://gedcomx.org/Residence"
	};
	const char* kGenderTypes[] = {
		"http://gedcomx.org/Female",
		"http://gedcomx.org/Male",
		"http://gedcomx.org/Unknown",
		"http://gedcomx.org/Other"
	};
}

gedcomx::TypeChoices Window::typeChoicesFor(const std::string& category, const std::vector<std::string>& builtIns) const {
	static const std::vector<std::string> none;
	auto it = customTypes_.find(category);
	return gedcomx::makeTypeChoices(builtIns, it != customTypes_.end() ? it->second : none);
}

void Window::rememberCustomType(const std::string& category, const std::string& value) {
	const std::string v = gedcomx::trimType(value);
	if (v.empty()) return;
	auto& list = customTypes_[category];
	if (std::find(list.begin(), list.end(), v) != list.end()) return;  // already known
	list.push_back(v);  // shows in the dropdown at once
	pendingCustomTypeSaves_.emplace_back(category, v);  // App saves it 
}

void Window::resetFactForm() {
	editingFactIndex_ = -1;
	factDateBuffer_[0] = factPlaceBuffer_[0] = factTypeCustomBuffer_[0] = factValueBuffer_[0] = '\0';
	factDate_ = gedcomx::Date();
	factPlaceId_.clear();
	selectedFactTypeIndex_ = 0;
}

void Window::resetNameForm() {
	editingNameIndex_ = -1;
	nameGivenBuffer_[0] = nameSurnameBuffer_[0] = '\0';
	nameTitleBuffer_[0] = nameNicknameBuffer_[0] = nameCallNameBuffer_[0] = '\0';
}

void Window::requestNewPersonEditor() {
	personEditorForChild_ = false;
	workingPerson_ = gedcomx::Person{};
	editingExistingPerson_ = false;
	editNames_.clear();
	resetNameForm();

	primaryGivenBuffer_[0] = primarySurnameBuffer_[0] = primaryTitleBuffer_[0] = primaryNicknameBuffer_[0] = primaryCallNameBuffer_[0] = '\0';
	genderIndex_ = 2;

	selectedSourceIndex_ = -1;
	resetFactForm();

	personAttrForm_.reset();

	editingAddressIndex_ = -1;
	addrStateBuffer_[0] = addrCityBuffer_[0] = addrStateBuffer_[0] = addrPostalBuffer_[0] = addrCountryBuffer_[0] = '\0';

	personEventsFor_.clear();
	personEvents_.clear();
	eventPersonNames_.clear();

	showPersonEditor_ = true;
}

void Window::requestEditPersonEditor(const gedcomx::Person& person) {
	personEditorForChild_ = false;
	workingPerson_ = person;
	workingPerson_.id = storage::stripRowKeyPrefix(person.id, person.sourceId);
	editingExistingPerson_ = true;

	primaryGivenBuffer_[0] = primarySurnameBuffer_[0] = primaryTitleBuffer_[0] = primaryNicknameBuffer_[0] = primaryCallNameBuffer_[0] = '\0';
	editNames_.clear();
	resetNameForm();

	if (!person.names.empty()) {
		const whp::NameValues v = whp::nameValuesOf(person.names[0]);
		strncpy_s(primaryGivenBuffer_, v.given.c_str(), _TRUNCATE);
		strncpy_s(primarySurnameBuffer_, v.surname.c_str(), _TRUNCATE);
		strncpy_s(primaryTitleBuffer_, v.title.c_str(), _TRUNCATE);
		strncpy_s(primaryNicknameBuffer_, v.nickName.c_str(), _TRUNCATE);
		strncpy_s(primaryCallNameBuffer_, v.callName.c_str(), _TRUNCATE);

		for (size_t i = 1; i < person.names.size(); ++i) {
			const whp::NameValues av = whp::nameValuesOf(person.names[i]);
			EditableNameEntry entry;
			entry.base = person.names[i];
			strncpy_s(entry.given, av.given.c_str(), _TRUNCATE);
			strncpy_s(entry.surname, av.surname.c_str(), _TRUNCATE);
			strncpy_s(entry.title, av.title.c_str(), _TRUNCATE);
			strncpy_s(entry.nickName, av.nickName.c_str(), _TRUNCATE);
			strncpy_s(entry.callName, av.callName.c_str(), _TRUNCATE);
			editNames_.push_back(entry);
		}
	}

	genderIndex_ = 2;
	if (person.gender) {
		for (int i = 0; i < IM_ARRAYSIZE(kGenderTypes); ++i) {
			if (person.gender->type == kGenderTypes[i]) {
				genderIndex_ = i;
				break;
			}
		}
	}

	selectedSourceIndex_ = -1;  // resolved against knownSources in the top strip
	resetFactForm();

	personAttrForm_.reset();

	editingAddressIndex_ = -1;
	addrStreetBuffer_[0] = addrCityBuffer_[0] = addrStateBuffer_[0] = addrPostalBuffer_[0] = addrCountryBuffer_[0] = '\0';

	personEventsFor_.clear();
	personEvents_.clear();
	eventPersonNames_.clear();
	pendingPersonEventsRequest_ = person.id;  // the row key, as loaded

	showPersonEditor_ = true;
}

void Window::renderPersonEditorTopStrip(const std::vector<gedcomx::SourceDescription>& knownSources) {
	ImGui::InputText("Given", primaryGivenBuffer_, sizeof(primaryGivenBuffer_));
	ImGui::InputText("Surname", primarySurnameBuffer_, sizeof(primarySurnameBuffer_));
	ImGui::InputText("Title", primaryTitleBuffer_, sizeof(primaryTitleBuffer_));
	ImGui::InputText("Nickname", primaryNicknameBuffer_, sizeof(primaryNicknameBuffer_));
	ImGui::InputText("Call Name", primaryCallNameBuffer_, sizeof(primaryCallNameBuffer_));

	if (ImGui::BeginCombo("Gender", genderIndex_ >= 0 && genderIndex_ < IM_ARRAYSIZE(kGenderTypes)
		? gedcomx::formatTypeUri(kGenderTypes[genderIndex_]).c_str() : "")) {
		for (int i = 0; i < IM_ARRAYSIZE(kGenderTypes); ++i) {
			std::string label = gedcomx::formatTypeUri(kGenderTypes[i]);
			if (ImGui::Selectable(label.c_str(), i == genderIndex_)) genderIndex_ = i;
		}
		ImGui::EndCombo();
	}

	ImGui::Spacing();
	ImGui::Text("Source");

	if (selectedSourceIndex_ < 0 && !workingPerson_.sourceId.empty()) {
		for (int i = 0; i < (int)knownSources.size(); ++i) {
			if (knownSources[i].id == workingPerson_.sourceId) {
				selectedSourceIndex_ = i;
				break;
			}
		}
	}

	ImGui::BeginDisabled(editingExistingPerson_ || personEditorForChild_);
	if (ImGui::BeginCombo("##EditSourceCombo",
		selectedSourceIndex_ >= 0 && selectedSourceIndex_ < (int)knownSources.size()
		? knownSources[selectedSourceIndex_].primaryTitle().c_str() : "Select a source...")) {
		renderSelectableList<gedcomx::SourceDescription>(
			knownSources, &selectedSourceIndex_,
			[](const gedcomx::SourceDescription& s) { return s.primaryTitle(); },
			[](const gedcomx::SourceDescription& s) { return s.id; }
		);
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	if (ImGui::Button("+ New Source"))
		openSourceEditor(SourceEditorOwner::PersonEditor, nullptr);
	ImGui::EndDisabled();

	// Editing the selected source stays available even when the picker above is locked
	ImGui::SameLine();
	const bool haveSource = selectedSourceIndex_ >= 0 && selectedSourceIndex_ < (int)knownSources.size();
	ImGui::BeginDisabled(!haveSource);
	if (ImGui::Button("Edit Source"))
		openSourceEditor(SourceEditorOwner::PersonEditor, &knownSources[selectedSourceIndex_]);
	ImGui::EndDisabled();

	renderSourceEditor(SourceEditorOwner::PersonEditor);  // renders inside this popup, like the Citation Editor

	if (!pendingAutoSelectSourceId_.empty()) {
		for (int i = 0; i < (int)knownSources.size(); ++i) {
			if (knownSources[i].id == pendingAutoSelectSourceId_) {
				selectedSourceIndex_ = i;
				pendingAutoSelectSourceId_.clear();
				break;
			}
		}
	}

	if (editingExistingPerson_) {
		ImGui::Spacing();
		ImGui::TextDisabled("ID: %s", workingPerson_.id.c_str());
	}
}

void Window::renderPersonEditorNamesTab() {
	for (int i = 0; i < (int)editNames_.size(); ++i) {
		ImGui::PushID(i);
		const auto& name = editNames_[i];
		// ImGui::BulletText("%s", whp::joinNonEmpty({ name.given, name.surname }, " ").c_str());
		std::string label = whp::joinNonEmpty({ name.given, name.surname }, " ");
		if (label.empty() && !name.base.nameForms.empty())
			label = name.base.nameForms[0].fullText;
		if (label.empty())
			label = whp::joinNonEmpty({ name.title, name.nickName, name.callName }, " ");
		ImGui::BulletText("%s", label.c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Edit")) {
			editingNameIndex_ = i;
			strncpy_s(nameGivenBuffer_, name.given, _TRUNCATE);
			strncpy_s(nameSurnameBuffer_, name.surname, _TRUNCATE);
			strncpy_s(nameTitleBuffer_, name.title, _TRUNCATE);
			strncpy_s(nameNicknameBuffer_, name.nickName, _TRUNCATE);
			strncpy_s(nameCallNameBuffer_, name.callName, _TRUNCATE);
		}
		ImGui::SameLine();
		bool removed = false;
		if (ImGui::SmallButton("Remove")) {
			editNames_.erase(editNames_.begin() + i);
			if (editingNameIndex_ == i) resetNameForm();
			else if (editingNameIndex_ > i) --editingNameIndex_;
			removed = true;
		}
		ImGui::PopID();
		if (removed) break;
	}

	ImGui::Separator();
	ImGui::Text(editingNameIndex_ >= 0 ? "Edit Name" : "Add Name");
	ImGui::InputText("Given", nameGivenBuffer_, sizeof(nameGivenBuffer_));
	ImGui::InputText("Surname", nameSurnameBuffer_, sizeof(nameSurnameBuffer_));
	ImGui::InputText("Title", nameTitleBuffer_, sizeof(nameTitleBuffer_));
	ImGui::InputText("Nickname", nameNicknameBuffer_, sizeof(nameNicknameBuffer_));
	ImGui::InputText("Call Name", nameCallNameBuffer_, sizeof(nameCallNameBuffer_));

	const bool empty = nameGivenBuffer_[0] == '\0' && nameSurnameBuffer_[0] == '\0' && nameTitleBuffer_[0] == '\0' && nameNicknameBuffer_[0] == '\0' && nameCallNameBuffer_[0] == '\0';
	ImGui::BeginDisabled(empty);
	if (ImGui::Button(editingNameIndex_ >= 0 ? "Update Name" : "Add Name")) {
		EditableNameEntry entry;
		if (editingNameIndex_ >= 0) entry = editNames_[editingNameIndex_];  // keeps the base and the fields the form does not show
		strncpy_s(entry.given, nameGivenBuffer_, _TRUNCATE);
		strncpy_s(entry.surname, nameSurnameBuffer_, _TRUNCATE);
		strncpy_s(entry.title, nameTitleBuffer_, _TRUNCATE);
		strncpy_s(entry.nickName, nameNicknameBuffer_, _TRUNCATE);
		strncpy_s(entry.callName, nameCallNameBuffer_, _TRUNCATE);
		if (editingNameIndex_ >= 0) editNames_[editingNameIndex_] = entry;
		else editNames_.push_back(entry);
		resetNameForm();
	}
	ImGui::EndDisabled();

	if (editingNameIndex_ >= 0) {
		ImGui::SameLine();
		if (ImGui::Button("Cancel Edit")) resetNameForm();
	}
}

void Window::renderPersonEditorFactsTab() {
	const std::vector<std::string> builtIns(std::begin(kFactTypes), std::end(kFactTypes));
	const gedcomx::TypeChoices choices = typeChoicesFor("person_fact", builtIns);
	if (selectedFactTypeIndex_ < 0 || selectedFactTypeIndex_ > choices.customEntryIndex())
		selectedFactTypeIndex_ = 0;  // the list can shrink (a type deleted later)

	for (int i = 0; i < (int)workingPerson_.facts.size(); ++i) {
		ImGui::PushID(i);
		const auto& fact = workingPerson_.facts[i];
		ImGui::BulletText("%s", factSummary(fact).c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Edit")) {
			editingFactIndex_ = i;
			selectedFactTypeIndex_ = gedcomx::indexOfType(choices, fact.type);
			strncpy_s(factTypeCustomBuffer_, fact.type.c_str(), sizeof(factTypeCustomBuffer_) - 1);
			strncpy_s(factDateBuffer_, fact.date.original.c_str(), sizeof(factDateBuffer_) - 1);
			strncpy_s(factPlaceBuffer_, fact.place.original.c_str(), sizeof(factPlaceBuffer_) - 1);
			strncpy_s(factValueBuffer_, fact.value.c_str(), _TRUNCATE);
			factDate_ = fact.date;  // the whole date: formal form, calendar, quality and sort value
			factPlaceId_ = fact.place.descriptionId;
		}
		ImGui::SameLine();
		bool removed = false;
		if (ImGui::SmallButton("Remove")) {
			workingPerson_.facts.erase(workingPerson_.facts.begin() + i);
			if (editingFactIndex_ == i) editingFactIndex_ = -1;
			else if (editingFactIndex_ > i) --editingFactIndex_;
			removed = true;
		}
		ImGui::PopID();
		if (removed) break;
	}

	ImGui::Separator();
	ImGui::Text(editingFactIndex_ >= 0 ? "Edit Fact" : "Add Fact");
	auto typeLabel = [&](int i) {
		return i < choices.customEntryIndex() ? gedcomx::formatTypeUri(choices.values[i]) : std::string("Custom...");
	};
	if (ImGui::BeginCombo("Type", typeLabel(selectedFactTypeIndex_).c_str())) {
		for (int i = 0; i < choices.count(); ++i)
			if (ImGui::Selectable(typeLabel(i).c_str(), i == selectedFactTypeIndex_))
				selectedFactTypeIndex_ = i;
		ImGui::EndCombo();
	}
	const bool isCustomType = selectedFactTypeIndex_ == choices.customEntryIndex();
	if (isCustomType)
		ImGui::InputText("Custom Type", factTypeCustomBuffer_, sizeof(factTypeCustomBuffer_));

	// the words can be typed (a text-only date); "..." opens the Date editor for the structured form
	if (renderDateInput("factDate", factDate_, factDateBuffer_, sizeof(factDateBuffer_), ImGui::CalcItemWidth()))
		openDateEditor(DateEditorTarget::PersonFact, factDate_);
	ImGui::SameLine();
	ImGui::TextUnformatted("Date");

	ImGui::InputText("Place", factPlaceBuffer_, sizeof(factPlaceBuffer_));  // what the source says
	if (renderPlacePicker("##factPlace", factPlaceId_, nullptr, ImGui::CalcItemWidth() - 60.0f)) {
		if (factPlaceBuffer_[0] == '\0')
			strncpy_s(factPlaceBuffer_, placeTitleById(factPlaceId_).c_str(), _TRUNCATE);
	}
	applyPendingPlaceLink(PlaceEditorOwner::Person, factPlaceId_, factPlaceBuffer_, sizeof(factPlaceBuffer_));
	ImGui::SameLine(0.0f, 4.0f);
	ImGui::BeginDisabled(factPlaceId_.empty());
	if (ImGui::SmallButton("Unlink")) factPlaceId_.clear();
	ImGui::EndDisabled();
	ImGui::SameLine(0.0f, 4.0f);
	if (ImGui::SmallButton("New...")) openPlaceEditor(PlaceEditorOwner::Person, nullptr);
	ImGui::SameLine();
	ImGui::TextUnformatted("Linked place");
	ImGui::InputText("Value", factValueBuffer_, sizeof(factValueBuffer_));

	const std::string customText = gedcomx::trimType(factTypeCustomBuffer_);
	const bool noCustomType = isCustomType && customText.empty();
	ImGui::BeginDisabled(noCustomType);
	if (ImGui::Button(editingFactIndex_ >= 0 ? "Update Fact" : "Add Fact")) {
		gedcomx::Fact base = editingFactIndex_ >= 0 ? workingPerson_.facts[editingFactIndex_] : gedcomx::Fact{};  // keeps id, value, conclusion
		std::string chosenType = customText;
		if (isCustomType) {
			const std::string builtIn = gedcomx::findBuiltIn(builtIns, customText);
			if (!builtIn.empty()) chosenType = builtIn;  // typed a standard type: use the standard value
			else rememberCustomType("person_fact", customText);  // genuinely new: save it
		}
		const std::string factType = isCustomType ? chosenType : choices.values[selectedFactTypeIndex_];
		gedcomx::Fact fact = whp::factFromForm(base, factType, factDate_, factPlaceBuffer_, factPlaceId_, factValueBuffer_);

		if (editingFactIndex_ >= 0) {
			workingPerson_.facts[editingFactIndex_] = fact;
		}
		else {
			fact.id = idgen::generateLocalId("F_");
			workingPerson_.facts.push_back(fact);
		}

		resetFactForm();
	}
	ImGui::EndDisabled();

	if (editingFactIndex_ >= 0) {
		ImGui::SameLine();
		if (ImGui::Button("Cancel Edit")) {
			resetFactForm();
		}
	}
}

void Window::renderPersonEditorCitationsTab(const std::vector<gedcomx::SourceDescription>& knownSources) {
	renderCitationRefs(CitationEditorOwner::Person, workingPerson_.conclusion.sources, knownSources);
}

void Window::renderPersonEditorAttributesTab() {
	renderAttributesList(workingPerson_.attributes, personAttrForm_);
}

void Window::renderAttributesList(std::vector<gedcomx::Attribute>& attributes, AttributesForm& form) {
	for (int i = 0; i < (int)attributes.size(); ++i) {
		ImGui::PushID(i);
		const auto& attr = attributes[i];
		ImGui::BulletText("%s: %s", attr.type.c_str(), attr.value.c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Edit")) {
			form.editingIndex = i;
			strncpy_s(form.type, attr.type.c_str(), _TRUNCATE);
			strncpy_s(form.value, attr.value.c_str(), _TRUNCATE);
		}
		ImGui::SameLine();
		bool removed = false;
		if (ImGui::SmallButton("Remove")) {
			attributes.erase(attributes.begin() + i);
			if (form.editingIndex == i) form.reset();
			else if (form.editingIndex > i) --form.editingIndex;
			removed = true;
		}
		ImGui::PopID();
		if (removed) break;
	}

	ImGui::Separator();
	ImGui::Text(form.editingIndex >= 0 ? "Edit Attribute" : "Add Attribute");
	ImGui::InputText("Type", form.type, sizeof(form.type));
	ImGui::InputText("Value", form.value, sizeof(form.value));

	bool empty = form.type[0] == '\0' || form.value[0] == '\0';
	ImGui::BeginDisabled(empty);
	if (ImGui::Button(form.editingIndex >= 0 ? "Update Attribute" : "Add Attribute")) {
		gedcomx::Attribute attr;
		attr.type = form.type;
		attr.value = form.value;

		if (form.editingIndex >= 0) {
			attr.id = attributes[form.editingIndex].id;
			attributes[form.editingIndex] = attr;
		}
		else {
			attr.id = idgen::generateLocalId("AT_");
			attributes.push_back(attr);
		}

		form.reset();
	}													
	ImGui::EndDisabled();

	if (form.editingIndex >= 0) {
		ImGui::SameLine();
		if (ImGui::Button("Cancel Edit")) {
			form.reset(); 
		}
	}
}

void Window::renderPersonEditorAddressesTab() {
	for (int i = 0; i < (int)workingPerson_.addresses.size(); ++i) {
		ImGui::PushID(i);
		const auto& addr = workingPerson_.addresses[i];
		ImGui::BulletText("%s", whp::addressSummary(addr).c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Edit")) {
			editingAddressIndex_ = i;
			strncpy_s(addrStreetBuffer_, addr.street.c_str(), sizeof(addrStreetBuffer_) - 1);
			strncpy_s(addrCityBuffer_, addr.city.c_str(), sizeof(addrCityBuffer_) - 1);
			strncpy_s(addrStateBuffer_, addr.stateOrProvince.c_str(), sizeof(addrStateBuffer_) - 1);
			strncpy_s(addrPostalBuffer_, addr.postalCode.c_str(), sizeof(addrPostalBuffer_) - 1);
			strncpy_s(addrCountryBuffer_, addr.country.c_str(), sizeof(addrCountryBuffer_) - 1);
		}
		ImGui::SameLine();
		bool removed = false;
		if (ImGui::SmallButton("Remove")) {
			workingPerson_.addresses.erase(workingPerson_.addresses.begin() + i);
			if (editingAddressIndex_ == i) editingAddressIndex_ = -1;
			else if (editingAddressIndex_ > i) --editingAddressIndex_;
			removed = true;
		}
		ImGui::PopID();
		if (removed) break;
	}

	ImGui::Separator();
	ImGui::Text(editingAddressIndex_ >= 0 ? "Edit Address" : "Add Address");
	ImGui::InputText("Street", addrStreetBuffer_, sizeof(addrStreetBuffer_));
	ImGui::InputText("City", addrCityBuffer_, sizeof(addrCityBuffer_));
	ImGui::InputText("State/Province", addrStateBuffer_, sizeof(addrStateBuffer_));
	ImGui::InputText("Postal Code", addrPostalBuffer_, sizeof(addrPostalBuffer_));
	ImGui::InputText("Country", addrCountryBuffer_, sizeof(addrCountryBuffer_));

	bool empty = addrCityBuffer_[0] == '\0' && addrCountryBuffer_[0] == '\0';
	ImGui::BeginDisabled(empty);
	if (ImGui::Button(editingAddressIndex_ >= 0 ? "Update Address" : "Add Address")) {
		gedcomx::Address addr;
		addr.street = addrStreetBuffer_;
		addr.city = addrCityBuffer_;
		addr.stateOrProvince = addrStateBuffer_;
		addr.postalCode = addrPostalBuffer_;
		addr.country = addrCountryBuffer_;

		if (editingAddressIndex_ >= 0) {
			addr.id = workingPerson_.addresses[editingAddressIndex_].id;
			workingPerson_.addresses[editingAddressIndex_] = addr;
		}
		else {
			addr.id = idgen::generateLocalId("AD_");
			workingPerson_.addresses.push_back(addr);
		}

		editingAddressIndex_ = -1;
		addrStreetBuffer_[0] = addrCityBuffer_[0] = addrStateBuffer_[0] = addrPostalBuffer_[0] = addrCountryBuffer_[0] = '\0';
	}
	ImGui::EndDisabled();

	if (editingAddressIndex_ >= 0) {
		ImGui::SameLine();
		if (ImGui::Button("Cancel Edit")) {
			editingAddressIndex_ = -1;
			addrStreetBuffer_[0] = addrCityBuffer_[0] = addrStateBuffer_[0] = addrPostalBuffer_[0] = addrCountryBuffer_[0] = '\0';
		}
	}
}

void Window::renderPersonEditor(const std::vector<gedcomx::SourceDescription>& knownSources) {
	if (showPersonEditor_ && !ImGui::IsPopupOpen("Person Editor")) {
		ImGui::OpenPopup("Person Editor");
	}

	ImGui::SetNextWindowSize(ImVec2(480, 520), ImGuiCond_FirstUseEver);
	if (beginModal("Person Editor", &showPersonEditor_)) {
		renderPersonEditorTopStrip(knownSources);
		ImGui::Separator();

		if (ImGui::BeginTabBar("PersonEditorTabs")) {
			if (ImGui::BeginTabItem("Facts")) {
				renderPersonEditorFactsTab();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Events")) {
				renderPersonEditorEventsTab();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Names")) {
				renderPersonEditorNamesTab();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Citations")) {
				renderPersonEditorCitationsTab(knownSources);
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Attributes")) {
				renderPersonEditorAttributesTab();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Addresses")) {
				renderPersonEditorAddressesTab();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}

		renderCitationEditor(CitationEditorOwner::Person, knownSources);
		renderPlaceEditor(PlaceEditorOwner::Person, knownSources);
		if (auto picked = renderDateEditor(DateEditorTarget::PersonFact)) {
			factDate_ = *picked;
			strncpy_s(factDateBuffer_, picked->original.c_str(), _TRUNCATE);
		}

		renderEventEditor(knownSources);  // in this order: the picker opens the editor on a later frame
		renderExistinEventPicker();

		ImGui::Separator();
		bool noSource = selectedSourceIndex_ < 0 || selectedSourceIndex_ >= (int)knownSources.size();
		bool noName = primaryGivenBuffer_[0] == '\0' && primarySurnameBuffer_[0] == '\0';

		ImGui::BeginDisabled(noSource || noName);
		if (ImGui::Button("Save")) {
			gedcomx::Person result = workingPerson_;
			result.sourceId = knownSources[selectedSourceIndex_].id;
			result.id = editingExistingPerson_ ? workingPerson_.id : idgen::generateLocalId("P_");

			if (genderIndex_ >= 0 && genderIndex_ < IM_ARRAYSIZE(kGenderTypes))
				result.gender = gedcomx::Gender{ kGenderTypes[genderIndex_] };

			result.names.clear();

			const gedcomx::Name primaryBase = workingPerson_.names.empty() ? gedcomx::Name{} : workingPerson_.names[0];
			result.names.push_back(whp::nameFromForm(primaryBase, { primaryGivenBuffer_, primarySurnameBuffer_, primaryTitleBuffer_, primaryNicknameBuffer_, primaryCallNameBuffer_ }));

			for (const auto& n : editNames_) {
				gedcomx::Name name = whp::nameFromForm(n.base, { n.given, n.surname, n.title, n.nickName, n.callName });
				if (!whp::nameIsEmpty(name)) result.names.push_back(name);
			}

			if (personEditorForChild_) {
				StagedChild sc;
				sc.person = result;
				sc.person.id = result.sourceId + ":" + result.id;  // staged people use row-key ids, like search results
				sc.isNew = true;
				stagedChildren_.push_back(std::move(sc));
				personEditorForChild_ = false;
			}
			else {
				personEditResult_ = std::make_pair(result, result.sourceId);
			}
			showPersonEditor_ = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndDisabled();

		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			showPersonEditor_ = false;
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}

	if (!showPersonEditor_) personEditorForChild_ = false;
}

std::optional<std::pair<gedcomx::Person, std::string>> Window::consumePersonEditResult() {
	auto result = personEditResult_;
	personEditResult_.reset();

	return result;
}

void Window::requestNewChildPersonEditor() {
	requestNewPersonEditor();
	workingPerson_.sourceId = relationshipSourceId_;  // the top strip resolves this
	personEditorForChild_ = true;  // we lock the picker below
}