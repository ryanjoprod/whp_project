#include <algorithm>
#include <cfloat>
#include <cstring>

#include "id_generator.h"
#include "window.h"
#include <imgui_stdlib.h>
#include <string>

#include "gedcomx/citation.h"

namespace {
// GEDCOM X confidence levels. Index 0 means "not set".
constexpr const char *kCitationConfidence[] = {"", "http://gedcomx.org/Low",
                                               "http://gedcomx.org/Medium",
                                               "http://gedcomx.org/High"};

const gedcomx::Citation *
findCitation(const std::vector<gedcomx::Citation> &citations,
             const std::string &id) {
  auto it =
      std::find_if(citations.begin(), citations.end(),
                   [&](const gedcomx::Citation &c) { return c.id == id; });
  return it != citations.end() ? &*it : nullptr;
}

std::string sourceTitle(const std::vector<gedcomx::SourceDescription> &sources,
                        const std::string &sourceId) {
  auto it = std::find_if(
      sources.begin(), sources.end(),
      [&](const gedcomx::SourceDescription &s) { return s.id == sourceId; });
  return it != sources.end() ? it->primaryTitle() : "(unknown source)";
}

// "Source title - p. 12" or "Source title - whole source"
std::string
citationLabel(const gedcomx::SourceReference &ref,
              const std::vector<gedcomx::Citation> &citations,
              const std::vector<gedcomx::SourceDescription> &sources) {
  if (const auto *c = findCitation(citations, ref.citationId))
    return sourceTitle(sources, c->sourceId) + " - " +
           gedcomx::citationSummary(*c);
  // Not in the list (a bare citation of a breand-new source, say): the id still
  // says enough
  if (auto sourceId = gedcomx::bareCitationSourceId(ref.citationId))
    return sourceTitle(sources, *sourceId) + " - whole source";
  return "(unknown citation)";
}
} // namespace

std::optional<gedcomx::Citation> Window::consumeCitationSave() {
  auto result = citationSaveResults_;
  citationSaveResults_.reset();
  return result;
}

std::vector<gedcomx::SourceReference> &Window::citationTargetRefs() {
  switch (citationEditorOwner_) {
  case CitationEditorOwner::Relationship:
    return workingRelationship_.conclusion.sources;
  case CitationEditorOwner::Place:
    return workingPlace_.conclusion.sources;
  case CitationEditorOwner::Event:
    return workingEvent_.conclusion.sources;
  default:
    return workingPerson_.conclusion.sources;
  }
}

// --- The list on the Citations tabs ---

void Window::renderCitationRefs(
    CitationEditorOwner owner, std::vector<gedcomx::SourceReference> &refs,
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  for (int i = 0; i < (int)refs.size(); ++i) {
    ImGui::PushID(i);
    ImGui::BulletText(
        "%s", citationLabel(refs[i], knownCitations_, knownSources).c_str());
    ImGui::SameLine();

    const gedcomx::Citation *citation =
        findCitation(knownCitations_, refs[i].citationId);
    if (citation &&
        !gedcomx::isBare(*citation)) { // a bare citation has nothing to edit
      if (ImGui::SmallButton("Edit"))
        openCitationEditor(owner, citation);
      ImGui::SameLine();
    }

    bool removed = ImGui::SmallButton("Remove");
    ImGui::PopID();
    if (removed) {
      refs.erase(refs.begin() + i);
      break;
    }
  }

  ImGui::Separator();

  std::string callerSourceId;
  switch (owner) {
  case CitationEditorOwner::Person: {
    if (selectedSourceIndex_ >= 0 &&
        selectedSourceIndex_ < (int)knownSources.size())
      callerSourceId = knownSources[selectedSourceIndex_].id;
    break;
  }
  case CitationEditorOwner::Relationship: {
    callerSourceId = relationshipSourceId_;
    break;
  }
  case CitationEditorOwner::Event: {
    callerSourceId = workingEvent_.sourceId;
    break;
  }
  default: // Place has no source
    break;
  }

  // The newest real citation already on this editor, when it belongs to that
  // source (issue #24)
  const gedcomx::Citation *callerCitation = nullptr;
  for (auto it = refs.rbegin(); it != refs.rend(); ++it) {
    const gedcomx::Citation *c = findCitation(knownCitations_, it->citationId);
    if (c && !gedcomx::isBare(*c) && c->sourceId == callerSourceId) {
      callerCitation = c;
      break;
    }
  }

  // Fallback to last saved citation
  if (!callerCitation) {
    const gedcomx::Citation *last =
        findCitation(knownCitations_, lastCitationId_);
    if (last && !gedcomx::isBare(*last) &&
        (callerSourceId.empty() || last->sourceId == callerSourceId))
      callerCitation = last;
  }

  if (ImGui::Button("Add Citation...")) {
    openCitationEditor(owner, nullptr, callerSourceId, callerCitation);
  }
}

