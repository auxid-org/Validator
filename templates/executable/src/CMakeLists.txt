# Everything but main.cpp is in a library, so that the tests can use it.
add_library(@CODE@ @LIB@
    cpp/@NAME@.cpp
)

target_sources(@CODE@
    PUBLIC FILE_SET project_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_LIST_DIR}/modules"
        FILES
            modules/@NAME@.cppm
)

target_link_libraries(@CODE@ PUBLIC libauxid)
set_target_properties(@CODE@ PROPERTIES CXX_SCAN_FOR_MODULES ON)

add_executable(@NAME@ cpp/main.cpp)
target_link_libraries(@NAME@ PRIVATE @CODE@)
set_target_properties(@NAME@ PROPERTIES CXX_SCAN_FOR_MODULES ON)
