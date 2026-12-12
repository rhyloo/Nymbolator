cmake_minimum_required(VERSION 3.22)
project(vhdlview LANGUAGES CXX)

set(VV_FLAVOR cov CACHE STRING "cov | asan | release")
set_property(CACHE VV_FLAVOR PROPERTY STRINGS cov asan release)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Test)

add_compile_options(-Wall -Wextra -Wpedantic -Werror -fno-exceptions)
if(VV_FLAVOR STREQUAL "cov")
  add_compile_options(-O0 -g -fprofile-instr-generate -fcoverage-mapping)
  add_link_options(-fprofile-instr-generate)
elseif(VV_FLAVOR STREQUAL "asan")
  add_compile_options(-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all)
  add_link_options(-fsanitize=address,undefined)
elseif(VV_FLAVOR STREQUAL "release")
  add_compile_options(-Os -flto -ffunction-sections -fdata-sections)
  add_link_options(-flto -fuse-ld=gold -Wl,--gc-sections -s)
else()
  message(FATAL_ERROR "VV_FLAVOR desconocido: ${VV_FLAVOR}")
endif()

add_library(vvcore STATIC src/lexer.cpp src/parser.cpp)
target_include_directories(vvcore PUBLIC src)

add_library(vvui STATIC src/window.cpp)
target_link_libraries(vvui PUBLIC vvcore Qt6::Widgets)

add_executable(vhdlview src/main.cpp)
target_link_libraries(vhdlview PRIVATE vvui)

enable_testing()
set(VV_TEST_ENV "QT_QPA_PLATFORM=offscreen" "LLVM_PROFILE_FILE=${CMAKE_BINARY_DIR}/prof/%p.profraw"
    "ASAN_OPTIONS=detect_leaks=1:abort_on_error=0" "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp:print_suppressions=0"
    "UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1")

function(vv_test name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE vvui Qt6::Test)
  target_compile_definitions(${name} PRIVATE VV_FIXTURE="${CMAKE_SOURCE_DIR}/tests/fixtures/OV7670_ArtyA7/OV7670_ArtyA7_srcs")
  if(VV_FLAVOR STREQUAL "asan")
    add_test(NAME ${name} COMMAND setarch ${CMAKE_SYSTEM_PROCESSOR} -R $<TARGET_FILE:${name}>)
  else()
    add_test(NAME ${name} COMMAND ${name})
  endif()
  set_tests_properties(${name} PROPERTIES ENVIRONMENT "${VV_TEST_ENV}" FIXTURES_SETUP tests)
  if(VV_FLAVOR STREQUAL "cov")
    set_property(TEST ${name} APPEND PROPERTY FIXTURES_REQUIRED build)
  endif()
  set_property(GLOBAL APPEND PROPERTY VV_TESTS ${name})
endfunction()

if(NOT VV_FLAVOR STREQUAL "release")
  vv_test(t_main src/main.cpp tests/main_hook.cpp)
  vv_test(t_text tests/t_text.cpp)
  vv_test(t_lexer tests/t_lexer.cpp)
  vv_test(t_parser tests/t_parser.cpp)
endif()

if(VV_FLAVOR STREQUAL "cov")
  add_test(NAME build COMMAND ${CMAKE_COMMAND} -DBIN=${CMAKE_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/tests/cmake/build.cmake)
  set_tests_properties(build PROPERTIES FIXTURES_SETUP build)
endif()

if(VV_FLAVOR STREQUAL "cov")
  get_property(vv_tests GLOBAL PROPERTY VV_TESTS)
  set(vv_objs)
  foreach(t IN LISTS vv_tests)
    list(APPEND vv_objs $<TARGET_FILE:${t}>)
  endforeach()
  string(REPLACE ";" "," vv_objs "${vv_objs}")
  add_test(NAME coverage COMMAND ${CMAKE_COMMAND} -DBIN=${CMAKE_BINARY_DIR} -DSRC=${CMAKE_SOURCE_DIR} "-DOBJS=${vv_objs}"
           -P ${CMAKE_SOURCE_DIR}/tests/cmake/coverage.cmake)
  set_tests_properties(coverage PROPERTIES FIXTURES_REQUIRED tests)
endif()

if(VV_FLAVOR STREQUAL "cov")
  find_program(VV_TIDY NAMES clang-tidy-14 clang-tidy REQUIRED)
  add_test(NAME tidy COMMAND ${CMAKE_COMMAND} -DTIDY=${VV_TIDY} -DBIN=${CMAKE_BINARY_DIR} -DSRC=${CMAKE_SOURCE_DIR}
           -P ${CMAKE_SOURCE_DIR}/tests/cmake/tidy.cmake)
  set_tests_properties(tidy PROPERTIES FIXTURES_REQUIRED build)
endif()

if(VV_FLAVOR STREQUAL "cov")
  foreach(f asan release)
    add_test(NAME ${f} COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DBIN=${CMAKE_BINARY_DIR}/_${f} -DFLAVOR=${f}
             -DCXX=${CMAKE_CXX_COMPILER} -P ${CMAKE_SOURCE_DIR}/tests/cmake/subbuild.cmake)
  endforeach()
endif()

if(VV_FLAVOR STREQUAL "release")
  add_test(NAME size COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:vhdlview> -DBASE=${CMAKE_SOURCE_DIR}/tests/budget_baseline.txt
           -P ${CMAKE_SOURCE_DIR}/tests/cmake/budgets.cmake)
  add_executable(bench tests/bench.cpp)
  target_link_libraries(bench PRIVATE vvui)
  add_test(NAME bench COMMAND bench ${CMAKE_SOURCE_DIR}/tests/budget_baseline.txt)
  set_tests_properties(bench PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" FAIL_REGULAR_EXPRESSION "FALLO")
endif()
