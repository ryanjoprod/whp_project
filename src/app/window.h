#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include "animation/tween.h"

#include "gedcomx/citation.h"
#include "gedcomx/date_parts.h"
#include "gedcomx/event.h"
#include "gedcomx/fact.h"
#include "gedcomx/parent_child.h"
#include "gedcomx/person.h"
#include "gedcomx/relationship.h"
#include "gedcomx/source_description.h"

#include "storage/database.h"

#include "app_settings.h"
#include "camera.h"
#include "camera_move.h"
#include "child_link_plan.h"
#include "event_picker_logic.h"
#include "person_picker_logic.h"
#include "place_logic.h"
#include "source_logic.h"
#include "text_format.h"
#include "tree_layout.h"
#include "type_choices.h"
#include "window_state.h"

inline std::string lowered(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return (char)std::tolower(c); });
  return s;
}

struct EditableNote {
  std::string lang;
  std::string subject; // kept as loaded; the UI only edits the text
  std::string text;
};

enum class ReferencesKind { Source, Citation };

struct ReferencesRequest {
  ReferencesKind kind;
  std::string id;
};

struct EditableAttribute {
  std::string id; // kept as loaded; new rows get one when collected
  char type[128] = "";
  char value[256] = "";
};

struct EditablePlaceName {
  char value[256] = "";
  char lang[16] = "";
  gedcomx::Date date;
  char dateText[128] = "";
};

struct EditablePlaceParent {
  std::string parentId;
  gedcomx::Date date;
  char dateText[128] = "";
};

struct EditablePlaceUrl {
  char url[512] = "";
  char description[256] = "";
  char type[64] = "";
};

struct EventChange {
  gedcomx::Event
      event; // a loaded event keeps its row keys; a new one has local ids
  std::string sourceId;
  std::string personRowKey; // who editor asked, so App can refresh that list
};

// "#RRGGBB" to an ImGui color; grey if it is missing or malformed
inline ImU32 colorFromHex(const std::string &hex) {
  unsigned int rgb = 0;
  if (hex.size() != 7 || std::sscanf(hex.c_str(), "#%6x", &rgb) != 1)
    return IM_COL32(128, 128, 128, 255);

  return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
}

// What the People Groups window shows about one saved group. App fills it in.
struct GroupDetails {
  long long groupId = 0;
  std::string founderKey;
  std::string founderName;
  std::vector<std::pair<std::string, std::string>>
      members;                 // (person key, name), added by hand
  std::size_t totalPeople = 0; // founder, members and all their descendants
};

struct GroupMemberChange {
  long long groupId = 0;
  std::string personKey;
  bool add = true; // false = remove
};

struct SourceChoice {
  std::string sourceId;
  std::string citationId; // "" = the source itself
};

// Names one link on the canvas, so App can say how many sources state it
inline std::string linkKey(const gedcomx::Relationship &rel) {
  return rel.type + '\n' + rel.person1Id + '\n' + rel.person2Id;
}

class Window {
public:
  explicit Window(const whp::WindowState &saved = whp::WindowState());
  ~Window();

  Window(const Window &) = delete;
  Window &operator=(const Window &) = delete;

  whp::WindowState captureWindowState(); // current normal rectangle and
                                         // maximized flag, for savin at exit
  enum class ViewMode { AllSources, Aggregate, SingleSource };

