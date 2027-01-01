# The Nintendo Switch: devkitPro's static FFmpeg, and the SDL3 that
# tools/switch/Dockerfile builds (docs/switch.md).
find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3-static)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED libavformat libavcodec libswresample libavutil)
add_library(Ffmpeg INTERFACE)
target_include_directories(Ffmpeg SYSTEM INTERFACE ${FFMPEG_STATIC_INCLUDE_DIRS})
target_link_libraries(Ffmpeg INTERFACE ${FFMPEG_STATIC_LDFLAGS})
set(HOMM3_PLATFORM_LIBRARIES SDL3::SDL3 Ffmpeg)
set(HOMM3_PLATFORM_SOURCES
  Switch/Overlay.cpp
  Switch/Profile.cpp
  Switch/Replace.cpp
  Switch/System.cpp
  Sdl3/PixelArt.cpp
  Desktop/Flow.cpp
  Desktop/Writer.cpp)
set(HOMM3_PLATFORM_CXX -DHOMM3_PIXEL_ART)
set(HOMM3_PLATFORM_GAME_CXX "")
# System.cpp has these.
set(HOMM3_PLATFORM_GAME_LINK
  "LINKER:--wrap=main" "LINKER:--wrap=atexit" "LINKER:--wrap=exit" "LINKER:--wrap=_Exit" "LINKER:--wrap=rename"
  "LINKER:--wrap=SDL_ShowSimpleMessageBox")

add_compile_options("SHELL:-include \"${CMAKE_CURRENT_LIST_DIR}/NewlibNames.h\"")

# FFmpeg brings a zlib of its own into the same static program, so the
# game's functions get other names.
foreach(name
  _dist_code _length_code _tr_align _tr_flush_block _tr_init _tr_stored_block _tr_tally
  adler32 compress compress2 crc32 deflate deflateCopy deflateEnd deflateInit2_ deflateInit_
  deflateParams deflateReset deflateSetDictionary deflate_copyright get_crc_table gzclose
  gzdopen gzeof gzerror gzflush gzgetc gzgets gzopen gzprintf gzputc gzputs gzread gzrewind
  gzseek gzsetparams gztell gzwrite inflate inflateEnd inflateInit2_ inflateInit_
  inflateReset inflateSetDictionary inflateSync inflateSyncPoint inflate_blocks
  inflate_blocks_free inflate_blocks_new inflate_blocks_reset inflate_blocks_sync_point
  inflate_codes inflate_codes_free inflate_codes_new inflate_copyright inflate_fast
  inflate_flush inflate_mask inflate_set_dictionary inflate_trees_bits inflate_trees_dynamic
  inflate_trees_fixed uncompress zError z_errmsg zcalloc zcfree zlibVersion zlib_errno)
  target_compile_definitions(zlib PUBLIC ${name}=homm3_z_${name})
endforeach()

# homm3.nro, which the homebrew menu starts, and what the menu shows for it.
# Empty means the default.
set(HOMM3_TITLE "" CACHE STRING "Switch: the title in the homebrew menu (default: the game's name)")
set(HOMM3_ICON "" CACHE FILEPATH "Switch: the icon, a 256x256 baseline JPEG (default: libnx's)")

function(homm3_platform_program target name)
  set(title "${name}")
  if(NOT HOMM3_TITLE STREQUAL "")
    set(title "${HOMM3_TITLE}")
  endif()
  set(icon "${NX_DEFAULT_ICON}")
  if(NOT HOMM3_ICON STREQUAL "")
    set(icon "${HOMM3_ICON}")
    if(NOT EXISTS "${icon}")
      message(FATAL_ERROR "HOMM3_ICON: no such file: ${icon}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${icon}")
    # The start of a JPEG, and the frame header of a baseline one with
    # 8 bits, 256 rows, 256 columns and three components.
    file(READ "${icon}" bytes HEX)
    if(NOT bytes MATCHES "^ffd8ff.*ffc00011080100010003")
      message(FATAL_ERROR "HOMM3_ICON: not a 256x256 baseline colour JPEG: ${icon}")
    endif()
  endif()
  nx_generate_nacp(OUTPUT homm3.nacp NAME "${title}" AUTHOR "homm3-decomp" VERSION "0.1.0")
  nx_create_nro(${target} OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/homm3.nro"
    NACP homm3.nacp ICON "${icon}")
endfunction()
