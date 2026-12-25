cmake_minimum_required(VERSION 3.22.1)
project(MindfulMoments LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

list(APPEND CMAKE_PREFIX_PATH "/usr/local")

find_package(SmartSpectra CONFIG REQUIRED)
find_package(OpenCV REQUIRED COMPONENTS core imgproc highgui imgcodecs)
find_package(Threads REQUIRED)

add_executable(mindful_moments
    src/main.cpp
    src/session.cpp
    src/ui.cpp
)

target_include_directories(mindful_moments PRIVATE src)
target_link_libraries(mindful_moments PRIVATE
    SmartSpectra::SDK
    ${OpenCV_LIBS}
    Threads::Threads
)

if(MSVC)
    target_compile_options(mindful_moments PRIVATE /W4)
else()
    target_compile_options(mindful_moments PRIVATE -Wall -Wextra -Wpedantic)
endif()

install(TARGETS mindful_moments RUNTIME DESTINATION bin)
