cmake_minimum_required(VERSION 3.22.1)
project("nuro_omega_v12")

find_package(Threads REQUIRED)
add_executable(nuro_omega_v12 nuro_omega_v12.cpp)
target_link_libraries(nuro_omega_v12 Threads::Threads)
set_target_properties(nuro_omega_v12 PROPERTIES
    OUTPUT_NAME "nuro_omega_v12"
    SUFFIX ".so"
)
