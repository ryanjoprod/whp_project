#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstring>
#include <string>

#include "id_generator.h"
#include "place_logic.h"
#include "window.h"

namespace {
constexpr const char *kPlaceTypes[] = {
    "Country", "State",    "Province", "County", "Township",
    "Parish",  "District", "Cemetery", "Church", "Building"};

void copyText(char *dest, size_t size, const std::string &text) {
  dest[0] = '\0';
  whp::copyToBuffer(dest, size, text.c_str());
}

const std::vector<std::string> &placeTypeBuiltIns() {
  static const std::vector<std::string> v(std::begin(kPlaceTypes),
                                          std::end(kPlaceTypes));
  return v;
}
} // namespace

// --- Known places (pushed by App) ---

void Window::setKnownPlaces(
    const std::vector<gedcomx::PlaceDescription> &places) {
  knownPlaces_ = places;
  placeIndex_ = whp::indexPlaces(knownPlaces_);

  placeRows_ = whp::placeRows(knownPlaces_);
}

std::optional<gedcomx::PlaceDescription> Window::consumePlaceSave() {
  auto result = placeSaveResult_;
  placeSaveResult_.reset();
  return result;
}

std::string Window::placeTitleById(const std::string &id) const {
  auto it = placeIndex_.find(id);
  return it == placeIndex_.end() ? "(missing place)"
                                 : whp::placeTitle(*it->second, placeIndex_);
}

// --- Open and collect ---

void Window::openPlaceEditor(PlaceEditorOwner owner,
                             const gedcomx::PlaceDescription *existing) {
  placeEditorOwner_ = owner;
  showPlaceEditor_ = true;
  workingPlace_ = existing ? *existing : gedcomx::PlaceDescription{};
  pendingPlaceLinkId_.clear();
  pendingPlaceLinkOwner_ = PlaceEditorOwner::None;

  copyText(placeTypeBuffer_, sizeof(placeTypeBuffer_), workingPlace_.type);
  copyText(placeCodeBuffer_, sizeof(placeCodeBuffer_), workingPlace_.code);
  copyText(placeLatBuffer_, sizeof(placeLatBuffer_),
           workingPlace_.latitude
               ? whp::formatCoordinate(*workingPlace_.latitude)
               : "");
  copyText(placeLonBuffer_, sizeof(placeLonBuffer_),
           workingPlace_.longitude
               ? whp::formatCoordinate(*workingPlace_.longitude)
               : "");

  placeNames_.clear();
  for (const auto &n : workingPlace_.names) {
    EditablePlaceName row;
    copyText(row.value, sizeof(row.value), n.value);
    copyText(row.lang, sizeof(row.lang), n.lang);
    row.date = n.date;
    copyText(row.dateText, sizeof(row.dateText), n.date.original);
    placeNames_.push_back(row);
  }
  if (placeNames_.empty())
    placeNames_.emplace_back(); // a new place starts with one empty name

  placeParents_.clear();
  for (const auto &j : workingPlace_.jurisdictions) {
    EditablePlaceParent row;
    row.parentId = j.parentId;
    row.date = j.date;
    copyText(row.dateText, sizeof(row.dateText), j.date.original);
    placeParents_.push_back(row);
  }

  placeUrls_.clear();
  for (const auto &u : workingPlace_.urls) {
    EditablePlaceUrl row;
    copyText(row.url, sizeof(row.url), u.url);
    copyText(row.description, sizeof(row.description), u.description);
    copyText(row.type, sizeof(row.type), u.type);
    placeUrls_.push_back(row);
  }

  fillEditableNotes(placeNotes_, workingPlace_.conclusion.notes);

  placeParentExcluded_.clear();
  if (!workingPlace_.id.empty()) {
    placeParentExcluded_ =
        whp::placeDescendants(workingPlace_.id, knownPlaces_);
    placeParentExcluded_.insert(workingPlace_.id);
  }
  placeParentFilterBuffer_[0] = '\0';
  placeDateRow_ = -1;
}

