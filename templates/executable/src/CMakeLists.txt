add_executable(@NAME@ cpp/main.cpp)

target_sources(@NAME@
    PRIVATE FILE_SET project_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_LIST_DIR}/modules"
        FILES
            modules/@NAME@.cppm
)

target_link_libraries(@NAME@ PRIVATE libauxid)
set_target_properties(@NAME@ PROPERTIES CXX_SCAN_FOR_MODULES ON)
