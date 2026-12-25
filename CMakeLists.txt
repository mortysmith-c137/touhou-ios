cmake_minimum_required(VERSION 3.21)
project(TouhouPort LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(TOUHOU_IOS_GAME "6" CACHE STRING "Upstream native game to build for iOS (6 or 7)")
set_property(CACHE TOUHOU_IOS_GAME PROPERTY STRINGS 6 7)
option(TOUHOU_NATIVE_PORTS "Build available TH6-TH19 upstream native ports" OFF)
set(TOUHOU_NATIVE_PORTS_TH6 ON CACHE BOOL "Build TH6 native port")
set(TOUHOU_NATIVE_PORTS_TH7 ON CACHE BOOL "Build TH7 native port")
set(TOUHOU_NATIVE_PORTS_TH9 ON CACHE BOOL "Build TH9 native port")
set(TOUHOU_NATIVE_PORTS_TH12 ON CACHE BOOL "Build TH12 native port")

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  if(TOUHOU_IOS_GAME STREQUAL "6")
    set(TOUHOU_IOS_PORT th06)
    set(TOUHOU_IOS_BINARY_DIR th06-ios)
    include(cmake/PrepareTh06IOS.cmake)
  elseif(TOUHOU_IOS_GAME STREQUAL "7")
    set(TOUHOU_IOS_PORT th07)
    set(TOUHOU_IOS_BINARY_DIR th07-ios)
    include(cmake/PrepareTh07IOS.cmake)
  else()
    message(FATAL_ERROR "TOUHOU_IOS_GAME must be 6 or 7")
  endif()
  set(EAGLER_COMMON_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/eagler-touhou/common"
    CACHE PATH "Shared upstream game sources" FORCE)
  set(TH_GOTHIC_FONT_FILE
    "${EAGLER_COMMON_ROOT}/fonts/msgothic.ttc"
    CACHE FILEPATH "TH06 runtime font" FORCE)
  set(TH_EXTERNAL_ASSETS ON CACHE BOOL "Load original game files from Documents" FORCE)
  set(TH_DEV_TOOLS OFF CACHE BOOL "Disable upstream developer-only game options" FORCE)
  set(TH_ENABLE_THPRAC OFF CACHE BOOL "Disable optional practice integration" FORCE)
  set(TH_ENABLE_THCRAP OFF CACHE BOOL "Disable optional localization integration" FORCE)
  set(TH_ENABLE_NETPLAY OFF CACHE BOOL "Disable optional netplay integration" FORCE)
  set(TH_ENABLE_MULTIPLAYER_GAMEPLAY OFF CACHE BOOL "Disable optional multiplayer gameplay" FORCE)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "Link vendored SDL libraries statically" FORCE)
  set(SDL_SHARED OFF CACHE BOOL "Do not build SDL as a shared library for iOS" FORCE)
  set(SDL_STATIC ON CACHE BOOL "Build SDL as a static library for iOS" FORCE)
  set(SDLIMAGE_PNG_LIBPNG OFF CACHE BOOL "Use SDL_image's stb PNG decoder" FORCE)
  set(SDLTTF_PLUTOSVG OFF CACHE BOOL "Disable optional SVG emoji dependency" FORCE)

  add_subdirectory("third_party/eagler-touhou/ports/${TOUHOU_IOS_PORT}"
    "${TOUHOU_IOS_BINARY_DIR}")
  target_include_directories(${TOUHOU_IOS_PORT} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ios")
  foreach(TH_IOS_RESOURCE IN ITEMS
      "${TH_GOTHIC_FONT_FILE}"
      "${EAGLER_COMMON_ROOT}/fonts/Umefont.LICENSE.html")
    get_filename_component(TH_IOS_RESOURCE_NAME "${TH_IOS_RESOURCE}" NAME)
    add_custom_command(TARGET ${TOUHOU_IOS_PORT} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${TH_IOS_RESOURCE}"
        "$<TARGET_FILE_DIR:${TOUHOU_IOS_PORT}>/${TH_IOS_RESOURCE_NAME}"
      VERBATIM)
  endforeach()
  return()
endif()

find_package(SDL2 REQUIRED)
find_package(Lua 5.4 REQUIRED)

set(STB_DIR ${CMAKE_SOURCE_DIR}/src)

set(SRC src/main.cpp src/pbg3.cpp src/anm.cpp)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  add_executable(TouhouPort MACOSX_BUNDLE ${SRC})
  set_target_properties(TouhouPort PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/ios/Info.plist
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.example.touhouport"
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "13.0"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
    XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO")
  target_link_libraries(TouhouPort PRIVATE lua_lib SDL2::SDL2main SDL2::SDL2-static
    "-framework UIKit" "-framework Foundation" "-framework AVFoundation"
    "-framework CoreMotion" "-framework Metal" "-framework QuartzCore"
    "-framework OpenGLES" "-framework GameController" "-framework CoreHaptics"
    "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreGraphics"
    "-framework CoreBluetooth" "-framework ImageIO" "-framework MobileCoreServices"
    "-framework CoreVideo" "-framework CoreFoundation" "-ObjC")
else()
  add_executable(TouhouPort ${SRC})
  if(TARGET lua_lib)
    target_link_libraries(TouhouPort PRIVATE lua_lib SDL2::SDL2main SDL2::SDL2-static)
  else()
    target_link_libraries(TouhouPort PRIVATE ${LUA_LIBRARIES} SDL2::SDL2)
  endif()
endif()

target_include_directories(TouhouPort PRIVATE ${STB_DIR} ${CMAKE_SOURCE_DIR}/src ${LUA_INCLUDE_DIR})

if(TOUHOU_NATIVE_PORTS)
  set(EAGLER_COMMON_ROOT "${CMAKE_SOURCE_DIR}/third_party/eagler-touhou/common" CACHE PATH "" FORCE)
  set(TH_EXTERNAL_ASSETS ON CACHE BOOL "" FORCE)
  set(TH_DEV_TOOLS OFF CACHE BOOL "" FORCE)
  set(TH_ENABLE_THPRAC OFF CACHE BOOL "" FORCE)
  set(TH_ENABLE_THCRAP OFF CACHE BOOL "" FORCE)
  set(TH_ENABLE_NETPLAY OFF CACHE BOOL "" FORCE)
  set(TH_ENABLE_MULTIPLAYER_GAMEPLAY OFF CACHE BOOL "" FORCE)
  if(TOUHOU_NATIVE_PORTS_TH6)
    add_subdirectory(third_party/eagler-touhou/ports/th06 th06-port)
  endif()
  if(TOUHOU_NATIVE_PORTS_TH7)
    add_subdirectory(third_party/eagler-touhou/ports/th07 th07-port)
  endif()
  if(TOUHOU_NATIVE_PORTS_TH9)
    add_subdirectory(third_party/eagler-touhou/ports/th09 th09-port)
  endif()
  if(TOUHOU_NATIVE_PORTS_TH12)
    add_subdirectory(third_party/eagler-touhou/ports/th12 th12-port)
  endif()
endif()