// --- The editor ---

void Window::startNewCitationForm() {
  workingCitation_ = gedcomx::Citation{};
  citationDate_ = gedcomx::Date{};
  citationPageBuffer_[0] = citationDateBuffer_[0] = '\0';
  citationConfidenceIndex_ = 0;
}

void Window::fillCitationForm(const gedcomx::Citation &c) {
  workingCitation_ = c;
  whp::copyToBuffer(citationPageBuffer_, c.page.c_str());
  whp::copyToBuffer(citationDateBuffer_, c.date.original.c_str());
  citationDate_ =
      c.date; // the whole date, with its formal form, calendar and sort value

  citationConfidenceIndex_ = 0;
  for (int i = 0; i < IM_ARRAYSIZE(kCitationConfidence); ++i)
    if (c.confidence == kCitationConfidence[i])
      citationConfidenceIndex_ = i;

  citationNotes_.clear();
  fillEditableNotes(citationNotes_, c.notes);
  fillEditableAttributes(citationAttributes_, c.attributes);

  citationReferences_.clear();
  citationReferencesFor_.clear();
  if (!workingCitation_.id.empty())
    pendingReferencesRequest_ =
        ReferencesRequest{ReferencesKind::Citation, c.id};
}

void Window::openCitationEditor(CitationEditorOwner owner,
                                const gedcomx::Citation *existing,
                                const std::string &callerSourceId,
                                const gedcomx::Citation *callerCitation) {
  citationEditorOwner_ = owner;
  showCitationEditor_ = true;
  citationSourceLocked_ = existing != nullptr;

  if (existing)
    fillCitationForm(*existing);
  else if (callerCitation)
    fillCitationForm(*callerCitation); // editable; same rules as picking it in
                                       // the Citation box
  else
    startNewCitationForm();

  // An existing citation keeps its source; a new one starts on the calling
  // editor's source, or on the last cited source when the editor has none
  // (issue #24).
  pendingCitationSourceId_ = existing         ? existing->sourceId
                             : callerCitation ? callerCitation->sourceId
                             : !callerSourceId.empty()  ? callerSourceId
                             : !layerSourceId().empty() ? layerSourceId()
                                                        : lastCitedSourceId_;
  citationSourceIndex_ = -1;
}

void Window::renderEditableNotes(std::vector<EditableNote> &notes) {
  for (int i = 0; i < (int)notes.size(); ++i) {
    ImGui::PushID(i);
    ImGui::InputTextMultiline("##note", &notes[i].text,
                              ImVec2(-FLT_MIN, 70.0f));
    bool removed = ImGui::SmallButton("Remove note");
    ImGui::PopID();
    if (removed) {
      notes.erase(notes.begin() + i);
      break;
    }
  }
  if (ImGui::Button("Add note"))
    notes.emplace_back();
}

void Window::fillEditableNotes(std::vector<EditableNote> &out,
                               const std::vector<gedcomx::Note> &notes) {
  out.clear();
  for (const auto &n : notes) {
    EditableNote note;
    note.lang = n.lang;
    note.subject = n.subject;
    note.text = n.text;
    out.push_back(std::move(note));
  }
}

std::vector<gedcomx::Note>
Window::collectNotes(const std::vector<EditableNote> &notes) {
  std::vector<gedcomx::Note> out;
  for (const auto &n : notes) {
    if (n.text.empty())
      continue; // an empty note is note a note
    out.push_back({n.lang, n.subject, n.text});
  }

  return out;
}

void Window::renderEditableAttributes(
    std::vector<EditableAttribute> &attributes) {
  for (int i = 0; i < (int)attributes.size(); ++i) {
    ImGui::PushID(i);
    ImGui::SetNextItemWidth(140.0f);
    ImGui::InputTextWithHint("##type", "Type", attributes[i].type,
                             sizeof(attributes[i].type));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##value", "Value", attributes[i].value,
                             sizeof(attributes[i].value));
    ImGui::SameLine();
    bool removed = ImGui::SmallButton("Remove");
    ImGui::PopID();
    if (removed) {
      attributes.erase(attributes.begin() + i);
      break;
    }
  }
  if (ImGui::Button("Add attribute"))
    attributes.emplace_back();
}

