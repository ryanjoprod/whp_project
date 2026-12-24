#include "window.h"

void Window::editGroup(const storage::PeopleGroup& group) {
  groupEdit_ = group;
  whp::copyToBuffer(groupNameBuffer_, group.name.c_str());
  whp::copyToBuffer(groupDescriptionBuffer_, group.description.c_str());

  unsigned int rgb = 0x808080;  // grey when no color is saved
  if (group.color.size() == 7) std::sscanf(group.color.c_str(), "#%6x", &rgb);
  groupColor_[0] = ((rgb >> 16) & 0xFF) / 255.0f;
  groupColor_[1] = ((rgb >> 8) & 0xFF) / 255.0f;
  groupColor_[2] = (rgb & 0xFF)/ 255.0f;
}

void Window::renderPeopleGroups() {
  if (showPeopleGroups_ && !ImGui::IsPopupOpen("People Groups"))
    ImGui::OpenPopup("People Groups");

  ImGui::SetNextWindowSize(ImVec2(460.0f, 420.0f), ImGuiCond_Appearing);
  if (!beginModal("People Groups", &showPeopleGroups_)) return;

  if (ImGui::BeginChild("##groupRows", ImVec2(0.0f, 140.0f), ImGuiChildFlags_Borders)) {
    for (const auto& group : peopleGroups_) {
      ImGui::PushID(static_cast<int>(group.id));
      if (ImGui::Selectable(group.name.c_str(), group.id == groupEdit_.id)) editGroup(group);
      ImGui::PopID();
    }
  }
  ImGui::EndChild();
  if (ImGui::Button("New group")) editGroup({});

  ImGui::SeparatorText(groupEdit_.id == 0 ? "New group" : "Edit group");
  ImGui::InputText("Name", groupNameBuffer_, sizeof(groupNameBuffer_));
  ImGui::ColorEdit3("Color", groupColor_);
  ImGui::InputTextMultiline("Description", groupDescriptionBuffer_, sizeof(groupDescriptionBuffer_), ImVec2(0.0f, 60.0f));

  ImGui::BeginDisabled(groupNameBuffer_[0] == '\0');
  if (ImGui::Button("Save")) {
    storage::PeopleGroup group = groupEdit_;  // keeps the id and the founder
    group.name = groupNameBuffer_;
    group.description = groupDescriptionBuffer_;
    char hex[8];
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", (int)(groupColor_[0] * 255.0f + 0.5f), (int)(groupColor_[1] * 255.0f + 0.5f), (int)(groupColor_[2] * 255.0f + 0.5f));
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
