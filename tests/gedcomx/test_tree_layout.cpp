#include <doctest/doctest.h>

#include <cmath>
#include <algorithm>

#include "gedcomx/tree_layout.h"

using gedcomx::TreeLayoutInput;
using gedcomx::assignGenerations;
using gedcomx::layoutTree;

TEST_CASE("assignGenerations puts a lone person on row 0") {
	TreeLayoutInput in;
	in.people = { "A" };
	in.rootId = "A";

	auto rows = assignGenerations(in);
	CHECK(rows.at("A") == 0);
}

TEST_CASE("assignGenerations puts parents above and children below the root") {
	TreeLayoutInput in;
	in.people = { "F", "M", "C" };
	in.couples = { { "F", "M" } };
	in.parentChild = { { "F", "C" },{ "M", "C" } };

	in.rootId = "C";
	auto fromChild = assignGenerations(in);
	CHECK(fromChild.at("F") == -1);
	CHECK(fromChild.at("M") == -1);
	CHECK(fromChild.at("C") == 0);

	in.rootId = "F";
	auto fromParent = assignGenerations(in);
	CHECK(fromParent.at("F") == 0);
	CHECK(fromParent.at("M") == 0);
	CHECK(fromParent.at("C") == 1);
}

TEST_CASE("assignGenerations puts siblings on the same row") {
	TreeLayoutInput in;
	in.people = { "P1", "P2", "K1", "K2" };
	in.couples = { { "P1", "P2" } };
	in.parentChild = { { "P1", "K1" },{ "P2", "K1" },{ "P1", "K2" },{ "P2", "K2" } };
	in.rootId = "K1";

	auto rows = assignGenerations(in);
	CHECK(rows.at("P1") == -1);
	CHECK(rows.at("K1") == 0);
	CHECK(rows.at("K2") == 0);
}

TEST_CASE("assignGenerations lines up both side of a marriage") {
	// The root's father has two more generations of known ancestors, the mother's parents are known too.
	// The mother's parents must sit on the SAME row as the father's parents, directly above their children.
	TreeLayoutInput in;
	in.people = { "GG1", "GG2", "FP1", "FP2", "MP1", "MP2", "F", "M", "C" };
	in.couples = { { "GG1", "GG2" },{ "FP1", "FP2" },{ "MP1", "MP2" },{ "F", "M" } };
	in.parentChild = { { "GG1", "FP1" },{ "FP1", "F" },{ "MP1", "M" },{ "F", "C" },{ "M", "C" } };
	in.rootId = "C";

	auto rows = assignGenerations(in);
	CHECK(rows.at("GG1") == -3);
	CHECK(rows.at("FP1") == -2);
	CHECK(rows.at("MP1") == -2);
	CHECK(rows.at("MP2") == -2);
	CHECK(rows.at("F") == -1);
	CHECK(rows.at("M") == -1);
	CHECK(rows.at("C") == 0);
}

TEST_CASE("assignGenerations keeps several partners of one person on one row") {
	TreeLayoutInput in;
	in.people = { "A", "B", "C", "D" };
	in.couples = { { "A", "B" },{ "A", "C" } };
	in.parentChild = { { "A", "D" },{ "B", "D" } };
	in.rootId = "A";

	auto rows = assignGenerations(in);
	CHECK(rows.at("A") == 0);
	CHECK(rows.at("B") == 0);
	CHECK(rows.at("C") == 0);
	CHECK(rows.at("D") == 1);
}

TEST_CASE("assignGenerations ignores ids it was not given") {
	TreeLayoutInput in;
	in.people = { "A" };
	in.couples = { { "A", "NOBODY" } };
	in.parentChild = { { "NOBODY", "A" } };
	in.rootId = "A";

	auto rows = assignGenerations(in);
	CHECK(rows.size() == 1);
	CHECK(rows.at("A") == 0);
}

TEST_CASE("assignGenerations survives a parent-child cycle in the data") {
	TreeLayoutInput in;
	in.people = { "A", "B" };
	in.parentChild = { { "A", "B" },{ "B", "A" } };
	in.rootId = "A";

	auto rows = assignGenerations(in);  // the point: it returns at all
	CHECK(rows.size() == 2);
}

TEST_CASE("assignGenerations normalizes a disconnected group on its own") {
	TreeLayoutInput in;
	in.people = { "X", "Y", "Z" };
	in.parentChild = { { "Y", "Z" } };
	in.rootId = "X";

	auto rows = assignGenerations(in);
	CHECK(rows.at("X") == 0);
	CHECK(rows.at("Y") == 0);
	CHECK(rows.at("Z") == 1);
}

TEST_CASE("layoutTree puts a lone person at the origin") {
	TreeLayoutInput in;
	in.people = { "A" };
	in.rootId = "A";

	auto at = layoutTree(in);
	CHECK(at.at("A").x == doctest::Approx(0.0));
	CHECK(at.at("A").y == doctest::Approx(0.0));
}

