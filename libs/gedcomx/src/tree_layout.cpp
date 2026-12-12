#include <algorithm>
#include <queue>
#include <set>
#include <unordered_map>
#include <cmath>
#include <limits>

#include "gedcomx/tree_layout.h"

namespace gedcomx {
	namespace {
		// Union-find over small integers
		class DisjointSets {
		public:
			explicit DisjointSets(size_t count) : parent_(count) {
				for (size_t i = 0; i < count; ++i)
					parent_[i] = i;
			}

			size_t find(size_t x) {
				while (parent_[x] != x) {
					parent_[x] = parent_[parent_[x]];
					x = parent_[x];
				}
				return x;
			}

			void unite(size_t a, size_t b) {
				parent_[find(a)] = find(b);
			}

		private:
			std::vector<size_t> parent_;
		};

		// The people grouped the way both steps need them. People are numbered by their place in the input.
		struct Structure {
			std::unordered_map<std::string, size_t> indexOf;
			DisjointSets units;  // partners share a unit, and so a row
			DisjointSets families;  // everyone who is connected to anyone
			std::vector<std::set<size_t>> childUnits;  // indexed by a unit's representative person
			std::vector<std::set<size_t>> parentUnits;
			std::vector<std::set<size_t>> partners;  // indexed by person: the direct couple links

			explicit Structure(size_t count)
				: units(count), families(count), childUnits(count), parentUnits(count), partners(count) {}
		};

		Structure buildStructure(const TreeLayoutInput& input) {
			const size_t count = input.people.size();
			Structure s(count);
			for (size_t i = 0; i < count; ++i)
				s.indexOf.emplace(input.people[i], i);

			for (const auto& couple : input.couples) {
				auto a = s.indexOf.find(couple.first);
				auto b = s.indexOf.find(couple.second);
				if (a == s.indexOf.end() || b == s.indexOf.end() || a->second == b->second) continue;
				s.units.unite(a->second, b->second);
				s.families.unite(a->second, b->second);
				s.partners[a->second].insert(b->second);
				s.partners[b->second].insert(a->second);
			}

			// Parent-child links, as links between units. All couples are joined first, so unit ids are final.
			for (const auto& link : input.parentChild) {
				auto parent = s.indexOf.find(link.first);
				auto child = s.indexOf.find(link.second);
				if (parent == s.indexOf.end() || child == s.indexOf.end()) continue;
				s.families.unite(parent->second, child->second);

				const size_t parentUnit = s.units.find(parent->second);
				const size_t childUnit = s.units.find(child->second);
				if (parentUnit == childUnit) continue;  // bad data: someone is their own partner's child
				s.childUnits[parentUnit].insert(childUnit);
				s.parentUnits[childUnit].insert(parentUnit);
			}

			return s;
		}

		// The row of every person (by index): the root's row is 0
		std::vector<int> rowOfPerson(const TreeLayoutInput& input, Structure& s) {
			const size_t count = input.people.size();

			// Longest chain from the top: a unit is one row below its lowest parent unit.
			std::vector<int> generation(count, 0);
			std::vector<size_t> waiting(count, 0);  // parent units not yet placed
			std::queue<size_t> ready;
			for (size_t i = 0; i < count; ++i) {
				if (s.units.find(i) != i) continue;
				waiting[i] = s.parentUnits[i].size();
				if (waiting[i] == 0) ready.push(i);
			}

			std::vector<size_t> order;  // top to bottom; units stuck in a cycle never gets here and stay on row 0
			while (!ready.empty()) {
				const size_t unit = ready.front();
				ready.pop();
				order.push_back(unit);
				for (size_t child : s.childUnits[unit]) {
					generation[child] = std::max(generation[child], generation[unit] + 1);
					if (--waiting[child] == 0) ready.push(child);
				}
			}

			// A unit with no know parents sites directly above its lowest-placed child, not at the very top
			for (auto it = order.rbegin(); it != order.rend(); ++it) {
				const size_t unit = *it;
				if (!s.parentUnits[unit].empty() || s.childUnits[unit].empty()) continue;
				int lowest = generation[*s.childUnits[unit].begin()];
				for (size_t child : s.childUnits[unit])
					lowest = std::min(lowest, generation[child]);
				generation[unit] = lowest - 1;
			}

			// Each connected group is shifted on its own: the root's group so the root is row 0, any other
			// group so its top row is 0.
			std::unordered_map<size_t, int> shift;
			for (size_t i = 0; i < count; ++i) {
				const size_t family = s.families.find(i);
				const int row = generation[s.units.find(i)];
				auto found = shift.find(family);
				if (found == shift.end())
					shift.emplace(family, row);
				else found->second = std::min(found->second, row);
			}
			auto root = s.indexOf.find(input.rootId);
			if (root != s.indexOf.end())
				shift[s.families.find(root->second)] = generation[s.units.find(root->second)];

			std::vector<int> rows(count);
			for (size_t i = 0; i < count; ++i)
				rows[i] = generation[s.units.find(i)] - shift[s.families.find(i)];

			return rows;
		}

