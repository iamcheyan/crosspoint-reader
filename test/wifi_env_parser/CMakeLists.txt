add_executable(WifiEnvParserTest test_wifi_env_parser.cpp ${REPO_ROOT}/src/WifiEnvParser.cpp)
target_include_directories(WifiEnvParserTest PRIVATE ${REPO_ROOT}/src)
target_link_libraries(WifiEnvParserTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(WifiEnvParserTest)
