cmake_minimum_required(VERSION 3.21)
project(TouhouPort LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-2.30.9)
  FetchContent_MakeAvailable(SDL2)

  FetchContent_Declare(lua
    URL https://www.lua.org/ftp/lua-5.4.7.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(lua)
  file(GLOB LUA_SRC ${lua_SOURCE_DIR}/src/*.c)
  list(FILTER LUA_SRC EXCLUDE REGEX ".*/(lua|luac|loslib|liolib|linit)\\.c$")
  add_library(lua_lib STATIC ${LUA_SRC})
  target_include_directories(lua_lib PUBLIC ${lua_SOURCE_DIR}/src)
else()
  find_package(SDL2 REQUIRED)
  find_package(Lua 5.4 REQUIRED)
endif()

set(STB_DIR ${CMAKE_SOURCE_DIR}/src)

set(SRC src/main.cpp src/pbg3.cpp)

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
