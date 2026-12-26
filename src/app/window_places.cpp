#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstring>

#include "window.h"
#include "id_generator.h"

namespace {
	constexpr const char* kPlaceTypes[] = { "Country", "State", "Province", "County", "Township", "Parish", "District", "Cemetery", "Church", "Building" };

	void copyText(char* dest, size_t size, const std::string& text) {
		dest[0] = '\0';
		whp::copyToBuffer(dest, size, text.c_str());
	}

	const std::vector<std::string>& placeTypeBuiltIns() {
		static const std::vector<std::string> v(std::begin(kPlaceTypes), std::end(kPlaceTypes));
		return v;
	}
}

// --- Known places (pushed by App) ---

void Window::setKnownPlaces(const std::vector<gedcomx::PlaceDescription>& places) {
	knownPlaces_ = places;
	placeIndex_ = whp::indexPlaces(knownPlaces_);

	placePickList_.clear();
	for (const auto& p : knownPlaces_)
		placePickList_.emplace_back(whp::placeTitle(p, placeIndex_), p.id);
	std::sort(placePickList_.begin(), placePickList_.end(),
		[](const auto& a, const auto& b) {
			return lowered(a.first) < lowered(b.first);
	});
}

std::optional<gedcomx::PlaceDescription> Window::consumePlaceSave() {
	auto result = placeSaveResult_;
	placeSaveResult_.reset();
	return result;
}

std::string Window::placeTitleById(const std::string& id) const {
	auto it = placeIndex_.find(id);
	return it == placeIndex_.end() ? id + " (missing)" : whp::placeTitle(*it->second, placeIndex_);
}

// --- Open and collect ---

void Window::openPlaceEditor(PlaceEditorOwner owner, const gedcomx::PlaceDescription* existing) {
	placeEditorOwner_ = owner;
	showPlaceEditor_ = true;
	workingPlace_ = existing ? *existing : gedcomx::PlaceDescription{};
	pendingPlaceLinkId_.clear();
	pendingPlaceLinkOwner_ = PlaceEditorOwner::None;

	copyText(placeTypeBuffer_, sizeof(placeTypeBuffer_), workingPlace_.type);
	copyText(placeCodeBuffer_, sizeof(placeCodeBuffer_), workingPlace_.code);
	copyText(placeLatBuffer_, sizeof(placeLatBuffer_), workingPlace_.latitude ? whp::formatCoordinate(*workingPlace_.latitude) : "");
	copyText(placeLonBuffer_, sizeof(placeLonBuffer_), workingPlace_.longitude ? whp::formatCoordinate(*workingPlace_.longitude) : "");

	placeNames_.clear();
	for (const auto& n : workingPlace_.names) {
		EditablePlaceName row;
		copyText(row.value, sizeof(row.value), n.value);
		copyText(row.lang, sizeof(row.lang), n.lang);
		row.date = n.date;
		copyText(row.dateText, sizeof(row.dateText), n.date.original);
		placeNames_.push_back(row);
	}
	if (placeNames_.empty()) placeNames_.emplace_back();  // a new place starts with one empty name

	placeParents_.clear();
	for (const auto& j : workingPlace_.jurisdictions) {
		EditablePlaceParent row;
		row.parentId = j.parentId;
		row.date = j.date;
		copyText(row.dateText, sizeof(row.dateText), j.date.original);
		placeParents_.push_back(row);
	}

	placeUrls_.clear();
	for (const auto& u : workingPlace_.urls) {
		EditablePlaceUrl row;
		copyText(row.url, sizeof(row.url), u.url);
		copyText(row.description, sizeof(row.description), u.description);
		copyText(row.type, sizeof(row.type), u.type);
		placeUrls_.push_back(row);
	}

	fillEditableNotes(placeNotes_, workingPlace_.conclusion.notes);

	placeParentExcluded_.clear();
	if (!workingPlace_.id.empty()) {
		placeParentExcluded_ = whp::placeDescendants(workingPlace_.id, knownPlaces_);
		placeParentExcluded_.insert(workingPlace_.id);
	}
	placeParentFilterBuffer_[0] = '\0';
	placeDateRow_ = -1;
}