std::string Window::collectPlace(gedcomx::PlaceDescription &out) const {
  out = workingPlace_; // keeps the id, confidence, language and citations
  const std::string typedType = whp::trimType(placeTypeBuffer_);
  const std::string builtInType =
      whp::findBuiltIn(placeTypeBuiltIns(), typedType);
  out.type = builtInType.empty() ? typedType
                                 : builtInType; // "country" becomes Country
  out.code = placeCodeBuffer_;

  if (std::string e = whp::parseCoordinate(placeLatBuffer_, 90.0, out.latitude);
      !e.empty())
    return "Latitude: " + e;
  if (std::string e =
          whp::parseCoordinate(placeLonBuffer_, 180.0, out.longitude);
      !e.empty())
    return "Longitude: " + e;

  out.names.clear();
  for (const auto &row : placeNames_) {
    if (row.value[0] == '\0')
      continue; // a blank row is not a name
    out.names.push_back({row.lang, row.value, row.date});
  }

  out.jurisdictions.clear();
  for (const auto &row : placeParents_)
    out.jurisdictions.push_back({row.parentId, row.date});

  out.urls.clear();
  for (const auto &row : placeUrls_) {
    if (row.url[0] == '\0' && row.description[0] == '\0' && row.type[0] == '\0')
      continue;
    out.urls.push_back({row.url, row.description, row.type});
  }

  out.conclusion.notes = collectNotes(placeNotes_);
  return whp::validatePlace(out);
}

bool Window::renderPlaceTable(char *filter, size_t filterSize,
                              std::string &selectedId,
                              const std::unordered_set<std::string> *excluded,
                              ImVec2 size) {
  bool doubleClicked = false;

  if (ImGui::IsWindowAppearing())
    ImGui::SetKeyboardFocusHere(); // start typing at once
  ImGui::SetNextItemWidth(size.x > 0.0f ? size.x - 60.0f : -60.0);
  ImGui::InputTextWithHint("##filter", "Filter by name or type...", filter,
                           filterSize);
  ImGui::SameLine();
  if (ImGui::Button("Clear"))
    filter[0] = '\0';

  const ImGuiTableFlags flags =
      ImGuiTableFlags_Sortable | ImGuiTableFlags_Resizable |
      ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders;
  if (!ImGui::BeginTable("##places", 3, flags, size))
    return false;

  ImGui::TableSetupScrollFreeze(0, 1); // the headings stay put
  ImGui::TableSetupColumn("Name",
                          ImGuiTableColumnFlags_WidthStretch |
                              ImGuiTableColumnFlags_DefaultSort,
                          1.0f);
  ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.7f);
  ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 2.0f);
  ImGui::TableHeadersRow();

  whp::PlaceColumn sortBy = whp::PlaceColumn::Name;
  bool ascending = true;
  if (const ImGuiTableSortSpecs *specs = ImGui::TableGetSortSpecs();
      specs && specs->SpecsCount > 0) {
    sortBy = static_cast<whp::PlaceColumn>(specs->Specs[0].ColumnIndex);
    ascending = specs->Specs[0].SortDirection != ImGuiSortDirection_Descending;
  }

  const whp::PlaceTree tree =
      whp::placeTree(placeRows_, filter, excluded, sortBy, ascending);
  const bool filtering = filter[0] != '\0';
  std::unordered_set<std::string>
      reveal; // parents of the chosen place, opened once
  if (ImGui::IsWindowAppearing())
    reveal = whp::placeAncestors(placeRows_, selectedId);

  // A lambda can't call itself by name, so it is handed itself as "self"
  auto drawPlace = [&](auto &&self, const whp::PlaceRow &row) -> void {
    const auto children = tree.children.find(row.id);
    const bool hasChildren = children != tree.children.end();

    ImGui::PushID(row.id.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();

    ImGuiTreeNodeFlags nodeFlags =
        ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_OpenOnArrow;
    if (!hasChildren)
      nodeFlags |=
          ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (row.id == selectedId)
      nodeFlags |= ImGuiTreeNodeFlags_Selected;
    if (hasChildren && (filtering || reveal.count(row.id)))
      ImGui::SetNextItemOpen(true);

    const bool open =
        ImGui::TreeNodeEx("##place", nodeFlags, "%s", row.name.c_str());
    if (ImGui::IsItemClicked() &&
        !ImGui::IsItemToggledOpen()) { // the arrow only opens
      selectedId = row.id;
      doubleClicked = ImGui::IsMouseDoubleClicked(0);
    }
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(row.type.c_str());
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(row.title.c_str());

    if (hasChildren && open) {
      for (const whp::PlaceRow *child : children->second)
        self(self, *child);
      ImGui::TreePop();
    }
    ImGui::PopID();
  };

  ImGui::PushID(filtering); // a search has its own open/closed memory
  for (const whp::PlaceRow *root : tree.roots)
    drawPlace(drawPlace, *root);
  ImGui::PopID();
  ImGui::EndTable();

  return doubleClicked;
}

