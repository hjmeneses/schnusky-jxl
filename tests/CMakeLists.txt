# Pruebas del decodificador sin OBS:
#   cmake -S tests -B build_tests
#   cmake --build build_tests --config Release
#   ctest --test-dir build_tests -C Release
cmake_minimum_required(VERSION 3.28...3.30)

project(schnusky-jxl-tests LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 17)

include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/libjxl.cmake")

add_library(sjxl_decode STATIC ../src/jxl-decode.c)
target_include_directories(sjxl_decode PUBLIC ../src)
target_link_libraries(sjxl_decode PUBLIC JXL::dec)

add_executable(jxl-probe jxl-probe.c)
target_link_libraries(jxl-probe PRIVATE sjxl_decode)
set_target_properties(jxl-probe PROPERTIES LINKER_LANGUAGE CXX)

add_executable(jxl-tests jxl-tests.c)
target_link_libraries(jxl-tests PRIVATE sjxl_decode)
set_target_properties(jxl-tests PROPERTIES LINKER_LANGUAGE CXX)
target_compile_definitions(jxl-tests PRIVATE "SJXL_TEST_DATA=\"${CMAKE_CURRENT_SOURCE_DIR}/data\"")

if(NOT WIN32)
  target_link_libraries(jxl-probe PRIVATE m)
  target_link_libraries(jxl-tests PRIVATE m)
endif()

enable_testing()
add_test(NAME decode COMMAND jxl-tests)
