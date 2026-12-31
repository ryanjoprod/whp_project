#include <algorithm>
#include <cfloat>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <tuple>
#include <unordered_set>

#include "bus_lanes.h"
#include "child_list.h"
#include "edge_route.h"
#include "id_generator.h"
#include "node_shape.h"
#include "relationship_style.h"
#include "spring_style.h"
#include "text_format.h"
#include "window.h"

#include "storage/database.h"

namespace {
// Squared disatnce from point p to segment ab (all in screen space)
float distSqToSegment(ImVec2 p, ImVec2 a, ImVec2 b) {
  float abx = b.x - a.x, aby = b.y - a.y;
  float lenSq = abx * abx + aby * aby;
  float t =
      lenSq > 0.0f ? ((p.x - a.x) * abx + (p.y - a.y) * aby) / lenSq : 0.0f;
  t = std::clamp(
      t, 0.0f,
      1.0f); // keep the closest point on the segment, not the infinite line
  float cx = a.x + t * abx - p.x;
  float cy = a.y + t * aby - p.y;
  return cx * cx + cy * cy;
}

void bulletWrapped(const std::string &text) {
  ImGui::Bullet();
  ImGui::SameLine();
  ImGui::TextWrapped("%s", text.c_str());
}

constexpr float kTreeSpacingX =
    140.0f; // world units per person-width of the tree layout
constexpr float kTreeSpacingY = 120.0f; // world units per row
constexpr float kBusLaneGap =
    5.0f; // world units: bars closer than this horizontally get different lanes
constexpr float kTreeLayoutZoom =
    0.7f; // the zoom the tree makes room for: pills stay clear of each other
          // down to here
constexpr float kTreePillGap =
    16.0f; // screen pixels, at that zoom, kept free between neighboring pills
constexpr float kStreetWideMargin =
    kTreeSpacingX; // a long link first wants a street one person-width clear of
                   // everyone
constexpr float kStreetTightMargin =
    0.15f * kTreeSpacingX; // ...and settles for this when no wide streets exist

ImU32 lineColorFor(whp::LineColor color) {
  switch (color) {
  case whp::LineColor::ParentChild:
    return IM_COL32(214, 164, 84, 255); // amber, as before
  case whp::LineColor::ParentChildLight:
    return IM_COL32(232, 208, 156, 255);
  case whp::LineColor::CoupleEnded:
    return IM_COL32(176, 96, 96, 255); // muted red
  case whp::LineColor::Couple:
    break;
  }
  return IM_COL32(150, 150, 150, 255); // gray, as before
}

// How the Aggregate view marks something that several sources agree on. The
// width changes too, so it does not rely on color alone
ImU32 sourceColor(size_t count) {
  if (count >= 3)
    return IM_COL32(240, 135, 168, 255); // rose
  if (count == 2)
    return IM_COL32(180, 156, 255, 255); // violet
  return IM_COL32(255, 255, 255, 255);
}

// Shrinks when zoomed out, so the edge don't swamp small pills
float sourceOutline(size_t count, float zoom) {
  if (count < 2)
    return 2.0f;
  const float width = count >= 3 ? 3.0f : 3.0f;
  return std::max(2.0f, width * std::min(zoom, 1.0f));
}

// ImDrawList has no dashed lines, so walk the segment and draw the "on" pieces.
// Lengths are in screen pixels.
void drawPatternLine(ImDrawList *drawList, ImVec2 a, ImVec2 b, ImU32 color,
                     float thickness, whp::LinePattern pattern) {
  if (pattern == whp::LinePattern::Solid) {
    drawList->AddLine(a, b, color, thickness);
    return;
  }

  static const float dashed[] = {8.0f, 5.0f};
  static const float dotted[] = {2.0f, 5.0f};
  static const float dashDot[] = {9.0f, 4.0f, 2.0f, 4.0f};
  static const float longDashed[] = {16.0f, 6.0f};

  const float *seq = dashed;
  int count = 2;
  switch (pattern) {
  case whp::LinePattern::Dotted:
    seq = dotted;
    break;
  case whp::LinePattern::DashDot:
    seq = dashDot;
    count = 4;
    break;
  case whp::LinePattern::LongDashed:
    seq = longDashed;
    break;
  default:
    break;
  }

  const float dx = b.x - a.x, dy = b.y - a.y;
  const float len = std::sqrt(dx * dx + dy * dy);
  if (len < 1.0f)
    return;
  const float ux = dx / len, uy = dy / len;

  float pos = 0.0f;
  for (int i = 0; pos < len; ++i) {
    const float step = seq[i % count];
    if (i % 2 == 0) { // even slots are drawn, odd slots are gaps
      const float end = std::min(pos + step, len);
      drawList->AddLine(ImVec2(a.x + ux * pos, a.y + uy * pos),
                        ImVec2(a.x + ux * end, a.y + uy * end), color,
                        thickness);
    }
    pos += step;
  }
}

constexpr float kLabelPadX = 8.0f; // screen pixels, left and right of the text
constexpr float kLabelPadY = 4.0f; // above and below
constexpr float kMaxLabelWidth =
    110.0f; // longer names are shortened with "..."
} // namespace

void Window::updateLayout(
    const std::vector<gedcomx::Person> &people,
    const std::vector<gedcomx::Relationship> &relationships) {
  static std::mt19937 rng(12345);
  std::uniform_real_distribution<float> jitter(-50.0f, 50.0f);

  ImVec2 worldCenter(0.0f, 0.0f);
  for (const auto &person : people) {
    if (nodePositions_.find(person.id) == nodePositions_.end()) {
      nodePositions_[person.id] =
          ImVec2(worldCenter.x + jitter(rng), worldCenter.y + jitter(rng));
      nodeVelocities_[person.id] = ImVec2(0, 0);
    }
  }

  const float repulsionStrength = settings_.repulsionStrength;
  const float springStrength = settings_.springStrength;
  const float restLength = settings_.restLength;
  const float damping = settings_.damping;
  const float centeringStrength = settings_.centeringStrength;

  std::unordered_map<std::string, ImVec2> forces;

  // Look each node up once. The pair loop runs about n*n/2 times, too often for
  // string lookups.
  std::vector<ImVec2> points(people.size());
  std::vector<ImVec2> push(people.size(), ImVec2(0, 0));
  for (size_t i = 0; i < people.size(); ++i)
    points[i] = nodePositions_[people[i].id];

  for (size_t i = 0; i < people.size(); ++i) {
    for (size_t j = i + 1; j < people.size(); ++j) {
      const float dx = points[i].x - points[j].x;
      const float dy = points[i].y - points[j].y;
      const float distSq = std::max(dx * dx + dy * dy, 1.0f);
      const float dist = std::sqrt(distSq);

      const float force = repulsionStrength / distSq;
      const float fx = (dx / dist) * force;
      const float fy = (dy / dist) * force;

      push[i].x += fx;
      push[i].y += fy;
      push[j].x -= fx;
      push[j].y -= fy;
    }
  }

  for (size_t i = 0; i < people.size(); ++i)
    forces[people[i].id] = push[i];

  for (const auto &rel : relationships) {
    if (!nodePositions_.count(rel.person1Id) ||
        !nodePositions_.count(rel.person2Id))
      continue;

    ImVec2 &posA = nodePositions_[rel.person1Id];
    ImVec2 &posB = nodePositions_[rel.person2Id];

    float dx = posB.x - posA.x;
    float dy = posB.y - posA.y;
    float dist = std::max(std::sqrt(dx * dx + dy * dy), 1.0f);

    const whp::SpringScale scale = whp::springScaleFor(rel);
    float force =
        springStrength * scale.strength * (dist - restLength * scale.rest);
    float fx = (dx / dist) * force;
    float fy = (dy / dist) * force;

    forces[rel.person1Id].x += fx;
    forces[rel.person1Id].y += fy;
    forces[rel.person2Id].x -= fx;
    forces[rel.person2Id].y -= fy;
  }

  for (const auto &person : people) {
    ImVec2 &pos = nodePositions_[person.id];
    forces[person.id].x += (worldCenter.x - pos.x) * centeringStrength;
    forces[person.id].y += (worldCenter.y - pos.y) * centeringStrength;
  }

  for (const auto &person : people) {
    if (person.id == draggedNodeId_)
      continue;

    ImVec2 &vel = nodeVelocities_[person.id];
    ImVec2 &pos = nodePositions_[person.id];
    ImVec2 &f = forces[person.id];

    vel.x = (vel.x + f.x) * damping;
    vel.y = (vel.y + f.y) * damping;

    const float maxSpeed = 500.0f;
    float speed = std::sqrt(vel.x * vel.x + vel.y * vel.y);
    if (speed > maxSpeed) {
      vel.x = (vel.x / speed) * maxSpeed;
      vel.y = (vel.y / speed) * maxSpeed;
    }

    pos.x += vel.x * 0.016f;
    pos.y += vel.y * 0.016f;
  }
}

