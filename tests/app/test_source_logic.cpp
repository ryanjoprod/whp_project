#include <doctest/doctest.h>

#include "source_logic.h"

namespace {
  gedcomx::SourceDescription makeSource(const std::string& id, const std::string& title, const std::string& abbreviation) {
    gedcomx::SourceDescription s;
    s.id = id;
    s.titles.push_back({ "", title });
    s.abbreviation = abbreviation;
    return s;
  }

  gedcomx::Citation makeCitation(const std::string& id, const std::string& sourceId, const std::string& page) {
    gedcomx::Citation c;
    c.id = id;
    c.sourceId = sourceId;
    c.page = page;
    return c;
  }

  std::vector<whp::SourceRow> twoSources() {
    return whp::sourceRows(
      { makeSource("S1", "Tanakh", "JPS"), makeSource("S2", "Genealogical Tables", "GTSW") },
      { makeCitation("C2", "S1", "Ruth 4"), makeCitation("C1", "S1", "Genesis 5"), makeCitation(gedcomx::bareCitationId("S1"), "S1", "") });
  }
}

TEST_CASE("sourceRows puts each source's citations under it, without the whole-source one") {
  const auto rows = twoSources();
  REQUIRE_EQ(rows.size(), 2);
  REQUIRE_EQ(rows[0].citations.size(), 2);
  CHECK_EQ(rows[0].citations[0].label, "Genesis 5");
  CHECK(rows[1].citations.empty());
  CHECK_EQ(rows[1].title, "Genealogical Tables");
}

TEST_CASE("visibleSourceRows keeps every citation when the source itself matches") {
  const auto rows = twoSources();
  const auto found = whp::visibleSourceRows(rows, "jps", whp::SourceColumn::Title, true);
  REQUIRE_EQ(found.size(), 1);
  CHECK_EQ(found[0].citations.size(), 2);
  CHECK_FALSE(found[0].matchedByCitation);
}

TEST_CASE("visibleSourceRows lists a source for a matching citation only") {
  const auto rows = twoSources();
  const auto found = whp::visibleSourceRows(rows, "RUTH", whp::SourceColumn::Title, true);
  REQUIRE_EQ(found.size(), 1);
  CHECK(found[0].matchedByCitation);
  REQUIRE_EQ(found[0].citations.size(), 1);
  CHECK_EQ(found[0].citations[0]->id, "C2");
}

TEST_CASE("visibleSourceRows sorts by the chosen column") {
  const auto rows = twoSources();
  const auto up = whp::visibleSourceRows(rows, "", whp::SourceColumn::Abbreviation, true);
  const auto down = whp::visibleSourceRows(rows, "", whp::SourceColumn::Abbreviation, false);
  CHECK_EQ(up.front().source->id, "S2");
  CHECK_EQ(down.front().source->id, "S1");
}
