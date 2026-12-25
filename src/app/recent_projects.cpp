#include <algorithm>
#include <filesystem>

#include <nlohmann/json.hpp>

#include "recent_projects.h"

namespace whp {
  namespace {
    // One spelling per file, so "a/./b" and "a/b" (or / and \ on Windows) count as the same project.
    std::string normalized(const std::string& path) {
      std::filesystem::path p(std::u8string(path.begin(), path.end()));
      const std::u8string out = p.lexically_normal().make_preferred().u8string();
      return std::string(out.begin(), out.end());
    }
  }

  void addRecentProject(std::vector<std::string>& recent, const std::string& path) {
    const std::string clean = normalized(path);
    std::erase(recent, clean);
    recent.insert(recent.begin(), clean);
    if (recent.size() > kMaxRecentProjects)
      recent.resize(kMaxRecentProjects);
  }

  std::string serializeRecentProjects(const std::vector<std::string>& recent) {
    return nlohmann::json(recent).dump(2);
  }

  std::vector<std::string> deserializeRecentProjects(const std::string& jsonText) {
    try {
      return nlohmann::json::parse(jsonText).get<std::vector<std::string>>();
    }
    catch (const nlohmann::json::exception&) {
      return {};
    }
  }
}