void Window::applyPendingPlaceLink(PlaceEditorOwner owner,
                                   std::string &placeId) {
  if (pendingPlaceLinkOwner_ != owner || pendingPlaceLinkId_.empty())
    return;
  if (placeIndex_.find(pendingPlaceLinkId_) == placeIndex_.end())
    return; // App has not saved it eyt; try next frame
  placeId = pendingPlaceLinkId_;
  pendingPlaceLinkId_.clear();
  pendingPlaceLinkOwner_ = PlaceEditorOwner::None;
}

// A text box (what the source says) plus a "..." button. Returns true on the
// frame "..." is pressed
bool Window::renderPlaceInput(const char *id, char *buffer, size_t bufferSize,
                              float width) {
  ImGui::PushID(id);
  ImGui::SetNextItemWidth(width - 34.0f);
  ImGui::InputTextWithHint("##text", "place", buffer, bufferSize);
  ImGui::SameLine(0.0f, 4.0f);
  const bool open = ImGui::Button("...");
  ImGui::PopID();
  return open;
}

void Window::openPlaceChooser(PlaceEditorOwner owner,
                              const std::string &placeId) {
  placeChooserOwner_ = owner;
  showPlaceChooser_ = true;
  chooserPlaceId_ = placeId;
  chooserFilterBuffer_[0] = '\0';
}

void Window::renderPlaceChooser(
    PlaceEditorOwner owner, std::string &placeId, char *buffer,
    size_t bufferSize,
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  if (placeChooserOwner_ != owner)
    return; // only the form that asked for it renders it

  if (showPlaceChooser_ && !ImGui::IsPopupOpen("Linked Place")) {
    ImGui::OpenPopup("Linked Place");
  }

  if (beginModal("Linked Place", &showPlaceChooser_,
                 ImGuiWindowFlags_AlwaysAutoResize)) {
    applyPendingPlaceLink(
        owner, chooserPlaceId_); // a place made with "New..." gets selected

    bool accept =
        renderPlaceTable(chooserFilterBuffer_, sizeof(chooserFilterBuffer_),
                         chooserPlaceId_, nullptr, ImVec2(560.0f, 300.0f));

    ImGui::Text("Selected: %s", chooserPlaceId_.empty()
                                    ? "(none)"
                                    : placeTitleById(chooserPlaceId_).c_str());
    if (ImGui::Button("New..."))
      openPlaceEditor(owner, nullptr);
    ImGui::SameLine();
    ImGui::BeginDisabled(chooserPlaceId_.empty());
    if (ImGui::Button("Unlink"))
      chooserPlaceId_.clear();
    ImGui::EndDisabled();

    ImGui::Separator();
    if (ImGui::Button("OK"))
      accept = true;
    if (accept) { // OK, or a double-click on a row
      placeId = chooserPlaceId_;
      if (buffer[0] == '\0' && !placeId.empty())
        copyText(buffer, bufferSize,
                 placeTitleById(placeId)); // never overwrite the source's words
      showPlaceChooser_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      showPlaceChooser_ = false;
      ImGui::CloseCurrentPopup();
    }

    renderPlaceEditor(
        owner, knownSources); // inside this popup, so the two modals nest
    ImGui::EndPopup();
  }

  if (!showPlaceChooser_)
    placeChooserOwner_ = PlaceEditorOwner::None;
}

