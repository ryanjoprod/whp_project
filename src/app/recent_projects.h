#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace whp {
  // The File -> Open Recent list: newest first, UTF-8 .whproj paths (issue #22)
  inline constexpr std::size_t kMaxRecentProjects = 3;

  // Puts 'path' at the front. A path already in the list moves up instead of appearing twice.
  void addRecentProject(std::vector<std::string>& recent, const std::string& path);

  std::string serializeRecentProjects(const std::vector<std::string>& recent);
  std::vector<std::string> deserializeRecentProjects(const std::string& jsonText);  // bad text gives an empty list
}