std::string Window::collectPlace(gedcomx::PlaceDescription& out) const {
	out = workingPlace_;  // keeps the id, confidence, language and citations
	const std::string typedType = whp::trimType(placeTypeBuffer_);
	const std::string builtInType = whp::findBuiltIn(placeTypeBuiltIns(), typedType);
	out.type = builtInType.empty() ? typedType : builtInType;  // "country" becomes Country
	out.code = placeCodeBuffer_;

	if (std::string e = whp::parseCoordinate(placeLatBuffer_, 90.0, out.latitude); !e.empty()) return "Latitude: " + e;
	if (std::string e = whp::parseCoordinate(placeLonBuffer_, 180.0, out.longitude); !e.empty()) return "Longitude: " + e;

	out.names.clear();
	for (const auto& row : placeNames_) {
		if (row.value[0] == '\0') continue;  // a blank row is not a name
		out.names.push_back({ row.lang, row.value, row.date });
	}

	out.jurisdictions.clear();
	for (const auto& row : placeParents_)
		out.jurisdictions.push_back({ row.parentId, row.date });

	out.urls.clear();
	for (const auto& row : placeUrls_) {
		if (row.url[0] == '\0' && row.description[0] == '\0' && row.type[0] == '\0') continue;
		out.urls.push_back({ row.url, row.description, row.type });
	}

	out.conclusion.notes = collectNotes(placeNotes_);
	return whp::validatePlace(out);
}