// --- Tabs ---

void Window::renderPlaceNamesTab() {
  for (int i = 0; i < (int)placeNames_.size(); ++i) {
    auto &row = placeNames_[i];
    ImGui::PushID(i);
    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputTextWithHint("##value", i == 0 ? "Primary name" : "Other name",
                             row.value, sizeof(row.value));
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::InputTextWithHint("##lang", "lang", row.lang, sizeof(row.lang));
    ImGui::SameLine(0.0f, 4.0f);
    if (renderDateInput("date", row.date, row.dateText, sizeof(row.dateText),
                        150.0f)) {
      placeDateRow_ = i;
      openDateEditor(DateEditorTarget::PlaceName, row.date);
    }
    ImGui::SameLine();
    const bool removed = ImGui::SmallButton("Remove");
    ImGui::PopID();
    if (removed) {
      placeNames_.erase(placeNames_.begin() + i);
      break;
    }
  }
  if (ImGui::Button("Add name"))
    placeNames_.emplace_back();
  ImGui::TextDisabled(
      "The first name is the primary one. A date says when a name was in use.");
}

void Window::renderPlaceLocationTab() {
  const whp::TypeChoices typeChoices =
      typeChoicesFor("place", placeTypeBuiltIns());
  renderSuggestInput("##type", placeTypeBuffer_, sizeof(placeTypeBuffer_),
                     typeChoices.values, 200.0f);
  ImGui::SameLine();
  ImGui::TextUnformatted("Type");

  ImGui::SetNextItemWidth(200.0f);
  ImGui::InputText("Code", placeCodeBuffer_, sizeof(placeCodeBuffer_));

  std::optional<double> unused;
  const std::string latError =
      whp::parseCoordinate(placeLatBuffer_, 90.0, unused);
  const std::string lonError =
      whp::parseCoordinate(placeLonBuffer_, 180.0, unused);

  ImGui::SetNextItemWidth(200.0f);
  ImGui::InputText("Latitude", placeLatBuffer_, sizeof(placeLatBuffer_));
  if (!latError.empty())
    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", latError.c_str());
  ImGui::SetNextItemWidth(200.0f);
  ImGui::InputText("Longitude", placeLonBuffer_, sizeof(placeLonBuffer_));
  if (!lonError.empty())
    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", lonError.c_str());
  ImGui::TextDisabled(
      "Decimal degrees, like 38.8462 and -77.3064. Leave blank if unknown.");

  ImGui::LabelText("ID", "%s",
                   workingPlace_.id.empty() ? "(assigned on OK)"
                                            : workingPlace_.id.c_str());
}

