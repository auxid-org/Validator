# Everything but main.cpp is in a library, so that the tests can use it.
add_library(@CODE@ @LIB@
    cpp/@NAME@.cpp
)

target_include_directories(@CODE@ PUBLIC
    $<BUILD_INTERFACE:${@NAME@_ROOT}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(@CODE@ PUBLIC libauxid)
set_target_properties(@CODE@ PROPERTIES CXX_SCAN_FOR_MODULES ON)

add_executable(@NAME@ cpp/main.cpp)
target_link_libraries(@NAME@ PRIVATE @CODE@)
set_target_properties(@NAME@ PROPERTIES CXX_SCAN_FOR_MODULES ON)
