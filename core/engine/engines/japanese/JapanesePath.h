#pragma once

#include <algorithm>
#include <limits>
#include <unordered_map>
#include "model/JapaneseContext.h"
#include "model/LatticeDecoder.h"
#include "model/SingleKanji.h"

namespace ProjectKey {

// Viterbi over POS states. Paths ending at the same position with the same
// right ID have identical future costs, so only the cheapest needs to survive.
inline std::vector<Segment> JapanesePath(const JapaneseContext& model, const Lattice& lattice, const std::vector<Segment>& baseline) {
  struct Step {
    int64_t cost;
    uint32_t previous;
    const LatticeNode* node;
    const std::string* word;
  };
  if (!model.hasLexicalCosts()) return {};
  std::vector<std::unordered_map<uint32_t, Step>> states(lattice.length + 1);
  states[0][0] = {0, 0, nullptr, nullptr};
  std::vector<const Segment*> preferred(lattice.length);
  for (const auto& segment : baseline) preferred[segment.start] = &segment;
  for (const auto& node : lattice.nodes) {
    if (node.overridden) return {};
    auto& dest = states[node.start + node.length];
    for (const auto& word : node.unigrams()) {
      if (word.score() == SingleKanji::kManualScore) break;
      auto prior = preferred[node.start];
      int support = prior && prior->length == node.length && prior->text == word.value()
                        ? 80 * static_cast<int>(node.length) : 0;
      auto add = [&](JapaneseContext::Entry entry) {
        for (const auto& [right, before] : states[node.start]) {
          auto cost = before.cost + model.edge(right, entry.left) + entry.lexical - support;
          auto it = dest.find(entry.right);
          if (it == dest.end() || cost < it->second.cost) {
            dest[entry.right] = {cost, right, &node, &word.value()};
          }
        }
      };
      if (node.punctuation) add({0, 0, 0, true});
      else model.visit(node.reading, word.value(), add);
    }
  }
  if (states.back().empty()) return {};
  int64_t best = std::numeric_limits<int64_t>::max();
  uint32_t right = 0;
  for (const auto& [id, step] : states.back()) {
    auto cost = step.cost + model.edge(id, 0);
    if (cost < best) {
      best = cost;
      right = id;
    }
  }
  std::vector<Segment> result;
  for (size_t end = lattice.length; end;) {
    const auto& step = states[end].at(right);
    const auto& node = *step.node;
    result.push_back({*step.word, node.reading, node.start, node.length});
    right = step.previous;
    end = node.start;
  }
  std::reverse(result.begin(), result.end());
  return result;
}

}  // namespace ProjectKey
