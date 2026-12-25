#include <SDL3/SDL_dialog.h>

#include "window.h"
#include "logger.h"
#include "id_generator.h"
#include "storage/database.h"

using whp::Logger;
using whp::LogLevel;

// --- Open Source File ---

void Window::requestOpenFileDialog() {
    SDL_DialogFileFilter filters[] = {
        { "GEDCOM X (JSON)", "json" },
        { "All files", "*" }
    };

    SDL_ShowOpenFileDialog(&Window::handleFileDialogResult, this, window_, filters, 2, nullptr, true);
}

void Window::handleFileDialogResult(void* userdata, const char* const* filelist, int filter) {
    Window* self = static_cast<Window*>(userdata);
    if (!filelist) return;

    std::lock_guard<std::mutex> lock(self->openedFilesMutex_);
    for (int i = 0; filelist[i] != nullptr; ++i) {
        self->openedFiles_.push_back(filelist[i]);
    }
}

std::vector<std::string> Window::consumeOpenedFiles() {
    std::lock_guard<std::mutex> lock(openedFilesMutex_);
    std::vector<std::string> result = std::move(openedFiles_);
    openedFiles_.clear();
    return result;
}

// --- Open Project ---

void Window::requestOpenProjectDialog() {
    SDL_DialogFileFilter filters[] = { { "WHP Project", "whproj" } };
    SDL_ShowOpenFileDialog(&Window::handleOpenProjectDialogResult, this, window_, filters, 1, nullptr, false);
}

void Window::handleOpenProjectDialogResult(void* userdata, const char* const* filelist, int filter) {
    Window* self = static_cast<Window*>(userdata);
    if (!filelist || !filelist[0]) return;

    std::lock_guard<std::mutex> lock(self->openProjectMutex_);
    self->pendingOpenProjectPath_ = filelist[0];
}

std::optional<std::string> Window::consumeOpenProjectRequest() {
    std::lock_guard<std::mutex> lock(openProjectMutex_);
    std::optional<std::string> result = pendingOpenProjectPath_;
    pendingOpenProjectPath_.reset();
    return result;
}

// --- New Project ---

void Window::requestNewProjectDialog() {
    SDL_ShowOpenFolderDialog(&Window::handleNewProjectFolderDialogResult, this, window_, nullptr, false);
}

void Window::handleNewProjectFolderDialogResult(void* userdata, const char* const* filelist, int filter) {
    Window* self = static_cast<Window*>(userdata);
    if (!filelist || !filelist[0]) return;

    std::lock_guard<std::mutex> lock(self->newProjectFolderMutex_);
    self->pendingNewProjectFolder_ = filelist[0];
}

