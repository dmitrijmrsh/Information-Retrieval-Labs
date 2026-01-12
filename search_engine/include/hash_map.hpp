#pragma once

#include "hash_node.hpp"

template<typename U, typename T>
class HashMap {
  private:
    static const size_t BUCKET_COUNT = 100000;

    size_t getHash(const U& key) const {
      return std::hash<U>{}(key) % BUCKET_COUNT;
    }

  public:
    std::vector<std::unique_ptr<HashNode<U, T>>> buckets;
    HashMap() { buckets.resize(BUCKET_COUNT); }

    T& get(const U& key) {
      size_t h = getHash(key);

      HashNode<U, T>* curr = buckets[h].get();
      while (curr) {
        if (curr->key == key) {
          return curr->value;
        }

        curr = curr->next.get();
      }

      auto newNode = std::make_unique<HashNode<U, T>>(key);
      newNode->next = std::move(buckets[h]);
      buckets[h] = std::move(newNode);

      return buckets[h]->value;
    }

    HashNode<U, T>* getNode(const U& key) {
      size_t h = getHash(key);

      HashNode<U, T>* curr = buckets[h].get();
      while (curr) {
        if (curr->key == key) {
          return curr;
        }

        curr = curr->next.get();
      }

      auto newNode = std::make_unique<HashNode<U, T>>(key);
      HashNode<U, T>* rawPtr = newNode.get();

      newNode->next = std::move(buckets[h]);
      buckets[h] = std::move(newNode);

      return rawPtr;
    }

    T* find(const U& key) {
      size_t h = getHash(key);
      HashNode<U, T>* curr = buckets[h].get();

      while (curr) {
        if (curr->key == key) {
          return &curr->value;
        }

        curr = curr->next.get();
      }

      return nullptr;
    }

    template <typename Func>
    void traverse(Func callback) {
      for (const auto& bucket : buckets) {
        HashNode<U, T>* curr = bucket.get();

        while (curr) {
          callback(curr->key, curr->value);
          curr = curr->next.get();
        }
      }
    }

    uint32_t size() const {
      int size = 0;

      for (const auto& bucket : buckets) {
        HashNode<U, T>* curr = bucket.get();
        
        while (curr) {
          ++size;
          curr = curr->next.get();
        }
      }

      return size;
    }    
};