#pragma once

#include <memory>

template <typename U, typename T>
struct HashNode {
  U key;
  T value;
  std::unique_ptr<HashNode> next;

  HashNode(const U& k) : key(k), next(nullptr), value{} {}
};