		// A unit's people in a line: partners next to each other, chains in order (B-A-C), nobody twice
		std::vector<size_t> orderMembers(const std::vector<size_t>& members, const std::vector<std::set<size_t>>& partners) {
			std::vector<size_t> ordered;
			std::set<size_t> placed;

			auto walk = [&](size_t start) {
				size_t current = start;
				for (;;) {
					ordered.push_back(current);
					placed.insert(current);
					bool moved = false;
					for (size_t next : partners[current]) {
						if (placed.count(next)) continue;
						current = next;
						moved = true;
						break;
					}
					if (!moved) return;
				}
			};

			for (size_t m : members)  // start from an end of the chain
				if (!placed.count(m) && partners[m].size() <= 1) walk(m);
			for (size_t m : members)  // anything left (a loop of partners)
				if (!placed.count(m)) walk(m);

			return ordered;
		}

		// the non-decreasing sequence closest (least squares) to `values`: pool adjacent violators.
		std::vector<double> nonDecreasingFit(const std::vector<double>& values) {
			struct Block {
				double sum;
				size_t count;
			};

			std::vector<Block> blocks;
			for (double value : values) {
				blocks.push_back({ value, 1 });
				while (blocks.size() > 1) {
					Block& last = blocks[blocks.size() - 1];
					Block& before = blocks[blocks.size() - 2];
					if (before.sum / before.count <= last.sum / last.count) break;
					before.sum += last.sum;
					before.count += last.count;
					blocks.pop_back();
				}
			}

			std::vector<double> fitted;
			for (const auto& block : blocks)
				fitted.insert(fitted.end(), block.count, block.sum / block.count);

			return fitted;
		}

		constexpr double kUnitGap = 0.5;  // empty space between neighboring units, in person-widths
	}

	std::map<std::string, int> assignGenerations(const TreeLayoutInput& input) {
		Structure s = buildStructure(input);
		const std::vector<int> rows = rowOfPerson(input, s);

		std::map<std::string, int> result;
		for (size_t i = 0; i < input.people.size(); ++i)
			result[input.people[i]] = rows[i];

		return result;
	}

