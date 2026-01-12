#include "../include/mongo_reader.hpp"

int main() {
  mongocxx::instance instance{};

  MongoReader reader("mongodb://localhost:27017", nullptr);
  reader.readDocsWithoutIndexation();

  return 0;
}