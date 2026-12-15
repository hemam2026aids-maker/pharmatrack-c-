cmake_minimum_required(VERSION 3.20)
project(PharmaTrack LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(httplib CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)

add_executable(pharmatrack main.cpp)
target_link_libraries(pharmatrack PRIVATE
    httplib::httplib
    nlohmann_json::nlohmann_json
    unofficial::sqlite3::sqlite3
)