	std::map<std::string, TreePoint> layoutTree(const TreeLayoutInput& input) {
		const size_t count = input.people.size();
		std::map<std::string, TreePoint> result;
		if (count == 0)
			return result;

		Structure s = buildStructure(input);
		const std::vector<int> personRow = rowOfPerson(input, s);

		// The units: one per group of partners, in input order.
		std::vector<size_t> unitIds;
		std::vector<std::vector<size_t>> members(count);  // indexed by the unit's representative
		for (size_t i = 0; i < count; ++i) {
			const size_t unit = s.units.find(i);
			if (unit == i)
				unitIds.push_back(i);
			members[unit].push_back(i);
		}
		for (size_t unit : unitIds)
			members[unit] = orderMembers(members[unit], s.partners);

		const int topRow = *std::min_element(personRow.begin(), personRow.end());
		const int bottomRow = *std::max_element(personRow.begin(), personRow.end());
		std::vector<std::vector<size_t>> rows(static_cast<size_t>(bottomRow - topRow + 1));

		// First order: the order the units are found walking out from the root (parents, then children).
		std::vector<bool> seen(count, false);
		std::vector<size_t> discovered;
		auto discoverFrom = [&](size_t start) {
			std::queue<size_t> queue;
			queue.push(start);
			seen[start] = true;
			while (!queue.empty()) {
				const size_t unit = queue.front();
				queue.pop();
				discovered.push_back(unit);
				for (size_t next : s.parentUnits[unit])
					if (!seen[next]) {
						seen[next] = true;
						queue.push(next);
					}
				for (size_t next : s.childUnits[unit])
					if (!seen[next]) {
						seen[next] = true;
						queue.push(next);
					}
			}
		};
		auto rootIt = s.indexOf.find(input.rootId);
		if (rootIt != s.indexOf.end())
			discoverFrom(s.units.find(rootIt->second));
		for (size_t unit : unitIds)
			if (!seen[unit])
				discoverFrom(unit);

		for (size_t unit : discovered)
			rows[static_cast<size_t>(personRow[unit] - topRow)].push_back(unit);

		// The skeleton: every unit hangs under ONE parent unit, the one found first walking out from the root.
		// Ordering and placement only follow these links, so a family stays together even when a child's partner
		// comes from a different family. The other parent links are still drawn, they just don't pull the layout.
		std::vector<size_t> discoveryIndex(count, 0);
		for (size_t k = 0; k < discovered.size(); ++k)
			discoveryIndex[discovered[k]] = k;
		constexpr size_t kNone = std::numeric_limits<size_t>::max();
		std::vector<size_t> primaryParent(count, kNone);
		std::vector<std::vector<size_t>> primaryChildren(count);
		for (size_t unit : unitIds) {
			for (size_t parent : s.parentUnits[unit])
				if (primaryParent[unit] == kNone || discoveryIndex[parent] < discoveryIndex[primaryParent[unit]])
					primaryParent[unit] = parent;
			if (primaryParent[unit] != kNone)
				primaryChildren[primaryParent[unit]].push_back(unit);
		}

		// Birth-order keys per unit: the saved list order first, then birth date (unknown last), then id. A partner 
		// who married in must not decide where the family's child stands, so use the members who are somebody's child count.
		constexpr long long kUnknownBirth = std::numeric_limits<long long>::max();
		constexpr int kNoOrder = std::numeric_limits<int>::max();
		std::vector<bool> isChild(count, false);
		for (const auto& edge : input.parentChild) {
			auto parent = s.indexOf.find(edge.first);
			auto child = s.indexOf.find(edge.second);
			if (parent != s.indexOf.end() && child != s.indexOf.end())
				isChild[child->second] = true;
		}
		std::vector<long long> unitBirth(count, kUnknownBirth);
		std::vector<int> unitOrder(count, kNoOrder);
		for (size_t unit : unitIds) {
			bool anyChild = false;
			for (size_t p : members[unit])
				if (isChild[p]) anyChild = true;
			for (size_t p : members[unit]) {
				if (anyChild && !isChild[p]) continue;
				auto birth = input.birthSort.find(input.people[p]);
				if (birth != input.birthSort.end())
					unitBirth[unit] = std::min(unitBirth[unit], birth->second);
				auto order = input.childOrder.find(input.people[p]);
				if (order != input.childOrder.end())
					unitOrder[unit] = std::min(unitOrder[unit], order->second);
			}
		}

		// Which of the parent unit's members are this unit's parents (positions in the parent unit's member list).
		// Half-siblings by different partners get different keys, so each partner's children stay together.
		std::vector<std::vector<size_t>> familyKey(count);
		for (const auto& edge : input.parentChild) {
			auto parent = s.indexOf.find(edge.first);
			auto child = s.indexOf.find(edge.second);
			if (parent == s.indexOf.end() || child == s.indexOf.end()) continue;
			const size_t childUnit = s.units.find(child->second);
			if (primaryParent[childUnit] != s.units.find(parent->second)) continue;
			const auto& list = members[primaryParent[childUnit]];
			const size_t position = static_cast<size_t>(std::find(list.begin(), list.end(), parent->second) - list.begin());
			familyKey[childUnit].push_back(position);
		}
		for (auto& key : familyKey) {
			std::sort(key.begin(), key.end());
			key.erase(std::unique(key.begin(), key.end()), key.end());
		}

		// Fewer crossings: sort each row by where the units it connects to sit in THEIR rows (as a fraction
		// of the row, so rows of diferent lengths compare), downwards by parents, then upwards by children.
		std::vector<double> fraction(count, 0.0);
		auto refreshFractions = [&]() {
			for (const auto& row : rows)
				for (size_t k = 0; k < row.size(); ++k)
					fraction[row[k]] = (k + 0.5) / row.size();
		};

		auto sortRow = [&](std::vector<size_t>& row, bool byParents) {
			std::vector<std::pair<long long, size_t>> keyed;
			for (size_t unit : row) {
				double key = fraction[unit];
				if (byParents) {
					if (primaryParent[unit] != kNone)
						key = fraction[primaryParent[unit]];
				}
				else if (!primaryChildren[unit].empty()) {
					double sum = 0.0;
					for (size_t n : primaryChildren[unit])
						sum += fraction[n];
					key = sum / primaryChildren[unit].size();
				}
				keyed.emplace_back(std::llround(key * 1e6), unit);	// quantized, so equal keys really are equal
			}
			std::stable_sort(keyed.begin(), keyed.end(),
				[&](const std::pair<long long, size_t>& a, const std::pair<long long, size_t>& b) {
					if (a.first != b.first) return a.first < b.first;
					if (familyKey[a.second] != familyKey[b.second]) return familyKey[a.second] < familyKey[b.second];
					if (unitOrder[a.second] != unitOrder[b.second]) return unitOrder[a.second] < unitOrder[b.second];
					if (unitBirth[a.second] != unitBirth[b.second]) return unitBirth[a.second] < unitBirth[b.second];
					return input.people[members[a.second][0]] < input.people[members[b.second][0]];
			});
			for (size_t k = 0; k < row.size(); ++k)
				row[k] = keyed[k].second;
		};
		for (int round = 0; round < 4; ++round) {
			refreshFractions();
			for (size_t r = 1; r < rows.size(); ++r) {
				sortRow(rows[r], true);
				refreshFractions();
			}
			for (int r = static_cast<int>(rows.size()) - 2; r >= 0; --r) {
				sortRow(rows[r], false);
				refreshFractions();
			}
		}

		// Finish downwards, so every family is one block under its parent
		refreshFractions();
		for (size_t r = 1; r < rows.size(); ++r) {
			sortRow(rows[r], true);
			refreshFractions();
		}

		// How wide each person is (in person-widths). Missing or not positive means the usual 1.0, which gives
		// exactly the layout from before width existed.
		std::vector<double> personWidth(count, 1.0);
		for (size_t i = 0; i < count; ++i) {
			const auto found = input.personWidth.find(input.people[i]);
			if (found != input.personWidth.end() && found->second > 0.0)
				personWidth[i] = found->second;
		}

		// Horizontal positions, as the center of each unit.
		std::vector<double> width(count, 0.0);
		std::vector<double> center(count, 0.0);
		for (size_t unit : unitIds) {
			for (size_t unit : unitIds) {
				double sum = 0.0;
				for (size_t person : members[unit])
					sum += personWidth[person];
				width[unit] = sum;  // partners stand side by side, so a unit is as wide as its people together
			}
		}
		for (const auto& row : rows) {
			double edge = 0.0;
			for (size_t unit : row) {
				center[unit] = edge + width[unit] / 2.0;
				edge += width[unit] + kUnitGap;
			}
		}

		// ...then pull each unit toward the average of its parents (or children), and fix the row so nothing
		// overlaps and the order is kept.
		auto settle = [&](const std::vector<size_t>& row, bool toParents) {
			std::vector<double> offset(row.size(), 0.0);
			std::vector<double> shifted(row.size(), 0.0);
			for (size_t k = 0; k < row.size(); ++k) {
				if (k > 0)
					offset[k] = offset[k - 1] + (width[row[k - 1]] + width[row[k]]) / 2.0 + kUnitGap;

				double desired = center[row[k]];
				if (toParents) {
					if (primaryParent[row[k]] != kNone)
						desired = center[primaryParent[row[k]]];
				}
				else if (!primaryChildren[row[k]].empty()) {
					double sum = 0.0;
					for (size_t n : primaryChildren[row[k]])
						sum += center[n];
					desired = sum / primaryChildren[row[k]].size();
				}
				shifted[k] = desired - offset[k];  // "no overlap" now just means: never decreasing
			}
			const std::vector<double> fitted = nonDecreasingFit(shifted);
			for (size_t k = 0; k < row.size(); ++k)
				center[row[k]] = fitted[k] + offset[k];
		};
		for (int round = 0; round < 6; ++round) {
			for (size_t r = 1; r < rows.size(); ++r)
				settle(rows[r], true);
			for (int r = static_cast<int>(rows.size()) - 2; r >= 0; --r)
				settle(rows[r], false);
		}

		// Spread each unit's people around its center, and put the root at x = 0;
		std::vector<TreePoint> points(count);
		for (size_t unit : unitIds) {
			double edge = center[unit] - width[unit] / 2.0;
			for (size_t person : members[unit]) {
				points[person].x = edge + personWidth[person] / 2.0;  // the middle of this person's own slot
				points[person].y = static_cast<double>(personRow[person]);
				edge += personWidth[person];
			}
		}
		const double rootX = rootIt != s.indexOf.end() ? points[rootIt->second].x : 0.0;
		for (size_t i = 0; i < count; ++i) {
			points[i].x -= rootX;
			result[input.people[i]] = points[i];
		}
		return result;
	}
}