// A combo that picks a place by title, with a filter. Returns true on the frame a place is picked
bool Window::renderPlacePicker(const char* id, std::string& placeId, const std::unordered_set<std::string>* excluded, float width) {
	bool picked = false;
	const std::string preview = placeId.empty() ? "Choose a place..." : placeTitleById(placeId);

	ImGui::SetNextItemWidth(width);
	if (ImGui::BeginCombo(id, preview.c_str())) {
		if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
		ImGui::InputTextWithHint("##filter", "Filter...", placeParentFilterBuffer_, sizeof(placeParentFilterBuffer_));  // one filter box shared by every picker
		const std::string needle = lowered(placeParentFilterBuffer_);

		for (const auto& entry : placePickList_) {
			if (excluded && excluded->count(entry.second)) continue;
			if (!needle.empty() && lowered(entry.first).find(needle) == std::string::npos) continue;
			ImGui::PushID(entry.second.c_str());
			if (ImGui::Selectable(entry.first.c_str(), entry.second == placeId)) {
				placeId = entry.second;
				placeParentFilterBuffer_[0] = '\0';
				picked = true;
			}
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	return picked;
}

void Window::applyPendingPlaceLink(PlaceEditorOwner owner, std::string& placeId) {
	if (pendingPlaceLinkOwner_ != owner || pendingPlaceLinkId_.empty()) return;
	if (placeIndex_.find(pendingPlaceLinkId_) == placeIndex_.end()) return;  // App has not saved it eyt; try next frame
	placeId = pendingPlaceLinkId_;
	pendingPlaceLinkId_.clear();
	pendingPlaceLinkOwner_ = PlaceEditorOwner::None;
}

// A text box (what the source says) plus a "..." button. Returns true on the frame "..." is pressed
bool Window::renderPlaceInput(const char* id, char* buffer, size_t bufferSize, float width) {
	ImGui::PushID(id);
	ImGui::SetNextItemWidth(width - 34.0f);
	ImGui::InputTextWithHint("##text", "place", buffer, bufferSize);
	ImGui::SameLine(0.0f, 4.0f);
	const bool open = ImGui::Button("...");
	ImGui::PopID();
	return open;
}

void Window::openPlaceChooser(PlaceEditorOwner owner, const std::string& placeId) {
	placeChooserOwner_ = owner;
	showPlaceChooser_ = true;
	chooserPlaceId_ = placeId;
	placeParentFilterBuffer_[0] = '\0';
}

void Window::renderPlaceChooser(PlaceEditorOwner owner, std::string& placeId, char* buffer, size_t bufferSize, const std::vector<gedcomx::SourceDescription>& knownSources) {
	if (placeChooserOwner_ != owner) return;  // only the form that asked for it renders it

	if (showPlaceChooser_ && !ImGui::IsPopupOpen("Linked Place")) {
		ImGui::OpenPopup("Linked Place");
	}

	if (beginModal("Linked Place", &showPlaceChooser_, ImGuiWindowFlags_AlwaysAutoResize)) {
		applyPendingPlaceLink(owner, chooserPlaceId_);  // a place made with "New..." gets selected

		renderPlacePicker("##linkedPlace", chooserPlaceId_, nullptr, 320.0f);
		ImGui::SameLine();
		if (ImGui::Button("New...")) openPlaceEditor(owner, nullptr);
		ImGui::SameLine();
		ImGui::BeginDisabled(chooserPlaceId_.empty());
		if (ImGui::Button("Unlink")) chooserPlaceId_.clear();
		ImGui::EndDisabled();

		ImGui::Separator();
		if (ImGui::Button("OK")) {
			placeId = chooserPlaceId_;
			if (buffer[0] == '\0' && !placeId.empty())
				copyText(buffer, bufferSize, placeTitleById(placeId));  // never overwrite the source's words
			showPlaceChooser_ = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			showPlaceChooser_ = false;
			ImGui::CloseCurrentPopup();
		}

		renderPlaceEditor(owner, knownSources);  // inside this popup, so the two modals nest
		ImGui::EndPopup();
	}

	if (!showPlaceChooser_) placeChooserOwner_ = PlaceEditorOwner::None;
}

// --- Tabs ---

void Window::renderPlaceNamesTab() {
	for (int i = 0; i < (int)placeNames_.size(); ++i) {
		auto& row = placeNames_[i];
		ImGui::PushID(i);
		ImGui::SetNextItemWidth(220.0f);
		ImGui::InputTextWithHint("##value", i == 0 ? "Primary name" : "Other name", row.value, sizeof(row.value));
		ImGui::SameLine(0.0f, 4.0f);
		ImGui::InputTextWithHint("##lang", "lang", row.lang, sizeof(row.lang));
		ImGui::SameLine(0.0f, 4.0f);
		if (renderDateInput("date", row.date, row.dateText, sizeof(row.dateText), 150.0f)) {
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
	if (ImGui::Button("Add name")) placeNames_.emplace_back();
	ImGui::TextDisabled("The first name is the primary one. A date says when a name was in use.");
}

void Window::renderPlaceLocationTab() {
	const whp::TypeChoices typeChoices = typeChoicesFor("place", placeTypeBuiltIns());
	renderSuggestInput("##type", placeTypeBuffer_, sizeof(placeTypeBuffer_), typeChoices.values, 200.0f);
	ImGui::SameLine();
	ImGui::TextUnformatted("Type");
	
	ImGui::SetNextItemWidth(200.0f);
	ImGui::InputText("Code", placeCodeBuffer_, sizeof(placeCodeBuffer_));

	std::optional<double> unused;
	const std::string latError = whp::parseCoordinate(placeLatBuffer_, 90.0, unused);
	const std::string lonError = whp::parseCoordinate(placeLonBuffer_, 180.0, unused);

	ImGui::SetNextItemWidth(200.0f);
	ImGui::InputText("Latitude", placeLatBuffer_, sizeof(placeLatBuffer_));
	if (!latError.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", latError.c_str());
	ImGui::SetNextItemWidth(200.0f);
	ImGui::InputText("Longitude", placeLonBuffer_, sizeof(placeLonBuffer_));
	if (!lonError.empty())
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", lonError.c_str());
	ImGui::TextDisabled("Decimal degrees, like 38.8462 and -77.3064. Leave blank if unknown.");

	ImGui::LabelText("ID", "%s", workingPlace_.id.empty() ? "(assigned on OK)" : workingPlace_.id.c_str());
}

void Window::renderPlaceParentsTab() {
	for (int i = 0; i < (int)placeParents_.size(); ++i) {
		auto& row = placeParents_[i];
		ImGui::PushID(i);

		renderPlacePicker("##parent", row.parentId, &placeParentExcluded_, 300.0f);

		ImGui::SameLine(0.0f, 4.0f);
		if (renderDateInput("date", row.date, row.dateText, sizeof(row.dateText), 150.0f)) {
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
	ImGui::TextDisabled("The first parent is the main one: it builds the place's title.");
	ImGui::TextDisabled("Add more, with dates, if the place moved between parents.");
}

void Window::renderPlaceLinksTab() {
	for (int i = 0; i < (int)placeUrls_.size(); ++i) {
		auto& row = placeUrls_[i];
		ImGui::PushID(i);
		ImGui::SetNextItemWidth(250.0f);
		ImGui::InputTextWithHint("##url", "https://...", row.url, sizeof(row.url));
		ImGui::SameLine(0.0f, 4.0f);
		ImGui::SetNextItemWidth(130.0f);
		ImGui::InputTextWithHint("##description", "description", row.description, sizeof(row.description));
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
	if (ImGui::Button("Add link")) placeUrls_.emplace_back();
}

void Window::renderPlaceCitationsTab(const std::vector<gedcomx::SourceDescription>& knownSources) {
	renderCitationRefs(CitationEditorOwner::Place, workingPlace_.conclusion.sources, knownSources);
}

// --- The Place Editor ---

void Window::renderPlaceEditor(PlaceEditorOwner owner, const std::vector<gedcomx::SourceDescription>& knownSources) {
	if (placeEditorOwner_ != owner) return;  // only the place that asked for it renders it

	if (showPlaceEditor_ && !ImGui::IsPopupOpen("Place Editor")) {
		ImGui::OpenPopup("Place Editor");
	}

	if (beginModal("Place Editor", &showPlaceEditor_, ImGuiWindowFlags_AlwaysAutoResize)) {
		gedcomx::PlaceDescription preview;
		const std::string error = collectPlace(preview);

		ImGui::TextUnformatted(whp::placeTitle(preview, placeIndex_).c_str());
		ImGui::Separator();

		if (ImGui::BeginTabBar("PlaceEditorTab")) {
			auto tab = [&](const char* label, auto&& body) {
				if (ImGui::BeginTabItem(label)) {
					ImGui::BeginChild(label, ImVec2(560.0f, 0.0f), ImGuiChildFlags_AutoResizeY);  // as tal as its tab needs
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
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", error.empty() ? " " : error.c_str());

		ImGui::BeginDisabled(!error.empty());
		if (ImGui::Button("OK")) {
			gedcomx::PlaceDescription p = preview;
			if (!p.type.empty() && whp::findBuiltIn(placeTypeBuiltIns(), p.type).empty())
				rememberCustomType("place", p.type);  // genuinely new: save it
			const bool isNew = p.id.empty();
			if (p.id.empty())
				p.id = whp::idgen::generateLocalId("PL_");
			placeSaveResult_ = p;
			if (isNew && owner != PlaceEditorOwner::App && owner != PlaceEditorOwner::List) {
				pendingPlaceLinkOwner_ = owner;  // the fact that asked for it links it as soon as the place is known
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

		// The Date editor renders inside this popup, like it does inside the Citation Editor
		if (auto picked = renderDateEditor(DateEditorTarget::PlaceName)) {
			if (placeDateRow_ >= 0 && placeDateRow_ < (int)placeNames_.size()) {
				auto& row = placeNames_[placeDateRow_];
				row.date = *picked;
				copyText(row.dateText, sizeof(row.dateText), picked->original);
			}
		}
		if (auto picked = renderDateEditor(DateEditorTarget::PlaceParent)) {
			if (placeDateRow_ >= 0 && placeDateRow_ < (int)placeParents_.size()) {
				auto& row = placeParents_[placeDateRow_];
				row.date = *picked;
				copyText(row.dateText, sizeof(row.dateText), picked->original);
			}
		}

		renderCitationEditor(CitationEditorOwner::Place, knownSources);

		ImGui::EndPopup();
	}

	if (!showPlaceEditor_) placeEditorOwner_ = PlaceEditorOwner::None;
}

// --- The Places List ---

void Window::renderPlaceList(const std::vector<gedcomx::SourceDescription>& knownSources) {
	if (showPlaceList_ && !ImGui::IsPopupOpen("Places")) {
		ImGui::OpenPopup("Places");
	}

	ImGui::SetNextWindowSize(ImVec2(520.0f, 440.0f), ImGuiCond_Appearing);
	if (beginModal("Places", &showPlaceList_)) {
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputTextWithHint("##placeFilter", "Filter...", placeFilterBuffer_, sizeof(placeFilterBuffer_));
		const std::string needle = lowered(placeFilterBuffer_);

		auto editSelected = [&] {
			auto it = placeIndex_.find(selectedPlaceId_);
			if (it != placeIndex_.end())
				openPlaceEditor(PlaceEditorOwner::List, it->second);
		};

		if (ImGui::BeginChild("##placeRows", ImVec2(0.0f, -(ImGui::GetFrameHeightWithSpacing() + 4.0f)))) {
			for (const auto& entry : placePickList_) {
				if (!needle.empty() && lowered(entry.first).find(needle) == std::string::npos) continue;
				ImGui::PushID(entry.second.c_str());
				if (ImGui::Selectable(entry.first.c_str(), entry.second == selectedPlaceId_, ImGuiSelectableFlags_AllowDoubleClick)) {
					selectedPlaceId_ = entry.second;
					if (ImGui::IsMouseDoubleClicked(0)) editSelected();
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();

		if (ImGui::Button("New place..."))
			openPlaceEditor(PlaceEditorOwner::List, nullptr);
		ImGui::SameLine();
		ImGui::BeginDisabled(placeIndex_.find(selectedPlaceId_) == placeIndex_.end());
		if (ImGui::Button("Edit...")) editSelected();
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Close")) {
			showPlaceList_ = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		ImGui::TextDisabled("%d places", (int)placePickList_.size());

		renderPlaceEditor(PlaceEditorOwner::List, knownSources);  // inside ths popup, so the two modals nest
		ImGui::EndPopup();
	}
}