void Window::renderPlaceParentsTab() {
  for (int i = 0; i < (int)placeParents_.size(); ++i) {
    auto &row = placeParents_[i];
    ImGui::PushID(i);

    const std::string parent = row.parentId.empty()
                                   ? "Choose a place..."
                                   : placeTitleById(row.parentId);
    if (ImGui::Button((parent + "##parent").c_str(), ImVec2(300.0f, 0.0f))) {
      showParentPicker_ =
          true; // opened by renderParentPicker, outside this tab
      parentPickRow_ = i;
      parentPickId_ = row.parentId;
      placeParentFilterBuffer_[0] = '\0';
    }

    ImGui::SameLine(0.0f, 4.0f);
    if (renderDateInput("date", row.date, row.dateText, sizeof(row.dateText),
                        150.0f)) {
      placeDateRow_ = i;
      openDateEditor(DateEditorTarget::PlaceParent, row.date);
    }
    ImGui::SameLine();
    const bool removed = ImGui::SmallButton("Remove");
    ImGui::PopID();
    if (removed) {
      placeParents_.erase(placeParents_.begin() + i);
      break;
    }
  }
  if (ImGui::Button("Add parent"))
    placeParents_.emplace_back();
  ImGui::TextDisabled(
      "The first parent is the main one: it builds the place's title.");
  ImGui::TextDisabled(
      "Add more, with dates, if the place moved between parents.");
}

void Window::renderPlaceLinksTab() {
  for (int i = 0; i < (int)placeUrls_.size(); ++i) {
    auto &row = placeUrls_[i];
    ImGui::PushID(i);
    ImGui::SetNextItemWidth(250.0f);
    ImGui::InputTextWithHint("##url", "https://...", row.url, sizeof(row.url));
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::SetNextItemWidth(130.0f);
    ImGui::InputTextWithHint("##description", "description", row.description,
                             sizeof(row.description));
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::SetNextItemWidth(70.0f);
    ImGui::InputTextWithHint("##type", "type", row.type, sizeof(row.type));
    ImGui::SameLine();
    const bool removed = ImGui::SmallButton("Remove");
    ImGui::PopID();
    if (removed) {
      placeUrls_.erase(placeUrls_.begin() + i);
      break;
    }
  }
  if (ImGui::Button("Add link"))
    placeUrls_.emplace_back();
}

void Window::renderPlaceCitationsTab(
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  renderCitationRefs(CitationEditorOwner::Place,
                     workingPlace_.conclusion.sources, knownSources);
}

// --- The Place Editor ---

void Window::renderPlaceEditor(
    PlaceEditorOwner owner,
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  if (placeEditorOwner_ != owner)
    return; // only the place that asked for it renders it

  if (showPlaceEditor_ && !ImGui::IsPopupOpen("Place Editor")) {
    ImGui::OpenPopup("Place Editor");
  }

  if (beginModal("Place Editor", &showPlaceEditor_,
                 ImGuiWindowFlags_AlwaysAutoResize)) {
    gedcomx::PlaceDescription preview;
    const std::string error = collectPlace(preview);

    ImGui::TextUnformatted(whp::placeTitle(preview, placeIndex_).c_str());
    ImGui::Separator();

    if (ImGui::BeginTabBar("PlaceEditorTab")) {
      auto tab = [&](const char *label, auto &&body) {
        if (ImGui::BeginTabItem(label)) {
          ImGui::BeginChild(
              label, ImVec2(560.0f, 0.0f),
              ImGuiChildFlags_AutoResizeY); // as tal as its tab needs
          body();
          ImGui::EndChild();
          ImGui::EndTabItem();
        }
      };
      tab("Names", [&] { renderPlaceNamesTab(); });
      tab("Location", [&] { renderPlaceLocationTab(); });
      tab("Parents", [&] { renderPlaceParentsTab(); });
      tab("Links", [&] { renderPlaceLinksTab(); });
      tab("Citations", [&] { renderPlaceCitationsTab(knownSources); });
      tab("Notes", [&] { renderEditableNotes(placeNotes_); });
      ImGui::EndTabBar();
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s",
                       error.empty() ? " " : error.c_str());

    ImGui::BeginDisabled(!error.empty());
    if (ImGui::Button("OK")) {
      gedcomx::PlaceDescription p = preview;
      if (!p.type.empty() &&
          whp::findBuiltIn(placeTypeBuiltIns(), p.type).empty())
        rememberCustomType("place", p.type); // genuinely new: save it
      const bool isNew = p.id.empty();
      if (p.id.empty())
        p.id = whp::idgen::generateLocalId("PL_");
      placeSaveResult_ = p;
      if (isNew && owner != PlaceEditorOwner::App &&
          owner != PlaceEditorOwner::List) {
        pendingPlaceLinkOwner_ = owner; // the fact that asked for it links it
                                        // as soon as the place is known
        pendingPlaceLinkId_ = p.id;
      }
      showPlaceEditor_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      showPlaceEditor_ = false;
      ImGui::CloseCurrentPopup();
    }

    // The Date editor renders inside this popup, like it does inside the
    // Citation Editor
    if (auto picked = renderDateEditor(DateEditorTarget::PlaceName)) {
      if (placeDateRow_ >= 0 && placeDateRow_ < (int)placeNames_.size()) {
        auto &row = placeNames_[placeDateRow_];
        row.date = *picked;
        copyText(row.dateText, sizeof(row.dateText), picked->original);
      }
    }
    if (auto picked = renderDateEditor(DateEditorTarget::PlaceParent)) {
      if (placeDateRow_ >= 0 && placeDateRow_ < (int)placeParents_.size()) {
        auto &row = placeParents_[placeDateRow_];
        row.date = *picked;
        copyText(row.dateText, sizeof(row.dateText), picked->original);
      }
    }

    renderParentPicker();
    renderCitationEditor(CitationEditorOwner::Place, knownSources);

    ImGui::EndPopup();
  }

  if (!showPlaceEditor_)
    placeEditorOwner_ = PlaceEditorOwner::None;
}

