#include "../include/searcher.hpp"
#include "../include/indexer.hpp"
#include "../include/mongo_reader.hpp"

#include <cxxopts.hpp>
#include <mongocxx/instance.hpp>

int main(int argc, char* argv[]) {
  cxxopts::Options options("search_engine", "Information retrieval search engine");

  options.add_options()
  ("i", "Build index")
  ("d", "Dump path", cxxopts::value<std::string>()->default_value("../dump.idx"))
  ("h", "Print help");

  auto opt = options.parse(argc, argv);

  if (opt.count("h")) {
    std::cout << options.help() << std::endl;
    return 0;
  }

  bool shouldBuildIndex = opt.count("i") > 0;
  std::string dumpPath = opt["d"].as<std::string>();

  std::vector<std::string> urls;

  auto stemmer = std::make_unique<PorterStemmer>();
  auto tokenizer = std::make_shared<Tokenizer>(std::move(stemmer));
  auto source = std::make_shared<RamIndexProvider>();
  auto indexer = std::make_shared<BooleanIndexer>(source, tokenizer);

  std::chrono::_V2::system_clock::time_point startTime, endTime;
  std::chrono::duration<double> duration;

  if (shouldBuildIndex) {
    mongocxx::instance instance{};
    MongoReader reader("mongodb://localhost:27017", indexer);

    std::cout << "Started reading documents" << std::endl;
    
    startTime = std::chrono::high_resolution_clock::now();
    reader.readDocs();
    endTime = std::chrono::high_resolution_clock::now();

    duration = endTime - startTime;
    std::cout << "Total time: " << duration.count() << " sec" << std::endl;

    startTime = std::chrono::high_resolution_clock::now();
    source->dump(dumpPath);
    endTime = std::chrono::high_resolution_clock::now();

    duration = endTime - startTime;
    std::cout << "Index dumped in " << duration.count() << " sec" << std::endl;
  }

  auto mappedSource = std::make_shared<MappedIndexProvider>(dumpPath);
  BooleanSearcher searcher(mappedSource, tokenizer);

  while (true) {
    std::cout << "Enter query: ";
    std::string req;
    std::getline(std::cin, req);

    startTime = std::chrono::high_resolution_clock::now();
    auto result = searcher.findDocument(req);
    endTime = std::chrono::high_resolution_clock::now();
    duration = endTime - startTime;

    std::cout << "Top 10 results" << std::endl;
    for (int i = 0; i < 10 && i < result.size(); ++i) {
      std::cout << "[" << i + 1 << "] " << result[i] << std::endl; 
    }

    std::cout << "Query time: " << duration.count() << " sec" << std::endl;
    std::cout << "Number of results: " << result.size() << " items" << std::endl;
  }

  return 0;
}