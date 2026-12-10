cmake_minimum_required(VERSION 3.16)
project(FC4PrototypeBuildGraph LANGUAGES CXX)
# SDK-free reproduction of the nested private Visual Studio solution.
option(FC4_FAIL_FIXTURE "Force a child executable to fail" OFF)
add_subdirectory(child fc4-native EXCLUDE_FROM_ALL)
add_subdirectory(child fc4-common EXCLUDE_FROM_ALL)
include("${CMAKE_CURRENT_LIST_DIR}/../../private-ngx/prototype_checks.cmake")
