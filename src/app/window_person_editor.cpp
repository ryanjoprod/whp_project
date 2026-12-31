#include <algorithm>
#include <string>

#include "fact_form.h"
#include "id_generator.h"
#include "name_form.h"
#include "text_format.h"
#include "window.h"

#include "type_choices.h"

namespace {
const char *kFactTypes[] = {
    "http://gedcomx.org/Birth", "http://gedcomx.org/Death",
    "http://gedcomx.org/Marriage", "http://gedcomx.org/Residence"};
const char *kGenderTypes[] = {
    "http://gedcomx.org/Female", "http://gedcomx.org/Male",
    "http://gedcomx.org/Unknown", "http://gedcomx.org/Other"};
} // namespace

whp::TypeChoices
Window::typeChoicesFor(const std::string &category,
                       const std::vector<std::string> &builtIns) const {
  static const std::vector<std::string> none;
  auto it = customTypes_.find(category);
  return whp::makeTypeChoices(builtIns,
                              it != customTypes_.end() ? it->second : none);
}

void Window::rememberCustomType(const std::string &category,
                                const std::string &value) {
  const std::string v = whp::trimType(value);
  if (v.empty())
    return;
  auto &list = customTypes_[category];
  if (std::find(list.begin(), list.end(), v) != list.end())
    return;          // already known
  list.push_back(v); // shows in the dropdown at once
  pendingCustomTypeSaves_.emplace_back(category, v); // App saves it
}

void Window::resetFactForm() {
  factNotes_.clear();
  editingFactIndex_ = -1;
  factDateBuffer_[0] = factPlaceBuffer_[0] = factTypeBuffer_[0] =
      factValueBuffer_[0] = '\0';
  factDate_ = gedcomx::Date();
  factPlaceId_.clear();
}

void Window::resetNameForm() {
  editingNameIndex_ = -1;
  nameGivenBuffer_[0] = nameSurnameBuffer_[0] = '\0';
  nameTitleBuffer_[0] = nameNicknameBuffer_[0] = nameCallNameBuffer_[0] = '\0';
}

void Window::loadEditorGroups(const std::string &personKey) {
  editGroupsBefore_.clear();
  const auto it = addedToGroups_.find(personKey);
  if (it != addedToGroups_.end())
    editGroupsBefore_.insert(it->second.begin(), it->second.end());
  editGroups_ = editGroupsBefore_;
}

void Window::renderPersonEditorGroupsTab() {
  if (personEditorForChild_) {
    ImGui::TextDisabled("Save the child first, then edit them to add groups.");
    return;
  }
  if (peopleGroups_.empty()) {
    ImGui::TextDisabled("This project has no people groups yet.");
    return;
  }

  const std::string personKey =
      editingExistingPerson_ ? workingPerson_.sourceId + ":" + workingPerson_.id
                             : "";
  const auto member = personGroups_.find(
      personKey); // everyone in a group, however they got there

  for (const auto &group : peopleGroups_) {
    ImGui::PushID(static_cast<int>(group.id));

    // A member without being added by hand: ticked and locked
    const char *why = nullptr;
    if (editGroupsBefore_.count(group.id) == 0) {
      if (!personKey.empty() && group.founderKey == personKey)
        why = "founder";
      else if (member != personGroups_.end() &&
               std::find(member->second.begin(), member->second.end(),
                         group.id) != member->second.end())
        why = "by descent or a linked record";
    }

    bool ticked = why != nullptr || editGroups_.count(group.id) > 0;
    ImGui::BeginDisabled(why != nullptr);
    if (ImGui::Checkbox(group.name.c_str(), &ticked)) {
      if (ticked)
        editGroups_.insert(group.id);
      else
        editGroups_.erase(group.id);
    }
    ImGui::EndDisabled();

    if (why) {
      ImGui::SameLine();
      ImGui::TextDisabled("(%s)", why);
    }
    ImGui::PopID();
  }
}