void Window::fillEditableAttributes(
    std::vector<EditableAttribute> &out,
    const std::vector<gedcomx::Attribute> &attributes) {
  out.clear();
  for (const auto &a : attributes) {
    EditableAttribute row;
    row.id = a.id;
    whp::copyToBuffer(row.type, a.type.c_str());
    whp::copyToBuffer(row.value, a.value.c_str());
    out.push_back(std::move(row));
  }
}

std::vector<gedcomx::Attribute>
Window::collectAttributes(const std::vector<EditableAttribute> &attributes) {
  std::vector<gedcomx::Attribute> out;
  for (const auto &row : attributes) {
    if (row.type[0] == '\0' && row.value[0] == '\0')
      continue; // an empty row is not an attribute
    out.push_back({row.id.empty() ? whp::idgen::generateLocalId("AT_") : row.id,
                   row.type, row.value});
  }

  return out;
}

void Window::setReferences(ReferencesKind kind, const std::string &id,
                           std::vector<storage::Reference> refs) {
  if (kind == ReferencesKind::Source) {
    sourceReferencesFor_ = id;
    sourceReferences_ = std::move(refs);
  } else {
    citationReferencesFor_ = id;
    citationReferences_ = std::move(refs);
  }
}

void Window::renderReferencesTab(const std::vector<storage::Reference> &refs,
                                 bool showCitationColumn) {
  if (refs.empty()) {
    ImGui::TextDisabled("Nothing cites this yet.");
    return;
  }

  auto citationText = [&](const std::string &id) {
    for (const auto &c : knownCitations_)
      if (c.id == id)
        return gedcomx::citationSummary(
            c); // a bare citation	reads "whole source"
    return std::string("(unknown citation)");
  };

  const int columns = showCitationColumn ? 3 : 2;
  if (ImGui::BeginTable("##references", columns,
                        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_ScrollY,
                        ImVec2(520.0f, 180.0f))) {
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 120.f);
    ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
    if (showCitationColumn)
      ImGui::TableSetupColumn("Citation", ImGuiTableColumnFlags_WidthFixed,
                              140.f);
    ImGui::TableHeadersRow();
    for (const auto &r : refs) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(r.kind.c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(r.label.c_str());
      if (showCitationColumn) {
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(citationText(r.citationId).c_str());
      }
    }
    ImGui::EndTable();
  }
}

