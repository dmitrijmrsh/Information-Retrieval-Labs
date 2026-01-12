cmake_minimum_required(VERSION 3.16)
project(SearchEngine)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3")

find_package(mongocxx REQUIRED)
find_package(bsoncxx REQUIRED)

include(FetchContent)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GUMBO REQUIRED gumbo)

FetchContent_Declare(cxxopts GIT_REPOSITORY https://github.com/jarro2783/cxxopts.git GIT_TAG v3.3.1)
FetchContent_MakeAvailable(cxxopts)

add_library(lib
    src/index.cpp
    src/indexer.cpp
    src/mongo_reader.cpp
    src/searcher.cpp
    src/stemmer.cpp
    src/tokenizer.cpp
)

target_include_directories(lib PUBLIC include/ ${GUMBO_INCLUDE_DIRS})
target_link_libraries(lib PRIVATE mongo::mongocxx_shared mongo::bsoncxx_shared ${GUMBO_LDFLAGS})

add_executable(zipf src/zipf.cpp)
target_link_libraries(zipf PRIVATE mongo::mongocxx_shared mongo::bsoncxx_shared)
target_link_libraries(zipf PUBLIC lib)

add_executable(main src/main.cpp)
target_link_libraries(main PRIVATE mongo::mongocxx_shared mongo::bsoncxx_shared)
target_link_libraries(main PUBLIC lib)