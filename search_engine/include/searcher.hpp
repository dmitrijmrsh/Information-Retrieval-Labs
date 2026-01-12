#pragma once

#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "index.hpp"
#include "tokenizer.hpp"

std::vector<TermInfo> intersectLists(const std::span<const TermInfo> list1, const std::span<const TermInfo> list2);
std::vector<TermInfo> unionLists(const std::span<const TermInfo> list1, const std::span<const TermInfo> list2);
std::vector<TermInfo> notList(const std::span<const TermInfo> list, int totalDocs);

class ISearcher {
  protected:
    std::shared_ptr<Tokenizer> tokenizer;
    std::shared_ptr<IIndexProvider> source;

    int getPriority(const std::string& op);
    bool isOperator(const std::string& token);
    std::vector<TermInfo> evaluate(const std::vector<std::string>& tokens, int totalDocs);
    std::vector<std::string> parseQuery(const std::string& query);
    std::vector<std::string> sortingStation(const std::vector<std::string>& tokens);

    virtual std::vector<std::string> processResults(
      const std::vector<TermInfo>& docIds,
      const std::vector<std::string>& terms
    ) = 0;

  public:
    ISearcher(std::shared_ptr<IIndexProvider> src, std::shared_ptr<Tokenizer> tok);
    virtual ~ISearcher() = default;
    virtual std::vector<std::string> findDocument(const std::string& query);
};

class BooleanSearcher : public ISearcher {
  private:
    std::vector<std::string> processResults(
      const std::vector<TermInfo>& docIds,
      const std::vector<std::string>& terms
    ) override;

  public:
    BooleanSearcher(std::shared_ptr<IIndexProvider> src, std::shared_ptr<Tokenizer> tok);
};