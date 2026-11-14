cmake_minimum_required(VERSION 3.21)

project(BionicArmVision VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32)
    message(WARNING "This starter is configured primarily for Windows/MSVC.")
endif()

if(WIN32 AND NOT MSVC)
    message(FATAL_ERROR
        "This Windows build expects Microsoft's MSVC compiler.\n"
        "Use scripts/configure.ps1 or choose an x64 Visual Studio generator.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Accept either spelling when configuring by hand.
if(NOT OpenCV_DIR AND DEFINED ENV{OPENCV_DIR})
    file(TO_CMAKE_PATH "$ENV{OPENCV_DIR}" OpenCV_DIR)
endif()
if(NOT OpenCV_DIR AND DEFINED ENV{OpenCV_DIR})
    file(TO_CMAKE_PATH "$ENV{OpenCV_DIR}" OpenCV_DIR)
endif()

# Try standard Windows locations before showing a useful failure message.
if(NOT OpenCV_DIR)
    set(_opencv_candidates
        "C:/opencv/build"
        "C:/tools/opencv/build"
        "C:/Program Files/opencv/build"
        "$ENV{USERPROFILE}/Downloads/opencv/build"
        "${CMAKE_SOURCE_DIR}/opencv/build"
        "${CMAKE_SOURCE_DIR}/third_party/opencv/build")
    foreach(_candidate IN LISTS _opencv_candidates)
        if(EXISTS "${_candidate}/OpenCVConfig.cmake")
            set(OpenCV_DIR "${_candidate}" CACHE PATH "Folder containing OpenCVConfig.cmake" FORCE)
            break()
        endif()
    endforeach()
endif()

find_package(OpenCV QUIET COMPONENTS core highgui imgproc videoio dnn)
if(NOT OpenCV_FOUND)
    message(FATAL_ERROR
        "OpenCV was not found.\n"
        "Expected OpenCVConfig.cmake in your OpenCV build folder.\n"
        "Recommended: run scripts/configure.ps1 -OpenCVRoot \"C:\\path\\to\\opencv\"\n"
        "Or configure with: cmake -S . -B build -DOpenCV_DIR=C:/opencv/build\n"
        "Your OpenCV_DIR should usually end in /opencv/build, NOT /x64/vc16/bin.")
endif()

add_executable(BionicArm
    main.cpp
    hand_tracker.cpp
    hand_tracker.hpp)
target_include_directories(BionicArm PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(BionicArm PRIVATE ${OpenCV_LIBS})

if(MSVC)
    target_compile_options(BionicArm PRIVATE /W4 /permissive- /EHsc)
    target_compile_definitions(BionicArm PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

set_property(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT BionicArm)
set_target_properties(BionicArm PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:BionicArm>")

# Official Windows OpenCV packages keep runtime DLLs under build/x64/vcXX/bin.
# Copying that folder beside the .exe avoids requiring a permanent PATH edit.
set(_opencv_runtime_candidates
    "${OpenCV_DIR}/x64/vc17/bin"
    "${OpenCV_DIR}/x64/vc16/bin"
    "${OpenCV_DIR}/x64/vc15/bin"
    "${OpenCV_DIR}/bin")
set(OPENCV_RUNTIME_DIR "")
foreach(_candidate IN LISTS _opencv_runtime_candidates)
    if(EXISTS "${_candidate}")
        set(OPENCV_RUNTIME_DIR "${_candidate}")
        break()
    endif()
endforeach()

if(OPENCV_RUNTIME_DIR)
    add_custom_command(TARGET BionicArm POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${OPENCV_RUNTIME_DIR}" "$<TARGET_FILE_DIR:BionicArm>"
        COMMENT "Copying OpenCV runtime DLLs beside BionicArm.exe")
else()
    message(WARNING
        "OpenCV was found, but its runtime DLL folder was not. If the app reports a missing DLL,\n"
        "add OpenCV's build/x64/vc16/bin folder to PATH or copy its DLLs beside the executable.")
endif()

add_custom_command(TARGET BionicArm POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/models" "$<TARGET_FILE_DIR:BionicArm>/models"
    COMMENT "Copying hand-tracking models beside BionicArm.exe")

message(STATUS "OpenCV version: ${OpenCV_VERSION}")
message(STATUS "OpenCV config:  ${OpenCV_DIR}")
message(STATUS "OpenCV DLLs:    ${OPENCV_RUNTIME_DIR}")
message(STATUS "C++ compiler:   ${CMAKE_CXX_COMPILER}")
