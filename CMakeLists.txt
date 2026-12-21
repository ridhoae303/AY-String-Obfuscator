cmake_minimum_required(VERSION 3.16)
project(ay_string_obfuscator LANGUAGES CXX)

find_package(Threads REQUIRED)

add_library(ay_string_obfuscator INTERFACE)
target_include_directories(ay_string_obfuscator INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(ay_string_obfuscator INTERFACE cxx_std_17)

add_executable(ay_obfuscator_example examples/basic_usage.cpp)
target_link_libraries(ay_obfuscator_example PRIVATE
    ay_string_obfuscator
    Threads::Threads
)

include(CTest)
if(BUILD_TESTING)
    add_executable(ay_obfuscator_smoke_test tests/smoke.cpp)
    target_link_libraries(ay_obfuscator_smoke_test PRIVATE
        ay_string_obfuscator
        Threads::Threads
    )
    add_test(NAME ay_obfuscator_smoke_test COMMAND ay_obfuscator_smoke_test)
endif()