void Window::renderCitationEditor(
    CitationEditorOwner owner,
    const std::vector<gedcomx::SourceDescription> &knownSources) {
  if (citationEditorOwner_ != owner)
    return; // only the editor that asked for it renders it

  if (showCitationEditor_ && !ImGui::IsPopupOpen("Citation Editor")) {
    ImGui::OpenPopup("Citation Editor");
  }

  if (beginModal("Citation Editor", &showCitationEditor_,
                 ImGuiWindowFlags_AlwaysAutoResize)) {
    if (!pendingCitationSourceId_.empty()) {
      for (int i = 0; i < (int)knownSources.size(); ++i) {
        if (knownSources[i].id == pendingCitationSourceId_) {
          citationSourceIndex_ = i;
          break;
        }
      }
      pendingCitationSourceId_.clear();
    }

    // Source
    bool validSource = citationSourceIndex_ >= 0 &&
                       citationSourceIndex_ < (int)knownSources.size();
    std::string chosen = validSource
                             ? knownSources[citationSourceIndex_].primaryTitle()
                             : "Select a source...";
    if (validSource && !workingCitation_.id.empty())
      chosen += ": " + gedcomx::citationSummary(workingCitation_);

    ImGui::BeginDisabled(citationSourceLocked_);
    if (ImGui::Button((chosen + "##citationSource").c_str(),
                      ImVec2(ImGui::CalcItemWidth(), 0.0f)))
      openSourcePicker(SourcePickerOwner::Citation,
                       validSource ? knownSources[citationSourceIndex_].id : "",
                       workingCitation_.id);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextUnformatted("Source");

    if (!workingCitation_.id.empty())
      ImGui::TextDisabled(
          "Editing a shared citation changes it everywhere it is used.");
    else
      ImGui::TextDisabled("Leave the details blank to cite the whole source.");

    ImGui::InputText("Volume/Page", citationPageBuffer_,
                     sizeof(citationPageBuffer_));

    // the words can be typed (a text-only date); "..." opens the Date editor
    // for the structured form
    ImGui::SetNextItemWidth(ImGui::CalcItemWidth() - 36.0f);
    if (ImGui::InputText("##citationDate", citationDateBuffer_,
                         sizeof(citationDateBuffer_))) {
      gedcomx::DateParts typed;
      typed.kind = gedcomx::DateKind::TextOnly;
      typed.text = citationDateBuffer_;
      citationDate_ = gedcomx::toDate(typed);
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::Button("...##citationDate"))
      openDateEditor(DateEditorTarget::Citation, citationDate_);
    ImGui::SameLine();
    ImGui::TextUnformatted("Date");

    std::string confPreview =
        citationConfidenceIndex_ == 0
            ? "(none)"
            : gedcomx::formatTypeUri(
                  kCitationConfidence[citationConfidenceIndex_]);
    if (ImGui::BeginCombo("Confidence", confPreview.c_str())) {
      for (int i = 0; i < IM_ARRAYSIZE(kCitationConfidence); ++i) {
        std::string label =
            i == 0 ? "(none)" : gedcomx::formatTypeUri(kCitationConfidence[i]);
        if (ImGui::Selectable(label.c_str(), citationConfidenceIndex_ == i))
          citationConfidenceIndex_ = i;
      }
      ImGui::EndCombo();
    }
    ImGui::LabelText("ID", "%s",
                     workingCitation_.id.empty() ? "(assigned on OK)"
                                                 : workingCitation_.id.c_str());

    if (ImGui::BeginTabBar("CitationEditorTabs")) {
      if (ImGui::BeginTabItem("Notes")) {
        renderEditableNotes(citationNotes_);
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem("Attributes")) {
        renderEditableAttributes(citationAttributes_);
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem("References")) {
        if (workingCitation_.id.empty() ||
            citationReferencesFor_ != workingCitation_.id)
          ImGui::TextDisabled("Nothing cites this yet.");
        else
          renderReferencesTab(citationReferences_, false);
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }

    ImGui::Separator();
    ImGui::BeginDisabled(!validSource);
    if (ImGui::Button("OK")) {
      gedcomx::Citation c =
          workingCitation_; // keeps the id when editing, and the formal date
      c.sourceId = knownSources[citationSourceIndex_].id;
      c.page = citationPageBuffer_;
      c.date = citationDate_;
      c.confidence = kCitationConfidence[citationConfidenceIndex_];
      c.notes = collectNotes(citationNotes_);
      c.attributes = collectAttributes(citationAttributes_);

      std::string refId;
      if (c.id.empty() && gedcomx::isBlankCitation(c)) {
        refId = gedcomx::bareCitationId(
            c.sourceId); // whole source; its bare citation already exists
      } else {
        if (c.id.empty())
          c.id = whp::idgen::generateLocalId("C_");
        refId = c.id;
        citationSaveResults_ = c; // App saves it right away, before the person
                                  // or relationship is saved
        lastCitationId_ = refId; // only a real citation is offered again, not a
                                 // whole-source one
      }

      auto &refs = citationTargetRefs();
      bool already = std::any_of(refs.begin(), refs.end(),
                                 [&](const gedcomx::SourceReference &r) {
                                   return r.citationId == refId;
                                 });
      if (!already)
        refs.push_back({refId});

      lastCitedSourceId_ = c.sourceId;
      showCitationEditor_ = false;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      showCitationEditor_ = false;
      ImGui::CloseCurrentPopup();
    }

    if (auto choice =
            renderSourcePicker(SourcePickerOwner::Citation, knownSources)) {
      const int sourceBefore = citationSourceIndex_;
      for (int i = 0; i < (int)knownSources.size(); ++i)
        if (knownSources[i].id == choice->sourceId)
          citationSourceIndex_ = i;

      if (choice->citationId.empty()) {
        // a loaded citation belongs to its row; choosing a source row starts a
        // new one
        if (!workingCitation_.id.empty())
          startNewCitationForm();
      } else if (choice->citationId != workingCitation_.id ||
                 citationSourceIndex_ != sourceBefore) {
        for (const auto &existing : knownCitations_)
          if (existing.id == choice->citationId)
            fillCitationForm(existing);
      }
    }

    if (auto picked = renderDateEditor(DateEditorTarget::Citation)) {
      citationDate_ = *picked;
      citationDateBuffer_[0] = '\0';
      whp::copyToBuffer(citationDateBuffer_, picked->original.c_str());
    }

    ImGui::EndPopup();
  }

  if (!showCitationEditor_)
    citationEditorOwner_ = CitationEditorOwner::None;
}