TEST_CASE("layoutTree places partners side by side, one person-width apart") {
	TreeLayoutInput in;
	in.people = { "A", "B" };
	in.couples = { { "A", "B" } };
	in.rootId = "A";

	auto at = layoutTree(in);
	CHECK(at.at("A").y == doctest::Approx(at.at("B").y));
	CHECK(at.at("B").x - at.at("A").x == doctest::Approx(1.0));
}

TEST_CASE("layoutTree keeps a chain of partners in one line") {
	TreeLayoutInput in;
	in.people = { "A", "B", "C" };
	in.couples = { { "A", "B" },{ "A", "C" } };
	in.rootId = "A";

	auto at = layoutTree(in);  // A is in the middle: B, A, C
	CHECK(at.at("A").x - at.at("B").x == doctest::Approx(1.0));
	CHECK(at.at("C").x - at.at("A").x == doctest::Approx(1.0));
}

TEST_CASE("layoutTree centers a child under a couple") {
	TreeLayoutInput in;
	in.people = { "F", "M", "C" };
	in.couples = { { "F", "M" } };
	in.parentChild = { { "F", "C" },{ "M", "C" } };
	in.rootId = "C";

	auto at = layoutTree(in);
	CHECK(at.at("C").x == doctest::Approx(0.0));
	CHECK(at.at("F").y == doctest::Approx(-1.0));
	CHECK(at.at("C").y == doctest::Approx(0.0));
	CHECK((at.at("F").x + at.at("M").x) / 2.0 == doctest::Approx(at.at("C").x));
}

TEST_CASE("layoutTree centers parents over their children and keeps siblings apart") {
	TreeLayoutInput in;
	in.people = { "P1", "P2", "K1", "K2" };
	in.couples = { { "P1", "P2" } };
	in.parentChild = { { "P1", "K1" },{ "P2", "K1" },{ "P1", "K2" },{ "P2", "K2" } };
	in.rootId = "K1";

	auto at = layoutTree(in);
	CHECK(at.at("K1").x == doctest::Approx(0.0));
	CHECK(at.at("K2").x - at.at("K1").x == doctest::Approx(1.5));  // a person-width plus the gap
	CHECK((at.at("P1").x + at.at("P2").x) / 2.0 == doctest::Approx((at.at("K1").x + at.at("K2").x) / 2.0));
}

TEST_CASE("layoutTree never overlaps two people on the same row") {
	TreeLayoutInput in;
	in.people = { "GG1", "GG2", "FP1", "FP2", "MP1", "MP2", "F", "M", "C" };
	in.couples = { { "GG1", "GG2" },{ "FP1", "FP2" },{ "MP1", "MP2" },{ "F", "M" } };
	in.parentChild = { { "GG1", "FP1" },{ "FP1", "F" },{ "MP1", "M" },{ "F", "C" },{ "M", "C" } };
	in.rootId = "C";

	auto at = layoutTree(in);
	CHECK(at.at("C").x == doctest::Approx(0.0));

	for (const auto& a : at) {
		for (const auto& b : at) {
			if (a.first >= b.first) continue;  // each pair once
			if (a.second.y != b.second.y) continue;
			CHECK(std::abs(a.second.x - b.second.x) >= 0.999);
		}
	}
}

TEST_CASE("layoutTree gives the same answer every time") {
	TreeLayoutInput in;
	in.people = { "P1", "P2", "K1", "K2", "K3" };
	in.couples = { { "P1", "P2" } };
	in.parentChild = { { "P1", "K1" },{ "P2", "K1" },{ "P1", "K2" },{ "P2", "K2" },{ "P1", "K3" },{ "P2", "K3" } };
	in.rootId = "K2";

	auto first = layoutTree(in);
	auto second = layoutTree(in);
	for (const auto& entry : first) {
		CHECK(entry.second.x == doctest::Approx(second.at(entry.first).x));
		CHECK(entry.second.y == doctest::Approx(second.at(entry.first).y));
	}
}

TEST_CASE("siblings stand in birth order whoever the root is") {
	gedcomx::TreeLayoutInput in;
	in.people = { "dad", "mom", "cain", "abel", "seth" };
	in.couples = { { "dad", "mom" } };
	for (const char* kid : { "cain", "abel", "seth" }) {
		in.parentChild.emplace_back("dad", kid);
		in.parentChild.emplace_back("mom", kid);
	}
	in.birthSort = { { "cain", 1000 },{ "abel", 2000 },{ "seth", 3000 } };

	for (const char* root : { "cain", "abel", "seth", "dad" }) {
		in.rootId = root;
		auto pts = gedcomx::layoutTree(in);
		CHECK(pts["cain"].x < pts["abel"].x);
		CHECK(pts["abel"].x < pts["seth"].x);
	}
}

TEST_CASE("a sibling with no birth date goes last") {
	gedcomx::TreeLayoutInput in;
	in.people = { "dad", "a", "b", "c" };
	for (const char* kid : { "a", "b", "c" })
		in.parentChild.emplace_back("dad", kid);
	in.birthSort = { { "b", 1000 },{ "c", 2000 } };   // "a" unknown
	in.rootId = "a";
	auto pts = gedcomx::layoutTree(in);
	CHECK(pts["b"].x < pts["c"].x);
	CHECK(pts["c"].x < pts["a"].x);
}

