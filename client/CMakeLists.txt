add_executable(client main.cpp)

if(WIN32)
    target_link_libraries(client PRIVATE ws2_32)
endif()