#include <cstring>
#include <optional>

#include "id_generator.h"
#include "window.h"

void Window::openSourceEditor(SourceEditorOwner owner,
                              const gedcomx::SourceDescription *existing) {
  sourceEditorOwner_ = owner;
  showSourceEditor_ = true;
  workingSource_ = existing ? *existing : gedcomx::SourceDescription{};

  whp::copyToBuffer(sourceTitleBuffer_, workingSource_.primaryTitle().c_str());
  whp::copyToBuffer(sourceAuthorBuffer_, workingSource_.author.c_str());
  whp::copyToBuffer(sourcePubInfoBuffer_, workingSource_.publication.c_str());
  whp::copyToBuffer(sourceAbbrevBuffer_, workingSource_.abbreviation.c_str());
  fillEditableNotes(sourceNotes_, workingSource_.notes);
  fillEditableAttributes(sourceAttributes_, workingSource_.attributes);

  sourceReferences_.clear();
  sourceReferencesFor_.clear();
  if (!workingSource_.id.empty())
    pendingReferencesRequest_ =
        ReferencesRequest{ReferencesKind::Source, workingSource_.id};
}

void Window::renderSourceEditor(SourceEditorOwner owner) {
  if (sourceEditorOwner_ != owner)
    return; // only the place that asked for it renders it

  if (showSourceEditor_ && !ImGui::IsPopupOpen("Source Editor")) {
    ImGui::OpenPopup("Source Editor");
  }

  if (beginModal("Source Editor", &showSourceEditor_,
                 ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::InputText("Title", sourceTitleBuffer_, sizeof(sourceTitleBuffer_));
    ImGui::InputText("Author", sourceAuthorBuffer_,
                     sizeof(sourceAuthorBuffer_));
    ImGui::InputText("Pub. info.", sourcePubInfoBuffer_,
                     sizeof(sourcePubInfoBuffer_));
    ImGui::InputText("Abbreviation", sourceAbbrevBuffer_,
                     sizeof(sourceAbbrevBuffer_));
    ImGui::LabelText("ID", "%s",
                     workingSource_.id.empty() ? "(assigned on OK)"
                                               : workingSource_.id.c_str());

    if (ImGui::BeginTabBar("SourceEditorTabs")) {
      if (ImGui::BeginTabItem("Notes")) {
        renderEditableNotes(sourceNotes_);
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem("Attributes")) {
        renderEditableAttributes(sourceAttributes_);
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem("References")) {
        if (workingSource_.id.empty() ||
            sourceReferencesFor_ != workingSource_.id)
          ImGui::TextDisabled("Nothing cites this yet.");
        else
          renderReferencesTab(sourceReferences_, true);
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }

    ImGui::Separator();
    ImGui::BeginDisabled(sourceTitleBuffer_[0] == '\0');
    if (ImGui::Button("OK")) {
      gedcomx::SourceDescription src =
          workingSource_; // keeps the id and the citation text we don't edit
                          // yet
      const bool isNew = src.id.empty();
      if (isNew)
        src.id = whp::idgen::generateLocalId("S_");

      if (src.titles.empty())
        src.titles.push_back({"", sourceTitleBuffer_});
      else
        src.titles[0].value = sourceTitleBuffer_;

      src.author = sourceAuthorBuffer_;
      src.publication = sourcePubInfoBuffer_;
      src.abbreviation = sourceAbbrevBuffer_;
      src.notes = collectNotes(sourceNotes_);
      src.attributes = collectAttributes(sourceAttributes_);

      sourceSaveResult_ = src;
      // Only the Person Editor wants the new source picked for it
      if (isNew && owner == SourceEditorOwner::PersonEditor)
        pendingAutoSelectSourceId_ = src.id;

      showSourceEditor_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      showSourceEditor_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  if (!showSourceEditor_)
    sourceEditorOwner_ = SourceEditorOwner::None;
}

std::optional<gedcomx::SourceDescription> Window::consumeSourceSave() {
  auto result = sourceSaveResult_;
  sourceSaveResult_.reset();
  return result;
}

// --- The source picker ---
bool Window::renderSourceTable(std::string &sourceId, std::string *citationId,
                               ImVec2 size) {
  bool doubleClicked = false;

  const bool appearing = ImGui::IsWindowAppearing();
  if (appearing)
    ImGui::SetKeyboardFocusHere(); // start typing at once
  ImGui::SetNextItemWidth(size.x - 60.0f);
  ImGui::InputTextWithHint("##filter", "Filter...", sourceFilterBuffer_,
                           sizeof(sourceFilterBuffer_));
  ImGui::SameLine();
  if (ImGui::Button("Clear"))
    sourceFilterBuffer_[0] = '\0';

  const ImGuiTableFlags flags =
      ImGuiTableFlags_Sortable | ImGuiTableFlags_Resizable |
      ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders;
  if (!ImGui::BeginTable("##sources", 3, flags, size))
    return false;

  ImGui::TableSetupScrollFreeze(0, 1); // the headings stay put
  ImGui::TableSetupColumn(citationId ? "Source or citation" : "Title",
                          ImGuiTableColumnFlags_WidthStretch |
                              ImGuiTableColumnFlags_DefaultSort,
                          2.0f);
  ImGui::TableSetupColumn("Author", ImGuiTableColumnFlags_WidthStretch, 1.0f);
  ImGui::TableSetupColumn("Abbreviation", ImGuiTableColumnFlags_WidthStretch,
                          0.8f);
  ImGui::TableHeadersRow();

  whp::SourceColumn sortBy = whp::SourceColumn::Title;
  bool ascending = true;
  if (const ImGuiTableSortSpecs *specs = ImGui::TableGetSortSpecs();
      specs && specs->SpecsCount > 0) {
    sortBy = static_cast<whp::SourceColumn>(specs->Specs[0].ColumnIndex);
    ascending = specs->Specs[0].SortDirection != ImGuiSortDirection_Descending;
  }

  // Called right after a row: a click selects it, a double-click also accepts
  // it
  auto handleClick = [&](const std::string &source,
                         const std::string &citation) {
    if (!ImGui::IsItemClicked() || ImGui::IsItemToggledOpen())
      return; // the arrow only opens
    sourceId = source;
    if (citationId)
      *citationId = citation;
    doubleClicked = ImGui::IsMouseDoubleClicked(0);
  };

  for (const auto &visible : whp::visibleSourceRows(
           sourceRows_, sourceFilterBuffer_, sortBy, ascending)) {
    const whp::SourceRow &row = *visible.source;
    ImGui::PushID(row.id.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();

    const bool hasChildren = citationId && !visible.citations.empty();
    ImGuiTreeNodeFlags nodeFlags =
        ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_OpenOnArrow;
    if (!hasChildren)
      nodeFlags |=
          ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (row.id == sourceId && (!citationId || citationId->empty()))
      nodeFlags |= ImGuiTreeNodeFlags_Selected;

    // open it to show a match, or the citation that is already chosen
    if (hasChildren &&
        (visible.matchedByCitation ||
         (appearing && row.id == sourceId && !citationId->empty())))
      ImGui::SetNextItemOpen(true);

    const bool open =
        ImGui::TreeNodeEx("##source", nodeFlags, "%s", row.title.c_str());
    handleClick(row.id, "");
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(row.author.c_str());
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(row.abbreviation.c_str());

    if (hasChildren && open) {
      for (const whp::CitationRow *c : visible.citations) {
        ImGui::PushID(c->id.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGuiTreeNodeFlags leafFlags = ImGuiTreeNodeFlags_SpanAllColumns |
                                       ImGuiTreeNodeFlags_Leaf |
                                       ImGuiTreeNodeFlags_NoTreePushOnOpen;
        if (c->id == *citationId)
          leafFlags |= ImGuiTreeNodeFlags_Selected;
        ImGui::TreeNodeEx("##citation", leafFlags, "%s", c->label.c_str());
        handleClick(row.id, c->id);
        ImGui::PopID();
      }
      ImGui::TreePop();
    }
    ImGui::PopID();
  }
  ImGui::EndTable();
  return doubleClicked;
}

void Window::openSourcePicker(SourcePickerOwner owner,
                              const std::string &sourceId,
                              const std::string &citationId) {
  sourcePickerOwner_ = owner;
  showSourcePicker_ = true;
  pickedSourceId_ = sourceId;
  pickedCitationId_ = citationId;
  sourceFilterBuffer_[0] = '\0';
}

std::optional<SourceChoice> Window::renderSourcePicker(
    SourcePickerOwner owner,
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  std::optional<SourceChoice> choice;
  if (sourcePickerOwner_ != owner)
    return choice; // only the editor that asked for it renders it

  const bool withCitations = owner == SourcePickerOwner::Citation;
  const char *name =
      withCitations ? "Select Source or Citation" : "Select Source";
  if (showSourcePicker_ && !ImGui::IsPopupOpen(name)) {
    ImGui::OpenPopup(name);
    sourceRows_ = whp::sourceRows(
        knownSources, knownCitations_); // once per opening, not every frame
  }

  if (beginModal(name, &showSourcePicker_, ImGuiWindowFlags_AlwaysAutoResize)) {
    bool accept = renderSourceTable(
        pickedSourceId_, withCitations ? &pickedCitationId_ : nullptr,
        ImVec2(560.0f, 300.0f));

    ImGui::BeginDisabled(pickedSourceId_.empty());
    if (ImGui::Button("OK"))
      accept = true;
    ImGui::EndDisabled();
    if (accept) {
      choice = SourceChoice{pickedSourceId_, pickedCitationId_};
      showSourcePicker_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      showSourcePicker_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  if (!showSourcePicker_)
    sourcePickerOwner_ = SourcePickerOwner::None;

  return choice;
}
