add_executable(BookTitleTextTest
  BookTitleTextTest.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)

target_include_directories(BookTitleTextTest PRIVATE
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/src/util
)

target_link_libraries(BookTitleTextTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(BookTitleTextTest)