std::optional<ImVec2> Window::treeTargetOf(const std::string &id) const {
  auto it = treePoints_.find(id);
  if (it == treePoints_.end())
    return std::nullopt;
  return ImVec2(static_cast<float>(it->second.x) * kTreeSpacingX,
                static_cast<float>(it->second.y) * kTreeSpacingY);
}

// Tree layout: the positions come from whp::layoutTree. They are recomputed
// only when what they depend on changed (the people shown, their couple and
// parent links, or the root), and set on every node each frame.
void Window::applyTreeLayout(
    const std::vector<gedcomx::Person> &people,
    const std::vector<gedcomx::Relationship> &relationships,
    bool animateFromCurrent) {
  whp::TreeLayoutInput input;
  input.rootId = rootPersonId_;

  // How wide a person's pill is, in person-widths, at the reference zoom. Never
  // narrower than 1.0, so the layout only gets wider for long names. Text
  // measuring is slow, so each name is measured ones.
  auto widthOf = [&](const std::string &name) {
    const auto cached = treeWidthCache_.find(name);
    if (cached != treeWidthCache_.end())
      return cached->second;

    const std::string label =
        whp::ellipsize(name, kMaxLabelWidth, [](const std::string &s) {
          return ImGui::CalcTextSize(s.c_str()).x;
        });
    const float pillPixels =
        ImGui::CalcTextSize(label.c_str()).x + 2.0f * kLabelPadX;
    const float worldWidth = (pillPixels + kTreePillGap) / kTreeLayoutZoom;
    const double width =
        std::max(1.0, static_cast<double>(worldWidth / kTreeSpacingX));

    if (treeWidthCache_.size() > 5000)
      treeWidthCache_.clear(); // names that were edited away
    treeWidthCache_.emplace(name, width);
    return width;
  };

  for (const auto &person : people) {
    input.people.push_back(person.id);
    input.personWidth[person.id] = widthOf(person.primaryFullText());
    if (const auto *birth = person.primaryBirthFact();
        birth && birth->date.sortValue)
      input.birthSort[person.id] = *birth->date.sortValue;
  }
  for (const auto &rel : relationships) {
    if (rel.type == gedcomx::kParentChildType) {
      input.parentChild.emplace_back(rel.person1Id, rel.person2Id);
      if (rel.childOrder) {
        auto [it, inserted] =
            input.childOrder.try_emplace(rel.person2Id, *rel.childOrder);
        if (!inserted)
          it->second = std::min(it->second, *rel.childOrder);
      }
    } else if (rel.type == "http://gedcomx.org/Couple")
      input.couples.emplace_back(rel.person1Id, rel.person2Id);
  }

  const bool unchanged = input.people == lastTreeInput_.people &&
                         input.couples == lastTreeInput_.couples &&
                         input.parentChild == lastTreeInput_.parentChild &&
                         input.rootId == lastTreeInput_.rootId &&
                         input.birthSort == lastTreeInput_.birthSort &&
                         input.childOrder == lastTreeInput_.childOrder &&
                         input.personWidth == lastTreeInput_.personWidth;
  if (!unchanged) {
    treePoints_ = whp::layoutTree(input);
    lastTreeInput_ = std::move(input);
  }

  // Switching from Graph: every node slides from where it is to where the tree
  // puts it. If the layout changes in the middle of a slide, the slide
  // retargets from where each node is NOW (no jump).
  layoutTween_.setDuration(settings_.layoutAnimationSeconds);
  const bool startSlide =
      animateFromCurrent && settings_.layoutAnimationSeconds > 0.0f;
  const bool retargetSlide = !unchanged && layoutTween_.active();
  if (startSlide || retargetSlide) {
    for (const auto &person : people) {
      const auto target = treeTargetOf(person.id);
      if (!target)
        continue;
      if (startSlide) {
        auto current = nodePositions_.find(person.id);
        if (current !=
            nodePositions_.end()) // a new person has nowhere to slide from
          layoutTween_.moveTo(person.id, {current->second.x, current->second.y},
                              {target->x, target->y});
      } else if (auto now = layoutTween_.value(person.id)) {
        layoutTween_.moveTo(person.id, *now, {target->x, target->y});
      }
    }
  }

  layoutTween_.update(
      std::min(ImGui::GetIO().DeltaTime,
               0.1f)); // capped, so a stall does not skip the slide
  layoutAnimating_ = layoutTween_.active();

  for (const auto &person : people) {
    const auto target = treeTargetOf(person.id);
    if (!target)
      continue;
    if (auto slide = layoutTween_.value(person.id))
      nodePositions_[person.id] = ImVec2(slide->x, slide->y);
    else
      nodePositions_[person.id] = *target;
    nodeVelocities_[person.id] = ImVec2(
        0.0f, 0.0f); // so the graph layout starts calm if you switch back
  }

  if (!layoutAnimating_)
    layoutTween_
        .clear(); // the frame a slide ends still wrote the exact targets above
}

