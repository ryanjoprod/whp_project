#include "window.h"

void Window::editGroup(const storage::PeopleGroup &group) {
  groupEdit_ = group;
  groupDetails_ = {};
  groupFounderName_.clear();
  groupSearchBuffer_[0] = '\0';
  groupSearchResults_.clear();
  if (group.id != 0)
    pendingGroupDetails_ = group.id;

  whp::copyToBuffer(groupNameBuffer_, group.name.c_str());
  whp::copyToBuffer(groupDescriptionBuffer_, group.description.c_str());

  const ImVec4 color =
      ImGui::ColorConvertU32ToFloat4(colorFromHex(group.color));
  groupColor_[0] = color.x;
  groupColor_[1] = color.y;
  groupColor_[2] = color.z;
}

// Founder, hand-added members, and the search box that picks both
void Window::renderGroupPeople(
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  ImGui::SeparatorText("People");

  // The saved founder's name arrives from App; a newly picked one is already
  // known
  std::string founder = groupFounderName_;
  if (founder.empty() && groupDetails_.founderKey == groupEdit_.founderKey)
    founder = groupDetails_.founderName;

  ImGui::Text("Founder: %s",
              groupEdit_.founderKey.empty() ? "(none)" : founder.c_str());
  if (!groupEdit_.founderKey.empty()) {
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear"))
      groupEdit_.founderKey.clear();
  }

  if (groupEdit_.id != 0) {
    ImGui::Text("Added by hand (%zu people in the group, as saved):",
                groupDetails_.totalPeople);
    for (const auto &[key, name] : groupDetails_.members) {
      ImGui::PushID(key.c_str());
      if (ImGui::SmallButton("Remove"))
        pendingGroupMember_ = {groupEdit_.id, key, false};
      ImGui::SameLine();
      ImGui::TextUnformatted(name.c_str());
      ImGui::PopID();
    }
  } else {
    ImGui::TextDisabled("Save the group, then select it to add members.");
  }

  if (ImGui::InputText("Search people", groupSearchBuffer_,
                       sizeof(groupSearchBuffer_)))
    pendingGroupSearch_ = groupSearchBuffer_;

  for (const auto &person : groupSearchResults_) {
    ImGui::PushID(person.id.c_str()); // the row key
    if (ImGui::SmallButton("Founder")) {
      groupEdit_.founderKey = person.id;
      groupFounderName_ = person.primaryFullText();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(groupEdit_.id == 0);
    if (ImGui::SmallButton("Add"))
      pendingGroupMember_ = {groupEdit_.id, person.id, true};
    ImGui::EndDisabled();
    ImGui::SameLine();
    std::string source = "(unknown source)";
    for (const auto &s : knownSources)
      if (s.id == person.sourceId)
        source = s.primaryTitle();
    ImGui::Text("%s (%s)", person.primaryFullText().c_str(), source.c_str());
    ImGui::PopID();
  }
}

void Window::renderPeopleGroups(
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  if (showPeopleGroups_ && !ImGui::IsPopupOpen("People Groups"))
    ImGui::OpenPopup("People Groups");

  ImGui::SetNextWindowSize(ImVec2(460.0f, 640.0f), ImGuiCond_Appearing);
  if (!beginModal("People Groups", &showPeopleGroups_))
    return;

  if (ImGui::BeginChild("##groupRows", ImVec2(0.0f, 140.0f),
                        ImGuiChildFlags_Borders)) {
    for (const auto &group : peopleGroups_) {
      ImGui::PushID(static_cast<int>(group.id));
      if (ImGui::Selectable(group.name.c_str(), group.id == groupEdit_.id))
        editGroup(group);
      ImGui::PopID();
    }
  }
  ImGui::EndChild();
  if (ImGui::Button("New group"))
    editGroup({});

  ImGui::SeparatorText(groupEdit_.id == 0 ? "New group" : "Edit group");
  ImGui::InputText("Name", groupNameBuffer_, sizeof(groupNameBuffer_));
  ImGui::ColorEdit3("Color", groupColor_);
  ImGui::InputTextMultiline("Description", groupDescriptionBuffer_,
                            sizeof(groupDescriptionBuffer_),
                            ImVec2(0.0f, 60.0f));

  renderGroupPeople(knownSources);
  ImGui::Separator();

  ImGui::BeginDisabled(groupNameBuffer_[0] == '\0');
  if (ImGui::Button("Save")) {
    storage::PeopleGroup group = groupEdit_; // keeps the id and the founder
    group.name = groupNameBuffer_;
    group.description = groupDescriptionBuffer_;
    char hex[8];
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X",
                  (int)(groupColor_[0] * 255.0f + 0.5f),
                  (int)(groupColor_[1] * 255.0f + 0.5f),
                  (int)(groupColor_[2] * 255.0f + 0.5f));
    group.color = hex;
    pendingGroupSave_ = group;
    editGroup({});
  }
  ImGui::EndDisabled();

  ImGui::SameLine();
  ImGui::BeginDisabled(groupEdit_.id == 0);
  if (ImGui::Button("Delete")) {
    pendingGroupDelete_ = groupEdit_.id;
    editGroup({});
  }
  ImGui::EndDisabled();

  ImGui::SameLine();
  if (ImGui::Button("Close")) {
    showPeopleGroups_ = false;
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}
