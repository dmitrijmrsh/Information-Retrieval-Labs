#pragma once

#include "index_provider.hpp"
#include "hash_map.hpp"
#include "bin_format.hpp"

#include <vector>
#include <iostream>
#include <cstdint>

class RamIndexProvider : public IIndexProvider {
  public:
    std::vector<std::string> urls;
    HashMap<std::string, std::vector<TermInfo>> index;

    std::vector<TermInfo> getPostings(const std::string& term) override {
      auto* node = index.getNode(term);
      
      if (node != nullptr) {
        return node->value;
      }

      return std::vector<TermInfo>{};
    }

    void addUrl(std::string_view url);
    void addDocument(const std::string& token, uint32_t docId, uint32_t tf = 1);

    std::string getUrl(int docId) const override {
      if (docId >= 0 && docId < (int) urls.size()) {
        return urls[docId];
      }

      return "";
    }

    uint32_t getTotalDocs() const override {
      return (int) urls.size();
    }

    void dump(const std::string& file);
};

class MappedIndexProvider : public IIndexProvider {
  private:
    int fd = -1;
    size_t fileSize = 0;
    const char* mapAddr = nullptr;

    const BinFormat::TermEntry* termDirectory = nullptr;
    uint32_t numTerms = 0;
    std::vector<std::string> urls;
    uint32_t fileVersion = 0;

    const BinFormat::TermEntry* findTermEntry(std::string_view term) const;

  public:
    MappedIndexProvider(const std::string& filename) {
      load(filename);
    }

    ~MappedIndexProvider();

    void load(const std::string& filename);

    std::vector<TermInfo> getPostings(const std::string& term) override;
    std::string getUrl(int docId) const override;
    
    uint32_t getTotalDocs() const override {
      return (int) urls.size();
    }
};