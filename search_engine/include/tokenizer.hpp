#pragma once

#include "stemmer.hpp"

#include <memory>

class Tokenizer {
  private:
    std::vector<std::string> tokens;
    u_int64_t totalLen;
    std::unique_ptr<IStemmer> stemmer;
  
  public:
    Tokenizer(std::unique_ptr<IStemmer> stemmer);
    Tokenizer();

    virtual void tokenize(const std::string_view& text);
    virtual std::vector<std::string> getRawTokens(const std::string_view& text) const;

    std::vector<std::string> getTokens() const;
    size_t tokensAmount() const;
    double avgTokenLen() const;
};