  bool isRunning() const;
  void processEvents();
  void beginFrame();
  void renderTitleBarAndMenu(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void
  renderCanvas(const std::vector<gedcomx::Person> &people,
               const std::vector<gedcomx::Relationship> &relationships,
               const std::vector<gedcomx::SourceDescription> &knownSources,
               const std::unordered_map<std::string, std::vector<std::string>>
                   &aggregateSourceIds);
  void endFrame();
  void setLinkSourceCounts(std::unordered_map<std::string, size_t> counts) {
    linkSourceCounts_ = std::move(counts); // for the Aggregate view
  }
  void setLiveRedraw(
      std::function<void()> redraw); // called while the OS hold the main loop
                                     // (a resize drag); nullptr stop it

  // Window resize and reframe
  std::string consumeReRootRequest();
  void requestRefit() { needsRefit_ = true; }
  void setRootPerson(const std::string &id) {
    rootPersonId_ = id;
  } // the person the view is centered on
  void setEvictedCount(size_t n) { evictedCount_ = n; }
  void requestCenterOnRoot() {
    centerOnRoot_ = true;
  } // keeps zoom, recent on the root person
  void requestFocusOn(
      const std::string &personId) { // Go To Person for someone already on
                                     // screen: glide the camera to them
    focusPersonId_ = personId;
    focusStarted_ = false;
    selectedPersonId_ = personId; // the node that is drawn (in Aggregate it is
                                  // the merged node's id)
  }

  // File menu requests
  void requestOpenFileDialog();
  std::vector<std::string> consumeOpenedFiles();
  void requestOpenProjectDialog();
  std::optional<std::string> consumeOpenProjectRequest();
  void setProjectOpen(bool open) { projectOpen_ = open; }
  void setRecentProjects(const std::vector<std::string> &paths) {
    recentProjects_ = paths;
  }
  void requestNewProjectDialog();
  std::optional<std::pair<std::string, std::string>> consumeNewProjectRequest();
  void requestSaveProject() { saveProjectRequested_ = true; }
  bool consumeSaveProjectRequest();
  void requestBackupDialog();
  std::optional<std::string>
  consumeBackupRequest(); // the folder the user picked, once

  // Call this instead of acting immediately, whenever a New/Open Project
  // request meeds to first confirm discarding unsaved session state.
  void confirmProjectSwitch(std::function<void()> onConfirmed);

  // Camera state
  void setCameraState(float x, float y, float zoom) {
    camera_.setState(ImVec2(x, y), zoom);
  }
  ImVec2 cameraOffset() const { return camera_.offset(); }
  float cameraZoom() const { return camera_.zoom(); }
  bool treeLayout() const { return layoutMode_ == LayoutMode::Tree; }
  void setTreeLayout(bool tree) {
    layoutMode_ = tree ? LayoutMode::Tree : LayoutMode::Graph;
  }
  std::string lastCitationId() const { return lastCitationId_; }
  void setLastCitationId(const std::string &id) { lastCitationId_ = id; }
  std::string lastCitedSourceId() const { return lastCitedSourceId_; }
  void setLastCitedSourceId(const std::string &id) { lastCitedSourceId_ = id; }

  // Error Logging
  void renderLogWindow();
  void toggleLogWindow() { showLogWindow_ = !showLogWindow_; }

  // Physics Settings
  void setPhysicsSettings(const whp::AppSettings &settings) {
    settings_ = settings;
  }
  whp::AppSettings physicsSettings() const { return settings_; }

  // Settings Panel
  void renderSettingsPanel(int currentNeighborhoodDepth,
                           size_t currentMaxVisibleNodes);
  void toggleSettingsPanel() { showSettingsPanel_ = !showSettingsPanel_; }
  bool consumeSaveSettingsRequest();

  // Per-project settings: Window displayss current values (passed in each
  // frame) and reports back if the user changed something - App owns the
  // actual values and decides what to do with a change (e.g. re-root)
  std::optional<int> consumeNeighborhoodDepthChange();
  std::optional<size_t> consumeMaxVisibleNodesChange();

  // A text box that suggests matching words in a list under it. Returns true
  // when the text changed.
  bool renderSuggestInput(const char *id, char *buffer, size_t size,
                          const std::vector<std::string> &suggestions,
                          float width);

  // Modal window methods
  void renderCreationModals(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderExportModal(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void requestExportModal() {
    showExportModal_ = true;
    exportSourceId_.clear();
    sourceFilterBuffer_[0] = '\0';
  }
  void requestExportSaveDialog(const std::string &suggestedFileName);

  // Modal window state
  void requestNewSourceEditor() {
    openSourceEditor(SourceEditorOwner::App, nullptr);
  }
  void requestEditSourceEditor(const gedcomx::SourceDescription &source) {
    openSourceEditor(SourceEditorOwner::App, &source);
  }
  std::optional<gedcomx::SourceDescription> consumeSourceSave();
  // std::optional<std::pair<std::vector<gedcomx::Relationship>, std::string>>
  // consumeNewRelationshipRequest();
  std::optional<std::string> consumeExportSourceRequest();
  std::optional<std::string> consumeExportSavePath();

  // The person picker: App supplies the list, then the whole person that was
  // picked
  enum class PersonPickerTarget { None, Person1, Person2, Child, Link };
  std::optional<std::string>
  consumePersonListRequest(); // the source to list, "" = all
  void setPersonList(std::vector<storage::PersonSummary> people);
  std::optional<std::pair<PersonPickerTarget, std::string>>
  consumePickedPerson(); // (target, person key)
  void setPickedPerson(PersonPickerTarget target,
                       const gedcomx::Person &person);

  // Person window
  void requestNewPersonEditor();
  void requestEditPersonEditor(const gedcomx::Person &person);
  void renderPersonEditor(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  std::optional<std::pair<gedcomx::Person, std::string>>
  consumePersonEditResult();

  // Aggregate layer toggle
  void requestLinkPersonModal(const gedcomx::Person &person) {
    showLinkPersonModal_ = true;
    linkSourcePersonKey_ = person.id; // the row key
    linkSourceName_ = person.primaryFullText();
    linkTarget_.reset();
  }
  std::optional<std::pair<std::string, std::string>>
  consumeLinkPersonRequest(); // (personA, personB)
  void renderLinkPersonModal(
      const std::vector<gedcomx::SourceDescription> &knownSources);

  // Relationship window
  void requestNewRelationshipEditor(
      const gedcomx::Person *person1 = nullptr); // pre-filled as Person 1
  void requestEditRelationshipEditor(const gedcomx::Relationship &relationship,
                                     const gedcomx::Person &person1,
                                     const gedcomx::Person &person2);
  void renderRelationshipEditor(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  struct ExistingChild {
    gedcomx::Person child;
    std::optional<gedcomx::Relationship>
        link[2]; // [0] = from Person 1, [1] = from Person 2
  };
  std::optional<std::pair<std::string, std::string>>
  consumeChildLoadRequest(); // (parent1Key, parent2Key)
  void setExistingChildren(const std::vector<ExistingChild> &children);
  struct RelationshipSaveResult {
    gedcomx::Relationship couple;
    std::vector<gedcomx::Relationship> childLinks;
    std::vector<std::string> deleteLinksIds;
    std::string sourceId;
    bool isEdit = false;
    std::vector<gedcomx::Person>
        newPersons;         // new children, save before the links
    bool saveCouple = true; // false for the parent-first editor: onlt children
                            // and links are saved
  };
  std::optional<RelationshipSaveResult> consumeRelationshipSaveResult();
  void requestNewChildPersonEditor(); // the "+ New Person" in the Children tab
  void
  requestAddChildren(const gedcomx::Person &
                         parent); // parent-first "edit children" for one person

  // Delete
  struct DeleteRequest {
    enum class Kind { Person, Relationship } kind;
    std::string key;   // row key, e.g. "S1:P1" or "S1:R1"
    std::string label; // show in the confirmation
  };
  void requestDelete(DeleteRequest::Kind kind, const std::string &key,
                     const std::string &label);
  void renderDeleteConfirmModal();
  std::optional<DeleteRequest> consumeDeleteRequest();

  // View mode
  ViewMode viewMode() const { return viewMode_; }
  std::string viewModeSourceId() const { return viewModeSourceId_; }
  // The source being viewed, "" for All Sources and Aggregate. New records
  // start on it
  std::string layerSourceId() const {
    return viewMode_ == ViewMode::SingleSource ? viewModeSourceId_
                                               : std::string();
  }
  enum class LayoutMode { Graph, Tree };
  LayoutMode layoutMode_ = LayoutMode::Graph;
  std::string rootPersonId_;
  whp::TreeLayoutInput
      lastTreeInput_; // what the tree positions below were computed from
  std::unordered_map<std::string, double>
      treeWidthCache_; // full name -> width in person-widths; text does not
                       // change with the zoom
  std::map<std::string, whp::TreePoint> treePoints_;
  anim::TweenGroup<std::string, anim::Vec2>
      layoutTween_;              // the Graph -> Tree slide (issue #20)
  bool layoutAnimating_ = false; // true while nodes are sliding: Tree lines are
                                 // drawn straight until the ends
  std::optional<ImVec2> treeTargetOf(
      const std::string &id) const; // where the tree layout puts a person
  bool treeWasShown_ =
      false; // lets renderCanvas see the frame the layout switched to Tree
  void applyTreeLayout(const std::vector<gedcomx::Person> &people,
                       const std::vector<gedcomx::Relationship> &relationships,
                       bool animateFromCurrent);
  anim::Tween<float>
      graphBlend_; // Tree -> Graph: 0 = the tree positions, 1 = the physics own
  std::unordered_map<std::string, ImVec2>
      graphBlendFrom_; // where each node stood when the blend began
  std::unordered_map<std::string, ImVec2>
      graphPhysics_; // the physics' real positions while shown ones are blended
  void stepGraphLayout(const std::vector<gedcomx::Person> &people,
                       const std::vector<gedcomx::Relationship> &relationships);
  anim::Tween<float>
      elbowBlend_; // 0 = straight lines (Graph), 1 = elbows (Tree)
  std::map<std::pair<std::string, std::string>, float>
      busFraction_;  // lanes from the last settled Tree frame
  struct LongRoute { // a parent-child link crosses more than one row
    float streetX =
        0.0f; // world x of the long vertical, found by whp::findStreet
    float topFraction =
        0.5f; // lane of the bar under the parent (same meaning as busFraction_)
    float bottomFraction = 0.5f; // lane of the jog above the child
  };
  std::map<std::pair<std::string, std::string>, LongRoute>
      longRoutes_; // from the last settled Tree frame

  // Go to person
  void requestGoToPersonModal() {
    showGoToModal_ = true;
    goToSearchBuffer_[0] = '\0';
    goToSearchResults_.clear();
    selectedGoToIndex_ = -1;
  }
  void renderGoToPersonModal(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  std::optional<std::string> consumeGoToSearchQuery();
  void setGoToSearchResults(const std::vector<gedcomx::Person> &results);
  std::optional<std::string> consumeGoToPersonRequest(); // row key to jump to

  void setKnownCitations(const std::vector<gedcomx::Citation> &citations) {
    knownCitations_ = citations;
  }
  std::optional<gedcomx::Citation> consumeCitationSave();

  std::optional<ReferencesRequest> consumeReferencesRequest() {
    auto request = pendingReferencesRequest_;
    pendingReferencesRequest_.reset();
    return request;
  }
  void setReferences(ReferencesKind kind, const std::string &id,
                     std::vector<storage::Reference> refs);

  // Places
  void setKnownPlaces(const std::vector<gedcomx::PlaceDescription> &places);
  void requestPlaceList() { showPlaceList_ = true; }
  void requestNewPlaceEditor() {
    openPlaceEditor(PlaceEditorOwner::App, nullptr);
  }

  void setPeopleGroups(
      std::vector<storage::PeopleGroup> groups,
      std::unordered_map<std::string, std::vector<long long>> groupsOf,
      std::unordered_map<std::string, std::vector<long long>> addedTo) {
    peopleGroups_ = std::move(groups);
    personGroups_ = std::move(groupsOf);
    addedToGroups_ = std::move(addedTo);
  }
  void requestPeopleGroups() {
    showPeopleGroups_ = true;
    editGroup({});
  }
  std::vector<GroupMemberChange> consumePersonGroupChanges() {
    return std::exchange(personGroupChanges_, {});
  }
  std::optional<storage::PeopleGroup> consumePeopleGroupSave() {
    return std::exchange(pendingGroupSave_, std::nullopt);
  }
  std::optional<long long> consumePeopleGroupDelete() {
    return std::exchange(pendingGroupDelete_, std::nullopt);
  }

  std::optional<std::string> consumeGroupSearch() {
    return std::exchange(pendingGroupSearch_, std::nullopt);
  }

  std::optional<GroupMemberChange> consumeGroupMemberChange() {
    return std::exchange(pendingGroupMember_, std::nullopt);
  }

  std::optional<long long> consumeGroupDetailsRequest() {
    return std::exchange(pendingGroupDetails_, std::nullopt);
  }

  void setGroupSearchResults(std::vector<gedcomx::Person> results) {
    groupSearchResults_ = std::move(results);
  }

  void setGroupDetails(GroupDetails details) {
    groupDetails_ = std::move(details);
  }

  // Custom types (issue #16): App pushes the saved lists; the Windows queues
  // new ones for App to save
  void
  setCustomTypes(const std::map<std::string, std::vector<std::string>> &types) {
    customTypes_ = types;
  }
  std::vector<std::pair<std::string, std::string>> consumeCustomTypeSaves() {
    auto saves = std::move(pendingCustomTypeSaves_);
    pendingCustomTypeSaves_.clear();
    return saves;
  }
  void requestCustomTypeList() { showCustomTypeList_ = true; }
  std::vector<std::pair<std::string, std::string>> consumeCustomTypeDeletes() {
    auto deletes = std::move(pendingCustomTypeDeletes_);
    pendingCustomTypeDeletes_.clear();
    return deletes;
  }
  std::optional<gedcomx::PlaceDescription> consumePlaceSave();

  // Events (shared, multi-person records)
  std::optional<std::string> consumePersonEventsRequest() {
    auto request = pendingPersonEventsRequest_;
    pendingPersonEventsRequest_.reset();
    return request;
  }
  void
  setPersonEvents(const std::string &personRowKey,
                  std::vector<gedcomx::Event> events,
                  std::unordered_map<std::string, std::string> personNames);
  std::optional<EventChange> consumeEventChange();
  std::optional<std::string> consumeSourceEventsRequest() {
    auto request = pendingSourceEventsRequest_;
    pendingSourceEventsRequest_.reset();
    return request;
  }
  void setSourceEvents(
      const std::string &sourceId, std::vector<gedcomx::Event> events,
      const std::unordered_map<std::string, std::string> &personNames);
  std::optional<std::string> consumeDetailsEventsRequest() {
    auto request = pendingDetailsEventsRequest_;
    pendingDetailsEventsRequest_.reset();
    return request;
  }
  void setDetailsEvents(
      const std::string &personRowKey, std::vector<gedcomx::Event> events,
      const std::unordered_map<std::string, std::string> &personNames);
  void invalidateDetailsEvents() {
    detailsEventsRequestedFor_.clear();
  } // the panel asks again next frame

  // Update child order (Issue #7)
  void requestFillChildOrder() { fillChildOrderRequested_ = true; }
  bool consumeFillChildOrderRequest();

  // Update date sort values (Issue #42)
  void requestFillSortValues() { fillSortValuesRequested_ = true; }
  bool consumeFillSortValuesRequest();

private:
  std::string imguiIniPath_; // ImGui keeps a pointer to this, so it must
                             // outlive the context
  SDL_Window *window_ = nullptr;
  SDL_Renderer *renderer_ = nullptr;
  bool running_ = true;
  bool showLogWindow_ = false;
  static constexpr float kTitleBarHeight = 32.0f;
  static constexpr float kWindowButtonWidth = 40.0f;
  static constexpr int kResizeBorder = 6;
  static constexpr int kMinWindowWidth = 720;
  static constexpr int kMinWindowHeight = 420;
  void updateNormalRect();
  whp::IntRect normalRect_;
  bool maximized_ = false;

  // Redraw functions
  std::function<void()> liveRedraw_;
  bool liveRedrawInstalled_ = false;
  bool allowLiveRedraw_ =
      false; // true only while we are inside processEvents(): never mid-frame
  static bool SDLCALL eventWatch(void *userdata, SDL_Event *event);

  // Modal Popup helpers
  static constexpr float kPopupMargin = 16.0f;
  bool beginModal(const char *name, bool *open, ImGuiWindowFlags flags = 0,
                  float minWidth =
                      0.0f); // BeginPopupModal that never grows past the window
  void
  fitNextWindow(const char *name,
                float minWidth = 0.0f); // cap the next window's size and pull
                                        // its position inside the main window
  void renderContextMenus(const std::vector<gedcomx::Person> &people);
  // A menu item greyed out in the Aggregate view (merged people cannot be
  // edited), with the usual tooltip. `enabled` is any extra condition. Returns
  // true when it was clicked and is allowed.
  bool editMenuItem(const char *label, bool enabled = true,
                    const char *verb = "edit");

  struct EditableNameEntry {
    gedcomx::Name base; // the loaded name; what the form does not show survives
                        // (issue #43)
    char given[128] = "";
    char surname[128] = "";
    char title[128] = "";
    char nickName[128] = "";
    char callName[128] = "";
  };

  struct AttributesForm {
    int editingIndex = -1; // -1 = adding a new attribute
    char type[128] = "";
    char value[256] = "";
    void reset() {
      editingIndex = -1;
      type[0] = value[0] = '\0';
    }
  };

  // Draws a list of Selectable rows, giving each a unique ImGui ID via
  // "displayText##uniqueId" so items with identical display text (e.g.
  // two people both named "Adam") don't collide - see ImGui's ID-stack
  // rules. getDisplay/getId are called once per item, per frame.
  template <typename T>
  void
  renderSelectableList(const std::vector<T> &items, int *selectedIndex,
                       const std::function<std::string(const T &)> &getDisplay,
                       const std::function<std::string(const T &)> getId) {
    for (int i = 0; i < (int)items.size(); ++i) {
      bool isSelected = (i == *selectedIndex);
      std::string label = getDisplay(items[i]) + "##" + getId(items[i]);
      if (ImGui::Selectable(label.c_str(), isSelected)) {
        *selectedIndex = i;
      }
    }
  }

  // Window moving and resizing is done by the OS; this tells it where the title
  // strip and edges are
  static SDL_HitTestResult SDLCALL hitTestCallback(SDL_Window *window,
                                                   const SDL_Point *area,
                                                   void *data);
  std::atomic<int> menuRightEdge_{
      300}; // the title strip is draggable to the right of this (set while
            // drawing the menu)
  int pressedWindowButton_ = -1;
  void renderWindowButtons();
  std::string reRootRequestId_;

  // Layout state
  std::unordered_map<std::string, ImVec2> nodePositions_;
  std::unordered_map<std::string, ImVec2> nodeVelocities_;

  // Layout methods
  void updateLayout(const std::vector<gedcomx::Person> &people,
                    const std::vector<gedcomx::Relationship> &relationships);

  // Node drag state
  std::string draggedNodeId_;
  ImVec2 dragStartMousePos_; // used to distinguish click from drag
  ImVec2 rightClickStartPos_;
  bool rightClickArmed_ = false;      // press started on the canvas3
  ImVec2 dragGrabOffset_{0.0f, 0.0f}; // world-space gap from the mouse to the
                                      // node's center when the drag began
  std::optional<gedcomx::Relationship>
      contextRelationship_; // copy, not a pointer
  std::optional<gedcomx::Person>
      contextPerson_; // the person the node menu was opened on

  // Fact display state
  std::string selectedPersonId_;
  void renderDetailsPanel(
      const std::vector<gedcomx::Person> &people,
      const std::vector<gedcomx::Relationship> &relationships,
      const std::vector<gedcomx::SourceDescription> &knownSources,
      const std::unordered_map<std::string, std::vector<std::string>>
          &aggregateSourceIds);

  // Camera stuff
  whp::Camera camera_;
  bool needsRefit_ = true; // set true whenever the visible node set changes
  bool centerOnRoot_ = false;
  std::string
      focusPersonId_; // non-empyt while the camera is gliding to this person
  bool focusStarted_ = false; // the glide is built on the first frame, from
                              // where the camera is then
  float focusZoom_ = 1.0f;
  whp::CameraMove cameraMove_;
  size_t evictedCount_ = 0; // people the node cap removed on the last load;
                            // shown in the stats overlay

  // File menu requests
  std::mutex openedFilesMutex_;
  std::vector<std::string>
      openedFiles_; // pending files, filled by the async callback
  static void handleFileDialogResult(void *userdata,
                                     const char *const *filelist, int filter);

  // Open Projet (.whproj file dialog)
  std::mutex openProjectMutex_;
  std::optional<std::string> pendingOpenProjectPath_;
  static void handleOpenProjectDialogResult(void *usedata,
                                            const char *const *filelist,
                                            int filter);
  bool projectOpen_ = false;
  std::vector<std::string> recentProjects_; // File -> Open Recent, newest first

  // New Projet (folder dialog, then a name-prompt modal)
  std::mutex newProjectFolderMutex_;
  std::optional<std::string> pendingNewProjectFolder_;
  static void handleNewProjectFolderDialogResult(void *userdata,
                                                 const char *const *filelist,
                                                 int filter);
  bool showNewProjectNameModal_ = false;
  std::string newProjectFolder_;
  char newProjectNameBuffer_[128] = "";
  std::optional<std::pair<std::string, std::string>>
      newProjectResult_; // (folder, name)

  bool saveProjectRequested_ = false;
  bool switchConfirmRequested_ = false;

  void renderNewProjectModal();

  std::mutex backupMutex_;
  std::optional<std::string> pendingBackupFolder_;
  static void handleBackupFolderDialogResult(void *userdata,
                                             const char *const *filelist,
                                             int filter);

  // Switch projects
  bool showSwitchConfirmModal_ = false;
  std::function<void()> pendingSwitchAction_; // what to do if the user confirms
  void renderSwitchConfirmModal();

  // App settings
  whp::AppSettings settings_;
  bool showSettingsPanel_ = false;
  bool saveSettingsRequested_ = false;

  // Per-project settings
  std::optional<int> neighborhoodDepthChange_;
  std::optional<size_t> maxVisibleNodesChange_;

  // View Mode
  ViewMode viewMode_ = ViewMode::AllSources;
  std::string viewModeSourceId_;

  // Source Modal state
  std::string pendingAutoSelectSourceId_;
  std::optional<gedcomx::SourceDescription> sourceSaveResult_;

  enum class SourceEditorOwner { None, App, PersonEditor };

  SourceEditorOwner sourceEditorOwner_ = SourceEditorOwner::None;
  bool showSourceEditor_ = false;
  gedcomx::SourceDescription workingSource_; // empty id = a new source
  char sourceTitleBuffer_[256] = "";
  char sourceAuthorBuffer_[256] = "";
  char sourcePubInfoBuffer_[512] = "";
  char sourceAbbrevBuffer_[64] = "";
  std::vector<EditableNote> sourceNotes_;
  std::vector<EditableAttribute> sourceAttributes_;
  std::vector<EditableAttribute> citationAttributes_;

  void renderEditableAttributes(std::vector<EditableAttribute> &attributes);
  static void
  fillEditableAttributes(std::vector<EditableAttribute> &out,
                         const std::vector<gedcomx::Attribute> &attributes);
  static std::vector<gedcomx::Attribute>
  collectAttributes(const std::vector<EditableAttribute> &attributes);

  void openSourceEditor(SourceEditorOwner owner,
                        const gedcomx::SourceDescription *existing);
  void renderSourceEditor(SourceEditorOwner owner);

  // Person Modal state
  bool showPersonEditor_ = false;
  bool editingExistingPerson_ = false;
  gedcomx::Person workingPerson_;
  std::vector<EditableNameEntry> editNames_;
  int editingNameIndex_ = -1;
  char nameGivenBuffer_[128] = "";
  char nameSurnameBuffer_[128] = "";
  char nameTitleBuffer_[128] = "";
  char nameNicknameBuffer_[128] = "";
  char nameCallNameBuffer_[128] = "";

  char primaryGivenBuffer_[128] = "";
  char primarySurnameBuffer_[128] = "";
  char primaryTitleBuffer_[128] = "";
  char primaryNicknameBuffer_[128] = "";
  char primaryCallNameBuffer_[128] = "";
  int genderIndex_ = 2; // 0=Female, 1=Male, 2=Unknown, 3=Other

  AttributesForm personAttrForm_;
  std::vector<EditableNote> personNotes_;
  std::vector<EditableNote> factNotes_;
  AttributesForm relAttrForm_;
  std::vector<EditableNote> relNotes_;
  std::vector<EditableNote> relFactNotes_;

  int editingAddressIndex_ = -1;
  char addrStreetBuffer_[128] = "";
  char addrCityBuffer_[1128] = "";
  char addrStateBuffer_[128] = "";
  char addrPostalBuffer_[128] = "";
  char addrCountryBuffer_[64] = "";

  char factTypeBuffer_[256] = "";
  char factDateBuffer_[128] = "";
  char factPlaceBuffer_[128] = "";
  char factValueBuffer_[1024] = "";
  int editingFactIndex_ = -1; // -1 = adding; >=0 = editing that index
  gedcomx::Date factDate_;    // the structure date; the buffer is just what the
                              // text box show
  std::string factPlaceId_;   // the linked place ("" = none); factPlaceBuffer_
                              // stays what the source says
  std::string factSummary(const gedcomx::Fact &fact)
      const; // "Birth: 22 February 1732 - Paris, France"

  void resetFactForm();
  void resetNameForm();
  // A filter box over a sortable table of places. Returns true when a row is
  // double-clicked
  bool renderPlaceTable(char *filter, size_t filterSize, std::string &selectId,
                        const std::unordered_set<std::string> *excluded,
                        ImVec2 size);

  int selectedSourceIndex_ = -1;

  // --- Citation Editor (one popup, shared by the Person and Relationship
  // editors) ---
  enum class CitationEditorOwner { None, Person, Relationship, Place, Event };

  std::vector<gedcomx::Citation>
      knownCitations_;            // pushed by App; includes bare citations
  std::string lastCitedSourceId_; // preselected the next time the editor opens
  std::string lastCitationId_; // the citation saves last; offered again by the
                               // next Add Citation (issue #24)
  CitationEditorOwner citationEditorOwner_ = CitationEditorOwner::None;
  bool showCitationEditor_ = false;
  bool citationSourceLocked_ =
      false; // true when editing an existing citation from the list
  std::string pendingCitationSourceId_; // resolved against knownSources on the
                                        // next frame
  int citationSourceIndex_ = -1;
  int citationConfidenceIndex_ = 0;
  gedcomx::Citation workingCitation_; // empty id = a new citation
  char citationPageBuffer_[256] = "";
  char citationDateBuffer_[128] = "";
  gedcomx::Date citationDate_; // the structure date; the buffer above is just
                               // what the text box shows

  std::vector<EditableNote> citationNotes_;
  std::optional<gedcomx::Citation> citationSaveResults_;

  void renderCitationRefs(
      CitationEditorOwner owner, std::vector<gedcomx::SourceReference> &refs,
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void openCitationEditor(CitationEditorOwner owner,
                          const gedcomx::Citation *existing,
                          const std::string &callerSourceId = {},
                          const gedcomx::Citation *callerCitation = nullptr);
  void renderCitationEditor(
      CitationEditorOwner owner,
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderEditableNotes(std::vector<EditableNote> &notes);
  static void fillEditableNotes(std::vector<EditableNote> &out,
                                const std::vector<gedcomx::Note> &notes);
  static std::vector<gedcomx::Note>
  collectNotes(const std::vector<EditableNote> &notes);
  void fillCitationForm(const gedcomx::Citation &c);
  void startNewCitationForm();
  void renderAttributesList(std::vector<gedcomx::Attribute> &attributes,
                            AttributesForm &form);
  std::vector<gedcomx::SourceReference> &citationTargetRefs();

  std::optional<std::pair<gedcomx::Person, std::string>> personEditResult_;

  void renderPersonEditorTopStrip(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderPersonEditorNamesTab();
  void renderPersonEditorCitationsTab(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderPersonEditorAttributesTab();
  void renderPersonEditorAddressesTab();

  // Relationship Modal state
  gedcomx::Relationship workingRelationship_;
  bool showNewRelationshipModal_ = false;
  std::string relationshipSourceId_; // set once Person 1 is picked; scopes
                                     // Person 2's search
  int relEditingFactIndex_ = -1;
  char relFactTypeBuffer_[256] = "";
  char relFactDateBuffer_[128] = "";
  char relFactPlaceBuffer_[128] = "";
  char relFactValueBuffer_[1024] = "";
  gedcomx::Date relFactDate_;  // the structured date; the buffer is just what
                               // the text box shows
  std::string relFactPlaceId_; // the linked place ("" = none)
  void resetRelFactForm();

  // Relationship Type Modal state
  std::optional<std::pair<std::vector<gedcomx::Relationship>, std::string>>
      newRelationshipResult_;
  bool editingExistingRelationship_ = false;
  std::optional<std::pair<gedcomx::Relationship, std::string>>
      editRelationshipResult_;

  void renderRelationshipEditorTopStrip(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderRelationshipEditorChildrenTab();
  void renderRelationshipEditorFactsTab();
  void renderRelationshipEditorCitationsTab(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderRelationshipEditorAttributesTab();

  // Relationship Children tab
  // widen the search arrays by one slot: [2] = the Children tab's child search
  std::vector<gedcomx::Person> personSearchResults_[3];
  int selectedPersonIndex_[3] = {-1, -1, -1};

  struct StagedChild {
    gedcomx::Person person;
    std::optional<gedcomx::Relationship>
        link[2];               // existing ParentChild link per parent, if any
    int parentage[2] = {1, 1}; // index into kParentage; 1 = Unspecified
    bool isNew = false;        // not in the database yet; save with the couple
  };
  std::vector<StagedChild> stagedChildren_;
  std::vector<gedcomx::Relationship>
      removedChildLinks_; // existing links to delete on Save
  std::optional<std::pair<std::string, std::string>> pendingChildLoad_;
  void resetChildrenTabState();
  std::optional<RelationshipSaveResult> relationshipSaveResult_;

  bool personEditorForChild_ = false; // Person Editor is acting as "add child"
                                      // for the Relationship Editor
  bool showChildrenEditor_ = false;
  gedcomx::Person soloParent_;
  void renderChildrenEditor(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderChildrenEditorBody(
      const gedcomx::Person *parent1,
      const gedcomx::Person *person2); // parent2 may be null
  std::vector<whp::ChildLinkInput>
  collectChildInputs(int slotCount,
                     std::vector<gedcomx::Person> &newPersons) const;

  bool fillChildOrderRequested_ = false;
  bool fillSortValuesRequested_ = false;

  // Delete
  bool showDeleteConfirmModal_ = false;
  std::optional<DeleteRequest> pendingDelete_; // what the modal is asking about
  std::optional<DeleteRequest> deleteResult_; // set only when the user confirms

  // Export Modal
  bool showExportModal_ = false;
  std::string exportSourceId_;

  // The source table: its own popup for the Person and Citation editors, inside
  // the window for Export
  enum class SourcePickerOwner { None, Person, Citation };
  SourcePickerOwner sourcePickerOwner_ = SourcePickerOwner::None;
  bool showSourcePicker_ = false;
  std::string pickedSourceId_;
  std::string pickedCitationId_;
  char sourceFilterBuffer_[64] = "";
  std::vector<whp::SourceRow> sourceRows_; // built when a table opens
  bool renderSourceTable(std::string &sourceId, std::string *citationId,
                         ImVec2 size); // true on a double-click
  void openSourcePicker(SourcePickerOwner owner, const std::string &sourceId,
                        const std::string &citationId = {});
  std::optional<SourceChoice> renderSourcePicker(
      SourcePickerOwner owner,
      const std::vector<gedcomx::SourceDescription> &knownSources);
  std::optional<std::string> exportSourceResult_;
  std::mutex exportSaveMutex_;
  std::optional<std::string> pendingExportSavePath_;
  std::string pendingExportSourceId_; // which source the sae dialog is for
  static void handleExportSaveDialogResult(void *userdata,
                                           const char *const *filelist,
                                           int filter);

  // Aggregate Layer state
  bool showLinkPersonModal_ = false;
  std::string linkSourcePersonKey_;
  std::string linkSourceName_;
  std::unordered_map<std::string, size_t> linkSourceCounts_; // by linkKey
  std::optional<std::pair<std::string, std::string>> linkPersonResult_;
  std::optional<gedcomx::Person> linkTarget_; // the record picked to link to

  // Person picker state
  PersonPickerTarget personPickerTarget_ = PersonPickerTarget::None;
  bool showPersonPicker_ = false;
  std::string pickedPersonKey_;
  char personFilterBuffer_[64] = "";
  std::unordered_set<std::string>
      personExcluded_; // people who cannot be picked this time
  std::vector<storage::PersonSummary>
      personSummaries_; // from App, until the rows are built
  bool personRowsStale_ = false;
  bool personShownStale_ = false; // filter and sort again
  std::vector<whp::PersonRow> personRows_;
  std::vector<const whp::PersonRow *>
      personShown_; // filtered and sorted; points into personRows_;
  std::optional<std::string> pendingPersonListRequest_;
  std::optional<std::pair<PersonPickerTarget, std::string>>
      pendingPickedPerson_;
  void openPersonPicker(PersonPickerTarget target,
                        std::unordered_set<std::string> excluded = {});
  void renderPersonPicker(
      const std::vector<gedcomx::SourceDescription> &knownSources);

  // Person Search Modal
  bool showGoToModal_ = false;
  char goToSearchBuffer_[128] = "";
  std::vector<gedcomx::Person> goToSearchResults_;
  int selectedGoToIndex_ = -1;
  std::optional<std::string> pendingGoToSearchQuery_;
  std::optional<std::string> goToPersonResult_;

  std::optional<ReferencesRequest> pendingReferencesRequest_;
  std::vector<storage::Reference> sourceReferences_;
  std::string sourceReferencesFor_; // the id the list belongs to, so a stale
                                    // answer is never shown
  std::vector<storage::Reference> citationReferences_;
  std::string citationReferencesFor_;
  void renderReferencesTab(const std::vector<storage::Reference> &refs,
                           bool showCitationColumn);

  // --- Date Editor (one popup, opened from any date field) ---
  enum class DateEditorTarget {
    None,
    Citation,
    PlaceName,
    PlaceParent,
    PersonFact,
    RelationshipFact,
    Event
  };

  DateEditorTarget dateEditorTarget_ = DateEditorTarget::None;
  bool showDateEditor_ = false;
  int dateKindIndex_ = 0; // same order as gedcomx::DateKind
  int dateCalendarIndex_ = 0;
  int dateQualityIndex_ = 0;
  gedcomx::SimpleDate dateStart_;
  gedcomx::SimpleDate dateStop_;
  char dateTextBuffer_[256] = "";
  std::string dateCalendarNote_; // shown under the Calendar box

  void openDateEditor(DateEditorTarget target, const gedcomx::Date &initial);
  std::optional<gedcomx::Date> renderDateEditor(
      DateEditorTarget target); // the new date on the frame OK is pressed
  gedcomx::DateParts dateEditorParts() const;
  void convertDateEditorCalendar(int previousCalendar);

  // --- Place List and Place Editor ---
  enum class PlaceEditorOwner { None, App, List, Person, Relationship, Event };

  std::vector<gedcomx::PlaceDescription> knownPlaces_; // pushed by App
  whp::PlaceIndex
      placeIndex_; // points into knownPlaces_; rebuilt whenever that changes
  std::vector<whp::PlaceRow> placeRows_; // what the place tables show
  std::map<std::string, std::vector<std::string>>
      customTypes_; // category -> values, pushed by App
  std::vector<std::pair<std::string, std::string>>
      pendingCustomTypeSaves_; // (category, value) for App to save
  whp::TypeChoices
  typeChoicesFor(const std::string &category,
                 const std::vector<std::string> &builtIns) const;
  void rememberCustomType(const std::string &category,
                          const std::string &value);
  bool showCustomTypeList_ = false;
  std::vector<std::pair<std::string, std::string>>
      pendingCustomTypeDeletes_; // (category, value) for App to delete
  void renderCustomTypeList();
  void forgetCustomType(const std::string &category, const std::string &value);

  std::vector<storage::PeopleGroup> peopleGroups_;
  std::optional<storage::PeopleGroup> pendingGroupSave_;
  std::optional<long long> pendingGroupDelete_;
  bool showPeopleGroups_ = false;
  storage::PeopleGroup groupEdit_; // id 0 = a new one
  char groupNameBuffer_[128] = "";
  char groupDescriptionBuffer_[512] = "";
  float groupColor_[3] = {0.5f, 0.5f, 0.5f};
  void editGroup(const storage::PeopleGroup &group);
  void renderPeopleGroups(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderGroupPeople(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  std::unordered_map<std::string, std::vector<long long>>
      personGroups_; // person key -> group ids
  // The Person editor's Group tab. Ticks are applied on Save
  std::unordered_map<std::string, std::vector<long long>>
      addedToGroups_; // person key -> groups they were added to by hand
  std::set<long long> editGroups_;       // ticked in the editor
  std::set<long long> editGroupsBefore_; // ticked when it opened
  std::vector<GroupMemberChange>
      personGroupChanges_; // for App to apply after it saves the person
  void loadEditorGroups(const std::string &personKey);
  void renderPersonEditorGroupsTab();

  char groupSearchBuffer_[128] = "";
  std::vector<gedcomx::Person> groupSearchResults_;
  GroupDetails groupDetails_;
  std::string groupFounderName_; // of a founder picked but maybe not saved yet
  std::optional<std::string> pendingGroupSearch_;
  std::optional<GroupMemberChange> pendingGroupMember_;
  std::optional<long long> pendingGroupDetails_;

  bool showPlaceList_ = false;
  char placeFilterBuffer_[128] = "";
  std::string selectedPlaceId_;

  PlaceEditorOwner placeEditorOwner_ = PlaceEditorOwner::None;
  PlaceEditorOwner pendingPlaceLinkOwner_ = PlaceEditorOwner::None;
  std::string pendingPlaceLinkId_; // a place just created from a fact; linked
                                   // once App has saved it (issue #13)
  void applyPendingPlaceLink(PlaceEditorOwner owner, std::string &placeId);

  // The "Linked Place" popup, opened by the "..." next to a Place box
  PlaceEditorOwner placeChooserOwner_ = PlaceEditorOwner::None;
  bool showPlaceChooser_ = false;
  std::string
      chooserPlaceId_; // the choice in the popup; copied to the form on OK
  char chooserFilterBuffer_[64] = "";

  // The "Parent Place" popup, opened from the Place Editor's Parents tab
  bool showParentPicker_ = false;
  int parentPickRow_ = -1; // the parent row being chosen
  std::string parentPickId_;
  void renderParentPicker();
  static bool renderPlaceInput(const char *id, char *buffer, size_t bufferSize,
                               float width);
  void openPlaceChooser(PlaceEditorOwner owner, const std::string &placeId);
  void renderPlaceChooser(
      PlaceEditorOwner owner, std::string &placeId, char *buffer,
      size_t bufferSize,
      const std::vector<gedcomx::SourceDescription> &knownSources);

  bool showPlaceEditor_ = false;
  gedcomx::PlaceDescription workingPlace_; // empty id = a new place; keeps what
                                           // the editor does not show
  std::optional<gedcomx::PlaceDescription> placeSaveResult_;
  std::vector<EditablePlaceName> placeNames_;
  std::vector<EditablePlaceParent> placeParents_;
  std::vector<EditablePlaceUrl> placeUrls_;
  std::vector<EditableNote> placeNotes_;
  char placeTypeBuffer_[64] = "";
  char placeCodeBuffer_[64] = "";
  char placeLatBuffer_[32] = "";
  char placeLonBuffer_[32] = "";
  char placeParentFilterBuffer_[64] = "";
  std::unordered_set<std::string>
      placeParentExcluded_; // the place itself and everything below it
  int placeDateRow_ = -1;   // the row whose "..." opened the Date editor

  void openPlaceEditor(PlaceEditorOwner owner,
                       const gedcomx::PlaceDescription *existing);
  void renderPlaceEditor(
      PlaceEditorOwner owner,
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void
  renderPlaceList(const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderPlaceNamesTab();
  void renderPlaceLocationTab();
  void renderPlaceParentsTab();
  void renderPlaceLinksTab();
  void renderPlaceCitationsTab(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  std::string collectPlace(gedcomx::PlaceDescription &out)
      const; // first problem, or "" when out can be saved
  std::string placeTitleById(const std::string &id) const;
  static bool renderDateInput(const char *id, gedcomx::Date &date, char *buffer,
                              size_t bufferSize, float width);

  // --- Events tab of the Person editor ---
  std::optional<std::string> pendingPersonEventsRequest_;
  std::string
      personEventsFor_; // the person (row key) the list below belongs to
  std::vector<gedcomx::Event> personEvents_;
  std::unordered_map<std::string, std::string>
      eventPersonNames_; // person row key -> name
  std::optional<EventChange> eventChangeResult_;

  std::optional<std::string> pendingDetailsEventsRequest_;
  std::string detailsEventsRequestedFor_; // the person we last asked about;
                                          // cleared to force a reload
  std::string detailsEventsFor_; // the person the list below belongs to
  std::vector<gedcomx::Event> detailsEvents_;
  std::string eventSummary(const gedcomx::Event &event,
                           const std::string &personRowKey) const;
  std::string eventParticipants(const gedcomx::Event &event,
                                const std::string &personRowKey) const;

  std::string personEditorRowKey()
      const; // "sourceId:id" of the person being edited, "" for a new one
  void renderPersonEditorFactsTab();
  void renderPersonEditorEventsTab(); // shared-events tab

  // --- Event Editor: the person's reference to a shared event ---
  bool showEventEditor_ = false;
  gedcomx::Event workingEvent_; // loaded (row keeys) or new (empty id); keeps
                                // other people's roles
  std::string eventEditorPersonKey_;
  int eventMyRoleIndex_ =
      -1; // index into workingEvent_.roles; -1 = this person is being added
  char eventTypeBuffer_[256] = "";
  char eventDescriptionBuffer_[256] = "";
  gedcomx::Date eventDate_;
  char eventDateBuffer_[128] = "";
  char eventPlaceBuffer_[128] = "";
  std::string eventPlaceId_;
  char eventRoleBuffer_[256] = "";
  char eventRoleDetailsBuffer_[256] = "";
  std::vector<EditableNote> eventNotes_;

  std::optional<std::string> pendingSourceEventsRequest_;
  std::string sourceEventsFor_;
  std::vector<gedcomx::Event> sourceEvents_;
  bool showExistingEventPicker_ = false;
  std::string existingEventSelected_;
  char existingEventFilter_[64] = "";
  bool eventRowsStale_ = false;  // build the rows again
  bool eventShownStale_ = false; // filter and sort again
  std::vector<whp::EventRow> eventRows_;
  std::vector<const whp::EventRow *> eventShown_; // points into eventRows_

  void openEventEditor(const gedcomx::Event *existing);
  void renderEventEditor(
      const std::vector<gedcomx::SourceDescription> &knownSources);
  void renderExistinEventPicker();
  std::string collectEvent(
      gedcomx::Event &out) const; // first problem, or "" when out can be saved
};
