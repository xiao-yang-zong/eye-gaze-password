# 跨平台构建（macOS / Linux / Windows 均可）
# Windows 同学继续用 EyeGazePassword.sln 也行，两套构建共用同一份 src/。
#
# macOS:   brew install cmake opencv
#          cmake -S . -B build && cmake --build build
#          ./build/EyeGazePassword
# Windows: cmake -S . -B build -DOpenCV_DIR=D:/opencv/build
#          cmake --build build --config Release
cmake_minimum_required(VERSION 3.16)
project(EyeGazePassword CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenCV REQUIRED)
message(STATUS "OpenCV version: ${OpenCV_VERSION}")
# OpenCV 5 中 CascadeClassifier 在扩展模块 xobjdetect 里，确认它存在
if(OpenCV_VERSION VERSION_GREATER_EQUAL 5 AND NOT "opencv_xobjdetect" IN_LIST OpenCV_LIBS)
    message(FATAL_ERROR "OpenCV ${OpenCV_VERSION} 缺少 xobjdetect 模块（需带 contrib 的版本，Homebrew 的 opencv 已包含）")
endif()

add_executable(EyeGazePassword
    src/main.cpp
    src/GazeTracker.cpp
    src/PasswordGate.cpp
)
target_include_directories(EyeGazePassword PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(EyeGazePassword PRIVATE ${OpenCV_LIBS})

if(MSVC)
    # 源码含中文注释，按 UTF-8 读取；与 vcxproj 的设置保持一致
    target_compile_options(EyeGazePassword PRIVATE /utf-8 /W3)
    target_compile_definitions(EyeGazePassword PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(EyeGazePassword PRIVATE -Wall)
endif()

# 把级联 xml 拷到可执行文件旁边，在 build 目录里直接运行也能找到
add_custom_command(TARGET EyeGazePassword POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/data/haarcascades
            $<TARGET_FILE_DIR:EyeGazePassword>/data/haarcascades)
