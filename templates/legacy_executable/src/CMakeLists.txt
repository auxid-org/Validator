add_executable(@NAME@ cpp/main.cpp)

target_link_libraries(@NAME@ PRIVATE libauxid)
set_target_properties(@NAME@ PROPERTIES CXX_SCAN_FOR_MODULES ON)
