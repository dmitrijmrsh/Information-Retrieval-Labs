#pragma once

#include "index.hpp"
#include "tokenizer.hpp"

class IIndexer {
  protected:
    std::shared_ptr<Tokenizer> tokenizer;
    std::shared_ptr<RamIndexProvider> source;
  
  public:
    IIndexer(std::shared_ptr<RamIndexProvider> src, std::shared_ptr<Tokenizer> tok);
    
    virtual void addDocument(const std::string_view& urlView, const std::string_view& docView);
    virtual void processTokens(const std::vector<std::string>& tokens, int docId) = 0;
};

class BooleanIndexer : public IIndexer {
  public:
    BooleanIndexer(std::shared_ptr<RamIndexProvider> src, std::shared_ptr<Tokenizer> tok);
    void processTokens(const std::vector<std::string>& tokens, int docId) override;
};