void Window::renderCanvas(
    const std::vector<gedcomx::Person> &people,
    const std::vector<gedcomx::Relationship> &relationships,
    const std::vector<gedcomx::SourceDescription> &knownSources,
    const std::unordered_map<std::string, std::vector<std::string>>
        &aggregateSourceIds) {
  ImGuiViewport *viewport = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(
      ImVec2(viewport->WorkPos.x, viewport->WorkPos.y + kTitleBarHeight));
  ImGui::SetNextWindowSize(
      ImVec2(viewport->WorkSize.x, viewport->WorkSize.y - kTitleBarHeight));

  ImGuiWindowFlags canvasFlags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoBringToFrontOnFocus;

  ImGui::Begin("Canvas", nullptr, canvasFlags);

  if (people.empty()) {
    ImVec2 center(ImGui::GetWindowPos().x + ImGui::GetWindowSize().x * 0.5f,
                  ImGui::GetWindowPos().y + ImGui::GetWindowSize().y * 0.5f);
    const char *message =
        "No data loaded. Use File -> Open Source File... to get started.";
    ImVec2 textSize = ImGui::CalcTextSize(message);
    ImGui::GetWindowDrawList()->AddText(
        ImVec2(center.x - textSize.x * 0.5f, center.y - textSize.y * 0.5f),
        IM_COL32(150, 150, 150, 255), message);
  }

  ImVec2 mousePos = ImGui::GetIO().MousePos;
  const float clickMoveTolerance = 4.0f;

  if (ImGui::IsWindowHovered()) {
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
      ImVec2 delta = ImGui::GetIO().MouseDelta;
      camera_.pan(delta);
      focusPersonId_.clear(); // you took over the camera
    }

    float wheel = ImGui::GetIO().MouseWheel;
    if (wheel != 0.0f) {
      float zoomFactor = (wheel > 0) ? 1.1f : (1.0f / 1.1f);
      camera_.zoomAt(mousePos, zoomFactor);
      focusPersonId_.clear();
    }
  }

  ImDrawList *drawList = ImGui::GetWindowDrawList();
  ImVec2 canvasOrigin = ImGui::GetWindowPos();
  ImVec2 canvasSize = ImGui::GetWindowSize();
  camera_.setViewport(canvasOrigin, canvasSize);

  const bool treeNow = layoutMode_ == LayoutMode::Tree;
  if (treeNow != treeWasShown_) { // the frame we switched views
    const float target = treeNow ? 1.0f : 0.0f;
    const float from =
        std::min(std::max(elbowBlend_.value(), 0.0f),
                 1.0f); // a switch mid-blend continues from where it is
    elbowBlend_ = anim::Tween<float>(
        from, target, settings_.layoutAnimationSeconds); // 0s finishes at once
  }
  elbowBlend_.update(std::min(ImGui::GetIO().DeltaTime, 0.1f));
  const float elbowAmount = elbowBlend_.value();

  if (treeNow) {
    graphBlend_.cancel(); // leaving a Tree -> Graph blend: the shown positions
                          // are the start of the slide
    graphPhysics_.clear();
    graphBlendFrom_.clear();
    applyTreeLayout(people, relationships, !treeWasShown_);
  } else {
    layoutTween_.clear();
    layoutAnimating_ = false;
    if (treeWasShown_ && settings_.layoutAnimationSeconds >
                             0.0f) { // the frame we switched to Graph
      graphBlendFrom_ = nodePositions_;
      graphPhysics_.clear();
      graphBlend_ =
          anim::Tween<float>(0.0f, 1.0f, settings_.layoutAnimationSeconds);
    }
    stepGraphLayout(people, relationships);
  }
  treeWasShown_ = treeNow;

  std::unordered_set<std::string> currentIds;
  for (const auto &person : people)
    currentIds.insert(person.id);

  for (auto it = nodePositions_.begin(); it != nodePositions_.end();) {
    if (!currentIds.count(it->first)) {
      nodeVelocities_.erase(it->first);
      it = nodePositions_.erase(it);
    } else {
      ++it;
    }
  }

  if (centerOnRoot_) {
    auto it = nodePositions_.find(rootPersonId_);
    if (it != nodePositions_.end()) {
      camera_.setState(
          it->second,
          camera_.zoom()); // offset = world point at viewport center
      needsRefit_ = false; // skip the refit that loadNeighborhood asked for
    }
    centerOnRoot_ = false;
  }

  // Go To Person for someone on screen: the camera glides to their node. This
  // runs after the layout so the position is known. In Graph mode the node can
  // still be moving, so the target is refreshed every frame.
  if (!focusPersonId_.empty()) {
    const auto target = nodePositions_.find(focusPersonId_);
    if (target == nodePositions_.end()) {
      focusPersonId_.clear(); // not drawn in this view
    } else {
      const anim::Vec2 to{target->second.x, target->second.y};
      if (!focusStarted_) {
        const ImVec2 now = camera_.offset();
        focusZoom_ = whp::zoomForFocus(camera_.zoom());
        cameraMove_ =
            whp::CameraMove({now.x, now.y}, camera_.zoom(), to, focusZoom_,
                            settings_.layoutAnimationSeconds);
        focusStarted_ = true;
        needsRefit_ = false;
      } else {
        cameraMove_.setTarget(to, focusZoom_);
      }
      cameraMove_.update(std::min(ImGui::GetIO().DeltaTime, 0.1f));
      camera_.setState(ImVec2(cameraMove_.offset().x, cameraMove_.offset().y),
                       cameraMove_.zoom());
      if (cameraMove_.finished()) {
        focusPersonId_.clear();
        focusStarted_ = false;
      }
    }
  }

  if (needsRefit_ && !people.empty()) {
    ImVec2 minB(FLT_MAX, FLT_MAX), maxB(-FLT_MAX, -FLT_MAX);
    for (const auto &person : people) {
      ImVec2 pos = nodePositions_.count(person.id) ? nodePositions_[person.id]
                                                   : ImVec2(0, 0);
      minB.x = std::min(minB.x, pos.x);
      minB.y = std::min(minB.y, pos.y);
      maxB.x = std::max(maxB.x, pos.x);
      maxB.y = std::max(maxB.y, pos.y);
    }
    camera_.refitToBounds(minB, maxB);
    needsRefit_ = false;
  }

  const float nodeRadius = 20.0f;

  struct NodeBox {
    whp::NodeHalfSize half;
    std::string label; // already shortened; empty while labels are hidden
    ImVec2 textSize{0.0f, 0.0f};
  };
  const bool showLabels = camera_.zoom() > settings_.lodZoomThreshold;
  const float baseRadius = nodeRadius * camera_.zoom();
  const float textHeight = ImGui::GetTextLineHeight();

  std::unordered_map<std::string, NodeBox> nodeBoxes;
  nodeBoxes.reserve(people.size());
  for (const auto &person : people) {
    NodeBox box;
    if (showLabels) {
      box.label = whp::ellipsize(person.primaryFullText(), kMaxLabelWidth,
                                 [](const std::string &s) {
                                   return ImGui::CalcTextSize(s.c_str()).x;
                                 });
      box.textSize = ImGui::CalcTextSize(box.label.c_str());
    }
    box.half = whp::nodeHalfSize(baseRadius, showLabels, box.textSize.x,
                                 textHeight, kLabelPadX, kLabelPadY);
    nodeBoxes.emplace(person.id, std::move(box));
  }
  auto halfOf = [&](const std::string &id) {
    auto it = nodeBoxes.find(id);
    return it != nodeBoxes.end() ? it->second.half
                                 : whp::NodeHalfSize{baseRadius, baseRadius};
  };

  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && draggedNodeId_.empty() &&
      ImGui::IsWindowHovered()) {
    for (auto it = people.rbegin(); it != people.rend(); ++it) {
      ImVec2 screenPos = camera_.worldToScreen(nodePositions_[it->id]);
      if (whp::insideNode(halfOf(it->id), mousePos.x - screenPos.x,
                          mousePos.y - screenPos.y)) {
        draggedNodeId_ = it->id;
        dragStartMousePos_ = mousePos;

        const ImVec2 grabWorld = camera_.screenToWorld(mousePos);
        dragGrabOffset_ = ImVec2(nodePositions_[it->id].x - grabWorld.x,
                                 nodePositions_[it->id].y - grabWorld.y);
        break;
      }
    }
  }

  if (!draggedNodeId_.empty()) {
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      if (layoutMode_ ==
          LayoutMode::Graph) { // the tree layout owns the positions
        const ImVec2 mouseWorld = camera_.screenToWorld(mousePos);
        nodePositions_[draggedNodeId_] = ImVec2(
            mouseWorld.x + dragGrabOffset_.x, mouseWorld.y + dragGrabOffset_.y);
        nodeVelocities_[draggedNodeId_] = ImVec2(0, 0);
      }
    } else {
      float dx = mousePos.x - dragStartMousePos_.x;
      float dy = mousePos.y - dragStartMousePos_.y;
      if (dx * dx + dy * dy <= clickMoveTolerance * clickMoveTolerance) {
        selectedPersonId_ = draggedNodeId_;
      }
      draggedNodeId_.clear();
    }
  }

  if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
      ImGui::IsWindowHovered()) {
    rightClickStartPos_ = mousePos;
    rightClickArmed_ = true;
  }

  if (rightClickArmed_ && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
    rightClickArmed_ = false;
    float mdx = mousePos.x - rightClickStartPos_.x;
    float mdy = mousePos.y - rightClickStartPos_.y;
    bool wasClick =
        mdx * mdx + mdy * mdy <= clickMoveTolerance * clickMoveTolerance;

    if (wasClick && ImGui::IsWindowHovered()) {
      // Nodes win over lines
      const gedcomx::Person *hitPerson = nullptr;
      for (auto pit = people.rbegin(); pit != people.rend(); ++pit) {
        ImVec2 sp = camera_.worldToScreen(nodePositions_[pit->id]);
        if (whp::insideNode(halfOf(pit->id), mousePos.x - sp.x,
                            mousePos.y - sp.y)) {
          hitPerson = &*pit;
          break;
        }
      }

      if (hitPerson) {
        contextPerson_ = *hitPerson;
        selectedPlaceId_ =
            hitPerson->id; // like a left click: the Details panel follows
        ImGui::OpenPopup("PersonContext");
      } else {
        const float lineHitRadius = 6.0f;
        float bestSq = lineHitRadius * lineHitRadius;
        const gedcomx::Relationship *best = nullptr;
        for (const auto &rel : relationships) {
          if (rel.type != "http://gedcomx.org/Couple")
            continue; // only couples are editable
          auto it1 = nodePositions_.find(rel.person1Id);
          auto it2 = nodePositions_.find(rel.person2Id);
          if (it1 == nodePositions_.end() || it2 == nodePositions_.end())
            continue;
          float d =
              distSqToSegment(mousePos, camera_.worldToScreen(it1->second),
                              camera_.worldToScreen(it2->second));
          if (d <= bestSq) {
            bestSq = d;
            best = &rel;
          }
        }
        if (best) {
          contextRelationship_ = *best;
          ImGui::OpenPopup("RelationshipContext");
        } else {
          ImGui::OpenPopup("CanvasContext");
        }
      }
    }
  }

  // Tree mode: each child's parents, and which pairs are couples, so children
  // can hang from the couple's midpoint.
  std::map<std::string, std::vector<std::string>> parentsOf;
  std::set<std::pair<std::string, std::string>> couplePairs;
  if (elbowAmount > 0.0f) {
    for (const auto &rel : relationships) {
      if (rel.type == gedcomx::kParentChildType) {
        parentsOf[rel.person2Id].push_back(rel.person1Id);
      } else if (rel.type == "http://gedcomx.org/Couple") {
        couplePairs.insert({rel.person1Id, rel.person2Id});
        couplePairs.insert({rel.person2Id, rel.person1Id});
      }
    }
  }

  // Tree mode: every family's elbow bar gets its own lane (height) in the gap
  // between two rows, so bars of different families that cross horizontally
  // don't draw on top of each other. Done in world units, so lanes don't change
  // while you zoom or pan
  if (layoutMode_ == LayoutMode::Tree) {
    busFraction_.clear();
    longRoutes_.clear();

    using EdgeKey = std::pair<std::string, std::string>;
    enum class BarRole { Normal, Top, Bottom };
    struct BarLink {
      EdgeKey edge;
      BarRole role;
    };
    struct Bar {
      float left = 0.0f;
      float right = 0.0f;
      std::vector<BarLink> links;
    };

    // key: y of the row above the gap, y of the row below it, x that owns the
    // bar (all world units)
    std::map<std::tuple<float, float, float>, Bar> bars;
    auto addBar = [&](float gapTop, float gapBottom, float ownerX, float x1,
                      float x2, const EdgeKey &edge, BarRole role) {
      const auto key = std::make_tuple(gapTop, gapBottom, ownerX);
      const bool isNew = bars.find(key) == bars.end();
      Bar &bar = bars[key];
      if (isNew) {
        bar.left = bar.right = ownerX;
      }
      bar.left = std::min(bar.left, std::min(x1, x2));
      bar.right = std::max(bar.right, std::max(x1, x2));
      bar.links.push_back({edge, role});
    };

    auto rowOf = [](float y) {
      return static_cast<int>(std::lround(y / kTreeSpacingY));
    };

    // Who stands in each row, as the x-range the layout reserved for them
    std::map<int, std::vector<whp::Slot>> rowSlots;
    for (const auto &person : people) {
      auto pos = treeTargetOf(person.id);
      if (!pos)
        continue;
      auto widthIt = lastTreeInput_.personWidth.find(person.id);
      const double width =
          (widthIt != lastTreeInput_.personWidth.end() && widthIt->second > 0.0)
              ? widthIt->second
              : 1.0;
      const float half = static_cast<float>(width) * kTreeSpacingX * 0.5f;
      rowSlots[rowOf(pos->y)].push_back({pos->x - half, pos->x + half});
    }

    for (const auto &rel : relationships) {
      if (rel.type != gedcomx::kParentChildType)
        continue;
      const auto parentTarget = treeTargetOf(rel.person1Id);
      const auto childTarget = treeTargetOf(rel.person2Id);
      if (!parentTarget || !childTarget)
        continue;
      const ImVec2 parent = *parentTarget;
      const ImVec2 child = *childTarget;
      if (child.y <= parent.y)
        continue; // not an elbow

      // Same anchor rule as the drawing loop below: the couple's midpoint if
      // the other parent is a partner
      float anchorX = parent.x;
      for (const auto &other : parentsOf[rel.person2Id]) {
        if (other == rel.person1Id ||
            !couplePairs.count({rel.person1Id, other}))
          continue;
        auto ot = treeTargetOf(other);
        if (!ot)
          continue;
        anchorX = (parent.x + ot->x) * 0.5f;
        break;
      }

      const EdgeKey edge{rel.person1Id, rel.person2Id};
      const int parentRow = rowOf(parent.y);
      const int childRow = rowOf(child.y);
      if (childRow - parentRow <=
          1) { // the child is in the next row: one bar in one gap
        addBar(parent.y, child.y, anchorX, anchorX, child.x, edge,
               BarRole::Normal);
        continue;
      }

      // A long link crosses the rows in between. Look for a street through all
      // of them, nearest the parent's anchor: first a wide one, then a tight
      // one. With no street at all, it drops at the child.
      std::vector<std::vector<whp::Slot>> between;
      for (int row = parentRow + 1; row < childRow; ++row) {
        auto found = rowSlots.find(row);
        if (found != rowSlots.end())
          between.push_back(found->second);
      }
      auto street = whp::findStreet(between, child.x, kStreetWideMargin);
      if (!street) {
        street = whp::findStreet(between, child.x, kStreetTightMargin);
      }
      const float streetX = street.value_or(child.x);

      longRoutes_[edge] = LongRoute{streetX, 0.5f, 0.5f};
      addBar(parent.y, parent.y + kTreeSpacingY, anchorX, anchorX, streetX,
             edge, BarRole::Top);
      if (streetX != child.x) {
        addBar(child.y - kTreeSpacingY, child.y, streetX, streetX, child.x,
               edge, BarRole::Bottom);
      }
    }

    // Lanes are per row gap: only bars between the same two rows can overlap
    std::map<std::pair<float, float>, std::vector<const Bar *>> gaps;
    for (const auto &[key, bar] : bars) {
      gaps[{std::get<0>(key), std::get<1>(key)}].push_back(&bar);
    }
    for (const auto &[gapKey, members] : gaps) {
      std::vector<whp::BarSpan> spans;
      spans.reserve(members.size());
      for (const Bar *bar : members) {
        spans.push_back({bar->left, bar->right});
      }
      const whp::BusLanes lanes = whp::assignBusLanes(spans, kBusLaneGap);
      for (size_t i = 0; i < members.size(); ++i) {
        const float fraction = static_cast<float>(lanes.laneOf[i] + 1) /
                               static_cast<float>(lanes.laneCount + 1);
        for (const auto &link : members[i]->links) {
          if (link.role == BarRole::Normal) {
            busFraction_[link.edge] = fraction;
          } else if (link.role == BarRole::Top) {
            longRoutes_[link.edge].topFraction = fraction;
          } else {
            longRoutes_[link.edge].bottomFraction = fraction;
          }
        }
      }
    }
  }

  // Two layers: every colored edge is drawn under every line
  drawList->ChannelsSplit(2);
  drawList->ChannelsSetCurrent(1);

  for (const auto &rel : relationships) {
    auto it1 = nodePositions_.find(rel.person1Id);
    auto it2 = nodePositions_.find(rel.person2Id);
    if (it1 == nodePositions_.end() || it2 == nodePositions_.end())
      continue;

    size_t sourceCount = 1;
    if (viewMode_ == ViewMode::Aggregate) {
      const auto found = linkSourceCounts_.find(linkKey(rel));
      if (found != linkSourceCounts_.end())
        sourceCount = found->second;
    }
    // Draws one stretch of this link, with its edge if it has one
    auto stroke = [&](ImVec2 from, ImVec2 to, ImU32 color,
                      whp::LinePattern pattern) {
      if (sourceCount > 1) {
        drawList->ChannelsSetCurrent(0);
        drawList->AddLine(from, to, sourceColor(sourceCount),
                          2.0f + sourceOutline(sourceCount, camera_.zoom()));
        drawList->ChannelsSetCurrent(1);
      }
      drawPatternLine(drawList, from, to, color, 2.0f, pattern);
    };

    const ImVec2 a = camera_.worldToScreen(it1->second); // person1: the parent
    const ImVec2 b = camera_.worldToScreen(it2->second); // person2: the child

    const whp::RelationshipStyle style = whp::relationshipStyleFor(rel);
    const ImU32 lineColor = lineColorFor(style.color);

    if (elbowAmount > 0.0f) {
      // Start at the midpoint of the couple if this parent has a partner who is
      // also this child's parent
      ImVec2 anchor = a;
      for (const auto &other : parentsOf[rel.person2Id]) {
        if (other == rel.person1Id ||
            !couplePairs.count({rel.person1Id, other}))
          continue;
        auto ot = nodePositions_.find(other);
        if (ot == nodePositions_.end())
          continue;
        const ImVec2 o = camera_.worldToScreen(ot->second);
        anchor = ImVec2((a.x + o.x) * 0.5f, (a.y + o.y) * 0.5f);
        break;
      }

      const float childTop = b.y - halfOf(rel.person2Id).h;
      if (childTop > anchor.y + 1.0f) { // child is below: draw the elbow
        const ImVec2 end(b.x, childTop);
        const float k = elbowAmount;

        // The bend points between the anchor and the child. A line inside one
        // row gap has two; a long link has four: along the bar under the
        // parent, down the street, along the jog above the child
        ImVec2 bend[4];
        int bendCount = 2;
        const auto routeIt = longRoutes_.find({rel.person1Id, rel.person2Id});
        if (routeIt != longRoutes_.end()) {
          const LongRoute &route = routeIt->second;
          const float step =
              kTreeSpacingY * camera_.zoom(); // one row, in screen pixels
          const float halfHeight = halfOf(rel.person2Id).h;
          const float rowBelowTop =
              anchor.y + step -
              halfHeight; // top of the pills in the row under the parent
          const float rowAboveBottom =
              b.y - step; // y of the row above the child
          const float busTopY =
              anchor.y + (rowBelowTop - anchor.y) * route.topFraction;
          const float busBottomY =
              rowAboveBottom +
              (childTop - rowAboveBottom) * route.bottomFraction;
          const float streetX =
              camera_.worldToScreen(ImVec2(route.streetX, it2->second.y)).x;
          bend[0] = ImVec2(anchor.x, busTopY);
          bend[1] = ImVec2(streetX, busTopY);
          bend[2] = ImVec2(streetX, busBottomY);
          bend[3] = ImVec2(end.x, busBottomY);
          bendCount = 4;
        } else {
          const auto laneIt = busFraction_.find({rel.person1Id, rel.person2Id});
          const float fraction =
              laneIt != busFraction_.end() ? laneIt->second : 0.5f;
          const float busY = anchor.y + (childTop - anchor.y) * fraction;
          bend[0] = ImVec2(anchor.x, busY);
          bend[1] = ImVec2(end.x, busY);
        }

        // Straight line (k = 0) and elbow (k = 1) share the same points: each
        // bend starts evenly spaced along the straight line and moves to its
        // elbow position
        ImVec2 points[6];
        points[0] = anchor;
        for (int i = 0; i < bendCount; ++i) {
          const float t =
              static_cast<float>(i + 1) / static_cast<float>(bendCount + 1);
          points[i + 1] = ImVec2(
              anim::lerp(anchor.x + (end.x - anchor.x) * t, bend[i].x, k),
              anim::lerp(anchor.y + (end.y - anchor.y) * t, bend[i].y, k));
        }

        // The head sits on the END of the drawn line: its tip is on the child's
        // top edge and it points along the last segment, so it follows the line
        // through the whole Graph <-> Tree morph. The line stops at the base of
        // the head.
        ImVec2 lineEnd = end;
        ImVec2 headBase = end, headLeft = end, headRight = end;
        bool drawHead = false;
        if (rel.type == gedcomx::kParentChildType) {
          const ImVec2 prev = points[bendCount];
          const float dx = end.x - prev.x, dy = end.y - prev.y;
          const float segLen = std::sqrt(dx * dx + dy * dy);
          if (segLen >= 1.0f) {
            const float headLen =
                std::min(std::clamp(baseRadius * 0.6f, 6.0f, 14.0f), segLen);
            const ImVec2 dir(dx / segLen, dy / segLen);
            const ImVec2 perp(-dir.y, dir.x);
            const float half = headLen * 0.45f;
            headBase = ImVec2(end.x - dir.x * headLen, end.y - dir.y * headLen);
            headLeft =
                ImVec2(headBase.x + perp.x * half, headBase.y + perp.y * half);
            headRight =
                ImVec2(headBase.x - perp.x * half, headBase.y - perp.y * half);
            lineEnd = headBase;
            drawHead = true;
          }
        }
        points[bendCount + 1] = lineEnd;

        // Drop points that sit on top of each other: they spike the joins
        ImVec2 path[6] = {points[0]};
        int pathCount = 1;
        for (int i = 1; i <= bendCount + 1; ++i) {
          const ImVec2 last = path[pathCount - 1];
          if (std::fabs(points[i].x - last.x) > 0.5f ||
              std::fabs(points[i].y - last.y) > 0.5f)
            path[pathCount++] = points[i];
        }
        // One polyline each, so the corners join cleanly
        if (sourceCount > 1) {
          drawList->ChannelsSetCurrent(0);
          drawList->AddPolyline(path, pathCount, sourceColor(sourceCount),
                                2.0f +
                                    sourceOutline(sourceCount, camera_.zoom()));
          drawList->ChannelsSetCurrent(1);
        }
        if (style.pattern == whp::LinePattern::Solid) {
          drawList->AddPolyline(path, pathCount, lineColor, 2.0f);
        } else {
          for (int i = 0; i + 1 < pathCount; ++i)
            drawPatternLine(drawList, path[i], path[i + 1], lineColor, 2.0f,
                            style.pattern);
        }
        if (drawHead) {
          drawList->AddTriangleFilled(end, headLeft, headRight, lineColor);
        }

        continue;

        // otherwise fall through to the straight arrow
      }
    }

    if (rel.type != gedcomx::kParentChildType) {
      stroke(a, b, lineColor, style.pattern);
      continue;
    }

    const float dx = b.x - a.x, dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f)
      continue; // same spot: nothing to draw
    const ImVec2 dir(dx / len, dy / len);
    const float r = whp::nodeEdgeDistance(
        halfOf(rel.person2Id), dir.x,
        dir.y); // where the line meets the child's outline
    const float arrowLen = std::clamp(baseRadius * 0.6f, 6.0f, 14.0f);

    if (len <= r + arrowLen) {
      stroke(a, b, lineColor, whp::LinePattern::Solid);
      continue;
    }

    const ImVec2 perp(-dir.y, dir.x);
    const ImVec2 tip(b.x - dir.x * r,
                     b.y - dir.y * r); // touches the child's outline
    const ImVec2 base(tip.x - dir.x * arrowLen, tip.y - dir.y * arrowLen);
    const float half = arrowLen * 0.45f;

    stroke(a, base, lineColor, style.pattern);
    drawList->AddTriangleFilled(
        tip, ImVec2(base.x + perp.x * half, base.y + perp.y * half),
        ImVec2(base.x - perp.x * half, base.y - perp.y * half), lineColor);
  }
  drawList->ChannelsMerge();

  const bool aggregateLayer = viewMode_ == ViewMode::Aggregate;
  const gedcomx::Person *hovered = nullptr; // for the sources tooltip

  for (const auto &person : people) {
    const ImVec2 center = camera_.worldToScreen(nodePositions_[person.id]);
    const NodeBox &box = nodeBoxes[person.id];
    const ImVec2 lo(center.x - box.half.w, center.y - box.half.h);
    const ImVec2 hi(center.x + box.half.w, center.y + box.half.h);

    drawList->AddRectFilled(
        lo, hi, IM_COL32(70, 130, 200, 255),
        box.half.h); // rounding = half the height: round ends
    const auto sourcesIt = aggregateSourceIds.find(person.id);
    const size_t sourceCount =
        sourcesIt != aggregateSourceIds.end() ? sourcesIt->second.size() : 1;
    drawList->AddRect(lo, hi, sourceColor(sourceCount), box.half.h, 0,
                      sourceOutline(sourceCount, camera_.zoom()));
    if (aggregateLayer &&
        whp::insideNode(box.half, mousePos.x - center.x, mousePos.y - center.y))
      hovered = &person; // the last one drawn is on top

    if (!box.label.empty()) {
      drawList->AddText(ImVec2(center.x - box.textSize.x * 0.5f,
                               center.y - box.textSize.y * 0.5f),
                        IM_COL32(255, 255, 255, 255), box.label.c_str());
    }

    // One dot per people group, centered on the bottom edge
    const auto groupsIt = personGroups_.find(person.id);
    if (groupsIt != personGroups_.end()) {
      const std::vector<long long> &ids = groupsIt->second;
      const float dot = std::clamp(baseRadius * 0.25f, 3.0f, 6.0f);
      float x = center.x - (ids.size() - 1) * dot * 1.25f;
      for (const auto &group : peopleGroups_) {
        if (std::find(ids.begin(), ids.end(), group.id) == ids.end())
          continue;
        drawList->AddCircleFilled(ImVec2(x, hi.y), dot,
                                  colorFromHex(group.color));
        drawList->AddCircle(ImVec2(x, hi.y), dot, IM_COL32(255, 255, 255, 255));
        x += dot * 2.5f;
      }
    }
  }

  if (hovered && draggedNodeId_.empty() && ImGui::IsWindowHovered()) {
    const auto found = aggregateSourceIds.find(hovered->id);
    if (found != aggregateSourceIds.end()) {
      std::string text = hovered->primaryFullText();
      for (const auto &id : found->second) {
        std::string title = "(unknown source)";
        for (const auto &source : knownSources)
          if (source.id == id)
            title = source.primaryTitle();
        text += "\n " + title;
      }
      ImGui::SetTooltip("%s", text.c_str());
    }
  }

  // Stats overlay, upper right of the canvas
  {
    std::string layerName = "All Sources";
    if (viewMode_ == ViewMode::Aggregate) {
      layerName = "Aggregate";
    } else if (viewMode_ == ViewMode::SingleSource) {
      layerName = viewModeSourceId_; // fallback if the source isn't in the list
      for (const auto &source : knownSources) {
        if (source.id == viewModeSourceId_) {
          layerName = source.primaryTitle();
          break;
        }
      }
    }

    std::string peopleLine = "People: " + std::to_string(people.size());
    if (evictedCount_ > 0)
      peopleLine += " (cap reached, " + std::to_string(evictedCount_) + " cut)";
    const std::string lines[] = {
        std::string("View: ") +
            (layoutMode_ == LayoutMode::Tree ? "Tree" : "Graph"),
        std::string("Layer: ") + layerName, peopleLine,
        "Relationships: " + std::to_string(relationships.size()),
        "Sources: " + std::to_string(knownSources.size())};

    const float pad = 10.0f;  // panel edge to canvas edge
    const float inner = 8.0f; // panel edge to its text
    const float lineGap = 2.0f;
    const float legendGap = 6.0f;
    const float swatchLen = 30.0f; // legend sample line
    const float swatchGap = 8.0f;  // sample line to its label

    const auto legend = whp::legendFor(relationships);

    // Pass 1: how big is the content?
    float contentW = 0.0f;
    float contentH = 0.0f;
    for (const auto &line : lines) {
      const ImVec2 size = ImGui::CalcTextSize(line.c_str());
      contentW = std::max(contentW, size.x);
      contentH += size.y + lineGap;
    }
    if (!legend.empty()) {
      contentH += legendGap;
      for (const auto &entry : legend) {
        const ImVec2 size = ImGui::CalcTextSize(entry.label.c_str());
        contentW = std::max(contentW, swatchLen + swatchGap + size.x);
        contentH += size.y + lineGap;
      }
    }
    if (!peopleGroups_.empty()) {
      contentH += legendGap;
      for (const auto &group : peopleGroups_) {
        const ImVec2 size = ImGui::CalcTextSize(group.name.c_str());
        contentW = std::max(contentW, swatchLen + swatchGap + size.x);
        contentH += size.y + lineGap;
      }
    }

    const std::pair<size_t, const char *> sourceKey[] = {{2, "2 sources"},
                                                         {3, "3+ sources"}};
    if (aggregateLayer) {
      contentH += legendGap;
      for (const auto &[count, label] : sourceKey) {
        const ImVec2 size = ImGui::CalcTextSize(label);
        contentW = std::max(contentW, swatchLen + swatchGap + size.x);
        contentH += size.y + lineGap;
      }
    }

    contentH -= lineGap; // no gap after the last row

    // The panel
    const float panelRight = canvasOrigin.x + canvasSize.x - pad;
    const float panelTop = canvasOrigin.y + pad;
    const ImVec2 panelMin(panelRight - contentW - 2.0f * inner, panelTop);
    const ImVec2 panelMax(panelRight, panelTop + contentH + 2.0f * inner);
    drawList->AddRectFilled(panelMin, panelMax, IM_COL32(20, 22, 28, 215),
                            6.0f);
    drawList->AddRect(panelMin, panelMax, IM_COL32(90, 95, 110, 255), 6.0f);

    // Pass 2: the same drawing as before, inside the panel
    const float textRight = panelRight - inner;
    float y = panelTop + inner;
    for (const auto &line : lines) {
      const ImVec2 size = ImGui::CalcTextSize(line.c_str());
      drawList->AddText(ImVec2(textRight - size.x, y),
                        IM_COL32(180, 180, 180, 255), line.c_str());
      y += size.y + lineGap;
    }
    if (!legend.empty()) {
      y += legendGap;
      for (const auto &entry : legend) {
        const ImVec2 size = ImGui::CalcTextSize(entry.label.c_str());
        const float lineStart = textRight - swatchLen;
        const float midY = y + size.y * 0.5f;
        drawList->AddText(ImVec2(lineStart - swatchGap - size.x, y),
                          IM_COL32(180, 180, 180, 255), entry.label.c_str());
        drawPatternLine(
            drawList, ImVec2(lineStart, midY), ImVec2(textRight, midY),
            lineColorFor(entry.style.color), 2.0f, entry.style.pattern);
        y += size.y + lineGap;
      }
    }
    if (aggregateLayer) {
      y += legendGap;
      for (const auto &[count, label] : sourceKey) {
        const ImVec2 size = ImGui::CalcTextSize(label);
        const float left = textRight - swatchLen;
        drawList->AddText(ImVec2(left - swatchGap - size.x, y),
                          IM_COL32(180, 180, 180, 255), label);
        drawList->AddRect(
            ImVec2(left, y + 2.0f), ImVec2(textRight, y + size.y - 2.0f),
            sourceColor(count), size.y * 0.5f, 0, sourceOutline(count, 1.0f));
        y += size.y + lineGap;
      }
    }
    if (!peopleGroups_.empty()) {
      y += legendGap;
      for (const auto &group : peopleGroups_) {
        const ImVec2 size = ImGui::CalcTextSize(group.name.c_str());
        drawList->AddText(ImVec2(textRight - swatchLen - swatchGap - size.x, y),
                          IM_COL32(180, 180, 180, 255), group.name.c_str());
        drawList->AddCircleFilled(
            ImVec2(textRight - swatchLen * 0.5, y + size.y * 0.5f), 5.0f,
            colorFromHex(group.color));
        y += size.y + lineGap;
      }
    }
  }

  renderContextMenus(people);

  ImGui::End();

  renderDetailsPanel(people, relationships, knownSources, aggregateSourceIds);
}

