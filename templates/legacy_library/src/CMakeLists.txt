add_library(@NAME@ @LIB@
    cpp/@NAME@.cpp
)

target_include_directories(@NAME@ PUBLIC
    $<BUILD_INTERFACE:${@NAME@_ROOT}/include>
    $<INSTALL_INTERFACE:include>
)

target_link_libraries(@NAME@ PUBLIC libauxid)
set_target_properties(@NAME@ PROPERTIES CXX_SCAN_FOR_MODULES ON)
