#include <cstring>

#include "window.h"

#include "calendar/calendar.h"

namespace {
const char *const kDateKinds[] = {
    "Regular",         "Before",   "After", "About", "Between ... and ...",
    "From ... to ...", "Text only"}; // same order as gedcomx::DateKind
const char *const kDateQualities[] = {"Regular", "Estimated", "Calculated"};
const char *const kDateQualityValues[] = {"", "estimated", "calculated"};

void dateFields(const char *label, const char *id, gedcomx::SimpleDate &d,
                const cal::Calendar *calendar) {
  ImGui::PushID(id);
  ImGui::TextUnformatted(label);

  ImGui::SetNextItemWidth(70.0f);
  ImGui::InputInt("Day", &d.day, 0, 0);
  ImGui::SameLine();

  if (calendar) {
    const char *current =
        d.month == 0 ? "(none)" : calendar->monthName(d.year, d.month);
    ImGui::SetNextItemWidth(130.0f);
      if (ImGui::BeginCombo("Month", *current ? current : "?")) {
        if (ImGui::Selectable("(none)", d.month == 0))
          d.month = 0;
        for (int m = 1; m <= calendar->monthsInYear(d.year); ++m) {
          const bool exists =
              d.year < 1 || calendar->daysInMonth(d.year, m) != 0;
          ImGui::BeginDisabled(!exists);
          if (ImGui::Selectable(calendar->monthName(d.year, m), d.month == m))
            d.month = m;
          ImGui::EndDisabled();
        }
        ImGui::EndCombo();
      }
  } else {
    ImGui::SetNextItemWidth(70.0f);
    ImGui::InputInt("Month", &d.month, 0, 0);
  }

  ImGui::SameLine();
  ImGui::SetNextItemWidth(90.0f);
  ImGui::InputInt("Year", &d.year, 0, 0);
  ImGui::PopID();
}
} // namespace

void Window::openDateEditor(DateEditorTarget target,
                            const gedcomx::Date &initial) {
  const gedcomx::DateParts parts = gedcomx::fromDate(initial);

  dateEditorTarget_ = target;
  showDateEditor_ = true;

  dateKindIndex_ = (int)parts.kind;
  dateStart_ = parts.start;
  dateStop_ = parts.stop;

  dateCalendarIndex_ = 0;
  for (int i = 0; i < (int)cal::calendarNames().size(); ++i)
    if (parts.calendar == cal::calendarNames()[i])
      dateCalendarIndex_ = i;

  dateQualityIndex_ = 0;
  for (int i = 0; i < IM_ARRAYSIZE(kDateQualityValues); ++i)
    if (parts.quality == kDateQualityValues[i])
      dateQualityIndex_ = i;

  dateCalendarNote_.clear();
  dateTextBuffer_[0] = '\0';
  whp::copyToBuffer(dateTextBuffer_, parts.text.c_str());
}

gedcomx::DateParts Window::dateEditorParts() const {
  gedcomx::DateParts p;
  p.kind = (gedcomx::DateKind)dateKindIndex_;
  p.calendar =
      dateCalendarIndex_ == 0 ? "" : cal::calendarNames()[dateCalendarIndex_];
  p.quality = kDateQualityValues[dateQualityIndex_];
  p.start = dateStart_;
  p.stop = dateStop_;
  p.text = dateTextBuffer_;
  return p;
}