void Window::renderNewProjectModal() {
    {
        std::lock_guard<std::mutex> lock(newProjectFolderMutex_);
        if (pendingNewProjectFolder_) {
            newProjectFolder_ = *pendingNewProjectFolder_;
            pendingNewProjectFolder_.reset();
            newProjectNameBuffer_[0] = '\0';
            showNewProjectNameModal_ = true;
            ImGui::OpenPopup("New Project");
        }
    }

    if (beginModal("New Project", &showNewProjectNameModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Project location: %s", newProjectFolder_.c_str());
        ImGui::InputText("Project Name", newProjectNameBuffer_, sizeof(newProjectNameBuffer_));

        bool nameEmpty = newProjectNameBuffer_[0] == '\0';
        ImGui::BeginDisabled(nameEmpty);
        if (ImGui::Button("Create")) {
            newProjectResult_ = { newProjectFolder_, std::string(newProjectNameBuffer_) };
            ImGui::CloseCurrentPopup();
            showNewProjectNameModal_ = false;
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
            showNewProjectNameModal_ = false;
        }

        ImGui::EndPopup();
    }
}

std::optional<std::pair<std::string, std::string>> Window::consumeNewProjectRequest() {
    auto result = newProjectResult_;
    newProjectResult_.reset();
    return result;
}

// --- Save Project ---

bool Window::consumeSaveProjectRequest() {
    bool result = saveProjectRequested_;
    saveProjectRequested_ = false;
    return result;
}

// --- Update Child Order ---

bool Window::consumeFillChildOrderRequest() {
    bool result = fillChildOrderRequested_;
    fillChildOrderRequested_ = false;
    return result;
}

// --- Update Date Sort Values ---


bool Window::consumeFillSortValuesRequest() {
    bool result = fillSortValuesRequested_;
    fillSortValuesRequested_ = false;
    return result;
}

// --- Back Up Project ---

void Window::requestBackupDialog() {
    SDL_ShowOpenFolderDialog(&Window::handleBackupFolderDialogResult, this, window_, nullptr, false);
}

void Window::handleBackupFolderDialogResult(void* userdata, const char* const* filelist, int filter) {
    Window* self = static_cast<Window*>(userdata);
    if (!filelist || !filelist[0]) return;

    std::lock_guard<std::mutex> lock(self->backupMutex_);
    self->pendingBackupFolder_ = filelist[0];
}

std::optional<std::string> Window::consumeBackupRequest() {
    std::lock_guard<std::mutex> lock(backupMutex_);
    std::optional<std::string> result = pendingBackupFolder_;
    pendingBackupFolder_.reset();
    return result;
}

// --- Project Switch ---

void Window::confirmProjectSwitch(std::function<void()> onConfirmed) {
    pendingSwitchAction_ = std::move(onConfirmed);
    switchConfirmRequested_ = true;
}

void Window::renderSwitchConfirmModal() {
    if (switchConfirmRequested_) {
        switchConfirmRequested_ = false;
        showSwitchConfirmModal_ = true;
        ImGui::OpenPopup("Confirm Switch Project");
    }

    if (beginModal("Confirm Switch Project", &showSwitchConfirmModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("The current project will be saved before switching.");
        ImGui::Spacing();

        if (ImGui::Button("Switch")) {
            if (pendingSwitchAction_) pendingSwitchAction_();
            ImGui::CloseCurrentPopup();
            showSwitchConfirmModal_ = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            pendingSwitchAction_ = nullptr;
            ImGui::CloseCurrentPopup();
            showSwitchConfirmModal_ = false;
        }

        ImGui::EndPopup();
    }
}

// --- Log Window ---

void Window::renderLogWindow() {
    if (!showLogWindow_) return;

    ImGui::SetNextWindowSize(ImVec2(500, 300), ImGuiCond_FirstUseEver);
    fitNextWindow("Log");
    if (ImGui::Begin("Log", &showLogWindow_)) {
        ImGui::PushTextWrapPos(0.0f);

        for (const auto& entry : Logger::recentEntries()) {
            ImVec4 color = entry.level == LogLevel::Error ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f)
                : entry.level == LogLevel::Warning ? ImVec4(1.0f, 0.8f, 0.3f, 1.0f)
                : ImVec4(0.8f, 0.8f, 0.8f, 1.0f);
            ImGui::TextColored(color, "%s", entry.message.c_str());
        }

        ImGui::PopTextWrapPos();

        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
            ImGui::SetScrollHereY(1.0f);
        }
    }
    ImGui::End();
}

// --- Settings Panel ---

