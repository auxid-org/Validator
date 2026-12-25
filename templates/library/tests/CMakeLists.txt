set(SRC_FILES
    "cpp/main.cpp"
    "cpp/sample_test.cpp"
)

add_executable(TestSuite ${SRC_FILES})
target_link_libraries(TestSuite PRIVATE libauxid libauxid-test @CODE@)
set_target_properties(TestSuite PROPERTIES CXX_SCAN_FOR_MODULES ON)
add_test(NAME TestSuite COMMAND TestSuite)
