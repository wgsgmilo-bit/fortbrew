cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "Vita toolchain" FORCE)
  endif()
endif()

project(fortbrew C)

include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "Fortbrew")
set(VITA_TITLEID "FBRW00001")
set(VITA_VERSION "01.00")

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -Wall -Wno-unused-function")

get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SRC "${ROOT}/src")

include_directories("${SRC}" "$ENV{VITASDK}/arm-vita-eabi/include/SDL2")

add_executable(fortbrew
  ${SRC}/api.c
  ${SRC}/fb.c
  ${SRC}/render.c
  ${SRC}/hero.c
  ${SRC}/audio.c
  ${SRC}/generated_audio.c
  ${SRC}/net.c
  ${SRC}/transport_posix.c
  ${SRC}/game.c
  ${SRC}/game_online.c
  ${SRC}/game_render.c
  ${SRC}/main_vita.c
)

target_link_libraries(fortbrew
  SDL2
  vitaGL
  stdc++
  vitashark
  mathneon
  SceShaccCg_stub
  SceKernelDmacMgr_stub
  SceShaccCgExt
  taihen_stub
  SceIme_stub
  SceGxm_stub
  SceDisplay_stub
  SceCtrl_stub
  SceAppMgr_stub
  SceAppUtil_stub
  SceAudio_stub
  SceAudioIn_stub
  SceSysmodule_stub
  SceIofilemgr_stub
  SceCommonDialog_stub
  SceTouch_stub
  SceHid_stub
  SceMotion_stub
  ScePower_stub
  SceProcessmgr_stub
  SceNet_stub
  SceNetCtl_stub
  m
)

vita_create_self(fortbrew.self fortbrew)

vita_create_vpk(fortbrew.vpk ${VITA_TITLEID} fortbrew.self
  VERSION ${VITA_VERSION}
  NAME "${VITA_APP_NAME}"
  FILE ${ROOT}/assets/icon/icon_128.png sce_sys/icon0.png
)