void Window::requestNewPersonEditor() {
  personEditorForChild_ = false;
  workingPerson_ = gedcomx::Person{};
  workingPerson_.sourceId = layerSourceId(); // the top strip resolves this
  editingExistingPerson_ = false;
  editNames_.clear();
  resetNameForm();

  primaryGivenBuffer_[0] = primarySurnameBuffer_[0] = primaryTitleBuffer_[0] =
      primaryNicknameBuffer_[0] = primaryCallNameBuffer_[0] = '\0';
  genderIndex_ = 2;

  selectedSourceIndex_ = -1;
  resetFactForm();

  personAttrForm_.reset();
  personNotes_.clear();

  editingAddressIndex_ = -1;
  addrStreetBuffer_[0] = addrCityBuffer_[0] = addrStateBuffer_[0] =
      addrPostalBuffer_[0] = addrCountryBuffer_[0] = '\0';

  personEventsFor_.clear();
  personEvents_.clear();
  eventPersonNames_.clear();

  loadEditorGroups(""); // a new person is in no group
  showPersonEditor_ = true;
}

void Window::requestEditPersonEditor(const gedcomx::Person &person) {
  personEditorForChild_ = false;
  workingPerson_ = person;
  workingPerson_.id = storage::stripRowKeyPrefix(person.id, person.sourceId);
  editingExistingPerson_ = true;

  primaryGivenBuffer_[0] = primarySurnameBuffer_[0] = primaryTitleBuffer_[0] =
      primaryNicknameBuffer_[0] = primaryCallNameBuffer_[0] = '\0';
  editNames_.clear();
  resetNameForm();

  if (!person.names.empty()) {
    const whp::NameValues v = whp::nameValuesOf(person.names[0]);
    whp::copyToBuffer(primaryGivenBuffer_, v.given.c_str());
    whp::copyToBuffer(primarySurnameBuffer_, v.surname.c_str());
    whp::copyToBuffer(primaryTitleBuffer_, v.title.c_str());
    whp::copyToBuffer(primaryNicknameBuffer_, v.nickName.c_str());
    whp::copyToBuffer(primaryCallNameBuffer_, v.callName.c_str());

    for (size_t i = 1; i < person.names.size(); ++i) {
      const whp::NameValues av = whp::nameValuesOf(person.names[i]);
      EditableNameEntry entry;
      entry.base = person.names[i];
      whp::copyToBuffer(entry.given, av.given.c_str());
      whp::copyToBuffer(entry.surname, av.surname.c_str());
      whp::copyToBuffer(entry.title, av.title.c_str());
      whp::copyToBuffer(entry.nickName, av.nickName.c_str());
      whp::copyToBuffer(entry.callName, av.callName.c_str());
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

  selectedSourceIndex_ = -1; // resolved against knownSources in the top strip
  resetFactForm();

  personAttrForm_.reset();
  fillEditableNotes(personNotes_, person.conclusion.notes);

  editingAddressIndex_ = -1;
  addrStreetBuffer_[0] = addrCityBuffer_[0] = addrStateBuffer_[0] =
      addrPostalBuffer_[0] = addrCountryBuffer_[0] = '\0';

  personEventsFor_.clear();
  personEvents_.clear();
  eventPersonNames_.clear();
  pendingPersonEventsRequest_ = person.id; // the row key, as loaded
  loadEditorGroups(person.id);

  showPersonEditor_ = true;
}

void Window::renderPersonEditorTopStrip(
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  ImGui::InputText("Given", primaryGivenBuffer_, sizeof(primaryGivenBuffer_));
  ImGui::InputText("Surname", primarySurnameBuffer_,
                   sizeof(primarySurnameBuffer_));
  ImGui::InputText("Title", primaryTitleBuffer_, sizeof(primaryTitleBuffer_));
  ImGui::InputText("Nickname", primaryNicknameBuffer_,
                   sizeof(primaryNicknameBuffer_));
  ImGui::InputText("Call Name", primaryCallNameBuffer_,
                   sizeof(primaryCallNameBuffer_));

  if (ImGui::BeginCombo(
          "Gender",
          genderIndex_ >= 0 && genderIndex_ < IM_ARRAYSIZE(kGenderTypes)
              ? gedcomx::formatTypeUri(kGenderTypes[genderIndex_]).c_str()
              : "")) {
    for (int i = 0; i < IM_ARRAYSIZE(kGenderTypes); ++i) {
      std::string label = gedcomx::formatTypeUri(kGenderTypes[i]);
      if (ImGui::Selectable(label.c_str(), i == genderIndex_))
        genderIndex_ = i;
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

  const bool picked = selectedSourceIndex_ >= 0 &&
                      selectedSourceIndex_ < (int)knownSources.size();
  // Locked on a source layer too: anyone saved elsewhere would not be in the
  // view
  const bool onLayer =
      picked && knownSources[selectedSourceIndex_].id == layerSourceId();
  ImGui::BeginDisabled(editingExistingPerson_ || personEditorForChild_ ||
                       onLayer);
  const std::string sourceLabel =
      picked ? knownSources[selectedSourceIndex_].primaryTitle()
             : "Select a source...";
  if (ImGui::Button((sourceLabel + "##personSource").c_str(),
                    ImVec2(ImGui::CalcItemWidth(), 0.0f)))
    openSourcePicker(SourcePickerOwner::Person,
                     picked ? knownSources[selectedSourceIndex_].id : "");
  ImGui::SameLine();
  if (ImGui::Button("+ New Source"))
    openSourceEditor(SourceEditorOwner::PersonEditor, nullptr);
  ImGui::EndDisabled();

  // Editing the selected source stays available even when the picker above is
  // locked
  ImGui::SameLine();
  const bool haveSource = selectedSourceIndex_ >= 0 &&
                          selectedSourceIndex_ < (int)knownSources.size();
  ImGui::BeginDisabled(!haveSource);
  if (ImGui::Button("Edit Source"))
    openSourceEditor(SourceEditorOwner::PersonEditor,
                     &knownSources[selectedSourceIndex_]);
  ImGui::EndDisabled();

  renderSourceEditor(
      SourceEditorOwner::PersonEditor); // renders inside this popup, like the
                                        // Citation Editor

  if (auto choice =
          renderSourcePicker(SourcePickerOwner::Person, knownSources)) {
    for (int i = 0; i < (int)knownSources.size(); ++i)
      if (knownSources[i].id == choice->sourceId)
        selectedSourceIndex_ = i;
  }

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
    const auto &name = editNames_[i];
    // ImGui::BulletText("%s", whp::joinNonEmpty({ name.given, name.surname }, "
    // ").c_str());
    std::string label = whp::joinNonEmpty({name.given, name.surname}, " ");
    if (label.empty() && !name.base.nameForms.empty())
      label = name.base.nameForms[0].fullText;
    if (label.empty())
      label =
          whp::joinNonEmpty({name.title, name.nickName, name.callName}, " ");
    ImGui::BulletText("%s", label.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Edit")) {
      editingNameIndex_ = i;
      whp::copyToBuffer(nameGivenBuffer_, name.given);
      whp::copyToBuffer(nameSurnameBuffer_, name.surname);
      whp::copyToBuffer(nameTitleBuffer_, name.title);
      whp::copyToBuffer(nameNicknameBuffer_, name.nickName);
      whp::copyToBuffer(nameCallNameBuffer_, name.callName);
    }
    ImGui::SameLine();
    bool removed = false;
    if (ImGui::SmallButton("Remove")) {
      editNames_.erase(editNames_.begin() + i);
      if (editingNameIndex_ == i)
        resetNameForm();
      else if (editingNameIndex_ > i)
        --editingNameIndex_;
      removed = true;
    }
    ImGui::PopID();
    if (removed)
      break;
  }

  ImGui::Separator();
  ImGui::Text(editingNameIndex_ >= 0 ? "Edit Name" : "Add Name");
  ImGui::InputText("Given", nameGivenBuffer_, sizeof(nameGivenBuffer_));
  ImGui::InputText("Surname", nameSurnameBuffer_, sizeof(nameSurnameBuffer_));
  ImGui::InputText("Title", nameTitleBuffer_, sizeof(nameTitleBuffer_));
  ImGui::InputText("Nickname", nameNicknameBuffer_,
                   sizeof(nameNicknameBuffer_));
  ImGui::InputText("Call Name", nameCallNameBuffer_,
                   sizeof(nameCallNameBuffer_));

  const bool empty =
      nameGivenBuffer_[0] == '\0' && nameSurnameBuffer_[0] == '\0' &&
      nameTitleBuffer_[0] == '\0' && nameNicknameBuffer_[0] == '\0' &&
      nameCallNameBuffer_[0] == '\0';
  ImGui::BeginDisabled(empty);
  if (ImGui::Button(editingNameIndex_ >= 0 ? "Update Name" : "Add Name")) {
    EditableNameEntry entry;
    if (editingNameIndex_ >= 0)
      entry = editNames_[editingNameIndex_]; // keeps the base and the fields
                                             // the form does not show
    whp::copyToBuffer(entry.given, nameGivenBuffer_);
    whp::copyToBuffer(entry.surname, nameSurnameBuffer_);
    whp::copyToBuffer(entry.title, nameTitleBuffer_);
    whp::copyToBuffer(entry.nickName, nameNicknameBuffer_);
    whp::copyToBuffer(entry.callName, nameCallNameBuffer_);
    if (editingNameIndex_ >= 0)
      editNames_[editingNameIndex_] = entry;
    else
      editNames_.push_back(entry);
    resetNameForm();
  }
  ImGui::EndDisabled();

  if (editingNameIndex_ >= 0) {
    ImGui::SameLine();
    if (ImGui::Button("Cancel Edit"))
      resetNameForm();
  }
}

void Window::renderPersonEditorFactsTab() {
  const std::vector<std::string> builtIns(std::begin(kFactTypes),
                                          std::end(kFactTypes));
  const whp::TypeChoices choices = typeChoicesFor("person_fact", builtIns);

  for (int i = 0; i < (int)workingPerson_.facts.size(); ++i) {
    ImGui::PushID(i);
    const auto &fact = workingPerson_.facts[i];
    ImGui::BulletText("%s", factSummary(fact).c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Edit")) {
      editingFactIndex_ = i;
      whp::copyToBuffer(factTypeBuffer_,
                        gedcomx::formatTypeUri(fact.type).c_str());
      whp::copyToBuffer(factDateBuffer_, fact.date.original.c_str());
      whp::copyToBuffer(factPlaceBuffer_, fact.place.original.c_str());
      whp::copyToBuffer(factValueBuffer_, fact.value.c_str());
      factDate_ = fact.date; // the whole date: formal form, calendar, quality
                             // and sort value
      factPlaceId_ = fact.place.descriptionId;
      fillEditableNotes(factNotes_, fact.conclusion.notes);
    }
    ImGui::SameLine();
    bool removed = false;
    if (ImGui::SmallButton("Remove")) {
      workingPerson_.facts.erase(workingPerson_.facts.begin() + i);
      if (editingFactIndex_ == i)
        editingFactIndex_ = -1;
      else if (editingFactIndex_ > i)
        --editingFactIndex_;
      removed = true;
    }
    ImGui::PopID();
    if (removed)
      break;
  }

  ImGui::Separator();
  ImGui::Text(editingFactIndex_ >= 0 ? "Edit Fact" : "Add Fact");

  renderSuggestInput("##factType", factTypeBuffer_, sizeof(factTypeBuffer_),
                     whp::typeLabels(choices), ImGui::CalcItemWidth());
  ImGui::SameLine();
  ImGui::TextUnformatted("Type");

  // the words can be typed (a text-only date); "..." opens the Date editor for
  // the structured form
  if (renderDateInput("factDate", factDate_, factDateBuffer_,
                      sizeof(factDateBuffer_), ImGui::CalcItemWidth()))
    openDateEditor(DateEditorTarget::PersonFact, factDate_);
  ImGui::SameLine();
  ImGui::TextUnformatted("Date");

  if (renderPlaceInput("factPlace", factPlaceBuffer_, sizeof(factPlaceBuffer_),
                       ImGui::CalcItemWidth()))
    openPlaceChooser(PlaceEditorOwner::Person, factPlaceId_);
  ImGui::SameLine();
  ImGui::TextUnformatted("Place");
  if (!factPlaceId_.empty())
    ImGui::TextDisabled("Linked: %s", placeTitleById(factPlaceId_).c_str());

  ImGui::InputText("Value", factValueBuffer_, sizeof(factValueBuffer_));
  ImGui::TextUnformatted("Fact Notes");
  renderEditableNotes(factNotes_);

  const bool noType = whp::trimType(factTypeBuffer_).empty();
  ImGui::BeginDisabled(noType);
  if (ImGui::Button(editingFactIndex_ >= 0 ? "Update Fact" : "Add Fact")) {
    gedcomx::Fact base = editingFactIndex_ >= 0
                             ? workingPerson_.facts[editingFactIndex_]
                             : gedcomx::Fact{}; // keeps id, value, conclusion
    const std::string factType =
        whp::typeFromText(builtIns, factTypeBuffer_, base.type);
    if (whp::findBuiltIn(builtIns, factType).empty())
      rememberCustomType("person_fact", factType); // genuinely new: save it
    gedcomx::Fact fact =
        whp::factFromForm(base, factType, factDate_, factPlaceBuffer_,
                          factPlaceId_, factValueBuffer_);
    fact.conclusion.notes = collectNotes(factNotes_);

    if (editingFactIndex_ >= 0) {
      workingPerson_.facts[editingFactIndex_] = fact;
    } else {
      fact.id = whp::idgen::generateLocalId("F_");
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

void Window::renderPersonEditorCitationsTab(
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  renderCitationRefs(CitationEditorOwner::Person,
                     workingPerson_.conclusion.sources, knownSources);
}

void Window::renderPersonEditorAttributesTab() {
  renderAttributesList(workingPerson_.attributes, personAttrForm_);
}

void Window::renderAttributesList(std::vector<gedcomx::Attribute> &attributes,
                                  AttributesForm &form) {
  for (int i = 0; i < (int)attributes.size(); ++i) {
    ImGui::PushID(i);
    const auto &attr = attributes[i];
    ImGui::BulletText("%s: %s", attr.type.c_str(), attr.value.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Edit")) {
      form.editingIndex = i;
      whp::copyToBuffer(form.type, attr.type.c_str());
      whp::copyToBuffer(form.value, attr.value.c_str());
    }
    ImGui::SameLine();
    bool removed = false;
    if (ImGui::SmallButton("Remove")) {
      attributes.erase(attributes.begin() + i);
      if (form.editingIndex == i)
        form.reset();
      else if (form.editingIndex > i)
        --form.editingIndex;
      removed = true;
    }
    ImGui::PopID();
    if (removed)
      break;
  }

  ImGui::Separator();
  ImGui::Text(form.editingIndex >= 0 ? "Edit Attribute" : "Add Attribute");
  ImGui::InputText("Type", form.type, sizeof(form.type));
  ImGui::InputText("Value", form.value, sizeof(form.value));

  bool empty = form.type[0] == '\0' || form.value[0] == '\0';
  ImGui::BeginDisabled(empty);
  if (ImGui::Button(form.editingIndex >= 0 ? "Update Attribute"
                                           : "Add Attribute")) {
    gedcomx::Attribute attr;
    attr.type = form.type;
    attr.value = form.value;

    if (form.editingIndex >= 0) {
      attr.id = attributes[form.editingIndex].id;
      attributes[form.editingIndex] = attr;
    } else {
      attr.id = whp::idgen::generateLocalId("AT_");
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
    const auto &addr = workingPerson_.addresses[i];
    ImGui::BulletText("%s", whp::addressSummary(addr).c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Edit")) {
      editingAddressIndex_ = i;
      whp::copyToBuffer(addrStreetBuffer_, addr.street.c_str());
      whp::copyToBuffer(addrCityBuffer_, addr.city.c_str());
      whp::copyToBuffer(addrStateBuffer_, addr.stateOrProvince.c_str());
      whp::copyToBuffer(addrPostalBuffer_, addr.postalCode.c_str());
      whp::copyToBuffer(addrCountryBuffer_, addr.country.c_str());
    }
    ImGui::SameLine();
    bool removed = false;
    if (ImGui::SmallButton("Remove")) {
      workingPerson_.addresses.erase(workingPerson_.addresses.begin() + i);
      if (editingAddressIndex_ == i)
        editingAddressIndex_ = -1;
      else if (editingAddressIndex_ > i)
        --editingAddressIndex_;
      removed = true;
    }
    ImGui::PopID();
    if (removed)
      break;
  }

  ImGui::Separator();
  ImGui::Text(editingAddressIndex_ >= 0 ? "Edit Address" : "Add Address");
  ImGui::InputText("Street", addrStreetBuffer_, sizeof(addrStreetBuffer_));
  ImGui::InputText("City", addrCityBuffer_, sizeof(addrCityBuffer_));
  ImGui::InputText("State/Province", addrStateBuffer_,
                   sizeof(addrStateBuffer_));
  ImGui::InputText("Postal Code", addrPostalBuffer_, sizeof(addrPostalBuffer_));
  ImGui::InputText("Country", addrCountryBuffer_, sizeof(addrCountryBuffer_));

  bool empty = addrCityBuffer_[0] == '\0' && addrCountryBuffer_[0] == '\0';
  ImGui::BeginDisabled(empty);
  if (ImGui::Button(editingAddressIndex_ >= 0 ? "Update Address"
                                              : "Add Address")) {
    gedcomx::Address addr;
    addr.street = addrStreetBuffer_;
    addr.city = addrCityBuffer_;
    addr.stateOrProvince = addrStateBuffer_;
    addr.postalCode = addrPostalBuffer_;
    addr.country = addrCountryBuffer_;

    if (editingAddressIndex_ >= 0) {
      addr.id = workingPerson_.addresses[editingAddressIndex_].id;
      workingPerson_.addresses[editingAddressIndex_] = addr;
    } else {
      addr.id = whp::idgen::generateLocalId("AD_");
      workingPerson_.addresses.push_back(addr);
    }

    editingAddressIndex_ = -1;
    addrStreetBuffer_[0] = addrCityBuffer_[0] = addrStateBuffer_[0] =
        addrPostalBuffer_[0] = addrCountryBuffer_[0] = '\0';
  }
  ImGui::EndDisabled();

  if (editingAddressIndex_ >= 0) {
    ImGui::SameLine();
    if (ImGui::Button("Cancel Edit")) {
      editingAddressIndex_ = -1;
      addrStreetBuffer_[0] = addrCityBuffer_[0] = addrStateBuffer_[0] =
          addrPostalBuffer_[0] = addrCountryBuffer_[0] = '\0';
    }
  }
}

void Window::renderPersonEditor(
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  if (showPersonEditor_ && !ImGui::IsPopupOpen("Person Editor")) {
    ImGui::OpenPopup("Person Editor");
  }

  ImGui::SetNextWindowSize(ImVec2(480, 520), ImGuiCond_FirstUseEver);
  if (beginModal("Person Editor", &showPersonEditor_,
                 ImGuiWindowFlags_AlwaysAutoResize, 400.0f)) {
    ImGui::PushItemWidth(312.0f);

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
      if (ImGui::BeginTabItem("Group")) {
        renderPersonEditorGroupsTab();
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem("Notes")) {
        renderEditableNotes(personNotes_);
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }

    renderCitationEditor(CitationEditorOwner::Person, knownSources);
    renderPlaceChooser(PlaceEditorOwner::Person, factPlaceId_, factPlaceBuffer_,
                       sizeof(factPlaceBuffer_), knownSources);
    if (auto picked = renderDateEditor(DateEditorTarget::PersonFact)) {
      factDate_ = *picked;
      whp::copyToBuffer(factDateBuffer_, picked->original.c_str());
    }

    renderEventEditor(knownSources); // in this order: the picker opens the
                                     // editor on a later frame
    renderExistinEventPicker();

    ImGui::Separator();
    bool noSource = selectedSourceIndex_ < 0 ||
                    selectedSourceIndex_ >= (int)knownSources.size();
    bool noName =
        primaryGivenBuffer_[0] == '\0' && primarySurnameBuffer_[0] == '\0';

    ImGui::BeginDisabled(noSource || noName);
    if (ImGui::Button("Save")) {
      gedcomx::Person result = workingPerson_;
      result.sourceId = knownSources[selectedSourceIndex_].id;
      result.conclusion.notes = collectNotes(personNotes_);
      result.id = editingExistingPerson_ ? workingPerson_.id
                                         : whp::idgen::generateLocalId("P_");

      if (genderIndex_ >= 0 && genderIndex_ < IM_ARRAYSIZE(kGenderTypes))
        result.gender = gedcomx::Gender{kGenderTypes[genderIndex_]};

      result.names.clear();

      const gedcomx::Name primaryBase = workingPerson_.names.empty()
                                            ? gedcomx::Name{}
                                            : workingPerson_.names[0];
      result.names.push_back(whp::nameFromForm(
          primaryBase,
          {primaryGivenBuffer_, primarySurnameBuffer_, primaryTitleBuffer_,
           primaryNicknameBuffer_, primaryCallNameBuffer_}));

      for (const auto &n : editNames_) {
        gedcomx::Name name = whp::nameFromForm(
            n.base, {n.given, n.surname, n.title, n.nickName, n.callName});
        if (!whp::nameIsEmpty(name))
          result.names.push_back(name);
      }

      if (personEditorForChild_) {
        StagedChild sc;
        sc.person = result;
        sc.person.id =
            result.sourceId + ":" +
            result.id; // staged people use row-key ids, like search results
        sc.isNew = true;
        stagedChildren_.push_back(std::move(sc));
        personEditorForChild_ = false;
      } else {
        personEditResult_ = std::make_pair(result, result.sourceId);
        const std::string personKey = result.sourceId + ":" + result.id;
        personGroupChanges_.clear();
        for (long long id : editGroups_)
          if (editGroupsBefore_.count(id) == 0)
            personGroupChanges_.push_back({id, personKey, true});
        for (long long id : editGroupsBefore_)
          if (editGroups_.count(id) == 0)
            personGroupChanges_.push_back({id, personKey, false});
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

    ImGui::PopItemWidth();
    ImGui::EndPopup();
  }

  if (!showPersonEditor_)
    personEditorForChild_ = false;
}

std::optional<std::pair<gedcomx::Person, std::string>>
Window::consumePersonEditResult() {
  auto result = personEditResult_;
  personEditResult_.reset();

  return result;
}

void Window::requestNewChildPersonEditor() {
  requestNewPersonEditor();
  workingPerson_.sourceId =
      relationshipSourceId_;    // the top strip resolves this
  personEditorForChild_ = true; // we lock the picker below
}