void Window::renderParentPicker() {
  if (showParentPicker_ && !ImGui::IsPopupOpen("Parent Place")) {
    ImGui::OpenPopup("Parent Place");
  }

  if (beginModal("Parent Place", &showParentPicker_,
                 ImGuiWindowFlags_AlwaysAutoResize)) {
    bool accept = renderPlaceTable(
        placeParentFilterBuffer_, sizeof(placeParentFilterBuffer_),
        parentPickId_, &placeParentExcluded_, ImVec2(560.0f, 300.0f));

    ImGui::BeginDisabled(parentPickId_.empty());
    if (ImGui::Button("OK"))
      accept = true;
    ImGui::EndDisabled();
    if (accept) {
      if (parentPickRow_ >= 0 && parentPickRow_ < (int)placeParents_.size())
        placeParents_[parentPickRow_].parentId = parentPickId_;
      showParentPicker_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      showParentPicker_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
}

// --- The Places List ---

void Window::renderPlaceList(
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  if (showPlaceList_ && !ImGui::IsPopupOpen("Places")) {
    ImGui::OpenPopup("Places");
  }

  ImGui::SetNextWindowSize(ImVec2(520.0f, 440.0f), ImGuiCond_Appearing);
  if (beginModal("Places", &showPlaceList_)) {
    auto editSelected = [&] {
      auto it = placeIndex_.find(selectedPlaceId_);
      if (it != placeIndex_.end())
        openPlaceEditor(PlaceEditorOwner::List, it->second);
    };

    const float footer = ImGui::GetFrameHeightWithSpacing() + 4.0f;
    if (renderPlaceTable(placeFilterBuffer_, sizeof(placeFilterBuffer_),
                         selectedPlaceId_, nullptr, ImVec2(0.0f, -footer)))
      editSelected();

    if (ImGui::Button("New place..."))
      openPlaceEditor(PlaceEditorOwner::List, nullptr);
    ImGui::SameLine();
    ImGui::BeginDisabled(placeIndex_.find(selectedPlaceId_) ==
                         placeIndex_.end());
    if (ImGui::Button("Edit..."))
      editSelected();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Close")) {
      showPlaceList_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%d places", (int)placeRows_.size());

    renderPlaceEditor(PlaceEditorOwner::List,
                      knownSources); // inside ths popup, so the two modals nest
    ImGui::EndPopup();
  }
}
