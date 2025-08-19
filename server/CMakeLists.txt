add_executable(server main.cpp)

if(WIN32)
    target_link_libraries(server PRIVATE ws2_32)
endif()