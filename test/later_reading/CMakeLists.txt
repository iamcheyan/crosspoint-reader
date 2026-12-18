add_executable(LaterReadingCoreTest
  LaterReadingCoreTest.cpp
  ReadingGridCheck.cpp
  ${REPO_ROOT}/src/later/LaterReadingCore.cpp
)
target_include_directories(LaterReadingCoreTest PRIVATE
  ${REPO_ROOT}/src/later
)
target_link_libraries(LaterReadingCoreTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(LaterReadingCoreTest)
