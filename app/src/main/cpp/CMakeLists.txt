cmake_minimum_required(VERSION 3.22.1)
project("nuro_omega_v12")

add_executable(nuro_omega_v12 nuro_omega_v12.cpp)

if(NOT ANDROID)
    find_package(Threads REQUIRED)
    target_link_libraries(nuro_omega_v12 Threads::Threads)
endif()

set_target_properties(nuro_omega_v12 PROPERTIES
    PREFIX "lib"
    OUTPUT_NAME "nuro_omega_v12"
    SUFFIX ".so"
)
