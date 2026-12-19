#include <cstring>

#include "window.h"

#include "gedcomx/hebrew_calendar.h"

namespace {
	const char* const kDateCalendars[] = { "Gregorian", "Julian", "Hebrew", "French Republican", "Persian", "Islamic", "Swedish" };
	const char* const kDateKinds[] = { "Regular", "Before", "After", "About", "Between ... and ...", "From ... to ...", "Text only" };  // same order as gedcomx::DateKind
	const char* const kDateQualities[] = { "Regular", "Estimated", "Calculated" };
	const char* const kDateQualityValues[] = { "", "estimated", "calculated" };
	const char* const kDateMonths[] = { "(none)", "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };

	void dateFields(const char* label, const char* id, gedcomx::SimpleDate& d, bool namedMonths, bool hebrew) {
		ImGui::PushID(id);
		ImGui::TextUnformatted(label);

		ImGui::SetNextItemWidth(70.0f);
		ImGui::InputInt("Day", &d.day, 0, 0);
		ImGui::SameLine();
		if (hebrew) {
			const std::string current = d.month == 0 ? "(none)" : (d.month >= 1 && d.month <= 13 ? gedcomx::hebrewMonthName(d.year, d.month) : "?");
			ImGui::SetNextItemWidth(130.0f);
			if (ImGui::BeginCombo("Month", current.c_str())) {
				if (ImGui::Selectable("(none)", d.month == 0)) d.month = 0;
				for (int m = 1; m <= 13; ++m) {
					const bool exists = d.year < 1 || gedcomx::hebrewDaysInMonth(d.year, m) != 0;
					ImGui::BeginDisabled(!exists);
					if (ImGui::Selectable(gedcomx::hebrewMonthName(d.year, m), d.month == m)) d.month = m;
					ImGui::EndDisabled();
				}
				ImGui::EndCombo();
			}
		}
		else if (namedMonths) {
			ImGui::SetNextItemWidth(130.0f);
			ImGui::Combo("Month", &d.month, kDateMonths, IM_ARRAYSIZE(kDateMonths));  // 0 = none, 1..12
		}
		else {
			ImGui::SetNextItemWidth(70.0f);
			ImGui::InputInt("Month", &d.month, 0, 0);
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(90.0f);
		ImGui::InputInt("Year", &d.year, 0, 0);
		ImGui::PopID();
	}
}

void Window::openDateEditor(DateEditorTarget target, const gedcomx::Date& initial) {
	const gedcomx::DateParts parts = gedcomx::fromDate(initial);

	dateEditorTarget_ = target;
	showDateEditor_ = true;

	dateKindIndex_ = (int)parts.kind;
	dateStart_ = parts.start;
	dateStop_ = parts.stop;

	dateCalendarIndex_ = 0;
	for (int i = 0; i < IM_ARRAYSIZE(kDateCalendars); ++i)
		if (parts.calendar == kDateCalendars[i])
			dateCalendarIndex_ = i;

	dateQualityIndex_ = 0;
	for (int i = 0; i < IM_ARRAYSIZE(kDateQualityValues); ++i)
		if (parts.quality == kDateQualityValues[i])
			dateQualityIndex_ = i;

	dateTextBuffer_[0] = '\0';
	strncpy_s(dateTextBuffer_, parts.text.c_str(), sizeof(dateTextBuffer_) - 1);
}

gedcomx::DateParts Window::dateEditorParts() const {
	gedcomx::DateParts p;
	p.kind = (gedcomx::DateKind)dateKindIndex_;
	p.calendar = dateCalendarIndex_ == 0 ? "" : kDateCalendars[dateCalendarIndex_];
	p.quality = kDateQualityValues[dateQualityIndex_];
	p.start = dateStart_;
	p.stop = dateStop_;
	p.text = dateTextBuffer_;
	return p;
}

std::optional<gedcomx::Date> Window::renderDateEditor(DateEditorTarget target) {
	std::optional<gedcomx::Date> result;
	if (dateEditorTarget_ != target) return result;  // only the editor that asked for it renders it

	if (showDateEditor_ && !ImGui::IsPopupOpen("Date")) {
		ImGui::OpenPopup("Date");
	}

	if (beginModal("Date", &showDateEditor_, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::SetNextItemWidth(220.0f);
		ImGui::Combo("Type", &dateKindIndex_, kDateKinds, IM_ARRAYSIZE(kDateKinds));
		ImGui::SetNextItemWidth(220.0f);
		ImGui::Combo("Quality", &dateQualityIndex_, kDateQualities, IM_ARRAYSIZE(kDateQualities));
		ImGui::SetNextItemWidth(220.0f);
		ImGui::Combo("Calendar", &dateCalendarIndex_, kDateCalendars, IM_ARRAYSIZE(kDateCalendars));

		const auto kind = (gedcomx::DateKind)dateKindIndex_;
		const bool textOnly = kind == gedcomx::DateKind::TextOnly;
		const bool twoDates = kind == gedcomx::DateKind::Range || kind == gedcomx::DateKind::Span;
		const bool namedMonths = dateCalendarIndex_ <= 1;  // Gregorian and Julian

		ImGui::Separator();
		if (textOnly) {
			ImGui::SetNextItemWidth(320.0f);
			ImGui::InputText("Text", dateTextBuffer_, sizeof(dateTextBuffer_));
		}
		else {
			dateFields(twoDates ? "Start" : "Date", "start", dateStart_, namedMonths, dateCalendarIndex_ == 2);
			if (twoDates) dateFields("End", "stop", dateStop_, namedMonths, dateCalendarIndex_ == 2);
			ImGui::TextDisabled("Leave the day or month at 0 if unknown. A negative year is BC.");
		}

		const gedcomx::DateParts parts = dateEditorParts();
		const std::string error = gedcomx::validateDateParts(parts);

		ImGui::Separator();
		if (!error.empty()) {
			ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", error.c_str());
		}
		else {
			const gedcomx::Date preview = gedcomx::toDate(parts);
			ImGui::LabelText("Reads as", "%s", preview.original.empty() ? "(no date)" : preview.original.c_str());
			ImGui::LabelText("Formal", "%s", preview.formal.empty() ? "-" : preview.formal.c_str());
			ImGui::LabelText("Sort value", "%s", preview.sortValue ? std::to_string(*preview.sortValue).c_str() : "unknown");
		}

		ImGui::Separator();
		ImGui::BeginDisabled(!error.empty());
		if (ImGui::Button("OK")) {
			result = gedcomx::toDate(parts);
			showDateEditor_ = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndDisabled();

		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			showDateEditor_ = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	if (!showDateEditor_) dateEditorTarget_ = DateEditorTarget::None;
	return result;
}

// A text box (typing makes a text-only date) plus a "..." button. Returns true on the frame "..." is pressed.
bool Window::renderDateInput(const char* id, gedcomx::Date& date, char* buffer, size_t bufferSize, float width) {
	ImGui::PushID(id);
	ImGui::SetNextItemWidth(width - 34.0f);
	if (ImGui::InputTextWithHint("##text", "date", buffer, bufferSize)) {
		gedcomx::DateParts typed;
		typed.kind = gedcomx::DateKind::TextOnly;
		typed.text = buffer;
		date = gedcomx::toDate(typed);
	}
	ImGui::SameLine(0.0f, 4.0f);
	const bool open = ImGui::Button("...");
	ImGui::PopID();
	return open;
}