add_executable(lam_tests
  main.cpp
  tokenizer_test.cpp
  parser_test.cpp
  analysis_test.cpp
  krivine_test.cpp
  printer_test.cpp
  backend_test.cpp
)

target_sources(lam_tests
  PRIVATE
    FILE_SET CXX_MODULES
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES support.cppm)

target_link_libraries(lam_tests PRIVATE lam_core)

foreach(suite IN ITEMS tokenizer parser analysis krivine printer backend)
  add_test(NAME lam.unit.${suite} COMMAND lam_tests --suite ${suite})
  set_tests_properties(lam.unit.${suite} PROPERTIES TIMEOUT 60)
endforeach()

find_package(Python3 QUIET COMPONENTS Interpreter)

if(Python3_Interpreter_FOUND)
  add_test(
    NAME lam.cli
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cli_test.py" "$<TARGET_FILE:lam>")
  set_tests_properties(lam.cli PROPERTIES TIMEOUT 60)
else()
  message(STATUS "Python3 not found; skipping CLI tests")
endif()