void Window::renderSettingsPanel(int currentNeighborhoodDepth, size_t currentMaxVisibleNodes) {
    if (!showSettingsPanel_) return;

    ImGui::SetNextWindowSize(ImVec2(360, 0), ImGuiCond_FirstUseEver);
    fitNextWindow("Settings");
    if (ImGui::Begin("Settings", &showSettingsPanel_)) {
        ImGui::Text("Physics");
        ImGui::SliderFloat("Replusion", &settings_.repulsionStrength, 1000.0f, 20000.0f);
        ImGui::SliderFloat("Spring Strength", &settings_.springStrength, 0.001f, 0.1f);
        ImGui::SliderFloat("Rest Length", &settings_.restLength, 50.0f, 400.0f);
        ImGui::SliderFloat("Damping", &settings_.damping, 0.5f, 0.99f);
        ImGui::SliderFloat("Centering", &settings_.centeringStrength, 0.0f, 0.05f);
        ImGui::SliderInt("Graph Speed", &settings_.graphStepsPerFrame, 1, 8);

        ImGui::Spacing();
        ImGui::Text("Rendering");
        ImGui::SliderFloat("LOD Zoom Threshold", &settings_.lodZoomThreshold, 0.1f, 1.0f);

        ImGui::Spacing();
        ImGui::Text("Animation");
        ImGui::SliderFloat("Layout Switch (s)", &settings_.layoutAnimationSeconds, 0.0f, 1.0f, "%.2f");

        ImGui::Spacing();
        if (ImGui::Button("Save Settings")) {
            saveSettingsRequested_ = true;
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("Project Settings");

        int depth = currentNeighborhoodDepth;
        if (ImGui::SliderInt("Neighborhood Depth", &depth, 0, 20)) {
            neighborhoodDepthChange_ = depth;
        }

        int maxNodes = static_cast<int>(currentMaxVisibleNodes);
        if (ImGui::SliderInt("Max Visible Nodes", &maxNodes, 10, 10000, "%d", ImGuiSliderFlags_Logarithmic)) {
            maxVisibleNodesChange_ = static_cast<size_t>(maxNodes);
        }
        if (layoutMode_ == LayoutMode::Graph && maxNodes > 1000) {
            ImGui::TextDisabled("Graph physics cost grows with the square of the node count.");
        }
    }

    ImGui::End();
}

bool Window::consumeSaveSettingsRequest() {
    bool result = saveSettingsRequested_;
    saveSettingsRequested_ = false;

    return result;
}

std::optional<int> Window::consumeNeighborhoodDepthChange() {
    auto result = neighborhoodDepthChange_;
    neighborhoodDepthChange_.reset();

    return result;
}

std::optional<size_t> Window::consumeMaxVisibleNodesChange() {
    auto result = maxVisibleNodesChange_;
    maxVisibleNodesChange_.reset();

    return result;
}

// --- Person Modal ---

void Window::renderCreationModals(const std::vector<gedcomx::SourceDescription>& knownSources) {
    if (!personEditorForChild_) renderPersonEditor(knownSources);  // child mode renders inside the Relationship Editor
    renderRelationshipEditor(knownSources);
    renderChildrenEditor(knownSources);
    renderExportModal(knownSources);
    renderLinkPersonModal();
    renderSourceEditor(SourceEditorOwner::App);
    renderPlaceList(knownSources);
    renderPlaceEditor(PlaceEditorOwner::App, knownSources);
    renderCustomTypeList();
    renderPeopleGroups();
}

// --- Export Modal ---

void Window::renderExportModal(const std::vector<gedcomx::SourceDescription>& knownSources) {
    if (showExportModal_ && !ImGui::IsPopupOpen("Export Source")) {
        ImGui::OpenPopup("Export Source");
    }

    if (beginModal("Export Source", &showExportModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Choose a source to export:");

        if (ImGui::BeginCombo("##exportSourceCombo",
            selectedExportSourceIndex_ >= 0 && selectedExportSourceIndex_ < (int)knownSources.size()
            ? knownSources[selectedExportSourceIndex_].primaryTitle().c_str() : "Select a source...")) {
            renderSelectableList < gedcomx::SourceDescription>(
                knownSources, &selectedExportSourceIndex_,
                [](const gedcomx::SourceDescription& s) { return s.primaryTitle(); },
                [](const gedcomx::SourceDescription& s) { return s.id; }
            );
            ImGui::EndCombo();
        }

        bool noSourceSelected = selectedExportSourceIndex_ < 0 || selectedExportSourceIndex_ >= (int)knownSources.size();

        ImGui::Spacing();
        ImGui::BeginDisabled(noSourceSelected);
        if (ImGui::Button("Export...")) {
            exportSourceResult_ = knownSources[selectedExportSourceIndex_].id;
            selectedExportSourceIndex_ = -1;
            ImGui::CloseCurrentPopup();
            showExportModal_ = false;
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
            showExportModal_ = false;
        }

        ImGui::EndPopup();
    }
}

std::optional<std::string> Window::consumeExportSourceRequest() {
    auto result = exportSourceResult_;
    exportSourceResult_.reset();

    return result;
}

void Window::requestExportSaveDialog(const std::string& suggestedFileName) {
    SDL_DialogFileFilter filters[] = { {"GEDCOM X (JSON)", "json"} };
    SDL_ShowSaveFileDialog(&Window::handleExportSaveDialogResult, this, window_, filters, 1, suggestedFileName.c_str());
}

void Window::handleExportSaveDialogResult(void* userdata, const char* const* filelist, int filter) {
    Window* self = static_cast<Window*>(userdata);
    if (!filelist || !filelist[0]) return;

    std::lock_guard<std::mutex> lock(self->exportSaveMutex_);
    self->pendingExportSavePath_ = filelist[0];
}

std::optional<std::string> Window::consumeExportSavePath() {
    std::lock_guard<std::mutex> lock(exportSaveMutex_);
    std::optional<std::string> result = pendingExportSavePath_;
    pendingExportSavePath_.reset();

    return result;
}

// --- Link Person Modal ---

void Window::renderLinkPersonModal() {
    if (showLinkPersonModal_ && !ImGui::IsPopupOpen("Link Person")) {
        ImGui::OpenPopup("Link Person");
    }

    if (beginModal("Link Person", &showLinkPersonModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Link record: %s", linkSourcePersonKey_.c_str());
        ImGui::Separator();
        ImGui::Text("Search for the matching person in another source:");

        if (ImGui::InputText("Search", linkSearchBuffer_, sizeof(linkSearchBuffer_))) {
            pendingLinkSearchQuery_ = linkSearchBuffer_;
            selectedLinkIndex_ = -1;
        }

        // Filter out Person 1 so you can't link to it.
        std::vector<gedcomx::Person> filteredLinkResults;
        for (const auto& p : linkSearchResults_) {
            if (p.id != linkSourcePersonKey_) filteredLinkResults.push_back(p);
        }
        renderSelectableList<gedcomx::Person>(
            filteredLinkResults, &selectedLinkIndex_,
            [](const gedcomx::Person& p) { return p.primaryFullText(); },
            [](const gedcomx::Person& p) { return p.id; }
        );

        bool noneSelected = selectedLinkIndex_ < 0 || selectedLinkIndex_ >= (int)filteredLinkResults.size();

        ImGui::Spacing();
        ImGui::BeginDisabled(noneSelected);
        if (ImGui::Button("Link")) {
            linkPersonResult_ = std::make_pair(linkSourcePersonKey_, filteredLinkResults[selectedLinkIndex_].id);

            linkSearchBuffer_[0] = '\0';
            linkSearchResults_.clear();
            selectedLinkIndex_ = -1;
            ImGui::CloseCurrentPopup();
            showLinkPersonModal_ = false;
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            ImGui::CloseCurrentPopup();
            showLinkPersonModal_ = false;
        }

        ImGui::EndPopup();
    }
}

std::optional<std::pair<std::string, std::string>> Window::consumeLinkPersonRequest() {
    auto result = linkPersonResult_;
    linkPersonResult_.reset();

    return result;
}

std::optional<std::string> Window::consumeLinkSearchQuery() {
    auto result = pendingLinkSearchQuery_;
    pendingLinkSearchQuery_.reset();

    return result;
}

void Window::setLinkSearchResults(const std::vector<gedcomx::Person>& results) {
    linkSearchResults_ = results;
}

// --- Delete Functionality ---

void Window::requestDelete(DeleteRequest::Kind kind, const std::string& key, const std::string& label) {
    pendingDelete_ = DeleteRequest{ kind, key, label };
    showDeleteConfirmModal_ = true;
}

void Window::renderDeleteConfirmModal() {
    if (showDeleteConfirmModal_ && !ImGui::IsPopupOpen("Confirm Delete")) {
        ImGui::OpenPopup("Confirm Delete");
    }

    if (beginModal("Confirm Delete", &showDeleteConfirmModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (pendingDelete_) {
            if (pendingDelete_->kind == DeleteRequest::Kind::Person) {
                ImGui::Text("Delete %s?", pendingDelete_->label.c_str());
                ImGui::Spacing();
                ImGui::TextWrapped("This also removes every relationship this person is in, including any"
                    "outside the current view. The people on the other end are kept.");
            }
            else {
                ImGui::Text("Delete the relationship between %s?", pendingDelete_->label.c_str());
                ImGui::Spacing();
                ImGui::TextWrapped("Both people are kept.");
            }
            ImGui::Spacing();
            ImGui::TextDisabled("This cannot be undone.");
        }

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70f, 0.20f, 0.20f, 1.0f));
        if (ImGui::Button("Delete")) {
            deleteResult_ = pendingDelete_;
            pendingDelete_.reset();
            showDeleteConfirmModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleColor();

        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            pendingDelete_.reset();
            showDeleteConfirmModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

std::optional<Window::DeleteRequest> Window::consumeDeleteRequest() {
    auto result = deleteResult_;
    deleteResult_.reset();
    if (result && result->kind == DeleteRequest::Kind::Person && result->key == selectedPersonId_) {
        selectedPersonId_.clear();  // close the Details panel for a person that no longer exists
    }
    return result;
}

// --- Go To Person Modal ---

void Window::renderGoToPersonModal(const std::vector<gedcomx::SourceDescription>& knownSources) {
    if (showGoToModal_ && !ImGui::IsPopupOpen("Go to Person")) {
        ImGui::OpenPopup("Go to Person");
    }

    if (beginModal("Go to Person", &showGoToModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();  // start typing immediately
        if (ImGui::InputText("Search", goToSearchBuffer_, sizeof(goToSearchBuffer_))) {
            pendingGoToSearchQuery_ = goToSearchBuffer_;
            selectedGoToIndex_ = -1;
        }

        bool go = false;
        if (ImGui::BeginChild("GoToResults", ImVec2(420, 220), true)) {
            if (goToSearchResults_.empty()) {
                ImGui::TextDisabled(goToSearchBuffer_[0] == '\0' ? "Type a name to search all sources." : "No matches.");
            }
            for (int i = 0; i < (int)goToSearchResults_.size(); ++i) {
                const auto& p = goToSearchResults_[i];
                std::string source = p.sourceId;
                for (const auto& s : knownSources) {
                    if (s.id == p.sourceId) {
                        source = s.primaryTitle();
                        break;
                    }
                }
                std::string label = p.primaryFullText() + " (" + source + ")##" + p.id;
                if (ImGui::Selectable(label.c_str(), i == selectedGoToIndex_, ImGuiSelectableFlags_AllowDoubleClick)) {
                    selectedGoToIndex_ = i;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) go = true;
                }
            }
        }
        ImGui::EndChild();  // always paired, even if BeginChild returned false

        const bool noneSelected = selectedGoToIndex_ < 0 || selectedGoToIndex_ >= (int)goToSearchResults_.size();
        ImGui::BeginDisabled(noneSelected);
        if (ImGui::Button("Go")) go = true;
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            showGoToModal_ = false;
            ImGui::CloseCurrentPopup();
        }

        if (go && !noneSelected) {
            goToPersonResult_ = goToSearchResults_[selectedGoToIndex_].id;
            showGoToModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

std::optional<std::string> Window::consumeGoToSearchQuery() {
    auto r = pendingGoToSearchQuery_;
    pendingGoToSearchQuery_.reset();
    return r;
}

void Window::setGoToSearchResults(const std::vector<gedcomx::Person>& results) {
    goToSearchResults_ = results;
}

std::optional<std::string> Window::consumeGoToPersonRequest() {
    auto r = goToPersonResult_;
    goToPersonResult_.reset();
    if (r) selectedPersonId_ = *r;  // open Details for whoeve you landed on
    return r;
}
