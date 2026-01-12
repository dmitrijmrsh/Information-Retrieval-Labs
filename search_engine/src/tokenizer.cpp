#include <cctype>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "../include/tokenizer.hpp"

Tokenizer::Tokenizer(std::unique_ptr<IStemmer> s) : stemmer(std::move(s)) {}

Tokenizer::Tokenizer() : stemmer(std::make_unique<FakeStemmer>()) {}

std::vector<std::string> Tokenizer::getRawTokens(const std::string_view& query) const {
  std::vector<std::string> rawTokens;
  std::string currentToken;

  for (size_t i = 0; i < query.length(); ++i) {
    char c = query[i];
    bool isOpChar = (c == '(' || c == ')' || c == '!' || c == '&' || c == '|');

    if (c == ' ' || isOpChar) {
      if (!currentToken.empty()) {
        rawTokens.push_back(currentToken);
        currentToken.clear();
      }

      if (isOpChar) {
        rawTokens.emplace_back(1, c);
      }
    } else {
      currentToken += c;
    }
  }

  if (!currentToken.empty()) { 
    rawTokens.push_back(currentToken);
  }

  return rawTokens;
}

void Tokenizer::tokenize(const std::string_view& text) {
  tokens.clear();
  tokens.reserve(text.size() / 6);
  totalLen = 0;

  std::string currentToken;
  currentToken.reserve(32);

  int dotsInToken = 0;

  auto flushToken = [&]() {
    if (!currentToken.empty()) {
      totalLen += currentToken.size();

      stemmer->stem(currentToken);

      while (!currentToken.empty() && currentToken.back() == '\'') {
        currentToken.pop_back();
      }

      if (!currentToken.empty()) {
        tokens.push_back(currentToken);
      }

      currentToken.clear();
      dotsInToken = 0;
    }
  };

  for (size_t i = 0; i < text.size(); ++i) {
    unsigned char rawC = static_cast<unsigned char>(text[i]);
    char c = std::tolower(rawC);

    bool isBasicChar = std::isalnum(rawC);
    bool shouldInclude = false;

    if (c == '.' || c == ',') {
      if (dotsInToken == 0 && !currentToken.empty() && std::isdigit(static_cast<unsigned char>(currentToken.back()))) {
        if (i + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i + 1]))) {
            shouldInclude = true;
            dotsInToken++;
        }
      }
    }

    if (c == '\'') {
      if (!currentToken.empty() && i + 1 < text.size() && std::isalnum(static_cast<unsigned char>(text[i + 1]))) {
        shouldInclude = true;
      }
    }

    if (isBasicChar || shouldInclude) {
      if (!currentToken.empty() && isBasicChar && !shouldInclude) {
        unsigned char lastRaw = static_cast<unsigned char>(currentToken.back());

        if (std::isalnum(lastRaw)) {
          bool lastIsDigit = std::isdigit(lastRaw);
          bool currIsDigit = std::isdigit(rawC);
          if (lastIsDigit != currIsDigit) {
            flushToken();
          }
        }
      }

      currentToken += c;
    } else {
      flushToken();
    }
  }

  flushToken();
}

std::vector<std::string> Tokenizer::getTokens() const { 
  return tokens;
}

size_t Tokenizer::tokensAmount() const { 
  return tokens.size();
}

double Tokenizer::avgTokenLen() const { 
  return tokens.empty() ? 0 : double(totalLen) / tokens.size();
}