void Window::convertDateEditorCalendar(int previousCalendar) {
  gedcomx::DateParts parts = dateEditorParts();
  const std::string calendar = parts.calendar;
  parts.calendar =
      previousCalendar == 0 ? "" : cal::calendarNames()[previousCalendar];

  const gedcomx::CalendarConversion converted =
      gedcomx::convertCalendar(parts, calendar);
  dateCalendarNote_.clear();
  if (converted.change == gedcomx::CalendarChange::OutOfRange) {
    dateCalendarNote_ = std::string("The ") +
                        cal::calendarNames()[dateCalendarIndex_] +
                        " calendar cannot express a date this early.";
    dateCalendarIndex_ = previousCalendar;
    return;
  }
  if (converted.change == gedcomx::CalendarChange::Relabeled)
    return;

  if (converted.change == gedcomx::CalendarChange::Widened) {
    const bool isRange = converted.parts.kind == gedcomx::DateKind::Range ||
                         converted.parts.kind == gedcomx::DateKind::Span;
    dateCalendarNote_ = isRange ? "Converted to a range: a partial date covers "
                                  "different days in another calendar."
                                : "Converted to one day: a partial date covers "
                                  "different days in another calendar.";
  }
  dateKindIndex_ = (int)converted.parts.kind;
  dateStart_ = converted.parts.start;
  dateStop_ = converted.parts.stop;
}

std::optional<gedcomx::Date> Window::renderDateEditor(DateEditorTarget target) {
  std::optional<gedcomx::Date> result;
  if (dateEditorTarget_ != target)
    return result; // only the editor that asked for it renders it

  if (showDateEditor_ && !ImGui::IsPopupOpen("Date")) {
    ImGui::OpenPopup("Date");
  }

  if (beginModal("Date", &showDateEditor_, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::SetNextItemWidth(220.0f);
    ImGui::Combo("Type", &dateKindIndex_, kDateKinds, IM_ARRAYSIZE(kDateKinds));
    ImGui::SetNextItemWidth(220.0f);
    ImGui::Combo("Quality", &dateQualityIndex_, kDateQualities,
                 IM_ARRAYSIZE(kDateQualities));
    ImGui::SetNextItemWidth(220.0f);
    const int previousCalendar = dateCalendarIndex_;
    if (ImGui::Combo("Calendar", &dateCalendarIndex_,
                     cal::calendarNames().data(), (int)cal::calendarNames().size()) &&
        dateCalendarIndex_ != previousCalendar)
      convertDateEditorCalendar(previousCalendar);
    if (!dateCalendarNote_.empty())
      ImGui::TextDisabled("%s", dateCalendarNote_.c_str());

    const auto kind = (gedcomx::DateKind)dateKindIndex_;
    const bool textOnly = kind == gedcomx::DateKind::TextOnly;
    const bool twoDates =
        kind == gedcomx::DateKind::Range || kind == gedcomx::DateKind::Span;

    ImGui::Separator();
    if (textOnly) {
      ImGui::SetNextItemWidth(320.0f);
      ImGui::InputText("Text", dateTextBuffer_, sizeof(dateTextBuffer_));
    } else {
      const cal::Calendar *calendar =
          cal::calendarFor(cal::calendarNames()[dateCalendarIndex_]);
      dateFields(twoDates ? "Start" : "Date", "start", dateStart_, calendar);
      if (twoDates)
        dateFields("End", "stop", dateStop_, calendar);
      ImGui::TextDisabled(
          "Leave the day or month at 0 if unknown. A negative year is BC.");
    }

    const gedcomx::DateParts parts = dateEditorParts();
    const std::string error = gedcomx::validateDateParts(parts);

    ImGui::Separator();
    if (!error.empty()) {
      ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", error.c_str());
    } else {
      const gedcomx::Date preview = gedcomx::toDate(parts);
      ImGui::LabelText("Reads as", "%s",
                       preview.original.empty() ? "(no date)"
                                                : preview.original.c_str());
      ImGui::LabelText("Formal", "%s",
                       preview.formal.empty() ? "-" : preview.formal.c_str());
      ImGui::LabelText("Sort value", "%s",
                       preview.sortValue
                           ? std::to_string(*preview.sortValue).c_str()
                           : "unknown");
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

  if (!showDateEditor_)
    dateEditorTarget_ = DateEditorTarget::None;
  return result;
}

// A text box (typing makes a text-only date) plus a "..." button. Returns true
// on the frame "..." is pressed.
bool Window::renderDateInput(const char *id, gedcomx::Date &date, char *buffer,
                             size_t bufferSize, float width) {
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
