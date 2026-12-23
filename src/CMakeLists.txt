add_executable(auvld cpp/main.cpp)

target_sources(auvld
    PRIVATE FILE_SET project_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_LIST_DIR}/modules"
        FILES
            modules/auvld.cppm
)

target_link_libraries(auvld PRIVATE libauxid)
set_target_properties(auvld PROPERTIES CXX_SCAN_FOR_MODULES ON)