TEST_CASE("an explicit child order beats birth date") {
	gedcomx::TreeLayoutInput in;
	in.people = { "dad", "a", "b", "c" };
	for (const char* kid : { "a", "b", "c" })
		in.parentChild.emplace_back("dad", kid);
	in.birthSort = { { "a", 1000 },{ "b", 2000 },{ "c", 3000 } };
	in.childOrder = { { "c", 1 },{ "a", 2 },{ "b", 3 } };

	for (const char* root : { "a", "b", "c", "dad" }) {
		in.rootId = root;
		auto pts = gedcomx::layoutTree(in);
		CHECK(pts["c"].x < pts["a"].x);
		CHECK(pts["a"].x < pts["b"].x);
	}
}

TEST_CASE("children with a saved order come first, the rest follow birth date") {
	gedcomx::TreeLayoutInput in;
	in.people = { "dad", "a", "b", "c", "d" };
	for (const char* kid : { "a", "b", "c", "d" })
		in.parentChild.emplace_back("dad", kid);
	in.birthSort = { { "a", 4000 },{ "b", 1000 },{ "c", 2000 },{ "d", 3000 } };
	in.childOrder = { { "a", 1 } };  // only a has an order
	in.rootId = "dad";

	auto pts = gedcomx::layoutTree(in);
	CHECK(pts["a"].x < pts["b"].x);
	CHECK(pts["b"].x < pts["c"].x);
	CHECK(pts["c"].x < pts["d"].x);
}

TEST_CASE("children of different partners of one person form separate blocks") {
	TreeLayoutInput in;
	in.people = { "F", "M1", "M2", "A1", "B1", "A2" };
	in.couples = { { "F", "M1" },{ "F", "M2" } };
	in.parentChild = { { "F", "A1" },{ "M1", "A1" },{ "F", "B1" },{ "M2", "B1" },{ "F", "A2" },{ "M1", "A2" } };
	in.rootId = "F";
	in.birthSort = { { "A1", 1 },{ "B1", 2 },{ "A2", 3 } };

	auto points = layoutTree(in);
	const double lo = std::min(points.at("A1").x, points.at("A2").x);
	const double hi = std::max(points.at("A1").x, points.at("A2").x);
	const bool between = points.at("B1").x > lo && points.at("B1").x < hi;
	CHECK_FALSE(between);
}

TEST_CASE("siblings stay together when one child's partner comes from another family") {
	TreeLayoutInput in;
	in.people = { "P", "Q", "K1", "K2", "K3", "S", "SP1", "SP2", "T" };
	in.couples = { { "P", "Q" },{ "K2", "S" },{ "SP1", "SP2" } };
	in.parentChild = { { "P", "K1" },{ "Q", "K1" },{ "P", "K2" },{ "Q", "K2" },{ "P", "K3" },{ "Q", "K3" },{ "SP1", "S" },{ "SP2", "S" },{ "SP1", "T" },{ "SP2", "T" } };
	in.rootId = "P";
	in.birthSort = { { "K1", 1 },{ "K2", 2 },{ "K3", 3 },{ "T", 1 } };

	auto points = layoutTree(in);
	CHECK(points.at("K1").x < points.at("K2").x);  // birth order within the family
	CHECK(points.at("K2").x < points.at("K3").x);
	const bool strangerBetween = points.at("T").x > points.at("K1").x && points.at("T").x < points.at("K3").x;
	CHECK_FALSE(strangerBetween);
}

TEST_CASE("a wide person pushes their partner further away") {
	TreeLayoutInput in;
	in.people = { "A", "B" };
	in.couples = { { "A", "B" } };
	in.rootId = "A";
	in.personWidth["A"] = 3.0;

	auto points = layoutTree(in);
	CHECK(points.at("B").x - points.at("A").x == doctest::Approx(2.0));  // (3 + 1) / 2
}

TEST_CASE("a wide sibling pushes the next sibling away") {
	TreeLayoutInput in;
	in.people = { "P", "C1", "C2" };
	in.parentChild = { { "P", "C1" },{ "P", "C2" } };
	in.rootId = "P";
	in.personWidth["C1"] = 3.0;

	auto points = layoutTree(in);
	CHECK(points.at("C2").x - points.at("C1").x == doctest::Approx(2.5));  // (3 + 1) / 2 + the unit gap of 0.5
}

TEST_CASE("a missing or non-positive width means the usual width") {
	TreeLayoutInput plain;
	plain.people = { "A", "B" };
	plain.couples = { { "A", "B" } };
	plain.rootId = "A";

	TreeLayoutInput odd = plain;
	odd.personWidth["A"] = 0.0;
	odd.personWidth["B"] = -2.0;

	auto a = layoutTree(plain);
	auto b = layoutTree(odd);
	CHECK(b.at("A").x == doctest::Approx(a.at("A").x));
	CHECK(b.at("B").x == doctest::Approx(a.at("B").x));
}