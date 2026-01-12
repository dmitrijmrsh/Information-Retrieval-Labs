#pragma once

#include <gumbo.h>
#include <bsoncxx/builder/stream/document.hpp>
#include <bsoncxx/json.hpp>
#include <mongocxx/client.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/options/find.hpp>
#include <mongocxx/uri.hpp>
#include <memory>

#include "indexer.hpp"

class MongoReader {
  private:
    mongocxx::client client;
    uint64_t totalBytes{0};
    std::shared_ptr<IIndexer> indexer;

  public:
    MongoReader(const std::string& uri, std::shared_ptr<IIndexer> indexer);

    void readDocs();
    void readDocsWithoutIndexation();
    void extractText(GumboNode* node, std::string& buffer);
    void cleanText(std::string& text);
};