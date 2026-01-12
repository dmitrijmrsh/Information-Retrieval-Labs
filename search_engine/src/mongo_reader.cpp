#include "../include/mongo_reader.hpp"
#include "../include/indexer.hpp"
#include "../include/tokenizer.hpp"
#include "../include/document.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <unordered_map>

using bsoncxx::builder::stream::document;
using bsoncxx::builder::stream::finalize;

MongoReader::MongoReader(const std::string& uri, std::shared_ptr<IIndexer> indexer)
  : client(mongocxx::uri{uri}), indexer(std::move(indexer)) {}

void MongoReader::readDocs() {
  std::vector<Document> documents;

  auto database = client["crawler_db"];
  auto collection = database["docs"];

  auto projection = document{} << "url" << 1 << "rawHtml" << 1 << "_id" << 0 << finalize;

  int64_t count = collection.count_documents({});

  if (count > 0) {
    documents.reserve(static_cast<std::size_t>(count));
  }

  mongocxx::options::find opts;
  opts.projection(projection.view());

  auto cursor = collection.find({}, opts);
  int counter = 0;
  uint64_t totalDownloadedatabaseytes = 0;
  uint64_t totalContentBytes = 0;
  double totalIndexateTime = 0.;

  for (auto&& doc : cursor) {
    auto urlEle = doc["url"];
    auto contentEle = doc["rawHtml"];

    if (
      urlEle && contentEle &&
      urlEle.type() == bsoncxx::type::k_string &&
      contentEle.type() == bsoncxx::type::k_string
    ) {
      std::string url = std::string(urlEle.get_string().value);
      std::string html = std::string(contentEle.get_string().value);
      GumboOutput* output = gumbo_parse(html.c_str());

      std::string content;
      content.reserve(html.length() / 5);
      extractText(output->root, content);
      cleanText(content);

      auto startTime = std::chrono::high_resolution_clock::now();
      indexer->addDocument(url, content);
      auto endTime = std::chrono::high_resolution_clock::now();
      std::chrono::duration<double> duration = endTime - startTime;
      totalIndexateTime += duration.count();

      totalDownloadedatabaseytes += html.size();
      totalContentBytes += content.size();
      std::clog << "\rProcessed: " << ++counter << " docs";
      gumbo_destroy_output(&kGumboDefaultOptions, output);
    }
  }
    
  double speed_kb_s = (totalContentBytes / 1024.0) / totalIndexateTime;

  std::clog << "\nFinished. Total docs: " << counter << std::endl;
  std::clog << "Total indexate time: " << totalIndexateTime << std::endl;
  std::clog << "Speed indexate: " << speed_kb_s << std::endl;
  std::cout << "Total downloaded bytes: " << totalDownloadedatabaseytes / 1024.0 / 1024.0 << " MB\n";
  std::cout << "Total indexated bytes: " << totalContentBytes / 1024.0 / 1024.0 << " MB\n";
}

