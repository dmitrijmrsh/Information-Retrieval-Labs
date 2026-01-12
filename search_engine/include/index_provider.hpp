#pragma once

#include "term_info.hpp"

#include <vector>
#include <string>

class IIndexProvider {
  public:
    virtual ~IIndexProvider() = default;

    virtual std::vector<TermInfo> getPostings(const std::string& term) = 0;

    virtual std::string getUrl(int docId) const = 0;

    virtual uint32_t getTotalDocs() const = 0;
};