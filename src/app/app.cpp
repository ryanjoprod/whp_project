#include <algorithm>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <queue>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_set>

#include "app.h"
#include "app_paths.h"
#include "app_settings.h"
#include "id_generator.h"
#include "logger.h"
#include "recent_projects.h"

#include "gedcomx/parser.h"
#include "window.h"

using whp::AppSettings;
using whp::deserializeAppSettings;
using whp::deserializeProject;
using whp::Logger;
using whp::LogLevel;
using whp::Project;
using whp::userDataFolder;
using whp::WindowState;

namespace fs = std::filesystem;

App::App(const WindowState &windowState) : window_(windowState) {
  std::ifstream file(userDataFolder() / "recent_projects.json");
  if (file) {
    std::string jsonText((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
    recentProjects_ = whp::deserializeRecentProjects(jsonText);
    window_.setRecentProjects(recentProjects_);
  }
}

void App::rememberProject(const std::string &whprojPath) {
  whp::addRecentProject(recentProjects_, whprojPath);
  window_.setRecentProjects(recentProjects_);

  std::ofstream out(userDataFolder() / "recent_projects.json");
  out << whp::serializeRecentProjects(recentProjects_);
}

std::string App::projectFilePath() const {
  if (!currentProject_)
    return "";
  return currentProject_->projectFolder + "/" + currentProject_->projectName +
         ".whproj";
}

std::string App::physicsSettingsPath() const {
  if (!currentProject_)
    return "";
  return currentProject_->projectFolder + "/physics_settings.json";
}

void App::newProject(const std::string &folderPath,
                     const std::string &projectName) {
  closeCurrentProject();

  std::string projectFolder = folderPath + "/" + projectName;
  fs::create_directories(projectFolder);
  fs::create_directories(projectFolder + "/sources");

  Project project;
  project.projectFolder = projectFolder;
  project.projectName = projectName;
  project.dbFile = projectName + ".db";

  db_ =
      std::make_unique<storage::Database>(projectFolder + "/" + project.dbFile);
  currentProject_ = project;
  loadPhysicsSettings();

  saveProject(); // write the initial .whproj immediately
  rememberProject(projectFilePath());
}

void App::openProject(const std::string &whprojPath) {
  closeCurrentProject();

  std::ifstream file(whprojPath);
  if (!file) {
    Logger::log(LogLevel::Error, "Failed to open project file: " + whprojPath);
    return;
  }

  std::string jsonText((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
  std::string projectFolder = fs::path(whprojPath).parent_path().string();

  auto loaded = deserializeProject(jsonText, projectFolder);
  if (!loaded) {
    Logger::log(LogLevel::Error, "Failed to parse project file: " + whprojPath);
    return;
  }

  currentProject_ = loaded;
  loadPhysicsSettings();
  db_ = std::make_unique<storage::Database>(projectFolder + "/" +
                                            currentProject_->dbFile);

  knownSources_ = db_->loadAllSourceDescriptions();
  refreshKnownCitations();
  refreshKnownPlaces();
  refreshCustomTypes();
  refreshPeopleGroups();

  neighborhoodDepth_ = currentProject_->settings.neighborhoodDepth;
  maxVisibleNodes_ = currentProject_->settings.maxVisibleNodes;
  currentRootKey_ = currentProject_->currentRootKey;

  window_.setCameraState(currentProject_->cameraOffsetX,
                         currentProject_->cameraOffsetY,
                         currentProject_->cameraZoom);
  window_.setTreeLayout(currentProject_->settings.layout == "tree");
  window_.setLastCitationId(currentProject_->settings.lastCitationId);

  if (!currentRootKey_.empty()) {
    auto rootPerson = db_->loadPerson(currentRootKey_);
    if (rootPerson) {
      loadNeighborhood(currentRootKey_, neighborhoodDepth_);
    } else {
      Logger::log(
          LogLevel::Error,
          "Saved root person no longer exists; starting with an empty view.\n");
      currentRootKey_.clear();
    }
  }
  rememberProject(whprojPath);
}

void App::saveProject() {
  if (!currentProject_ || !db_)
    return;

  currentProject_->currentRootKey = currentRootKey_;

  ImVec2 offset = window_.cameraOffset();
  currentProject_->cameraOffsetX = offset.x;
  currentProject_->cameraOffsetY = offset.y;
  currentProject_->cameraZoom = window_.cameraZoom();

  currentProject_->settings.neighborhoodDepth = neighborhoodDepth_;
  currentProject_->settings.maxVisibleNodes = maxVisibleNodes_;
  currentProject_->settings.layout = window_.treeLayout() ? "tree" : "graph";
  currentProject_->settings.lastCitationId = window_.lastCitationId();
  currentProject_->settings.lastCitedSourceId = window_.lastCitedSourceId();

  std::ofstream out(projectFilePath());
  out << serializeProject(*currentProject_);
}

// Copies the whole project into a new timestamped folder under
// destinationFolder. The copy is itself a valid project (same layout), so
// restoring is just opening its .whproj.
void App::backUpProject(const std::string &destinationFolder) {
  if (!currentProject_ || !db_)
    return;

  saveProject(); // so the .whproj in the backup matches what is on screen

  std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  std::ostringstream stamp;
  stamp << std::put_time(&local, "%Y%m%d_%H%M%S");

  const std::string backupName =
      currentProject_->projectName + "_backup_" + stamp.str();
  const std::string backupFolder = destinationFolder + "/" + backupName;
  if (fs::exists(backupFolder))
    throw std::runtime_error("Backup folder already exists: " + backupFolder);
  fs::create_directories(backupFolder);

  const std::string &projectFolder = currentProject_->projectFolder;

  db_->backupTo(
      backupFolder + "/" +
      currentProject_->dbFile); // a consistent copy of the open database

  const std::string whprojName = currentProject_->projectName + ".whproj";
  fs::copy_file(projectFolder + "/" + whprojName,
                backupFolder + "/" + whprojName,
                fs::copy_options::overwrite_existing);

  if (fs::exists(projectFolder + "/sources"))
    fs::copy(projectFolder + "/sources", backupFolder + "/sources",
             fs::copy_options::recursive);

  if (fs::exists(projectFolder + "/physics_settings.json"))
    fs::copy_file(projectFolder + "/physics_settings.json",
                  backupFolder + "/physics_settings.json");

  Logger::log(LogLevel::Info, "Project backed up to: " + backupFolder);
}

void App::closeCurrentProject() {
  window_.setPhysicsSettings(AppSettings());
  window_.setTreeLayout(false);
  db_.reset(); // closes the database connection
  currentProject_.reset();
  visiblePeopleMap_.clear();
  visibleRelationshipsMap_.clear();
  evictedCount_ = 0;
  visiblePeople_.clear();
  visibleRelationships_.clear();
  currentRootKey_.clear();
  knownSources_.clear();
  knownCitations_.clear();
  window_.setKnownCitations(knownCitations_);
  window_.setKnownPlaces({});
  window_.setCustomTypes({});
  window_.setPeopleGroups({}, {}, {});
  window_.invalidateDetailsEvents();
}

void App::loadPhysicsSettings() {
  AppSettings settings; // defaults
  const std::string path = physicsSettingsPath();
  if (!path.empty()) {
    std::ifstream file(path);
    if (file) {
      std::string jsonText((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
      settings = deserializeAppSettings(jsonText);
    }
  }
  window_.setPhysicsSettings(settings);
}

void App::loadNeighborhood(const std::string &rootPersonKey, int depth,
                           bool refit) {

  std::unordered_set<std::string> visitedPersons;
  std::unordered_set<std::string> visitedRelationships;
  std::vector<std::string> boundaryPersons;

  // Third element: was this entry reached via a cross-source link? If so,
  // it still gets to explore its own relationships once, even past the
  // normal depth cut-off - otherwise linking two records only ever reveals
  // the linked person, never anything connected to them on that side.
  std::queue<std::tuple<std::string, int, bool>>
      toVisit; // (personKey, currentDepth, viaLink)
  toVisit.push({rootPersonKey, 0, false});
  visitedPersons.insert(rootPersonKey);

  while (!toVisit.empty()) {
    auto [personKey, currentDepth, viaLink] = toVisit.front();
    toVisit.pop();

    auto person = db_->loadPerson(personKey);
    if (person)
      visiblePeopleMap_[personKey] =
          *person; // union: insert-or-update, nothing removed here

    // Cross-source identity links are "free" - following one doesn't
    // consume depth budget, since it's not a genealogical distance,
    // it's the same person described by a difference source.
    try {
      for (const auto &linkedKey : db_->getLinkedPersonKeys(personKey)) {
        if (visitedPersons.insert(linkedKey).second) {
          toVisit.push({linkedKey, currentDepth, true});
        }
      }
    } catch (const std::exception &e) {
      Logger::log(LogLevel::Error,
                  std::string("Failed to resolve linked persons: ") + e.what());
    }

    if (currentDepth >= depth && !viaLink) {
      boundaryPersons.push_back(personKey); // not expanded
      continue;
    }

    for (const auto &rel : db_->loadRelationshipsForPerson(personKey)) {
      const std::string relKey = rel.sourceId + ":" + rel.id;
      if (visitedRelationships.insert(relKey).second) {
        visibleRelationshipsMap_[relKey] = rel;
      }

      // Whichever side isn't the person we came from is the neighbor to explore
      // next.
      const std::string &neighborKey =
          (rel.person1Id == personKey) ? rel.person2Id : rel.person1Id;
      if (visitedPersons.insert(neighborKey).second) {
        toVisit.push({neighborKey, currentDepth + 1, false});
      }
    }
  }

  // Edges *between* two people we already loaded belong on screen too. The walk
  // stops expanding at the depth limit, so an edge joining two boundary people
  // was never loaded
  for (const auto &key : boundaryPersons) {
    for (const auto &rel : db_->loadRelationshipsForPerson(key)) {
      if (!visitedPersons.count(rel.person1Id) ||
          !visitedPersons.count(rel.person2Id))
        continue;
      visibleRelationshipsMap_[rel.sourceId + ":" + rel.id] = rel;
    }
  }

  evictFarthestUntilUnderCap();
  rebuildVisibleVectors();
  if (refit)
    window_.requestRefit();
}

void App::reloadNeighborhoodFresh() {
  visiblePeopleMap_.clear();
  visibleRelationshipsMap_.clear();
  if (!currentRootKey_.empty())
    loadNeighborhood(currentRootKey_, neighborhoodDepth_);
  else
    rebuildVisibleVectors();
}

std::string App::loadSourceFile(const std::string &filePath) {
  std::string pathToLoad = filePath;

  if (currentProject_) {
    // Copy the source into this project's sources/ folder, so the
    // project stays self-contained/portable.
    fs::path sourcePath(filePath);
    std::string destPath = currentProject_->projectFolder + "/sources/" +
                           sourcePath.filename().string();

    try {
      if (fs::absolute(sourcePath) != fs::absolute(destPath)) {
        fs::copy_file(sourcePath, destPath,
                      fs::copy_options::overwrite_existing);
      }
    } catch (const std::exception &e) {
      Logger::log(LogLevel::Error,
                  std::string("Failed to copy source file into project: ") +
                      e.what());
      return ""; // don't proceed with a half-copied/inconsistent state
    }

    std::string relativePath = "sources/" + sourcePath.filename().string();
    if (std::find(currentProject_->sourceFiles.begin(),
                  currentProject_->sourceFiles.end(),
                  relativePath) == currentProject_->sourceFiles.end()) {
      currentProject_->sourceFiles.push_back(relativePath);
    }

    pathToLoad = destPath; // parse the copy, not the original
  }

  std::ifstream file(pathToLoad);
  if (!file) {
    Logger::log(LogLevel::Error, "Failed  to open file: " + pathToLoad);
    return "";
  };

  nlohmann::json document;
  file >> document;

  auto sourceDescriptions = gedcomx::parseSourceDescriptions(document);
  auto people = gedcomx::parsePersons(document);
  auto relationships = gedcomx::parseRelationships(document);
  auto agents = gedcomx::parseAgents(document);
  auto events = gedcomx::parseEvents(document);
  auto documents = gedcomx::parseDocuments(document);
  auto places = gedcomx::parsePlaceDescriptions(document);
  auto citations = gedcomx::parseCitations(document);

  gedcomx::resolveCitationReferences(people, relationships, events, places,
                                     citations);

  if (sourceDescriptions.empty()) {
    Logger::log(LogLevel::Error,
                "Import rejected: file has no SourceDescription: " +
                    pathToLoad);
    return "";
  }
  const std::string sourceId = sourceDescriptions[0].id;

  gedcomx::remapPlaceAndAgentIds(sourceId, places, agents, people,
                                 relationships, events);

  try {
    db_->runInTransaction([&] {
      for (const auto &p : places)
        db_->save(p);
      for (const auto &s : sourceDescriptions) {
        db_->save(s);
        db_->ensureBareCitation(s.id);
      }
      for (const auto &c : citations)
        db_->importCitations(c);
      for (const auto &p : places)
        db_->save(p); // after citations: a place can cite them
      for (const auto &p : people)
        db_->save(p, sourceId);
      for (const auto &r : relationships)
        db_->save(r, sourceId);
      for (const auto &a : agents)
        db_->save(a);
      for (const auto &e : events)
        db_->save(e, sourceId);
      for (const auto &d : documents)
        db_->save(d, sourceId);
    });
    refreshKnownCitations(); // the Windows needs the new citations for labels,
                             // Edit and reuse list
    refreshKnownPlaces();
    knownSources_ =
        db_->loadAllSourceDescriptions(); // the file may have brought new
                                          // sources with it
  } catch (const std::exception &e) {
    Logger::log(LogLevel::Error,
                std::string("Import failed, nothing was saved: ") + e.what());
  }

  // temporary test print code goes here

  // Return a re-rootable key for the first person in this file, it any,
  // so the caller can immediately navigate to what was just loaded.
  if (!people.empty()) {
    return sourceId + ":" + people[0].id;
  }

  return "";
}

void App::evictFarthestUntilUnderCap() {
  evictedCount_ = 0;
  if (visiblePeopleMap_.size() <= maxVisibleNodes_)
    return;

  // BFS distance from the *current* root, over the union graph's edges -
  // this reuses the exact same traversal shape as loadNeighborhood itself,
  // just measuring "how far" instead of "which nodes."
  std::unordered_map<std::string, int> distance;
  std::queue<std::string> toVisit;
  toVisit.push(currentRootKey_);
  distance[currentRootKey_] = 0;

  while (!toVisit.empty()) {
    std::string current = toVisit.front();
    toVisit.pop();

    for (const auto &[id, rel] : visibleRelationshipsMap_) {
      if (rel.person1Id != current && rel.person2Id != current)
        continue;
      const std::string &neighbor =
          (rel.person1Id == current) ? rel.person2Id : rel.person1Id;
      if (distance.find(neighbor) == distance.end()) {
        distance[neighbor] = distance[current] + 1;
        toVisit.push(neighbor);
      }
    }
  }

  // Anyone not reached by that BFS is disconnected from the current root
  // entirely - treat them as "farthest" so they're evicted first.
  std::vector<std::string> ids;
  for (const auto &[id, person] : visiblePeopleMap_)
    ids.push_back(id);

  std::sort(ids.begin(), ids.end(),
            [&](const std::string &a, const std::string &b) {
              int da = distance.count(a) ? distance[a]
                                         : std::numeric_limits<int>::max();
              int db = distance.count(b) ? distance[b]
                                         : std::numeric_limits<int>::max();

              return da > db; // farthest first
            });

  size_t toRemove = visiblePeopleMap_.size() - maxVisibleNodes_;
  evictedCount_ = toRemove;
  for (size_t i = 0; i < toRemove; ++i) {
    visiblePeopleMap_.erase(ids[i]);
  }

  // Drop any relationship that now references a removed person.
  for (auto it = visibleRelationshipsMap_.begin();
       it != visibleRelationshipsMap_.end();) {
    if (!visiblePeopleMap_.count(it->second.person1Id) ||
        !visiblePeopleMap_.count(it->second.person2Id)) {
      it = visibleRelationshipsMap_.erase(it);
    } else {
      ++it;
    }
  }
}

void App::rebuildVisibleVectors() {
  visiblePeople_.clear();
  for (const auto &[id, person] : visiblePeopleMap_)
    visiblePeople_.push_back(person);

  visibleRelationships_.clear();
  for (const auto &[id, rel] : visibleRelationshipsMap_)
    visibleRelationships_.push_back(rel);

  aggregateViewDirty_ =
      true; // whatever the toggle shows next needs recomputing
}

void App::rebuildAggregateView() {
  aggregateVisiblePeople_.clear();
  aggregateContributingSourceIds_.clear();
  aggregateVisibleRelationships_.clear();
  aggregateRepresentativeOf_.clear();

  if (!db_) {
    aggregateViewDirty_ = false;
    return;
  }

  // Resolve each currently visible person's "group identity": their
  // aggregate_id if manually linked, or their own row-key if not linked
  // (an unlinked person is treated as a singleton group of one).
  std::unordered_map<std::string, std::string> personToIdentity;
  std::unordered_map<std::string, std::string> identityToRepresentative;
  std::unordered_map<std::string, std::vector<gedcomx::Person>> identityGroups;

  for (const auto &person : visiblePeople_) {
    std::string identity;

    try {
      auto aggId = db_->getAggregateIdForPerson(person.id);
      identity = aggId ? *aggId : person.id;
    } catch (const std::exception &e) {
      Logger::log(LogLevel::Error,
                  std::string("Failed to resolve aggregate identity: ") +
                      e.what());
      identity = person.id;
    }

    personToIdentity[person.id] = identity;
    identityGroups[identity].push_back(person);

    // the first member seen represents its group, except that the current root
    // always represents its own group. The tree is anchored on the root's id: a
    // root that is merged away leaves the whole layout unanchored and shifted
    // compared with the other layers.
    const auto existing = identityToRepresentative.find(identity);
    if (existing == identityToRepresentative.end() ||
        person.id == currentRootKey_) {
      identityToRepresentative[identity] = person.id;
    }
  }

  for (const auto &[personId, identity] : personToIdentity)
    aggregateRepresentativeOf_[personId] = identityToRepresentative[identity];

  for (const auto &[identity, members] : identityGroups) {
    gedcomx::Person merged;
    merged.id = identityToRepresentative[identity];
    merged.sourceId =
        members[0].sourceId; // display-only; a merged node may span sources

    std::vector<std::string> sourceIds;
    for (const auto &m : members) {
      merged.names.insert(merged.names.end(), m.names.begin(), m.names.end());
      merged.facts.insert(merged.facts.end(), m.facts.begin(), m.facts.end());
      if (std::find(sourceIds.begin(), sourceIds.end(), m.sourceId) ==
          sourceIds.end())
        sourceIds.push_back(m.sourceId);
    }
    aggregateContributingSourceIds_[merged.id] = sourceIds;

    aggregateVisiblePeople_.push_back(std::move(merged));
  }

  // Resolve edges: a relationship between two persons who now share a
  // merged identity is internal to that merge and gets dropped; edges
  // between different identities are kept, remapped onto each identity's
  // representative id, and de-duplicated (two source relationships could
  // both connect the same pair of now-merged people).
  std::map<std::tuple<std::string, std::string, std::string>, size_t>
      seenPairs; // (type, a, b) -> index in aggregateVisibleRelationships_
  std::vector<std::unordered_set<std::string>> linkSources; // same indexes
  for (const auto &rel : visibleRelationships_) {
    auto it1 = personToIdentity.find(rel.person1Id);
    auto it2 = personToIdentity.find(rel.person2Id);
    if (it1 == personToIdentity.end() || it2 == personToIdentity.end())
      continue;
    if (it1->second == it2->second)
      continue; // same merged group - skip

    std::string rep1 = identityToRepresentative[it1->second];
    std::string rep2 = identityToRepresentative[it2->second];

    const bool sortedPair =
        rel.type == "http://gedcomx.org/Couple" &&
        rep2 < rep1; // a couple is the same either way round
    auto pairKey = std::make_tuple(rel.type, sortedPair ? rep2 : rep1,
                                   sortedPair ? rep1 : rep2);
    auto [seen, isNew] =
        seenPairs.try_emplace(pairKey, aggregateVisibleRelationships_.size());
    if (!isNew) {
      // The same link from another source: keep the smallest order either one
      // knows.
      auto &kept = aggregateVisibleRelationships_[seen->second];
      if (rel.childOrder &&
          (!kept.childOrder || *rel.childOrder < *kept.childOrder))
        kept.childOrder = rel.childOrder;
      linkSources[seen->second].insert(rel.sourceId);
      continue;
    }

    gedcomx::Relationship aggRel;
    aggRel.id = rel.id;
    aggRel.type = rel.type;
    aggRel.facts = rel.facts;
    aggRel.person1Id = rep1;
    aggRel.person2Id = rep2;
    aggRel.childOrder = rel.childOrder;
    aggregateVisibleRelationships_.push_back(std::move(aggRel));
    linkSources.push_back({rel.sourceId});
  }

  std::unordered_map<std::string, size_t> counts;
  for (size_t i = 0; i < linkSources.size(); ++i)
    counts[linkKey(aggregateVisibleRelationships_[i])] = linkSources[i].size();
  window_.setLinkSourceCounts(std::move(counts));

  aggregateViewDirty_ = false;
}

void App::refreshKnownCitations() {
  knownCitations_ = db_->loadAllCitations();
  window_.setKnownCitations(knownCitations_);
}

void App::refreshKnownPlaces() { window_.setKnownPlaces(db_->loadAllPlaces()); }

void App::servePeopleGroupPicker() {
  const auto query = window_.consumeGroupSearch();
  const auto change = window_.consumeGroupMemberChange();
  auto detailsFor = window_.consumeGroupDetailsRequest();
  if (!db_)
    return;

  try {
    if (query)
      window_.setGroupSearchResults(query->empty()
                                        ? std::vector<gedcomx::Person>{}
                                        : db_->searchPersonsByName(*query));

    if (change) {
      if (change->add)
        db_->addGroupMember(change->groupId, change->personKey);
      else
        db_->removeGroupMember(change->groupId, change->personKey);
      detailsFor = change->groupId; // show the new list
    }

    if (!detailsFor)
      return;

    const auto nameOf = [this](const std::string &key) {
      const auto person = db_->loadPerson(key);
      return person ? person->primaryFullText() : "(unknown person)";
    };

    GroupDetails details;
    details.groupId = *detailsFor;
    for (const auto &group : db_->loadPeopleGroups()) {
      if (group.id != *detailsFor || group.founderKey.empty())
        continue;
      details.founderKey = group.founderKey;
      details.founderName = nameOf(group.founderKey);
    }
    for (const auto &key : db_->loadGroupMembers(*detailsFor))
      details.members.emplace_back(key, nameOf(key));
    details.totalPeople = db_->loadGroupPeople(*detailsFor).size();
    window_.setGroupDetails(std::move(details));
  } catch (const std::exception &e) {
    Logger::log(LogLevel::Error,
                std::string("People group request failed: ") + e.what());
  }
}

void App::refreshCustomTypes() {
  std::map<std::string, std::vector<std::string>> byCategory;
  for (const auto &t : db_->loadCustomTypes())
    byCategory[t.category].push_back(t.value);
  window_.setCustomTypes(byCategory);
}

void App::refreshPeopleGroups() {
  shownChangeCount_ =
      db_->changeCount(); // first, so a failure isn't retried every frame
  try {
    auto groups = db_->loadPeopleGroups();
    std::unordered_map<std::string, std::vector<long long>> groupsOf;
    std::unordered_map<std::string, std::vector<long long>> addedTo;
    for (const auto &group : groups) {
      for (const auto &key : db_->loadGroupPeople(group.id))
        groupsOf[key].push_back(group.id);
      for (const auto &key : db_->loadGroupMembers(group.id))
        addedTo[key].push_back(group.id);
    }
    window_.setPeopleGroups(std::move(groups), std::move(groupsOf),
                            std::move(addedTo));
  } catch (const std::exception &e) {
    Logger::log(LogLevel::Error,
                std::string("Failed to load people groups: ") + e.what());
  }
}

void App::applyPeopleGroupChanges() {
  const auto save = window_.consumePeopleGroupSave();
  const auto remove = window_.consumePeopleGroupDelete();
  if (!db_ || (!save && !remove))
    return;
  try {
    if (save)
      db_->savePeopleGroup(*save);
    if (remove)
      db_->deletePeopleGroup(*remove);
  } catch (const std::exception &e) { // e.g. a name already taken
    Logger::log(LogLevel::Error,
                std::string("Failed to change the people group: ") + e.what());
  }
  refreshPeopleGroups();
}

std::unordered_map<std::string, std::string>
App::namesForEvents(const std::vector<gedcomx::Event> &events) {
  std::unordered_map<std::string, std::string> names;
  for (const auto &e : events) {
    for (const auto &role : e.roles) {
      if (names.count(role.personId))
        continue;
      auto person = db_->loadPerson(role.personId);
      names[role.personId] =
          person ? person->primaryFullText() : "(unknown person)";
    }
  }
  return names;
}

void App::pushPersonEvents(const std::string &personRowKey) {
  auto events = db_->loadEventsForPerson(personRowKey);
  auto names = namesForEvents(events);
  window_.setPersonEvents(personRowKey, std::move(events), std::move(names));
  window_.invalidateDetailsEvents();
}

void App::pushSourceEvents(const std::string &sourceId) {
  auto events = db_->loadEventsForSource(sourceId);
  auto names = namesForEvents(events);
  window_.setSourceEvents(sourceId, std::move(events), names);
}

void App::pushDetailsEvents(const std::string &personRowKey) {
  auto events = db_->loadEventsForPerson(personRowKey);
  auto names = namesForEvents(events);
  window_.setDetailsEvents(personRowKey, std::move(events), names);
}

void App::renderFrame() {
  // auto t0 = SDL_GetTicksNS();

  window_.beginFrame();
  window_.setRootPerson(currentRootKey_);
  window_.setEvictedCount(evictedCount_);
  window_.renderTitleBarAndMenu(knownSources_);
  switch (window_.viewMode()) {
  case Window::ViewMode::AllSources: {
    window_.renderCanvas(visiblePeople_, visibleRelationships_, knownSources_,
                         {});
    break;
  }
  case Window::ViewMode::SingleSource: {
    std::string filterId = window_.viewModeSourceId();
    std::vector<gedcomx::Person> filteredPeople;
    std::vector<gedcomx::Relationship> filteredRels;
    for (const auto &p : visiblePeople_)
      if (p.sourceId == filterId)
        filteredPeople.push_back(p);
    for (const auto &r : visibleRelationships_)
      if (r.sourceId == filterId)
        filteredRels.push_back(r);
    window_.renderCanvas(filteredPeople, filteredRels, knownSources_, {});
    break;
  }
  case Window::ViewMode::Aggregate: {
    if (aggregateViewDirty_)
      rebuildAggregateView();
    window_.renderCanvas(aggregateVisiblePeople_,
                         aggregateVisibleRelationships_, knownSources_,
                         aggregateContributingSourceIds_);
    break;
  }
  }
  window_.renderLogWindow();
  window_.renderSettingsPanel(neighborhoodDepth_, maxVisibleNodes_);
  window_.setProjectOpen(currentProject_.has_value());
  window_.renderCreationModals(knownSources_);
  window_.renderGoToPersonModal(knownSources_);
  window_.renderDeleteConfirmModal();
  window_.endFrame();

  /*
  auto ms = (SDL_GetTicksNS() - t0) / 1000000;
  if (ms > 50)
          Logger::log(LogLevel::Warning, "Slow frame: " + std::to_string(ms) + "
  ms");
  */
}

void App::run() {
  window_.setLiveRedraw([this] { renderFrame(); });

  while (window_.isRunning()) {
    window_.processEvents();
    renderFrame();

    auto newProjectReq = window_.consumeNewProjectRequest();
    if (newProjectReq) {
      auto folder = newProjectReq->first;
      auto name = newProjectReq->second;

      if (currentProject_) {
        // The confirm/switch itself can't throw - only the deferred
        // lambda's actual work can, so that's where the try/catch belongs
        window_.confirmProjectSwitch([this, folder, name]() {
          try {
            saveProject();
            newProject(folder, name);
          } catch (const std::exception &e) {
            Logger::log(LogLevel::Error,
                        std::string("Failed to create project: ") + e.what());
          }
        });
      } else {
        try {
          newProject(folder, name);
        } catch (const std::exception &e) {
          Logger::log(LogLevel::Error,
                      std::string("Failed to create project: ") + e.what());
        }
      }
    }

    auto openProjectReq = window_.consumeOpenProjectRequest();
    if (openProjectReq) {
      std::string path = *openProjectReq;
      if (currentProject_) {
        window_.confirmProjectSwitch([this, path]() {
          try {
            saveProject();
            openProject(path);
          } catch (const std::exception &e) {
            Logger::log(LogLevel::Error,
                        std::string("Failed to open project: ") + e.what());
          }
        });
      } else {
        try {
          openProject(path);
        } catch (const std::exception &e) {
          Logger::log(LogLevel::Error,
                      std::string("Failed to open project: ") + e.what());
        }
      }
    }

    if (auto newDepth = window_.consumeNeighborhoodDepthChange()) {
      neighborhoodDepth_ = *newDepth;
      reloadNeighborhoodFresh();
    }

    if (auto newMax = window_.consumeMaxVisibleNodesChange()) {
      maxVisibleNodes_ = *newMax;
      reloadNeighborhoodFresh(); // reload, not just evict: a bigger cap has to
                                 // bring people back
    }

    if (window_.consumeSaveProjectRequest()) {
      try {
        saveProject();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to save project: ") + e.what());
      }
    }

    if (window_.consumeFillChildOrderRequest()) {
      try {
        const int changed = db_->fillMissingChildOrder();
        Logger::log(LogLevel::Info, "Sibling order filled in for " +
                                        std::to_string(changed) +
                                        " parent-child links");
        aggregateViewDirty_ = true; // the merged view copies child order
        reloadNeighborhoodFresh();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to fill sibling order: ") + e.what());
      }
    }

    if (window_.consumeFillSortValuesRequest()) {
      try {
        const int changed = db_->fillMissingSortValues();
        Logger::log(LogLevel::Info, "Sort values filled in for " +
                                        std::to_string(changed) + " dates");
        aggregateViewDirty_ = true;
        reloadNeighborhoodFresh();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to fill sort values: ") + e.what());
      }
    }

    if (window_.consumeSaveSettingsRequest()) {
      const std::string path = physicsSettingsPath();
      if (path.empty()) {
        Logger::log(LogLevel::Warning,
                    "Open or create a project first: physics settings are "
                    "saved in the project folder.");
      } else {
        std::ofstream out(path);
        out << serializeAppSettings(window_.physicsSettings());
      }
    }

    for (const auto &path : window_.consumeOpenedFiles()) {
      try {
        window_.invalidateDetailsEvents();
        std::string newRoot = loadSourceFile(path);

        if (!newRoot.empty()) {
          currentRootKey_ = newRoot;
          loadNeighborhood(currentRootKey_, neighborhoodDepth_);
          saveProject();
        }
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    "Failed to load source file '" + path + "':" + e.what());
      }
    }

    std::string requestedRoot = window_.consumeReRootRequest();
    if (!requestedRoot.empty() && requestedRoot != currentRootKey_) {
      try {
        currentRootKey_ = requestedRoot;
        loadNeighborhood(currentRootKey_, neighborhoodDepth_);
        saveProject();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to load neighborhood: ") + e.what());
      }
    }

    if (auto goQuery = window_.consumeGoToSearchQuery()) {
      try {
        auto results = goQuery->empty() ? std::vector<gedcomx::Person>{}
                                        : db_->searchPersonsByName(*goQuery);
        window_.setGoToSearchResults(results);
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Person search failed: ") + e.what());
      }
    }

    if (auto goKey = window_.consumeGoToPersonRequest()) {
      try {
        // Who is drawn for this person in the current view? Empty means nobody.
        auto shownIdFor = [&](const std::string &key) -> std::string {
          const auto person = visiblePeopleMap_.find(key);
          if (person == visiblePeopleMap_.end())
            return {}; // beyond the depth setting
          switch (window_.viewMode()) {
          case Window::ViewMode::AllSources:
            return key;
          case Window::ViewMode::SingleSource:
            return person->second.sourceId == window_.viewModeSourceId()
                       ? key
                       : std::string();
          case Window::ViewMode::Aggregate: {
            if (aggregateViewDirty_)
              rebuildAggregateView();
            const auto rep = aggregateRepresentativeOf_.find(key);
            return rep != aggregateRepresentativeOf_.end() ? rep->second
                                                           : std::string();
          }
          }

          return {};
        };

        const std::string shownId = shownIdFor(*goKey);
        if (!shownId.empty()) {
          window_.requestFocusOn(shownId); // the root stays as it is
        } else {
          Logger::log(LogLevel::Info,
                      "That person is outside the current view (depth or "
                      "layer), so the view is re-rooted on them.");
          currentRootKey_ = *goKey;
          reloadNeighborhoodFresh();
          window_.requestCenterOnRoot();
          saveProject();
        }
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to go to person: ") + e.what());
      }
    }

    if (auto source = window_.consumeSourceSave()) {
      try {
        db_->runInTransaction([&] {
          db_->save(*source);
          db_->ensureBareCitation(
              source->id); // does nothing if it already exists
        });
        knownSources_ = db_->loadAllSourceDescriptions();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to save source: ") + e.what());
      }
    }

    if (auto citation = window_.consumeCitationSave()) {
      try {
        db_->save(*citation);
        refreshKnownCitations();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to save citation: ") + e.what());
      }
    }

    if (currentProject_ &&
        (window_.lastCitationId() != currentProject_->settings.lastCitationId ||
         window_.lastCitedSourceId() !=
             currentProject_->settings.lastCitedSourceId))
      saveProject(); // write the .whproj when the last-user citation changes

    if (auto place = window_.consumePlaceSave()) {
      try {
        db_->save(*place);
        refreshKnownPlaces();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to save place: ") + e.what());
      }
    }

    if (auto editedPerson = window_.consumePersonEditResult()) {
      const auto groupChanges =
          window_.consumePersonGroupChanges(); // taken even if the save fails
      try {
        gedcomx::Person person = editedPerson->first;
        const std::string &sourceId = editedPerson->second;
        std::string rowKey = sourceId + ":" + person.id;
        bool wasAlreadyVisible =
            visiblePeopleMap_.find(rowKey) != visiblePeopleMap_.end();

        db_->save(person, sourceId);

        for (const auto &change :
             groupChanges) { // after the save, so a new person exists
          if (change.add)
            db_->addGroupMember(change.groupId, change.personKey);
          else
            db_->removeGroupMember(change.groupId, change.personKey);
        }

        if (wasAlreadyVisible) {
          // loadNeighborhood only refreshes people it walks to, so update this
          // one explicitly
          if (auto fresh = db_->loadPerson(rowKey))
            visiblePeopleMap_[rowKey] = *fresh;
        } else {
          if (currentRootKey_.empty()) { // first person in an empty canvas
                                         // becomes the root
            currentRootKey_ = rowKey;
            saveProject();
          }
          // Otherwise leave the root alone, but make sure the new person is on
          // screen right now.
          if (auto fresh = db_->loadPerson(rowKey))
            visiblePeopleMap_[rowKey] = *fresh;
        }

        if (!currentRootKey_.empty()) {
          loadNeighborhood(currentRootKey_, neighborhoodDepth_, false);
        } else
          rebuildVisibleVectors();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Faield to save person: ") + e.what());
      }
    }

    for (int p = 0; p < 3; ++p) {
      if (auto sourceFilter = window_.consumePersonListRequest()) {
        try {
          if (db_)
            window_.setPersonList(db_->loadPersonSummaries(*sourceFilter));
        } catch (const std::exception &e) {
          Logger::log(LogLevel::Error,
                      std::string("Failed to list people: ") + e.what());
        }
      }

      if (auto picked = window_.consumePickedPerson()) {
        try {
          if (db_)
            if (auto person = db_->loadPerson(picked->second))
              window_.setPickedPerson(picked->first, *person);
        } catch (const std::exception &e) {
          Logger::log(LogLevel::Error,
                      std::string("Failed to load the chosen person: ") +
                          e.what());
        }
      }
    }

    if (auto r = window_.consumeRelationshipSaveResult()) {
      try {
        db_->runInTransaction([&] {
          for (const auto &p : r->newPersons)
            db_->save(p, r->sourceId);
          if (r->saveCouple)
            db_->save(r->couple, r->sourceId);
          if (!r->childLinks.empty())
            db_->saveAll(r->childLinks, r->sourceId);
          for (const auto &id : r->deleteLinksIds)
            db_->deleteRelationship(r->sourceId + ":" + id);
        });

        // loadNeighborhood unions into the visible maps, so deleted links must
        // leave the cache too.
        for (const auto &id : r->deleteLinksIds)
          visibleRelationshipsMap_.erase(r->sourceId + ":" + id);

        aggregateViewDirty_ = true;
        if (!currentRootKey_.empty())
          loadNeighborhood(currentRootKey_, neighborhoodDepth_, false);
        else
          rebuildVisibleVectors();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to save relationship: ") + e.what());
      }
    }

    if (auto del = window_.consumeDeleteRequest()) {
      try {
        bool deleted = false;

        if (del->kind == Window::DeleteRequest::Kind::Person) {
          // If the root is going away, pick a neighbor as the new root *before*
          // erasing edges
          std::string newRoot;
          if (currentRootKey_ == del->key) {
            for (const auto &[k, rel] : visibleRelationshipsMap_) {
              if (rel.person1Id == del->key) {
                newRoot = rel.person2Id;
                break;
              }
              if (rel.person2Id == del->key) {
                newRoot = rel.person1Id;
                break;
              }
            }
          }
          deleted = db_->deletePerson(del->key);
          visiblePeopleMap_.erase(del->key);
          for (auto it = visibleRelationshipsMap_.begin();
               it != visibleRelationshipsMap_.end();) {
            if (it->second.person1Id == del->key ||
                it->second.person2Id == del->key)
              it = visibleRelationshipsMap_.erase(it);
            else
              ++it;
          }
          if (currentRootKey_ == del->key) {
            currentRootKey_ = newRoot; // empty if the root had no neighbors
            saveProject();
          }
        } else {
          deleted = db_->deleteRelationship(del->key);
          visibleRelationshipsMap_.erase(del->key);
        }

        if (!deleted)
          Logger::log(LogLevel::Warning, "Delete matched no rows: " + del->key);

        aggregateViewDirty_ = true;
        if (!currentRootKey_.empty())
          loadNeighborhood(currentRootKey_, neighborhoodDepth_, false);
        else
          rebuildVisibleVectors();
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to delete: ") + e.what());
      }
    }

    if (auto exportSourceId = window_.consumeExportSourceRequest()) {
      pendingExportSourceId_ = *exportSourceId;

      auto it = std::find_if(knownSources_.begin(), knownSources_.end(),
                             [&](const gedcomx::SourceDescription &s) {
                               return s.id == *exportSourceId;
                             });
      std::string suggestedName =
          (it != knownSources_.end() ? it->primaryTitle() : *exportSourceId) +
          ".json";

      window_.requestExportSaveDialog(suggestedName);
    }

    if (auto savePath = window_.consumeExportSavePath()) {
      try {
        auto it = std::find_if(knownSources_.begin(), knownSources_.end(),
                               [&](const gedcomx::SourceDescription &s) {
                                 return s.id == pendingExportSourceId_;
                               });
        if (it == knownSources_.end()) {
          Logger::log(LogLevel::Error,
                      "Export failed: source no longer known.");
        } else {
          auto exportData = db_->gatherSourceExport(pendingExportSourceId_);
          nlohmann::json doc = gedcomx::serializeSourceExport(
              *it, exportData.persons, exportData.relationships,
              exportData.otherSources, exportData.citations, exportData.events,
              exportData.places);

          std::ofstream out(*savePath);
          out << doc.dump(2);
        }
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error, std::string("Export failed: ") + e.what());
      }
    }

    if (auto linkReq = window_.consumeLinkPersonRequest()) {
      try {
        const std::string &personA = linkReq->first;
        const std::string &personB = linkReq->second;

        // Decide the aggregate id: reuse one side's existing group if it
        // has one, otherwise the other side's, otherwise mint a new one.
        auto existingA = db_->getAggregateIdForPerson(personA);
        auto existingB = db_->getAggregateIdForPerson(personB);

        if (existingA && existingB && *existingA != *existingB)
          db_->mergeAggreates(*existingA,
                              *existingB); // B's whole group joins A's

        std::string aggregateId;
        if (existingA)
          aggregateId = *existingA;
        else if (existingB)
          aggregateId = *existingB;
        else
          aggregateId = whp::idgen::generateLocalId("AGG_");

        // Parse each row-key back into (sourceId, localId) for linkPersons'
        // expected shape.
        auto splitRowKey = [](const std::string &rowKey) {
          size_t colon = rowKey.find(':');
          return std::make_pair(rowKey.substr(0, colon),
                                rowKey.substr(colon + 1));
        };
        auto [sourceA, localA] = splitRowKey(personA);
        auto [sourceB, localB] = splitRowKey(personB);

        db_->linkPersons(aggregateId, {{sourceA, localA}, {sourceB, localB}});
        aggregateViewDirty_ = true;
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to link persons: ") + e.what());
      }
    }

    if (auto req = window_.consumeChildLoadRequest()) {
      try {
        std::vector<Window::ExistingChild> children;
        std::unordered_map<std::string, size_t> indexByChild;
        const std::string parents[2] = {req->first, req->second};

        for (int slot = 0; slot < 2; ++slot) {
          if (parents[slot].empty())
            continue; // single-parent mode
          for (auto &link : db_->loadChildLinks(parents[slot])) {
            auto it = indexByChild.find(link.person2Id);
            if (it == indexByChild.end()) {
              auto child = db_->loadPerson(link.person2Id);
              if (!child)
                continue;
              it = indexByChild.emplace(link.person2Id, children.size()).first;
              children.push_back({*child, {}});
            }
            children[it->second].link[slot] = std::move(link);
          }
        }

        // The couple's editor shows the couple's own children: those linked to
        // BOTH people (issue #28). A child of only one of them belongs to
        // another relationship and is edited from "Add / Edit Children...".
        // Single-parent mode (one parent key is empty) keeps all of that
        // parent's children.
        if (!parents[0].empty() && !parents[1].empty()) {
          std::erase_if(children, [](const Window::ExistingChild &c) {
            return !(c.link[0] && c.link[1]);
          });
        }

        auto orderOf = [](const Window::ExistingChild &c) {
          int best = std::numeric_limits<int>::max(); // unset sorts last
          for (const auto &link : c.link)
            if (link && link->childOrder)
              best = std::min(best, *link->childOrder);
          return best;
        };
        std::stable_sort(children.begin(), children.end(),
                         [&](const Window::ExistingChild &a,
                             const Window::ExistingChild &b) {
                           return orderOf(a) < orderOf(b);
                         });

        window_.setExistingChildren(children);
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to load children: ") + e.what());
      }
    }

    if (auto request = window_.consumeReferencesRequest()) {
      try {
        auto refs = request->kind == ReferencesKind::Source
                        ? db_->loadSourceReferences(request->id)
                        : db_->loadCitationReferences(request->id);
        window_.setReferences(request->kind, request->id, std::move(refs));
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to load references: ") + e.what());
      }
    }

    if (auto personKey = window_.consumePersonEventsRequest()) {
      try {
        pushPersonEvents(*personKey);
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to load events: ") + e.what());
      }
    }

    if (auto personKey = window_.consumeDetailsEventsRequest()) {
      try {
        pushDetailsEvents(*personKey);
      } catch (const std::exception &e) {
        Logger::log(
            LogLevel::Error,
            std::string("Failed to load events for the details panel: ") +
                e.what());
      }
    }

    if (db_) {
      for (const auto &[category, value] : window_.consumeCustomTypeSaves())
        db_->saveCustomType(category, value);
      for (const auto &[category, value] : window_.consumeCustomTypeDeletes())
        db_->deleteCustomType(category, value);
    }

    applyPeopleGroupChanges();
    servePeopleGroupPicker();

    if (db_ && db_->changeCount() != shownChangeCount_)
      refreshPeopleGroups();

    if (auto change = window_.consumeEventChange()) {
      try {
        const std::string prefix = change->sourceId + ":";
        auto toLocal =
            [&](const std::string &id) { // stripRowKeyPrefix would chop a local
                                         // id, so check first
              return id.compare(0, prefix.size(), prefix) == 0
                         ? id.substr(prefix.size())
                         : id;
            };

        gedcomx::Event event = change->event;
        event.id = toLocal(event.id);
        for (auto &role : event.roles)
          role.personId = toLocal(role.personId);

        if (event.roles.empty())
          db_->deleteEvent(prefix + event.id); // nobody left in it
        else
          db_->save(event, change->sourceId);

        pushPersonEvents(change->personRowKey);
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Faile to save event: ") + e.what());
      }
    }

    if (auto sourceId = window_.consumeSourceEventsRequest()) {
      try {
        pushSourceEvents(*sourceId);
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error,
                    std::string("Failed to load source events: ") + e.what());
      }
    }

    if (auto backupFolder = window_.consumeBackupRequest()) {
      try {
        backUpProject(*backupFolder);
      } catch (const std::exception &e) {
        Logger::log(LogLevel::Error, std::string("Backup failed: ") + e.what());
      }
    }
  }

  window_.setLiveRedraw(nullptr);
  {
    std::ofstream out(userDataFolder() / "window_state.json");
    out << serializeWindowState(window_.captureWindowState());
  }

  try {
    saveProject();
  } catch (const std::exception &e) {
    Logger::log(LogLevel::Error,
                std::string("Failed to save project on exit: ") + e.what());
  }
}
