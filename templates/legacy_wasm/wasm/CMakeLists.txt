target_compile_options(@NAME@ PUBLIC -msimd128 -pthread)
target_link_options(@NAME@ PUBLIC -pthread)

add_executable(@NAME@_wasm wasm_entry.cpp)
target_link_libraries(@NAME@_wasm PRIVATE @NAME@ libauxid)
set_target_properties(@NAME@_wasm PROPERTIES
    CXX_SCAN_FOR_MODULES ON
    SUFFIX ".mjs"
)
target_link_options(@NAME@_wasm PRIVATE
    -sMODULARIZE=1
    -sEXPORT_ES6=1
    -sEXPORT_NAME=@EXPORT@
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=134217728
    -sMAXIMUM_MEMORY=2147483648
    -sSTACK_SIZE=2097152
    -sNO_EXIT_RUNTIME=1
    -sENVIRONMENT=web,worker
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8','HEAPU32','HEAPF32','UTF8ToString','stringToUTF8','lengthBytesUTF8']"
)
