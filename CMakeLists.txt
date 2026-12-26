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

if(UNIX AND NOT APPLE)
    find_package(X11 REQUIRED)
endif()

set(MINDFUL_SOURCES
    src/cli.cpp
    src/breathing.cpp
    src/metrics.cpp
    src/session.cpp
    src/ui.cpp
)

add_executable(mindful_moments src/main.cpp ${MINDFUL_SOURCES})
target_include_directories(mindful_moments PRIVATE src)
target_link_libraries(mindful_moments PRIVATE
    SmartSpectra::SDK
    ${OpenCV_LIBS}
    Threads::Threads
)
if(UNIX AND NOT APPLE)
    target_link_libraries(mindful_moments PRIVATE X11::X11)
    target_compile_definitions(mindful_moments PRIVATE MINDFUL_USE_X11)
endif()

# SmartSpectra keeps its device key in the macOS Keychain, which needs a signed
# app bundle with a provisioning profile. scripts/build-macos.sh sets the team.
set(MINDFUL_TEAM_ID "" CACHE STRING "Apple Development team ID for the signed macOS app")
set(MINDFUL_BUNDLE_ID "" CACHE STRING "Bundle identifier for the signed macOS app")
if(APPLE AND MINDFUL_TEAM_ID)
    if(NOT CMAKE_GENERATOR STREQUAL "Xcode" OR NOT MINDFUL_BUNDLE_ID)
        message(FATAL_ERROR "The signed macOS app needs -G Xcode and MINDFUL_BUNDLE_ID")
    endif()
    set_target_properties(mindful_moments PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/macos/Info.plist.in"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${MINDFUL_BUNDLE_ID}"
        XCODE_ATTRIBUTE_DEVELOPMENT_TEAM "${MINDFUL_TEAM_ID}"
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "Apple Development"
        XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${CMAKE_SOURCE_DIR}/macos/mindful_moments.entitlements"
    )
endif()

add_executable(mindful_tests tests/test_main.cpp ${MINDFUL_SOURCES})
target_include_directories(mindful_tests PRIVATE src)
target_link_libraries(mindful_tests PRIVATE
    SmartSpectra::SDK
    ${OpenCV_LIBS}
    Threads::Threads
)

enable_testing()
add_test(NAME mindful_tests COMMAND mindful_tests)

foreach(target mindful_moments mindful_tests)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()

install(TARGETS mindful_moments RUNTIME DESTINATION bin BUNDLE DESTINATION .)
