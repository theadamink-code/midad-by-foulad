add_executable(ArabicMarkLayoutTest
  ArabicMarkLayoutTest.cpp
  ${REPO_ROOT}/lib/ArabicShaper/ArabicShaper.cpp
  ${REPO_ROOT}/lib/ArabicShaper/ArabicCharacter.cpp
)

target_include_directories(ArabicMarkLayoutTest PRIVATE
  ${REPO_ROOT}/lib/ArabicShaper
)

target_link_libraries(ArabicMarkLayoutTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ArabicMarkLayoutTest)
