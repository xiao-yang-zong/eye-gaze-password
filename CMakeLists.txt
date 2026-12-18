# 跨平台构建（macOS / Linux / Windows 均可）
# Windows 同学继续用 EyeGazePassword.sln 也行，两套构建共用同一份 src/。
#
# macOS:   brew install cmake opencv
#          cmake -S . -B build && cmake --build build
#          ./build/EyeGazePassword
#          ctest --test-dir build --output-on-failure      # 单元测试
# Windows: cmake -S . -B build -DOpenCV_DIR=D:/opencv/build
#          cmake --build build --config Release
cmake_minimum_required(VERSION 3.16)
project(EyeGazePassword CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------- 守卫：VS 工程必须列出 src/ 下所有 .cpp ----------
# 同学用 EyeGazePassword.vcxproj 编译，新增源文件忘了加进去，他那边就会链接失败。
# 这里在配置阶段就检查，CI 上会直接报红。
file(GLOB _all_src RELATIVE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/*.cpp)
file(READ ${CMAKE_SOURCE_DIR}/EyeGazePassword.vcxproj _vcxproj)
foreach(_f IN LISTS _all_src)
    string(FIND "${_vcxproj}" "<ClCompile Include=\"src\\${_f}\"" _pos)
    if(_pos EQUAL -1)
        message(FATAL_ERROR
            "src/${_f} 没有加进 EyeGazePassword.vcxproj。\n"
            "请在 vcxproj 的 ClCompile 列表和 .vcxproj.filters 里各加一行 src\\${_f}，"
            "否则 Windows 端用 VS 打开会链接失败。")
    endif()
endforeach()

# ---------- 核心逻辑库：不依赖 OpenCV，可单独做单元测试 ----------
add_library(egp_core STATIC
    src/Sha256.cpp
    src/PasswordGate.cpp
    src/GazeCalibrator.cpp
)
target_include_directories(egp_core PUBLIC src)

# ---------- 主程序 ----------
find_package(OpenCV REQUIRED)
message(STATUS "OpenCV version: ${OpenCV_VERSION}")
# OpenCV 5 中 CascadeClassifier 在扩展模块 xobjdetect 里，确认它存在
if(OpenCV_VERSION VERSION_GREATER_EQUAL 5 AND NOT "opencv_xobjdetect" IN_LIST OpenCV_LIBS)
    message(FATAL_ERROR "OpenCV ${OpenCV_VERSION} 缺少 xobjdetect 模块（需带 contrib 的版本，Homebrew 的 opencv 已包含）")
endif()

add_executable(EyeGazePassword
    src/main.cpp
    src/GazeTracker.cpp
)
target_include_directories(EyeGazePassword PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(EyeGazePassword PRIVATE egp_core ${OpenCV_LIBS})

# 把级联 xml 拷到可执行文件旁边，在 build 目录里直接运行也能找到
add_custom_command(TARGET EyeGazePassword POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/data/haarcascades
            $<TARGET_FILE_DIR:EyeGazePassword>/data/haarcascades)

# ---------- 单元测试 ----------
enable_testing()
add_executable(egp_tests
    tests/test_main.cpp
    tests/test_password.cpp
    tests/test_calibrator.cpp
)
target_link_libraries(egp_tests PRIVATE egp_core)
add_test(NAME unit_tests COMMAND egp_tests WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

foreach(_t IN ITEMS egp_core EyeGazePassword egp_tests)
    if(MSVC)
        # 源码含中文注释，按 UTF-8 读取；与 vcxproj 的设置保持一致
        target_compile_options(${_t} PRIVATE /utf-8 /W3)
        target_compile_definitions(${_t} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${_t} PRIVATE -Wall)
    endif()
endforeach()
