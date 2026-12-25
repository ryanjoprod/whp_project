#include <doctest/doctest.h>

#include "recent_projects.h"

TEST_CASE("recent projects: newest first, no duplicates, at most three") {
  std::vector<std::string> recent;
  for (const char* path : { "a.whproj", "b.whproj", "c.whproj", "a.whproj" })
    whp::addRecentProject(recent, path);
  CHECK(recent == std::vector<std::string>{ "a.whproj", "c.whproj", "b.whproj" });

  whp::addRecentProject(recent, "d.whproj");
  CHECK(recent == std::vector<std::string>{ "d.whproj", "a.whproj", "c.whproj" });
}

TEST_CASE("recent projects: two spellings of one path are one entry") {
  std::vector<std::string> recent;
  whp::addRecentProject(recent, "p/a.whproj");
  whp::addRecentProject(recent, "p/./a.whproj");
  CHECK(recent.size() == 1);
}

TEST_CASE("recent projects: saved text round trips, bad text is empty") {
  const std::vector<std::string> recent{ "a.whproj",  "b.whproj" };
  CHECK(whp::deserializeRecentProjects(whp::serializeRecentProjects(recent)) == recent);
  CHECK(whp::deserializeRecentProjects("not json").empty());
  CHECK(whp::deserializeRecentProjects("{\"a\":1}").empty());
}