void MongoReader::readDocsWithoutIndexation() {
  auto stemmer = std::make_unique<PorterStemmer>();
  Tokenizer tokenizer(std::move(stemmer));

  std::unordered_map<std::string, uint64_t> token2amount;
  token2amount.reserve(3000000);

  auto database = client["crawler_db"];
  auto collection = database["docs"];
  auto projection = document{} << "url" << 1 << "rawHtml" << 1 << "_id" << 0 << finalize;

  mongocxx::options::find opts;
  opts.projection(projection.view());
  auto cursor = collection.find({}, opts);

  int counter = 0;
  uint64_t totalContentBytes = 0;
  double totalTokenizeTime = 0.;

  std::string content;
  content.reserve(1024 * 100);

  for (auto&& doc : cursor) {
    auto urlEle = doc["url"];
    auto contentEle = doc["rawHtml"];

    if (urlEle && contentEle && urlEle.type() == bsoncxx::type::k_string &&
      contentEle.type() == bsoncxx::type::k_string) {
      auto htmlView = contentEle.get_string().value;

      GumboOutput* output = gumbo_parse_with_options(&kGumboDefaultOptions, htmlView.data(), htmlView.length());

      content.clear();
      extractText(output->root, content);
      cleanText(content);

      auto startTime = std::chrono::high_resolution_clock::now();

      tokenizer.tokenize(content);

      auto endTime = std::chrono::high_resolution_clock::now();
      totalTokenizeTime += std::chrono::duration<double>(endTime - startTime).count();
      totalContentBytes += content.size();

      for (const auto& token : tokenizer.getTokens()) {
        token2amount[token]++;
      }

      if (++counter % 100 == 0) {
        std::clog << "\rProcessed: " << counter << " docs";
      }

      gumbo_destroy_output(&kGumboDefaultOptions, output);
    }
  }

  uint64_t totalUniqueLen = 0;
  for (const auto& [token, _] : token2amount) {
    totalUniqueLen += token.size();
  }

  double speedMbs = (totalContentBytes / 1024.0 / 1024.0) / totalTokenizeTime;

  std::cout << "\n\n--- Statistics ---\n";
  std::cout << "Total tokenizing time: " << totalTokenizeTime << " s\n";
  std::cout << "Speed: " << speedMbs << " MB/s\n";
  std::cout << "Total tokenized: " << totalContentBytes / 1024.0 / 1024.0 << " MB\n";
  std::cout << "Unique tokens: " << token2amount.size() << "\n";
  std::cout << "Average token len: " << (token2amount.empty() ? 0 : (double)totalUniqueLen / token2amount.size()) << "\n";

  std::clog << "Saving to CSV...\n";
  std::ofstream csv("../../zipf/freq.csv");
  csv << "token;frequency\n";

  for (const auto& [token, amount] : token2amount) {
    csv << token << ';' << amount << '\n';
  }
}

void MongoReader::extractText(GumboNode* node, std::string& buffer) {
  if (node->type == GUMBO_NODE_TEXT) {
    buffer.append(node->v.text.text);
    return;
  }

  if (node->type == GUMBO_NODE_ELEMENT) {
    GumboTag tag = node->v.element.tag;

    if (
      tag == GUMBO_TAG_SCRIPT || 
      tag == GUMBO_TAG_STYLE || 
      tag == GUMBO_TAG_NOSCRIPT || 
      tag == GUMBO_TAG_IFRAME ||
      tag == GUMBO_TAG_HEAD || 
      tag == GUMBO_TAG_TITLE
    ) {
      return;
    }

    switch (tag) {
      case GUMBO_TAG_P:
      case GUMBO_TAG_DIV:
      case GUMBO_TAG_H1:
      case GUMBO_TAG_H2:
      case GUMBO_TAG_H3:
      case GUMBO_TAG_H4:
      case GUMBO_TAG_H5:
      case GUMBO_TAG_H6:
      case GUMBO_TAG_BR:
      case GUMBO_TAG_LI:
      case GUMBO_TAG_TR:
      case GUMBO_TAG_TD:
      case GUMBO_TAG_TH:
      case GUMBO_TAG_ARTICLE:
      case GUMBO_TAG_SECTION:
      case GUMBO_TAG_HEADER:
      case GUMBO_TAG_FOOTER:
      case GUMBO_TAG_BLOCKQUOTE:
      case GUMBO_TAG_PRE:
        buffer += ' ';
        break;

      default:
        break;
    }

    GumboVector* children = &node->v.element.children;
    for (unsigned int i = 0; i < children->length; ++i) {
      extractText(static_cast<GumboNode*>(children->data[i]), buffer);
    }
  }
}

void MongoReader::cleanText(std::string& text) {
  if (text.empty()) {
    return; 
  }

  for (char& ch : text) {
    if (std::isspace(static_cast<unsigned char>(ch))) {
      ch = ' ';
    }
  }

  auto newEnd = std::unique(text.begin(), text.end(), [](char lhs, char rhs) { return lhs == ' ' && rhs == ' '; });
  text.erase(newEnd, text.end());

  if (!text.empty() && text.front() == ' ') { 
    text.erase(0, 1);
  }

  if (!text.empty() && text.back() == ' ') { 
    text.pop_back();
  }
}