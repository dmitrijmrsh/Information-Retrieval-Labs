#include "../include/indexer.hpp"

void IIndexer::addDocument(const std::string_view& urlView, const std::string_view& docView) {
  uint32_t docId = source->getTotalDocs();

  source->addUrl(urlView);
  tokenizer->tokenize(docView);

  const std::vector<std::string>& tokens = tokenizer->getTokens();

  processTokens(tokens, docId);
}

IIndexer::IIndexer(std::shared_ptr<RamIndexProvider> src, std::shared_ptr<Tokenizer> tok)
  : source(src), tokenizer(std::move(tok)) {}

BooleanIndexer::BooleanIndexer(std::shared_ptr<RamIndexProvider> src, std::shared_ptr<Tokenizer> tok)
  : IIndexer(src, std::move(tok)) {}

void BooleanIndexer::processTokens(const std::vector<std ::string>& tokens, int docId) {
  for (const std::string& token : tokens) {
    source->addDocument(token, docId);
  }
}