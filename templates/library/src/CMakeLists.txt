add_library(@NAME@ @LIB@
    cpp/@NAME@.cpp
)

target_sources(@NAME@
    PUBLIC FILE_SET project_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_LIST_DIR}/modules"
        FILES
            modules/@NAME@.cppm
)

target_link_libraries(@NAME@ PUBLIC libauxid)
set_target_properties(@NAME@ PROPERTIES CXX_SCAN_FOR_MODULES ON)
