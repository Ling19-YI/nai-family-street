cmake_minimum_required(VERSION 3.20)

# 课程 GLUT 包只有 32 位库：Windows / MSVC 下需用 `-A Win32` 配置才能链接出窗口程序；
# 默认 x64 配置会自动走控制台降级入口（测试同样可编译通过）。
# 换机器时用 -DSTREET_GLUT_ROOT=<路径> 指定课程包，或传 -DSTREET_GLUT_ROOT= 关闭 GLUT。
set(STREET_GLUT_ROOT "D:/编程实践环境/OpenGL" CACHE PATH "课程 OpenGL/GLUT 包根目录")

project(nai_street LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/utf-8 /W3)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

# 核心库：六个模块（不含 main）。测试与主程序共用同一份实现。
add_library(street_core STATIC
  src/scene/scene.cpp
  src/pipeline/pipeline.cpp
  src/raster/raster.cpp
  src/tour/tour.cpp
  src/light/light.cpp
  src/trace/trace.cpp
)
target_include_directories(street_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

# 探测课程 GLUT 包（仅取 32 位 GLUT 头文件与库）；64 位 MSVC 目标不探测，避免 LNK1112。
set(STREET_HAS_GLUT OFF)
if(STREET_GLUT_ROOT AND NOT (MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8))
  find_path(STREET_GLUT_INCLUDE_DIR NAMES GLUT.H
    PATHS "${STREET_GLUT_ROOT}/INCLUDE" NO_DEFAULT_PATH)
  find_library(STREET_GLUT_LIBRARY NAMES glut32
    PATHS "${STREET_GLUT_ROOT}/LIB" NO_DEFAULT_PATH)
  find_library(STREET_OPENGL_LIBRARY NAMES OPENGL32 opengl32
    PATHS "${STREET_GLUT_ROOT}/LIB" NO_DEFAULT_PATH)
  find_library(STREET_GLU_LIBRARY NAMES glu32
    PATHS "${STREET_GLUT_ROOT}/LIB" NO_DEFAULT_PATH)
endif()
if(STREET_GLUT_INCLUDE_DIR AND STREET_GLUT_LIBRARY
   AND STREET_OPENGL_LIBRARY AND STREET_GLU_LIBRARY)
  set(STREET_HAS_GLUT ON)
endif()
message(STATUS "STREET_HAS_GLUT = ${STREET_HAS_GLUT} (STREET_GLUT_ROOT = ${STREET_GLUT_ROOT})")
if(STREET_GLUT_ROOT AND NOT STREET_HAS_GLUT
   AND NOT (MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8) AND EXISTS "${STREET_GLUT_ROOT}")
  message(WARNING "未找到课程 GLUT 头文件或库，street 将使用控制台降级入口")
endif()
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND EXISTS "${STREET_GLUT_ROOT}")
  message(STATUS "当前为 64 位目标：课程 GLUT 仅有 32 位库，street 使用控制台降级入口；需要窗口请加 -A Win32 配置")
endif()

# 主程序：找到 GLUT 走窗口入口，否则走控制台降级入口
add_executable(street src/main.cpp)
target_link_libraries(street PRIVATE street_core)
# 运行时资源：把 assets/ 同步到 exe 同目录（双击 exe 时也能按相对路径 assets/ 找到模型与纹理）
add_custom_command(TARGET street POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:street>/assets"
  VERBATIM)
if(STREET_HAS_GLUT)
  target_compile_definitions(street PRIVATE STREET_HAS_GLUT)
  target_include_directories(street PRIVATE "${STREET_GLUT_INCLUDE_DIR}")
  target_link_libraries(street PRIVATE
    "${STREET_GLUT_LIBRARY}" "${STREET_OPENGL_LIBRARY}" "${STREET_GLU_LIBRARY}")
  if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    # 课程包里的 OPENGL32.LIB / glut32.lib 是老库，没有 SafeSEH 标记
    target_link_options(street PRIVATE /SAFESEH:NO)
  endif()
  # 只拷贝 GLUT 的运行库（不要拷 OPENGL.DLL / GLU.DLL，会遮蔽系统实现）
  set(STREET_GLUT_DLL_DIR "${STREET_GLUT_ROOT}/DLL")
  if(WIN32 AND EXISTS "${STREET_GLUT_DLL_DIR}")
    foreach(_dll GLUT.DLL GLUT32.DLL)
      if(EXISTS "${STREET_GLUT_DLL_DIR}/${_dll}")
        add_custom_command(TARGET street POST_BUILD
          COMMAND ${CMAKE_COMMAND} -E copy_if_different
                  "${STREET_GLUT_DLL_DIR}/${_dll}" "$<TARGET_FILE_DIR:street>"
          VERBATIM)
      endif()
    endforeach()
  endif()
endif()

# 两项测试：预设 / 计算算例、接口链接检查
enable_testing()

add_executable(checks tests/checks.cpp)
target_link_libraries(checks PRIVATE street_core)
add_test(NAME checks COMMAND checks)
# 场景算例用相对路径读取 assets/models 与 assets/textures，固定以仓库根为工作目录
set_tests_properties(checks PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(interfaces tests/interfaces.cpp)
target_link_libraries(interfaces PRIVATE street_core)
add_test(NAME interfaces COMMAND interfaces)
