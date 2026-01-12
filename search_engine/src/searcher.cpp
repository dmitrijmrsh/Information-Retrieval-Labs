#include "../include/searcher.hpp"
#include "../include/index.hpp"
#include "../include/tokenizer.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <span>
#include <string>

std::vector<TermInfo> intersectLists(std::span<const TermInfo> l1, std::span<const TermInfo> l2) {
  std::vector<TermInfo> res;
  res.reserve(std::min(l1.size(), l2.size()));
  auto i1 = l1.begin(), i2 = l2.begin();

  while (i1 != l1.end() && i2 != l2.end()) {
    if (i1->docId < i2->docId)
      i1++;
    else if (i2->docId < i1->docId)
      i2++;
    else {
      res.push_back(*i1);
      i1++;
      i2++;
    }
  }

  return res;
}

std::vector<TermInfo> unionLists(std::span<const TermInfo> l1, std::span<const TermInfo> l2) {
  std::vector<TermInfo> res;
  res.reserve(l1.size() + l2.size());
  auto i1 = l1.begin(), i2 = l2.begin();

  while (i1 != l1.end() || i2 != l2.end()) {
    if (i1 == l1.end()) {
      res.push_back(*i2++);
      continue;
    }

    if (i2 == l2.end()) {
      res.push_back(*i1++);
      continue;
    }

    if (i1->docId < i2->docId)
      res.push_back(*i1++);
    else if (i2->docId < i1->docId)
      res.push_back(*i2++);
    else {
      res.push_back(*i1);
      i1++;
      i2++;
    }
  }

  return res;
}

std::vector<TermInfo> notList(std::span<const TermInfo> l, int totalDocs) {
  std::vector<TermInfo> res;
  res.reserve(std::max(0, totalDocs - (int)l.size()));
  int currentDoc = 0;
  auto it = l.begin();

  while (currentDoc < totalDocs) {
    if (it != l.end() && it->docId == (uint32_t) currentDoc) {
      it++;
    } else {
      res.push_back({(uint32_t)currentDoc, 0});
    }

    currentDoc++;
  }

  return res;
}

int ISearcher::getPriority(const std::string& op) {
  if (op == "!") { 
    return 3; 
  }

  if (op == "&") { 
    return 2; 
  }

  if (op == "|") { 
    return 1; 
  }

  return 0;
}

bool ISearcher::isOperator(const std::string& token) {
  return token == "!" || token == "&" || token == "|" || token == "(" || token == ")";
}

std::vector<std::string> ISearcher::findDocument(const std::string& query) {
  auto tokens = parseQuery(query);

  std::vector<std::string> queryTerms;
  for (const auto& token : tokens) {
    if (!isOperator(token)) {
      queryTerms.push_back(token);
    }
  }

  std::cout << "Tokens searching: [";
  for (const auto& token : queryTerms) {
      std::cout << token << ", ";
  }
  std::cout << "]\n";

  auto rpn = sortingStation(tokens);

  auto termsInfo = evaluate(rpn, source->getTotalDocs());

  if (termsInfo.empty()) { 
    return {}; 
  }

  return processResults(termsInfo, queryTerms);
}

std::vector<TermInfo> ISearcher::evaluate(const std::vector<std::string>& rpn, int totalDocs) {
  std::vector<std::vector<TermInfo>> stack;

  for (const auto& token : rpn) {
    if (!isOperator(token)) {
      stack.push_back(source->getPostings(token));
    } else {
      if (token == "!") {
        if (stack.empty()) continue;
        auto op1 = stack.back();
        stack.pop_back();
        stack.push_back(notList(op1, totalDocs));
      } else {
        if (stack.size() < 2) continue;
        auto right = stack.back();
        stack.pop_back();
        auto left = stack.back();
        stack.pop_back();
        if (token == "&") stack.push_back(intersectLists(left, right));
        else if (token == "|") stack.push_back(unionLists(left, right));
      }
    }
  }

  return stack.empty() ? std::vector<TermInfo>{} : stack.back();
}

std::vector<std::string> ISearcher::parseQuery(const std::string& query) {
  std::vector<std::string> rawTokens = tokenizer->getRawTokens(query);

  std::vector<std::string> processedTokens;

  auto addTokenWithImplicitAnd = [&](const std::string& newToken) {
    if (!processedTokens.empty()) {
      const std::string& last = processedTokens.back();

      if ((!isOperator(last) || last == ")") && (!isOperator(newToken) || newToken == "(" || newToken == "!")) {
        processedTokens.push_back("&");
      }
    }

    processedTokens.push_back(newToken);
  };

  for (const auto& t : rawTokens) {
    if (isOperator(t)) {
      addTokenWithImplicitAnd(t);
    } else {
      tokenizer->tokenize(t);
      auto subtokens = tokenizer->getTokens();

      for (const std::string& sub : subtokens) {
        addTokenWithImplicitAnd(sub);
      }
    }
  }

  return processedTokens;
}

ISearcher::ISearcher(std::shared_ptr<IIndexProvider> src, std::shared_ptr<Tokenizer> tok)
  : source(std::move(src)), tokenizer(std::move(tok)) {}

std::vector<std::string> ISearcher::sortingStation(const std::vector<std::string>& tokens) {
  std::vector<std::string> outputQueue;
  std::vector<std::string> operatorStack;

  for (const auto& token : tokens) {
    if (!isOperator(token)) {
      outputQueue.push_back(token);
    } else if (token == "(") {
      operatorStack.push_back("(");
    } else if (token == ")") {
      while (!operatorStack.empty() && operatorStack.back() != "(") {
        outputQueue.push_back(operatorStack.back());
        operatorStack.pop_back();
      }

      if (!operatorStack.empty()) operatorStack.pop_back();
    } else {
      while (!operatorStack.empty() && operatorStack.back() != "(" && getPriority(operatorStack.back()) >= getPriority(token)) {
        outputQueue.push_back(operatorStack.back());
        operatorStack.pop_back();
      }
      operatorStack.push_back(token);
    }
  }

  while (!operatorStack.empty()) {
    outputQueue.push_back(operatorStack.back());
    operatorStack.pop_back();
  }

  return outputQueue;
}

BooleanSearcher::BooleanSearcher(std::shared_ptr<IIndexProvider> src, std::shared_ptr<Tokenizer> tok) : ISearcher(src, tok) {}

std::vector<std::string> BooleanSearcher::processResults(const std::vector<TermInfo>& termsInfo, const std::vector<std::string>& terms) {
  std::vector<std::string> resultUrls;
  resultUrls.reserve(termsInfo.size());

  for (const auto& termInfo : termsInfo) {
    std::string url = source->getUrl(termInfo.docId);

    if (!url.empty()) {
      resultUrls.push_back(url);
    }
  }

  return resultUrls;
}