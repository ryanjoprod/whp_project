#include "window.h"

#include "person_picker_logic.h"
#include <utility>

void Window::openPersonPicker(PersonPickerTarget target,
                              std::unordered_set<std::string> excluded) {
  personPickerTarget_ = target;
  showPersonPicker_ = true;
  personExcluded_ = std::move(excluded);
  pickedPersonKey_.clear();
  personFilterBuffer_[0] = '\0';
  personRows_.clear();
  personShown_.clear();
  personShownStale_ = true;

  // Record links search every source. Person 1 follows the source layer, and
  // the others stay within Person 1's
  const bool oneSource = target == PersonPickerTarget::Person2 ||
                         target == PersonPickerTarget::Child;
  pendingPersonListRequest_ = oneSource ? relationshipSourceId_ : std::string();
  if (target == PersonPickerTarget::Person1)
    pendingPersonListRequest_ = layerSourceId();
}

std::optional<std::string> Window::consumePersonListRequest() {
  return std::exchange(pendingPersonListRequest_, std::nullopt);
}

void Window::setPersonList(std::vector<storage::PersonSummary> people) {
  personSummaries_ = std::move(people);
  personRowsStale_ =
      true; // rows are built on the next frame, where the sources are known
}

std::optional<std::pair<Window::PersonPickerTarget, std::string>>
Window::consumePickedPerson() {
  return std::exchange(pendingPickedPerson_, std::nullopt);
}

void Window::setPickedPerson(PersonPickerTarget target,
                             const gedcomx::Person &person) {
  switch (target) {
  case PersonPickerTarget::Person1:
    personSearchResults_[0] = {person};
    selectedPersonIndex_[0] = 0;
    // Person 1 locks the source; Person 2 has to start over within it.
    relationshipSourceId_ = person.sourceId;
    personSearchResults_[1].clear();
    selectedPersonIndex_[1] = -1;
    break;
  case PersonPickerTarget::Person2:
    personSearchResults_[1] = {person};
    selectedPersonIndex_[1] = 0;
    break;
  case PersonPickerTarget::Child: {
    StagedChild child;
    child.person = person;
    stagedChildren_.push_back(std::move(child));
    break;
  }
  case PersonPickerTarget::Link:
    linkTarget_ = person;
    break;
  case PersonPickerTarget::None:
    break;
  }
}

void Window::renderPersonPicker(
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  if (personPickerTarget_ == PersonPickerTarget::None)
    return;

  if (showPersonPicker_ && !ImGui::IsPopupOpen("Select Person")) {
    ImGui::OpenPopup("Select Person");
  }

  if (beginModal("Select Person", &showPersonPicker_,
                 ImGuiWindowFlags_AlwaysAutoResize)) {
    if (personRowsStale_) {
      personRows_ = whp::personRows(personSummaries_, knownSources);
      personSummaries_.clear();
      personRowsStale_ = false;
      personShown_.clear(); // it pointed into the old rows
      personShownStale_ = true;
    }

    bool accept = false;
    if (ImGui::IsWindowAppearing())
      ImGui::SetKeyboardFocusHere(); // start typing at once
    ImGui::SetNextItemWidth(580.0f);
    if (ImGui::InputTextWithHint("##filter", "Filter by name or birth date...",
                                 personFilterBuffer_,
                                 sizeof(personFilterBuffer_)))
      personShownStale_ = true;
    ImGui::SameLine();
    if (ImGui::Button("Clear")) {
      personFilterBuffer_[0] = '\0';
      personShownStale_ = true;
    }

    const ImGuiTableFlags flags =
        ImGuiTableFlags_Sortable | ImGuiTableFlags_Resizable |
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_Borders;
    if (ImGui::BeginTable("##people", 4, flags, ImVec2(640.0f, 320.0f))) {
      ImGui::TableSetupScrollFreeze(0, 1); // the headings stay put
      ImGui::TableSetupColumn("Name",
                              ImGuiTableColumnFlags_WidthStretch |
                                  ImGuiTableColumnFlags_DefaultSort,
                              2.0f);
      ImGui::TableSetupColumn("Gender", ImGuiTableColumnFlags_WidthStretch,
                              0.7f);
      ImGui::TableSetupColumn("Birth date", ImGuiTableColumnFlags_WidthStretch,
                              1.2f);
      ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthStretch,
                              0.9f);
      ImGui::TableHeadersRow();

      if (ImGuiTableSortSpecs *specs = ImGui::TableGetSortSpecs();
          specs && specs->SpecsCount > 0) {
        // Filtered and sorted again only when something changed, not every
        // frame
        if (specs->SpecsDirty || personShownStale_) {
          specs->SpecsDirty = false;
          personShownStale_ = false;
          personShown_ = whp::visiblePersonRows(
              personRows_, personFilterBuffer_, personExcluded_,
              static_cast<whp::PersonColumn>(specs->Specs[0].ColumnIndex),
              specs->Specs[0].SortDirection != ImGuiSortDirection_Descending);
        }
      }

      ImGuiListClipper clipper; // only the rows on screen are drawn
      clipper.Begin(static_cast<int>(personShown_.size()));
      while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
          const whp::PersonRow &row = *personShown_[i];
          ImGui::PushID(row.key.c_str());
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          if (ImGui::Selectable(row.name.c_str(), row.key == pickedPersonKey_,
                                ImGuiSelectableFlags_SpanAllColumns |
                                    ImGuiSelectableFlags_AllowDoubleClick)) {
            pickedPersonKey_ = row.key;
            accept = ImGui::IsMouseDoubleClicked(0);
          }
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(row.gender.c_str());
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(row.birth.c_str());
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(row.source.c_str());
          ImGui::PopID();
        }
      }
      ImGui::EndTable();
    }

    ImGui::BeginDisabled(pickedPersonKey_.empty());
    if (ImGui::Button("OK"))
      accept = true;
    ImGui::EndDisabled();
    if (accept) {
      pendingPickedPerson_ = std::make_pair(
          personPickerTarget_, pickedPersonKey_); // App loads the whole person
      showPersonPicker_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      showPersonPicker_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%d people", (int)personShown_.size());
    ImGui::EndPopup();
  }

  if (!showPersonPicker_)
    personPickerTarget_ = PersonPickerTarget::None;
}