void Window::renderDetailsPanel(
    const std::vector<gedcomx::Person> &people,
    const std::vector<gedcomx::Relationship> &relationships,
    const std::vector<gedcomx::SourceDescription> &knownSources,
    const std::unordered_map<std::string, std::vector<std::string>>
        &aggregateSourceIds) {
  if (selectedPersonId_.empty())
    return;

  auto it =
      std::find_if(people.begin(), people.end(), [&](const gedcomx::Person &p) {
        return p.id == selectedPersonId_;
      });
  if (it == people.end())
    return;

  const gedcomx::Person &person = *it;

  ImGui::SetNextWindowSize(ImVec2(320, 0), ImGuiCond_FirstUseEver);
  bool open = true;
  fitNextWindow("Person Details");
  if (ImGui::Begin("Person Details", &open)) {
    ImGui::Text("%s", person.primaryFullText().c_str());
    ImGui::Separator();

    auto multiSrcIt = aggregateSourceIds.find(person.id);
    if (multiSrcIt != aggregateSourceIds.end() &&
        multiSrcIt->second.size() > 1) {
      std::string joined;
      for (size_t i = 0; i < multiSrcIt->second.size(); ++i) {
        auto srcIt = std::find_if(knownSources.begin(), knownSources.end(),
                                  [&](const gedcomx::SourceDescription &s) {
                                    return s.id == multiSrcIt->second[i];
                                  });
        joined += srcIt != knownSources.end() ? srcIt->primaryTitle()
                                              : "(unknown source)";
        if (i + 1 < multiSrcIt->second.size())
          joined += ", ";
      }
      ImGui::TextDisabled("Sources: %s", joined.c_str());
    } else if (!person.sourceId.empty()) {
      auto srcIt = std::find_if(knownSources.begin(), knownSources.end(),
                                [&](const gedcomx::SourceDescription &s) {
                                  return s.id == person.sourceId;
                                });
      std::string sourceLabel = srcIt != knownSources.end()
                                    ? srcIt->primaryTitle()
                                    : "(unknown source)";
      ImGui::TextDisabled("Source: %s", sourceLabel.c_str());
    }

    if (!person.names.empty()) {
      const gedcomx::Name &main = person.names[0];
      if (!main.title.empty())
        ImGui::TextDisabled("Title: %s", main.title.c_str());
      if (!main.nickName.empty())
        ImGui::TextDisabled("Nickname: %s", main.nickName.c_str());
      if (!main.callName.empty())
        ImGui::TextDisabled("Call name: %s", main.callName.c_str());
    }
    if (person.gender)
      ImGui::TextDisabled("Gender: %s",
                          gedcomx::formatTypeUri(person.gender->type).c_str());
    for (size_t i = 1; i < person.names.size(); ++i) {
      if (!person.names[i].nameForms.empty())
        ImGui::TextDisabled("Also known as: %s",
                            person.names[i].nameForms[0].fullText.c_str());
    }

    if (!person.facts.empty()) {
      ImGui::Spacing();
      ImGui::Text("Facts:");
      for (const auto &fact : person.facts)
        bulletWrapped(factSummary(fact));
    }

    if (!person.attributes.empty()) {
      ImGui::Spacing();
      ImGui::Text("Attributes:");
      for (const auto &a : person.attributes)
        bulletWrapped(a.type + ": " + a.value);
    }

    if (!person.addresses.empty()) {
      ImGui::Spacing();
      ImGui::Text("Addresses:");
      for (const auto &a : person.addresses)
        bulletWrapped(whp::addressSummary(a));
    }

    if (viewMode_ == ViewMode::Aggregate) {
      ImGui::Spacing();
      ImGui::TextDisabled(
          "Switch to All Sources or a single source to see events.");
    } else {
      if (detailsEventsRequestedFor_ !=
          person.id) { // a new selection, or a forced reload
        detailsEventsRequestedFor_ = person.id;
        pendingDetailsEventsRequest_ = person.id;
      }
      if (detailsEventsFor_ != person.id) {
        ImGui::Spacing();
        ImGui::TextDisabled("Events: loading...");
      } else if (!detailsEvents_.empty()) {
        ImGui::Spacing();
        ImGui::Text("Events:");
        for (const auto &event : detailsEvents_) {
          bulletWrapped(eventSummary(event, person.id));
          const std::string others = eventParticipants(event, person.id);
          if (!others.empty()) {
            ImGui::Indent();
            ImGui::PushStyleColor(
                ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("With: %s", others.c_str());
            ImGui::PopStyleColor();
            ImGui::Unindent();
          }
        }
      }
    }

    bool shownHeader = false;
    for (int r = 0; r < (int)relationships.size(); ++r) {
      const auto &rel = relationships[r];
      if (rel.type != "http://gedcomx.org/Couple")
        continue;
      bool isP1 = rel.person1Id == person.id;
      if (!isP1 && rel.person2Id != person.id)
        continue;

      const std::string &partnerId = isP1 ? rel.person2Id : rel.person1Id;
      auto pit = std::find_if(
          people.begin(), people.end(),
          [&](const gedcomx::Person &p) { return p.id == partnerId; });

      if (!shownHeader) {
        ImGui::Spacing();
        ImGui::Text("Relationships:");
        shownHeader = true;
      }
      ImGui::PushID(r);
      ImGui::BulletText("%s", pit != people.end()
                                  ? pit->primaryFullText().c_str()
                                  : "(not in view)");
      ImGui::Indent();
      for (const auto &f : rel.facts)
        bulletWrapped(factSummary(f));
      ImGui::Unindent();

      const bool aggregate = (viewMode_ == ViewMode::Aggregate);
      ImGui::BeginDisabled(pit == people.end() || aggregate);
      if (ImGui::SmallButton("Edit...") && pit != people.end() && !aggregate) {
        requestEditRelationshipEditor(rel, isP1 ? person : *pit,
                                      isP1 ? *pit : person);
      }
      ImGui::EndDisabled();
      if (aggregate &&
          ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Switch to All Sources or a single source to edit");
      }
      ImGui::SameLine();
      ImGui::BeginDisabled(aggregate);
      if (ImGui::SmallButton("Delete...") && !aggregate) {
        const std::string partnerName =
            pit != people.end() ? pit->primaryFullText() : "(not in view)";
        requestDelete(DeleteRequest::Kind::Relationship,
                      rel.sourceId + ":" + rel.id,
                      person.primaryFullText() + " and " + partnerName);
      }
      ImGui::EndDisabled();
      ImGui::PopID();
    }

    auto nameOf = [&](const std::string &id) {
      auto it =
          std::find_if(people.begin(), people.end(),
                       [&](const gedcomx::Person &p) { return p.id == id; });
      return it != people.end() ? it->primaryFullText()
                                : std::string("(not in view)");
    };

    auto parentageText = [](const gedcomx::Relationship &rel) {
      std::string t = gedcomx::parentageTypeOf(rel);
      return t.empty() ? std::string() : " - " + gedcomx::formatTypeUri(t);
    };

    bool shownParents = false;
    for (const auto &rel : relationships) {
      if (rel.type != gedcomx::kParentChildType || rel.person2Id != person.id)
        continue;
      if (!shownParents) {
        ImGui::Spacing();
        ImGui::Text("Parents:");
        shownParents = true;
      }
      ImGui::BulletText("%s%s", nameOf(rel.person1Id).c_str(),
                        parentageText(rel).c_str());
    }

    bool shownChildren = false;
    std::map<std::string, long long> birthSort;
    for (const auto &p : people)
      if (const auto *birth = p.primaryBirthFact();
          birth && birth->date.sortValue)
        birthSort[p.id] = *birth->date.sortValue;

    const auto children = whp::childrenOf(person.id, relationships, birthSort);
    if (!children.empty()) {
      ImGui::Spacing();
      ImGui::Text("Children:");
    }
    for (const auto &child : children) {
      std::string text = nameOf(child.childId);
      if (!child.otherParentId.empty())
        text += " - " + nameOf(child.otherParentId);
      if (!child.parentage.empty())
        text += " - " + gedcomx::formatTypeUri(child.parentage);
      ImGui::BulletText("%s", text.c_str());
    }

    ImGui::Spacing();
    const bool aggregateKids = (viewMode_ == ViewMode::Aggregate);
    ImGui::BeginDisabled(aggregateKids);
    if (ImGui::Button("Add / Edit Children..."))
      requestAddChildren(person);
    ImGui::EndDisabled();
    if (aggregateKids &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("Switch to All Sources or a single source to edit");

    ImGui::Spacing();
    if (ImGui::Button("Edit Person...")) {
      requestEditPersonEditor(person);
    }

    if (!person.conclusion.confidence.empty()) {
      ImGui::Spacing();
      ImGui::TextDisabled(
          "Confidence: %s",
          gedcomx::formatTypeUri(person.conclusion.confidence).c_str());
    }

    if (!person.conclusion.notes.empty()) {
      ImGui::Spacing();
      ImGui::Text("Notes: ");
      for (const auto &note : person.conclusion.notes) {
        ImGui::BulletText("%s", note.text.c_str());
      }
    }

    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::Button("Explore from here")) {
      reRootRequestId_ = person.id;
    }
    ImGui::SameLine();
    if (ImGui::Button("Link to another person...")) {
      requestLinkPersonModal(person);
    }
    ImGui::SameLine();
    const bool aggregateMode = (viewMode_ == ViewMode::Aggregate);
    ImGui::BeginDisabled(aggregateMode);
    if (ImGui::Button("Delete Person...")) {
      requestDelete(DeleteRequest::Kind::Person, person.id,
                    person.primaryFullText());
    }
    ImGui::EndDisabled();
    if (aggregateMode &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
      ImGui::SetTooltip("Switch to All Sources or a single source to delete");
    }
  }
  ImGui::End();

  if (!open) {
    selectedPersonId_.clear();
    detailsEventsRequestedFor_.clear(); // reopening asks again
  }
}

std::string Window::consumeReRootRequest() {
  std::string result = reRootRequestId_;
  reRootRequestId_.clear();
  return result;
}

bool Window::editMenuItem(const char *label, bool enabled, const char *verb) {
  const bool aggregate = (viewMode_ == ViewMode::Aggregate);
  ImGui::BeginDisabled(aggregate || !enabled);
  const bool clicked = ImGui::MenuItem(label);
  ImGui::EndDisabled();
  if (aggregate && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("Switch to All Sources or a single source to %s", verb);
  return clicked && enabled && !aggregate;
}

// A linked place shows its full title ("Paris, Ile-de-France, France"); the
// type text is the fallback for an unlinked place or a link that no longer
// resolves
std::string Window::factSummary(const gedcomx::Fact &fact) const {
  std::string where = fact.place.original;
  if (!fact.place.descriptionId.empty() &&
      placeIndex_.count(fact.place.descriptionId))
    where = placeTitleById(fact.place.descriptionId);

  const std::string detail =
      whp::joinNonEmpty({fact.date.original, where, fact.value}, " - ");
  const std::string label = gedcomx::formatTypeUri(fact.type);
  return detail.empty() ? label : label + ": " + detail;
}

// "Baptism: 5 May 1900 - Paris, France - description (Witness)". The rolw shows
// only when it is not Principal.
std::string Window::eventSummary(const gedcomx::Event &event,
                                 const std::string &personRowKey) const {
  std::string where = event.place.original;
  if (!event.place.descriptionId.empty() &&
      placeIndex_.count(event.place.descriptionId))
    where = placeTitleById(event.place.descriptionId);

  const std::string detail =
      whp::joinNonEmpty({event.date.original, where, event.description}, " - ");
  std::string text = gedcomx::formatTypeUri(event.type);
  if (!detail.empty())
    text += ": " + detail;

  for (const auto &role : event.roles) {
    if (role.personId == personRowKey && !role.type.empty() &&
        role.type != "http://gedcomx.org/Principal")
      text += " (" + gedcomx::formatTypeUri(role.type) + ")";
  }

  return text;
}

// The other people in the event, by name ("" when this person is alone in it).
std::string Window::eventParticipants(const gedcomx::Event &event,
                                      const std::string &personRowKey) const {
  std::vector<std::string> names;
  for (const auto &role : event.roles) {
    if (role.personId == personRowKey)
      continue;
    auto it = eventPersonNames_.find(role.personId);
    names.push_back(it != eventPersonNames_.end() ? it->second
                                                  : "(unknown source)");
  }

  return whp::joinNonEmpty(names, ", ");
}

void Window::renderContextMenus(const std::vector<gedcomx::Person> &people) {
  if (ImGui::BeginPopup("PersonContext")) {
    if (contextPerson_) {
      const gedcomx::Person &person = *contextPerson_;

      ImGui::TextDisabled("%s", person.primaryFullText().c_str());
      ImGui::Separator();

      if (ImGui::MenuItem("Edit Person..."))
        requestEditPersonEditor(person);
      if (editMenuItem("Add / Edit Children..."))
        requestAddChildren(person);
      if (editMenuItem("Create Relationship..."))
        requestNewRelationshipEditor(&person);

      ImGui::Separator();
      if (ImGui::MenuItem("Explore from here"))
        reRootRequestId_ = person.id;
      if (ImGui::MenuItem("Link to another person..."))
        requestLinkPersonModal(person);

      ImGui::Separator();
      if (editMenuItem("Delete Person...", true, "delete"))
        requestDelete(DeleteRequest::Kind::Person, person.id,
                      person.primaryFullText());
    }
    ImGui::EndPopup();
  }

  if (ImGui::BeginPopup("RelationshipContext")) {
    if (contextRelationship_) {
      auto findPerson = [&](const std::string &id) {
        return std::find_if(
            people.begin(), people.end(),
            [&](const gedcomx::Person &p) { return p.id == id; });
      };
      auto p1 = findPerson(contextRelationship_->person1Id);
      auto p2 = findPerson(contextRelationship_->person2Id);
      bool both =
          p1 != people.end() && p2 != people.end(); // both ends must be in view

      if (editMenuItem("Edit Relationship...", both))
        requestEditRelationshipEditor(*contextRelationship_, *p1, *p2);

      ImGui::Separator();
      if (editMenuItem("Delete Relationship...", both, "delete"))
        requestDelete(DeleteRequest::Kind::Relationship,
                      contextRelationship_->sourceId + ":" +
                          contextRelationship_->id,
                      p1->primaryFullText() + " and " + p2->primaryFullText());
    }
    ImGui::EndPopup();
  }

  if (ImGui::BeginPopup("CanvasContext")) {
    ImGui::BeginDisabled(!projectOpen_);
    if (ImGui::MenuItem("New Person..."))
      requestNewPersonEditor();
    if (ImGui::MenuItem("Go to Person..."))
      requestGoToPersonModal();
    ImGui::EndDisabled();
    ImGui::EndPopup();
  }
}

// Tree -> Graph. The physics keeps running from the tree positions, as before.
// What changes is what is SHOWN: positions are blended from the tree
// arrangement toward the physics' own, over the Settings duration.
void Window::stepGraphLayout(
    const std::vector<gedcomx::Person> &people,
    const std::vector<gedcomx::Relationship> &relationships) {
  if (!draggedNodeId_.empty())
    graphBlend_.cancel(); // grabbing a node ends the blend: what is shown
                          // becomes the real position

  const bool blending = !graphBlend_.finished();
  if (blending) {
    // Last frame the shown positions replaced the real ones; put the real ones
    // back before stepping
    for (const auto &[id, pos] : graphPhysics_) {
      auto it = nodePositions_.find(id);
      if (it != nodePositions_.end())
        it->second = pos;
    }
  }

  for (int step = 0; step < settings_.graphStepsPerFrame; ++step)
    updateLayout(people, relationships);

  if (!blending) {
    graphPhysics_.clear();
    graphBlendFrom_.clear();
    return;
  }

  graphBlend_.update(std::min(ImGui::GetIO().DeltaTime, 0.1f));
  graphPhysics_ = nodePositions_; // the real positions, kept for next frame
  const float t = graphBlend_.value();
  for (const auto &person : people) {
    auto from = graphBlendFrom_.find(person.id);
    auto now = nodePositions_.find(person.id);
    if (from == graphBlendFrom_.end() || now == nodePositions_.end())
      continue; // a new person just appears
    now->second = ImVec2(anim::lerp(from->second.x, now->second.x, t),
                         anim::lerp(from->second.y, now->second.y, t));
  }
}
