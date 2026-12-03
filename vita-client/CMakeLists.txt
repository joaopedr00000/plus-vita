cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "VitaSDK toolchain")
  else()
    message(FATAL_ERROR "Set VITASDK to the VitaSDK installation directory")
  endif()
endif()

project(plus_vita_smoke C)
option(PLUS_VITA_RELEASE_CANDIDATE "Build the anonymous distribution profile" OFF)
option(PLUS_VITA_PS5_EXPERIMENTAL "Manual datacenter picker and experimental PS5 cloud H.264" OFF)
option(PLUS_VITA_BETA1 "Build the separately identified PS5 Cloud beta" OFF)
option(PLUS_VITA_BETA2 "Build Beta 2 with experimental QR pairing" OFF)
option(PLUS_VITA_BETA3 "Build adaptive streaming beta" OFF)
option(PLUS_VITA_FINAL_001 "Package the tested r3 profile as v0.0.1" OFF)
option(PLUS_VITA_FINAL_002 "Package the VitaPlus visual update as v0.0.2" OFF)
option(PLUS_VITA_FINAL_003 "Package VitaPlus privacy and regional policy update as v0.0.3" OFF)
option(PLUS_VITA_FINAL_004 "Package VitaPlus search and latency update as v0.0.4" OFF)
option(PLUS_VITA_FINAL_005 "Package VitaPlus library update as v0.0.5" OFF)
option(PLUS_VITA_FINAL_005_2 "Package VitaPlus reference layout as v0.0.5-2" OFF)
option(PLUS_VITA_FINAL_010 "Package VitaPlus v0.1.0" OFF)
option(PLUS_VITA_TEST_006_B4 "Package VitaPlus v0.0.6 B4 public beta" OFF)
option(PLUS_VITA_FINAL_007 "Package VitaPlus v0.0.7 stable with direct updater" OFF)
option(PLUS_VITA_TEST_007_B1 "Package VitaPlus v0.0.7 B1 audio stability" OFF)
option(PLUS_VITA_TEST_007_B2 "Package VitaPlus v0.0.7 B2 interruption recovery" OFF)
option(PLUS_VITA_TEST_007_B3 "Package VitaPlus v0.0.7 B3 audio continuity and PS5 discovery" OFF)
option(PLUS_VITA_TEST_007_B4 "Package VitaPlus v0.0.7 B4 Portal AVC experiment" OFF)
option(PLUS_VITA_TEST_007_B5 "Package VitaPlus v0.0.7 B5 Portal authorization diagnostics" OFF)
option(PLUS_VITA_TEST_007_B6 "Package VitaPlus v0.0.7 B6 media recovery" OFF)
option(PLUS_VITA_TEST_007_B8 "Package VitaPlus v0.0.7 B8 touchpad and motion" OFF)
option(PLUS_VITA_TEST_007_B9 "Build isolated PS5 codec experiment" OFF)
option(PLUS_VITA_TEST_007_B10 "Experimental HEVC GXM renderer" OFF)
if(PLUS_VITA_TEST_007_B10)
  if(NOT PLUS_VITA_TEST_007_B9)
    message(FATAL_ERROR "B10 requires B9")
  endif()
  enable_language(CXX)
endif()
option(PLUS_VITA_HEVC_REQUEST "Request PS5 HEVC rather than experimental AVC" OFF)
set(PLUS_VITA_FFMPEG_ROOT "" CACHE PATH "Static Vita FFmpeg HEVC install")
set(PLUS_VITA_HEVC OFF)
if(PLUS_VITA_TEST_007_B9)
  if(NOT PLUS_VITA_TEST_007_B8 OR NOT PLUS_VITA_PS5_EXPERIMENTAL)
    message(FATAL_ERROR "B9 requires B8 graphical experimental PS5 profile")
  endif()
  if(NOT EXISTS "${PLUS_VITA_FFMPEG_ROOT}/lib/libavcodec.a" OR
     NOT EXISTS "${PLUS_VITA_FFMPEG_ROOT}/lib/libavutil.a" OR
     NOT EXISTS "${PLUS_VITA_FFMPEG_ROOT}/lib/libswscale.a")
    message(FATAL_ERROR "B9 requires isolated static FFmpeg build")
  endif()
  set(PLUS_VITA_HEVC ON)
elseif(PLUS_VITA_HEVC_REQUEST)
  message(FATAL_ERROR "HEVC request is B9-only")
endif()
set(PLUS_VITA_CURL_ROOT "" CACHE PATH "Isolated Vita libcurl built with Mbed TLS")
set(PLUS_VITA_RELEASE_VERSION "v000" CACHE STRING "Distribution version (v000 or v002)")
if(NOT PLUS_VITA_RELEASE_VERSION MATCHES "^(v000|v002)$")
  message(FATAL_ERROR "Unsupported Plus-Vita distribution version")
endif()
if(PLUS_VITA_RELEASE_CANDIDATE)
  get_filename_component(PLUS_VITA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
  file(TO_CMAKE_PATH "$ENV{VITASDK}" PLUS_VITA_PUBLIC_SDK_ROOT)
  add_compile_options(
    "-ffile-prefix-map=${PLUS_VITA_SOURCE_ROOT}=/source"
    "-fmacro-prefix-map=${PLUS_VITA_SOURCE_ROOT}=/source"
    "-ffile-prefix-map=${PLUS_VITA_PUBLIC_SDK_ROOT}=/vitasdk"
    "-fmacro-prefix-map=${PLUS_VITA_PUBLIC_SDK_ROOT}=/vitasdk")
endif()

set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_DISABLE_INTRINSICS ON CACHE BOOL "" FORCE)
set(OPUS_FIXED_POINT ON CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../external/opus-1.6.1" opus)

include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

option(PLUS_VITA_DIAGNOSTIC_APP "Launch the historical diagnostic/test interface" OFF)
option(PLUS_VITA_PS3_STARTUP_SAMPLE "Collect PS3 stream samples from graphical Play" OFF)
option(PLUS_VITA_PS3_REPLAY "Replay the private audited PS3 sample on Vita" OFF)
option(PLUS_VITA_PS3_LIVE "Build the v001 graphical PS3 playback candidate" OFF)
option(PLUS_VITA_FONT_COMPARISON "Include the synthetic PVF/FreeType comparison screen" OFF)
option(PLUS_VITA_FONT_DEFAULT_FREETYPE "Use the Vita-tested B font on normal graphical screens" ON)
if(PLUS_VITA_DIAGNOSTIC_APP)
  set(VITA_APP_NAME "plus-vita smoke")
  set(PLUS_VITA_ENTRY_SOURCE src/main.c src/app/utf8.c)
else()
  set(VITA_APP_NAME "Plus Vita")
  set(PLUS_VITA_ENTRY_SOURCE src/app/main.c src/app/app.c src/app/utf8.c src/app/text.c src/app/font_vita.c src/app/render.c src/app/branding.c src/app/ui_flow.c src/app/attempt_log.c src/app/ui_vita.c src/app/account_vita.c src/app/play_vita.c src/app/covers.c src/platform/storage_migration.c src/platform/updater_vita.c src/platform/update_package.c src/platform/cover_image.c src/platform/cover_download.c src/platform/cover_resolve.c)
endif()
set(VITA_TITLEID "PLVT00001")
set(VITA_VERSION "00.01")
set(PLUS_VITA_PUBLIC_VERSION "00.01")
if(PLUS_VITA_RELEASE_CANDIDATE)
  set(VITA_APP_NAME "Plus-Vita")
  set(VITA_VERSION "00.11")
  set(PLUS_VITA_PUBLIC_VERSION "${PLUS_VITA_RELEASE_VERSION}")
  if(PLUS_VITA_RELEASE_VERSION STREQUAL "v002")
    set(VITA_VERSION "00.13")
    set(PLUS_VITA_RELEASE_PS3 ON)
  endif()
endif()
if(PLUS_VITA_BETA1)
  if(NOT PLUS_VITA_RELEASE_CANDIDATE OR NOT PLUS_VITA_PS5_EXPERIMENTAL OR NOT PLUS_VITA_RELEASE_VERSION STREQUAL "v002")
    message(FATAL_ERROR "Beta1 requires the v002 release profile and experimental PS5 Cloud")
  endif()
  set(VITA_APP_NAME "Plus-Vita Beta 1")
  set(VITA_TITLEID "PLVTB0001")
  set(VITA_VERSION "00.14")
  set(PLUS_VITA_PUBLIC_VERSION "v0.1.0-beta.1")
endif()
if(PLUS_VITA_BETA2)
  if(NOT PLUS_VITA_BETA1 OR PLUS_VITA_DIAGNOSTIC_APP OR PLUS_VITA_FONT_COMPARISON)
    message(FATAL_ERROR "Beta2 requires graphical beta profile")
  endif()
  set(VITA_APP_NAME "Plus-Vita Beta 2")
  set(VITA_VERSION "00.15")
  set(PLUS_VITA_PUBLIC_VERSION "v0.1.0-beta.2")
endif()
if(PLUS_VITA_BETA3)
  if(NOT PLUS_VITA_BETA2 OR PLUS_VITA_PS3_STARTUP_SAMPLE OR PLUS_VITA_PS3_REPLAY OR PLUS_VITA_PS3_LIVE)
    message(FATAL_ERROR "Beta3 requires Beta2 graphical release profile")
  endif()
  set(VITA_APP_NAME "Plus-Vita Beta 3")
  set(VITA_VERSION "00.16")
  set(PLUS_VITA_PUBLIC_VERSION "v0.1.0-beta.3")
endif()
if(PLUS_VITA_FINAL_001)
  if(NOT PLUS_VITA_BETA3)
    message(FATAL_ERROR "v0.0.1 requires the tested catalogue-r3 profile")
  endif()
  # Preserve the installed beta title ID and use a monotonic Vita APP_VER.
  set(VITA_APP_NAME "VitaPlus")
  set(VITA_VERSION "00.17")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.1")
endif()
if(PLUS_VITA_FINAL_002)
  if(NOT PLUS_VITA_FINAL_001)
    message(FATAL_ERROR "v0.0.2 requires the existing final profile")
  endif()
  set(VITA_APP_NAME "VitaPlus")
  set(VITA_VERSION "00.18")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.2")
endif()
if(PLUS_VITA_FINAL_003)
  if(NOT PLUS_VITA_FINAL_002)
    message(FATAL_ERROR "v0.0.3 requires the VitaPlus final profile")
  endif()
  set(VITA_VERSION "00.19")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.3")
endif()
if(PLUS_VITA_FINAL_004)
  if(NOT PLUS_VITA_FINAL_003)
    message(FATAL_ERROR "v0.0.4 requires the VitaPlus v0.0.3 profile")
  endif()
  set(VITA_VERSION "00.20")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.4")
endif()
if(PLUS_VITA_FINAL_005)
  if(NOT PLUS_VITA_FINAL_004)
    message(FATAL_ERROR "v0.0.5 requires the VitaPlus v0.0.4 profile")
  endif()
  set(VITA_VERSION "00.21")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.5")
endif()
if(PLUS_VITA_FINAL_005_2)
  if(NOT PLUS_VITA_FINAL_005)
    message(FATAL_ERROR "v0.0.5-2 requires the v0.0.5 profile")
  endif()
  set(VITA_VERSION "00.22")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.5-2")
endif()
if(PLUS_VITA_FINAL_010)
  if(NOT PLUS_VITA_FINAL_005_2)
    message(FATAL_ERROR "v0.1.0 requires the v0.0.5-2 profile")
  endif()
  set(VITA_VERSION "01.00")
  set(PLUS_VITA_PUBLIC_VERSION "v0.1.0")
endif()
if(PLUS_VITA_TEST_006_B4)
  if(NOT PLUS_VITA_FINAL_005_2 OR PLUS_VITA_FINAL_010)
    message(FATAL_ERROR "v0.0.6 B4 requires the v0.0.5-2 profile and excludes v0.1.0")
  endif()
  set(VITA_VERSION "00.31")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.6-b4")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.6 B4")
endif()
if(PLUS_VITA_FINAL_007)
  if(NOT PLUS_VITA_FINAL_005_2 OR PLUS_VITA_FINAL_010 OR PLUS_VITA_TEST_006_B4)
    message(FATAL_ERROR "v0.0.7 requires the v0.0.5-2 profile, without other final overrides")
  endif()
  set(VITA_VERSION "00.34")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.7")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.7")
endif()
if(PLUS_VITA_TEST_007_B1)
  if(NOT PLUS_VITA_FINAL_007)
    message(FATAL_ERROR "v0.0.7 B1 requires 0.0.7 profile")
  endif()
  set(VITA_VERSION "00.35")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b1")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B1")
endif()
if(PLUS_VITA_TEST_007_B2)
  if(NOT PLUS_VITA_FINAL_007 OR PLUS_VITA_TEST_007_B1)
    message(FATAL_ERROR "v0.0.7 B2 requires 0.0.7 profile without B1 override")
  endif()
  set(VITA_VERSION "00.36")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b2")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B2")
endif()
if(PLUS_VITA_TEST_007_B3)
  if(NOT PLUS_VITA_FINAL_007 OR PLUS_VITA_TEST_007_B1 OR PLUS_VITA_TEST_007_B2)
    message(FATAL_ERROR "v0.0.7 B3 requires 0.0.7 profile without prior beta overrides")
  endif()
  set(VITA_VERSION "00.37")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b3")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B3")
endif()
if(PLUS_VITA_TEST_007_B4)
  if(NOT PLUS_VITA_FINAL_007 OR PLUS_VITA_TEST_007_B1 OR PLUS_VITA_TEST_007_B2 OR PLUS_VITA_TEST_007_B3)
    message(FATAL_ERROR "v0.0.7 B4 requires 0.0.7 profile without prior beta overrides")
  endif()
  set(VITA_VERSION "00.38")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b4")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B4")
endif()
if(PLUS_VITA_TEST_007_B5)
  if(NOT PLUS_VITA_FINAL_007 OR PLUS_VITA_TEST_007_B1 OR PLUS_VITA_TEST_007_B2 OR PLUS_VITA_TEST_007_B3 OR PLUS_VITA_TEST_007_B4)
    message(FATAL_ERROR "v0.0.7 B5 requires 0.0.7 profile without prior beta overrides")
  endif()
  set(VITA_VERSION "00.39")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b5")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B5")
endif()
if(PLUS_VITA_TEST_007_B6)
  if(NOT PLUS_VITA_FINAL_007 OR PLUS_VITA_TEST_007_B1 OR PLUS_VITA_TEST_007_B2 OR PLUS_VITA_TEST_007_B3 OR PLUS_VITA_TEST_007_B4 OR PLUS_VITA_TEST_007_B5)
    message(FATAL_ERROR "v0.0.7 B6 requires 0.0.7 profile without prior beta overrides")
  endif()
  set(VITA_VERSION "00.40")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b6")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B6")
endif()
if(PLUS_VITA_TEST_007_B8)
  if(NOT PLUS_VITA_FINAL_007 OR PLUS_VITA_TEST_007_B1 OR PLUS_VITA_TEST_007_B2 OR PLUS_VITA_TEST_007_B3 OR PLUS_VITA_TEST_007_B4 OR PLUS_VITA_TEST_007_B5 OR PLUS_VITA_TEST_007_B6)
    message(FATAL_ERROR "v0.0.7 B8 requires 0.0.7 profile without prior beta overrides")
  endif()
  set(VITA_VERSION "00.42")
  set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b8")
  set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B8")
endif()
if(PLUS_VITA_TEST_007_B9)
  set(VITA_VERSION "00.45")
  if(PLUS_VITA_HEVC_REQUEST)
    set(VITA_APP_NAME "VitaPlus B9 HEVC")
    set(VITA_TITLEID "PVPS5H009")
    set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b9-hevc-auth3")
    set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B9 HEVC A3")
  else()
    set(VITA_APP_NAME "VitaPlus B9 AVC")
    set(VITA_TITLEID "PVPS5A009")
    set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b9-avc-auth3")
    set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B9 AVC A3")
  endif()
endif()
if(PLUS_VITA_TEST_007_B10)
  set(VITA_VERSION "00.47")
  if(PLUS_VITA_HEVC_REQUEST)
    set(VITA_VERSION "00.50")
    set(VITA_APP_NAME "VitaPlus B11.3 HEVC")
    set(VITA_TITLEID "PVPS5H011")
    set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b11.3-hevc")
    set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B11.3 HEVC")
  else()
    set(VITA_APP_NAME "VitaPlus B11 AVC")
    set(VITA_TITLEID "PVPS5A011")
    set(PLUS_VITA_PUBLIC_VERSION "v0.0.7-b11-avc")
    set(PLUS_VITA_DISPLAY_VERSION "0.0.7 B11 AVC")
  endif()
endif()
option(PLUS_VITA_PORTAL_LAB "Standalone Portal interoperability laboratory" OFF)
if(PLUS_VITA_PORTAL_LAB)
  if(NOT PLUS_VITA_TEST_007_B10 OR NOT PLUS_VITA_HEVC_REQUEST OR NOT PLUS_VITA_BETA3 OR NOT PLUS_VITA_FINAL_002)
    message(FATAL_ERROR "Portal Lab requires B11 HEVC, LAN QR and account vault")
  endif()
  set(VITA_APP_NAME "VitaPlus Portal Lab")
  set(VITA_TITLEID "PVPRTL001")
  set(VITA_VERSION "00.02")
  set(PLUS_VITA_PUBLIC_VERSION "portal-lab-0.2")
  set(PLUS_VITA_DISPLAY_VERSION "Portal Lab 0.2")
endif()
if(PLUS_VITA_PS3_STARTUP_SAMPLE)
  set(VITA_APP_NAME "Plus-Vita PS3 Test")
  set(VITA_TITLEID "PLVTPS352")
endif()
if(PLUS_VITA_PS3_REPLAY)
  if(PLUS_VITA_PS3_STARTUP_SAMPLE)
    message(FATAL_ERROR "Choose one PS3 test mode")
  endif()
  set(VITA_APP_NAME "Plus-Vita PS3 Replay")
  set(VITA_TITLEID "PLVTPS353")
  set(PLUS_VITA_ENTRY_SOURCE src/app/replay_main.c)
endif()
if(PLUS_VITA_PS3_LIVE)
  if(PLUS_VITA_PS3_STARTUP_SAMPLE OR PLUS_VITA_PS3_REPLAY OR PLUS_VITA_DIAGNOSTIC_APP)
    message(FATAL_ERROR "The PS3 playback candidate requires the graphical app")
  endif()
  set(VITA_APP_NAME "Plus-Vita PS3 Play")
  set(VITA_TITLEID "PLVTPS354")
  set(VITA_VERSION "00.02")
  set(PLUS_VITA_PUBLIC_VERSION "v001")
endif()
set(PLUS_VITA_TLS_PROBE_URL "" CACHE STRING
  "Optional controlled HTTPS URL for the physical certificate-rejection test")
set(PLUS_VITA_TLS_TRUSTED_CA_FILE "" CACHE FILEPATH
  "Optional DER test CA packaged for the controlled trusted-HTTPS test")
set(PLUS_VITA_PUBLIC_HTTPS_URL "" CACHE STRING
  "Optional credential-free public HTTPS URL for a system-trust test")
set(PLUS_VITA_POST_ECHO_URL "" CACHE STRING
  "Optional controlled LAN URL for a physical POST echo test")
option(PLUS_VITA_PUBLIC_APOLLO_TEST
  "Enable the explicitly authorized credential-free public Apollo GET test" OFF)
if(PLUS_VITA_DIAGNOSTIC_APP)
  set(PLUS_VITA_STREAM_DEFAULT OFF)
else()
  set(PLUS_VITA_STREAM_DEFAULT ON)
endif()
option(PLUS_VITA_INPUT_WORKER "Use accepted independent 4ms input sampling" ${PLUS_VITA_STREAM_DEFAULT})
option(PLUS_VITA_DEFERRED_LOG "Use accepted deferred streaming diagnostics" ${PLUS_VITA_STREAM_DEFAULT})
include("${CMAKE_CURRENT_LIST_DIR}/cmake/release_profile.cmake")
if(NOT PLUS_VITA_DIAGNOSTIC_APP AND (NOT PLUS_VITA_INPUT_WORKER OR NOT PLUS_VITA_DEFERRED_LOG))
  message(FATAL_ERROR "The graphical player requires the accepted input-worker/deferred-log stream profile")
endif()
if(PLUS_VITA_INPUT_WORKER AND PLUS_VITA_DEFERRED_LOG)
  # The combined D profile was accepted on Vita. A graphical player still
  # needs its own Play/stop and longer-session hardware validation.
  message(STATUS "Accepted combined input-worker/deferred-log stream profile")
endif()

set(PYLUX_ROOT "${CMAKE_CURRENT_LIST_DIR}/../external/pylux")
set(NANOPB_ROOT "${PYLUX_ROOT}/third-party/nanopb")
set(JSONC_ROOT "${CMAKE_CURRENT_LIST_DIR}/../external/json-c")
set(VITASDK_COMMON "$ENV{VITASDK}/share/gcc-arm-vita-eabi/samples/common")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/video_fec_backend.cmake")
if(NOT EXISTS "${PYLUX_ROOT}/lib/src/base64.c")
  message(FATAL_ERROR "Pylux submodule is missing; run: git submodule update --init --recursive")
endif()
if(NOT EXISTS "${NANOPB_ROOT}/pb_encode.c")
  message(FATAL_ERROR "Pylux nanopb submodule is missing; run: git submodule update --init --recursive")
endif()
if(NOT EXISTS "${JSONC_ROOT}/json_object.c")
  message(FATAL_ERROR "json-c submodule is missing; run: git submodule update --init --recursive")
endif()

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
set(BUILD_APPS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(DISABLE_WERROR ON CACHE BOOL "" FORCE)
set(DISABLE_THREAD_LOCAL_STORAGE ON CACHE BOOL "" FORCE)
set(DISABLE_EXTRA_LIBS ON CACHE BOOL "" FORCE)
set(DISABLE_STATIC_FPIC ON CACHE BOOL "" FORCE)
# VitaSDK/newlib exposes these, but json-c only probes several of them when
# CMake's target platform is classified as UNIX. The Vita toolchain is Generic.
set(HAVE_SNPRINTF 1 CACHE INTERNAL "VitaSDK provides snprintf" FORCE)
set(HAVE_VASPRINTF 1 CACHE INTERNAL "VitaSDK provides vasprintf" FORCE)
set(HAVE_DECL_INFINITY 1 CACHE INTERNAL "VitaSDK provides INFINITY" FORCE)
set(HAVE_DECL_ISINF 1 CACHE INTERNAL "VitaSDK provides isinf" FORCE)
set(HAVE_DECL_ISNAN 1 CACHE INTERNAL "VitaSDK provides isnan" FORCE)
set(HAVE_DECL_NAN 1 CACHE INTERNAL "VitaSDK provides NAN" FORCE)
add_subdirectory("${JSONC_ROOT}" "${CMAKE_BINARY_DIR}/json-c" EXCLUDE_FROM_ALL)

# Generate a local, build-only Takion copy with complete error propagation.
# The upstream function can clean up a failed stop-pipe/read/thread operation
# while accidentally returning success, which makes the caller close an
# object that was never fully initialized. Keep every worker on Chiaki's
# pthread abstraction so creation and cleanup use one consistent thread API.
set(PLUS_VITA_TAKION_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/takion_vita.c")
file(READ "${PYLUX_ROOT}/lib/src/takion.c" PLUS_VITA_TAKION_TEXT)
set(PLUS_VITA_TAKION_STOP_PIPE_OLD [=[
		CHIAKI_LOGE(takion->log, "Takion failed to create stop pipe");
		goto error_seq_num_local_mutex;
]=])
set(PLUS_VITA_TAKION_STOP_PIPE_NEW [=[
		CHIAKI_LOGE(takion->log, "Takion failed to create stop pipe: %s (%d)", chiaki_error_string(err), (int)err);
		ret = err;
		goto error_seq_num_local_mutex;
]=])
string(FIND "${PLUS_VITA_TAKION_TEXT}" "${PLUS_VITA_TAKION_STOP_PIPE_OLD}" PLUS_VITA_TAKION_STOP_PIPE_POS)
if(PLUS_VITA_TAKION_STOP_PIPE_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Takion stop-pipe error patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_TAKION_STOP_PIPE_OLD}" "${PLUS_VITA_TAKION_STOP_PIPE_NEW}"
  PLUS_VITA_TAKION_TEXT "${PLUS_VITA_TAKION_TEXT}")

set(PLUS_VITA_TAKION_EXTRA_READ_OLD [=[
			CHIAKI_LOGE(takion->log, "Takion had problem reading extra messages from socket using PSN Connection with error: " CHIAKI_SOCKET_ERROR_FMT, CHIAKI_SOCKET_ERROR_VALUE);
			goto error_sock;
]=])
set(PLUS_VITA_TAKION_EXTRA_READ_NEW [=[
			CHIAKI_LOGE(takion->log, "Takion had problem reading extra messages from socket using PSN Connection: %s (%d)", chiaki_error_string(err), (int)err);
			ret = err;
			goto error_sock;
]=])
string(FIND "${PLUS_VITA_TAKION_TEXT}" "${PLUS_VITA_TAKION_EXTRA_READ_OLD}" PLUS_VITA_TAKION_EXTRA_READ_POS)
if(PLUS_VITA_TAKION_EXTRA_READ_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Takion socket-read error patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_TAKION_EXTRA_READ_OLD}" "${PLUS_VITA_TAKION_EXTRA_READ_NEW}"
  PLUS_VITA_TAKION_TEXT "${PLUS_VITA_TAKION_TEXT}")

set(PLUS_VITA_TAKION_CONNECT_RESULT_OLD [=[
		if(r != CHIAKI_ERR_SUCCESS)
		{
			ret = err;
			goto error_sock;
		}
]=])
set(PLUS_VITA_TAKION_CONNECT_RESULT_NEW [=[
		if(r != 0)
		{
			CHIAKI_LOGE(takion->log, "Takion connect returned an unexpected result: %d", r);
			ret = CHIAKI_ERR_NETWORK;
			goto error_sock;
		}
]=])
string(FIND "${PLUS_VITA_TAKION_TEXT}" "${PLUS_VITA_TAKION_CONNECT_RESULT_OLD}" PLUS_VITA_TAKION_CONNECT_RESULT_POS)
if(PLUS_VITA_TAKION_CONNECT_RESULT_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Takion connect-result patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_TAKION_CONNECT_RESULT_OLD}" "${PLUS_VITA_TAKION_CONNECT_RESULT_NEW}"
  PLUS_VITA_TAKION_TEXT "${PLUS_VITA_TAKION_TEXT}")

set(PLUS_VITA_TAKION_OLD [=[
	err = chiaki_thread_create(&takion->thread, takion_thread_func, takion);

	chiaki_thread_set_name(&takion->thread, "Chiaki Takion");
]=])
set(PLUS_VITA_TAKION_NEW [=[
	err = chiaki_thread_create(&takion->thread, takion_thread_func, takion);
	if(err != CHIAKI_ERR_SUCCESS)
	{
		CHIAKI_LOGE(takion->log, "Takion failed to create worker thread: %s (%d)", chiaki_error_string(err), (int)err);
		ret = err;
		goto error_sock;
	}

	chiaki_thread_set_name(&takion->thread, "Chiaki Takion");
]=])
string(FIND "${PLUS_VITA_TAKION_TEXT}" "${PLUS_VITA_TAKION_OLD}" PLUS_VITA_TAKION_PATCH_POS)
if(PLUS_VITA_TAKION_PATCH_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Takion thread-create patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_TAKION_OLD}" "${PLUS_VITA_TAKION_NEW}"
  PLUS_VITA_TAKION_TEXT "${PLUS_VITA_TAKION_TEXT}")

string(REPLACE "#include <chiaki/takion.h>"
  "#include <chiaki/takion.h>\n#include \"socket_vita.h\""
  PLUS_VITA_TAKION_TEXT "${PLUS_VITA_TAKION_TEXT}")
set(PLUS_VITA_TAKION_SOCKET_OLD [=[
		takion->sock = socket(info->sa->sa_family, SOCK_DGRAM, IPPROTO_UDP);
]=])
set(PLUS_VITA_TAKION_SOCKET_NEW [=[
		takion->sock = plus_vita_socket_open("plus-vita-takion", info->sa->sa_family, SOCK_DGRAM, IPPROTO_UDP);
		if(!CHIAKI_SOCKET_IS_INVALID(takion->sock))
			CHIAKI_LOGI(takion->log, "Takion UDP socket created");
]=])
string(FIND "${PLUS_VITA_TAKION_TEXT}" "${PLUS_VITA_TAKION_SOCKET_OLD}" PLUS_VITA_TAKION_SOCKET_POS)
if(PLUS_VITA_TAKION_SOCKET_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Takion UDP socket patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_TAKION_SOCKET_OLD}" "${PLUS_VITA_TAKION_SOCKET_NEW}"
  PLUS_VITA_TAKION_TEXT "${PLUS_VITA_TAKION_TEXT}")
set(PLUS_VITA_TAKION_SOCKET_LOG_OLD [=[
			CHIAKI_LOGE(takion->log, "Takion failed to create socket");
]=])
set(PLUS_VITA_TAKION_SOCKET_LOG_NEW [=[
			CHIAKI_LOGE(takion->log, "Takion failed to create socket: native=0x%08x net_errno=%d errno=%d",
				(unsigned int)plus_vita_socket_last_native_result(), plus_vita_socket_last_net_errno(), errno);
]=])
string(FIND "${PLUS_VITA_TAKION_TEXT}" "${PLUS_VITA_TAKION_SOCKET_LOG_OLD}" PLUS_VITA_TAKION_SOCKET_LOG_POS)
if(PLUS_VITA_TAKION_SOCKET_LOG_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Takion UDP socket log patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_TAKION_SOCKET_LOG_OLD}" "${PLUS_VITA_TAKION_SOCKET_LOG_NEW}"
  PLUS_VITA_TAKION_TEXT "${PLUS_VITA_TAKION_TEXT}")

# Vita's SceNet can reject Takion's normal 4 MiB receive buffer even when the
# global network pool is large enough. Keep the protocol's advertised window,
# but progressively reduce only the local kernel buffer until SceNet accepts
# it. Datacenter probes exchange tiny packets, and the selected value is logged
# so later streaming work can tune it independently.
set(PLUS_VITA_TAKION_RCVBUF_OLD [=[
		const int rcvbuf_val = takion->a_rwnd;
		int r = setsockopt(takion->sock, SOL_SOCKET, SO_RCVBUF, (const CHIAKI_SOCKET_BUF_TYPE)&rcvbuf_val, sizeof(rcvbuf_val));
]=])
set(PLUS_VITA_TAKION_RCVBUF_NEW [=[
		int rcvbuf_val = takion->a_rwnd;
		int r = setsockopt(takion->sock, SOL_SOCKET, SO_RCVBUF, (const CHIAKI_SOCKET_BUF_TYPE)&rcvbuf_val, sizeof(rcvbuf_val));
		if(r < 0 && errno == ENOBUFS)
		{
			static const int vita_rcvbuf_fallbacks[] = {
				2 * 1024 * 1024, 1024 * 1024, 512 * 1024,
				256 * 1024, 128 * 1024, 64 * 1024
			};
			for(size_t i = 0; i < sizeof(vita_rcvbuf_fallbacks) / sizeof(vita_rcvbuf_fallbacks[0]); i++)
			{
				rcvbuf_val = vita_rcvbuf_fallbacks[i];
				r = setsockopt(takion->sock, SOL_SOCKET, SO_RCVBUF,
					(const CHIAKI_SOCKET_BUF_TYPE)&rcvbuf_val, sizeof(rcvbuf_val));
				if(r == 0 || errno != ENOBUFS)
					break;
			}
		}
		if(r == 0)
			CHIAKI_LOGI(takion->log, "Takion SO_RCVBUF requested=%u selected=%d", takion->a_rwnd, rcvbuf_val);
]=])
string(FIND "${PLUS_VITA_TAKION_TEXT}" "${PLUS_VITA_TAKION_RCVBUF_OLD}" PLUS_VITA_TAKION_RCVBUF_POS)
if(PLUS_VITA_TAKION_RCVBUF_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Takion receive-buffer patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_TAKION_RCVBUF_OLD}" "${PLUS_VITA_TAKION_RCVBUF_NEW}"
  PLUS_VITA_TAKION_TEXT "${PLUS_VITA_TAKION_TEXT}")
file(WRITE "${PLUS_VITA_TAKION_SOURCE}" "${PLUS_VITA_TAKION_TEXT}")
# Backport chiaki-ng 727917c000: retired queue entries must never be reused
# after the drop callback frees their payload.
set(PLUS_VITA_REORDER_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/reorderqueue_vita.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PYLUX_ROOT}/lib/src/reorderqueue.c")
file(READ "${PYLUX_ROOT}/lib/src/reorderqueue.c" PV_REORDER_TEXT)
set(PV_REORDER_OLD [=[
		queue->drop_cb(seq_num, entry->user, queue->drop_cb_user);

	// reduce count if necessary]=])
set(PV_REORDER_NEW [=[
		queue->drop_cb(seq_num, entry->user, queue->drop_cb_user);
	entry->set = false;
	entry->user = NULL;

	// reduce count if necessary]=])
string(FIND "${PV_REORDER_TEXT}" "${PV_REORDER_OLD}" PV_REORDER_POS)
if(PV_REORDER_POS EQUAL -1)
  message(FATAL_ERROR "Pylux reorder drop backport point not found")
endif()
string(REPLACE "${PV_REORDER_OLD}" "${PV_REORDER_NEW}" PV_REORDER_TEXT "${PV_REORDER_TEXT}")
file(WRITE "${PLUS_VITA_REORDER_SOURCE}" "${PV_REORDER_TEXT}")

# Vita's pthread condition variables use CLOCK_REALTIME for absolute deadlines.
# Requesting CLOCK_MONOTONIC is accepted by the compatibility layer but the
# resulting timed wait is still interpreted as real time, causing an immediate
# timeout. Generate a Vita-only Chiaki thread implementation with one consistent
# clock for condition waits and timed joins.
set(PLUS_VITA_THREAD_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/thread_vita.c")
file(READ "${PYLUX_ROOT}/lib/src/thread.c" PLUS_VITA_THREAD_TEXT)
string(REPLACE "#if !__APPLE__\n\tr = pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);"
  "#if !__APPLE__ && !defined(__vita__)\n\tr = pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);"
  PLUS_VITA_THREAD_TEXT "${PLUS_VITA_THREAD_TEXT}")
string(REPLACE "clock_gettime(CLOCK_MONOTONIC, timeout);"
  "clock_gettime(CLOCK_REALTIME, timeout);"
  PLUS_VITA_THREAD_TEXT "${PLUS_VITA_THREAD_TEXT}")
string(REPLACE "#if !__APPLE__ && !__SWITCH__"
  "#if !__APPLE__ && !__SWITCH__ && !defined(__vita__)"
  PLUS_VITA_THREAD_TEXT "${PLUS_VITA_THREAD_TEXT}")
file(WRITE "${PLUS_VITA_THREAD_SOURCE}" "${PLUS_VITA_THREAD_TEXT}")

# Pylux currently targets the Mbed TLS 2.x multipart GCM signature. VitaSDK
# ships Mbed TLS 3.x, whose one-shot crypt_and_tag call performs the complete
# GMAC operation and whose context members require the documented compatibility
# opt-in. Keep this adaptation build-local.
set(PLUS_VITA_GKCRYPT_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/gkcrypt_vita.c")
file(READ "${PYLUX_ROOT}/lib/src/gkcrypt.c" PLUS_VITA_GKCRYPT_TEXT)
set(PLUS_VITA_GKCRYPT_START_OLD [=[
	// encrypt without additional data
	if(mbedtls_gcm_starts(&actx, MBEDTLS_GCM_ENCRYPT, iv, CHIAKI_GKCRYPT_BLOCK_SIZE, NULL, 0) != 0)
	{
		mbedtls_gcm_free(&actx);
		return CHIAKI_ERR_UNKNOWN;
	}
]=])
string(FIND "${PLUS_VITA_GKCRYPT_TEXT}" "${PLUS_VITA_GKCRYPT_START_OLD}" PLUS_VITA_GKCRYPT_START_POS)
if(PLUS_VITA_GKCRYPT_START_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Mbed TLS 3 GKCrypt patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_GKCRYPT_START_OLD}" ""
  PLUS_VITA_GKCRYPT_TEXT "${PLUS_VITA_GKCRYPT_TEXT}")
file(WRITE "${PLUS_VITA_GKCRYPT_SOURCE}" "${PLUS_VITA_GKCRYPT_TEXT}")

# Mbed TLS 3 stores the software ECDH implementation in a tagged context
# rather than exposing the legacy fields at the top level. Generate a local
# source adaptation while retaining the upstream API and P-256 behavior.
set(PLUS_VITA_ECDH_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/ecdh_vita.c")
file(READ "${PYLUX_ROOT}/lib/src/ecdh.c" PLUS_VITA_ECDH_TEXT)
string(REPLACE "mbedtls_ecp_group_load(&ecdh->ctx.grp, MBEDTLS_ECP_DP_SECP256K1)"
  "mbedtls_ecdh_setup(&ecdh->ctx, MBEDTLS_ECP_DP_SECP256K1)"
  PLUS_VITA_ECDH_TEXT "${PLUS_VITA_ECDH_TEXT}")
string(REPLACE "mbedtls_ecp_group_load(&ecdh->ctx.grp, MBEDTLS_ECP_DP_SECP256R1)"
  "mbedtls_ecdh_setup(&ecdh->ctx, MBEDTLS_ECP_DP_SECP256R1)"
  PLUS_VITA_ECDH_TEXT "${PLUS_VITA_ECDH_TEXT}")
foreach(PLUS_VITA_ECDH_FIELD grp d Q Qp z)
  string(REPLACE "ecdh->ctx.${PLUS_VITA_ECDH_FIELD}"
    "ecdh->ctx.ctx.mbed_ecdh.${PLUS_VITA_ECDH_FIELD}"
    PLUS_VITA_ECDH_TEXT "${PLUS_VITA_ECDH_TEXT}")
endforeach()
# Populate the Mbed TLS 3 ECDH context through its supported keypair import
# state machine. Calling the low-level gen_public() directly fills coordinates
# but leaves read_public() without the context state it validates.
set(PLUS_VITA_ECDH_INIT_K1_OLD [=[
	CHECK(mbedtls_ecdh_setup(&ecdh->ctx, MBEDTLS_ECP_DP_SECP256K1));
	// build key
	CHECK(mbedtls_ecdh_gen_public(&ecdh->ctx.ctx.mbed_ecdh.grp, &ecdh->ctx.ctx.mbed_ecdh.d,
		&ecdh->ctx.ctx.mbed_ecdh.Q, mbedtls_ctr_drbg_random, &ecdh->drbg));
]=])
set(PLUS_VITA_ECDH_INIT_K1_NEW [=[
	mbedtls_ecp_keypair keypair;
	mbedtls_ecp_keypair_init(&keypair);
	int key_result = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256K1,
		&keypair, mbedtls_ctr_drbg_random, &ecdh->drbg);
	if(key_result == 0)
		key_result = mbedtls_ecdh_get_params(&ecdh->ctx, &keypair,
			MBEDTLS_ECDH_OURS);
	mbedtls_ecp_keypair_free(&keypair);
	CHECK(key_result);
]=])
set(PLUS_VITA_ECDH_INIT_R1_OLD [=[
CHECK(mbedtls_ecdh_setup(&ecdh->ctx, MBEDTLS_ECP_DP_SECP256R1));

	// Generate key pair
	CHECK(mbedtls_ecdh_gen_public(&ecdh->ctx.ctx.mbed_ecdh.grp, &ecdh->ctx.ctx.mbed_ecdh.d,
		&ecdh->ctx.ctx.mbed_ecdh.Q, mbedtls_ctr_drbg_random, &ecdh->drbg));
]=])
# The upstream block contains a tab-only blank line. Construct it without
# trailing whitespace in this CMake source, preserving the exact patch point.
string(REPLACE "\n\n" "\n\t\n" PLUS_VITA_ECDH_INIT_R1_OLD
  "${PLUS_VITA_ECDH_INIT_R1_OLD}")
set(PLUS_VITA_ECDH_INIT_R1_NEW [=[
	mbedtls_ecp_keypair keypair;
	mbedtls_ecp_keypair_init(&keypair);
	int key_result = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,
		&keypair, mbedtls_ctr_drbg_random, &ecdh->drbg);
	if(key_result == 0)
		key_result = mbedtls_ecdh_get_params(&ecdh->ctx, &keypair,
			MBEDTLS_ECDH_OURS);
	mbedtls_ecp_keypair_free(&keypair);
	CHECK(key_result);
]=])
foreach(PLUS_VITA_ECDH_INIT_CURVE K1 R1)
  string(FIND "${PLUS_VITA_ECDH_TEXT}"
    "${PLUS_VITA_ECDH_INIT_${PLUS_VITA_ECDH_INIT_CURVE}_OLD}"
    PLUS_VITA_ECDH_INIT_POS)
  if(PLUS_VITA_ECDH_INIT_POS EQUAL -1)
    message(FATAL_ERROR "Pylux Mbed TLS 3 ECDH init patch point ${PLUS_VITA_ECDH_INIT_CURVE} was not found")
  endif()
  string(REPLACE "${PLUS_VITA_ECDH_INIT_${PLUS_VITA_ECDH_INIT_CURVE}_OLD}"
    "${PLUS_VITA_ECDH_INIT_${PLUS_VITA_ECDH_INIT_CURVE}_NEW}"
    PLUS_VITA_ECDH_TEXT "${PLUS_VITA_ECDH_TEXT}")
endforeach()
# Mbed TLS 3's supported ECDH import API consumes the raw uncompressed
# ECPoint returned by BANG. Avoid reaching into implementation-specific Qp/z
# fields when importing the cloud server's P-256 key and exporting the secret.
set(PLUS_VITA_ECDH_DERIVE_OLD [=[
	GOTO_ERROR(mbedtls_mpi_lset(&ecdh->ctx.ctx.mbed_ecdh.Qp.Z, 1));
	// load Qp point form remote PK
	GOTO_ERROR(mbedtls_ecp_point_read_binary(&ecdh->ctx.ctx.mbed_ecdh.grp,
		&ecdh->ctx.ctx.mbed_ecdh.Qp, remote_key, remote_key_size));

	// build shared secret (diffie-hellman)
	GOTO_ERROR(mbedtls_ecdh_compute_shared(&ecdh->ctx.ctx.mbed_ecdh.grp,
		&ecdh->ctx.ctx.mbed_ecdh.z, &ecdh->ctx.ctx.mbed_ecdh.Qp, &ecdh->ctx.ctx.mbed_ecdh.d,
		mbedtls_ctr_drbg_random, &ecdh->drbg));

	// export shared secret to data buffer
	GOTO_ERROR(mbedtls_mpi_write_binary(&ecdh->ctx.ctx.mbed_ecdh.z,
		secret_out, CHIAKI_ECDH_SECRET_SIZE));
]=])
set(PLUS_VITA_ECDH_DERIVE_NEW [=[
	GOTO_ERROR(mbedtls_ecdh_read_public(&ecdh->ctx, remote_key,
		remote_key_size));

	size_t secret_size = 0;
	GOTO_ERROR(mbedtls_ecdh_calc_secret(&ecdh->ctx, &secret_size,
		secret_out, CHIAKI_ECDH_SECRET_SIZE, mbedtls_ctr_drbg_random,
		&ecdh->drbg));
	if(secret_size != CHIAKI_ECDH_SECRET_SIZE)
		goto error;
]=])
string(FIND "${PLUS_VITA_ECDH_TEXT}" "${PLUS_VITA_ECDH_DERIVE_OLD}"
  PLUS_VITA_ECDH_DERIVE_POS)
if(PLUS_VITA_ECDH_DERIVE_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Mbed TLS 3 ECDH derive patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_ECDH_DERIVE_OLD}" "${PLUS_VITA_ECDH_DERIVE_NEW}"
  PLUS_VITA_ECDH_TEXT "${PLUS_VITA_ECDH_TEXT}")
file(WRITE "${PLUS_VITA_ECDH_SOURCE}" "${PLUS_VITA_ECDH_TEXT}")

# Vita has a small descriptor/thread budget. Each datacenter probe already
# owns a Takion worker, socket, and stop pipe, so launching one outer worker per
# datacenter can exhaust resources. Generate a Vita-only copy that runs one
# complete probe at a time; other platforms retain the upstream parallel path.
set(PLUS_VITA_GAIKAI_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/cloudsession_gaikai_vita.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${PYLUX_ROOT}/lib/src/cloudsession_gaikai.c")
file(READ "${PYLUX_ROOT}/lib/src/cloudsession_gaikai.c" PLUS_VITA_GAIKAI_TEXT)
if(PLUS_VITA_TEST_007_B10 AND PLUS_VITA_HEVC_REQUEST)
  set(PV_540_OLD [=[if(res == 720)       { res_set = "720";  cw = 1280; ch = 720; }]=])
  set(PV_540_NEW [=[if(res == 540 && c->pscloud) { res_set = "540"; cw = 960; ch = 540; }
    else if(res == 720)       { res_set = "720";  cw = 1280; ch = 720; }]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_540_OLD}" PV_540_POS)
  if(PV_540_POS EQUAL -1)
    message(FATAL_ERROR "Pinned 540p request patch anchor missing")
  endif()
  string(REPLACE "${PV_540_OLD}" "${PV_540_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
endif()
set(PLUS_VITA_GAIKAI_PING_OLD [=[
			if(chiaki_thread_create(&threads[i], gk_ping_thread, j) == CHIAKI_ERR_SUCCESS)
				threaded[i] = true;
			else
			{
				gk_ping_thread(j); // fall back to inline if a thread won't start
				// gk_ping_thread set done+handoff (exchange returned 0, so it did NOT
				// free); the collect loop treats the slot as complete and frees it.
			}
]=])
set(PLUS_VITA_GAIKAI_PING_NEW [=[
#ifdef __vita__
			// One outer probe at a time. The probe itself still uses the normal
			// Chiaki pthread worker inside Takion.
			gk_ping_thread(j);
#else
			if(chiaki_thread_create(&threads[i], gk_ping_thread, j) == CHIAKI_ERR_SUCCESS)
				threaded[i] = true;
			else
			{
				gk_ping_thread(j); // fall back to inline if a thread won't start
				// gk_ping_thread set done+handoff (exchange returned 0, so it did NOT
				// free); the collect loop treats the slot as complete and frees it.
			}
#endif
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PLUS_VITA_GAIKAI_PING_OLD}" PLUS_VITA_GAIKAI_PING_POS)
if(PLUS_VITA_GAIKAI_PING_POS EQUAL -1)
  message(FATAL_ERROR "Pylux Gaikai ping-concurrency patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_GAIKAI_PING_OLD}" "${PLUS_VITA_GAIKAI_PING_NEW}"
  PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
# Do not log allocation response bodies: they may contain session material.
# Accept either pristine Pylux or an existing local copy with this fix.
set(PLUS_VITA_GAIKAI_ALLOC_OLD [=[
		if(resp.status_code != 200) { CHIAKI_LOGE(c->log, "[GAIKAI] step13 allocate http %ld: %s", resp.status_code, resp.data ? resp.data : ""); cc_http_response_fini(&resp); return CHIAKI_ERR_UNKNOWN; }
]=])
set(PLUS_VITA_GAIKAI_ALLOC_NEW [=[
		if(resp.status_code != 200) {
			CHIAKI_LOGE(c->log, "[GAIKAI] allocate HTTP status=%ld", resp.status_code);
			cc_http_response_fini(&resp);
			return CHIAKI_ERR_UNKNOWN;
		}
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PLUS_VITA_GAIKAI_ALLOC_OLD}"
  PLUS_VITA_GAIKAI_ALLOC_OLD_POS)
if(NOT PLUS_VITA_GAIKAI_ALLOC_OLD_POS EQUAL -1)
  string(REPLACE "${PLUS_VITA_GAIKAI_ALLOC_OLD}" "${PLUS_VITA_GAIKAI_ALLOC_NEW}"
    PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
else()
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PLUS_VITA_GAIKAI_ALLOC_NEW}"
    PLUS_VITA_GAIKAI_ALLOC_NEW_POS)
  if(PLUS_VITA_GAIKAI_ALLOC_NEW_POS EQUAL -1)
    message(FATAL_ERROR "Pylux Gaikai allocation-log patch point was not found")
  endif()
endif()
if(PLUS_VITA_PS5_EXPERIMENTAL)
  # Discover only: return the server-provided list without allocating a session.
  # Manual selection is strict; do not use a different datacenter implicitly.
  set(PV_DISCOVER_OLD [=[
	c->ping_results = json_object_new_array();
	if(use_forced)
]=])
  set(PV_DISCOVER_NEW [=[
	if(forced && strcmp(forced, "__list__") == 0)
	{
		c->dc_picker = gk_build_picker(c, dcs);
		json_object_put(dcs);
		return CHIAKI_ERR_CANCELED;
	}
	c->ping_results = json_object_new_array();
	if(use_forced)
]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_DISCOVER_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux datacenter discovery patch point not found")
  endif()
  string(REPLACE "${PV_DISCOVER_OLD}" "${PV_DISCOVER_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  # Empty, valid server lists are discovery results, not transport failures.
  set(PV_EMPTY_OLD [=[
	if(!dcs || json_object_get_type(dcs) != json_type_array || json_object_array_length(dcs) == 0)
]=])
  set(PV_EMPTY_NEW [=[
	if(dcs && json_object_get_type(dcs) == json_type_array && json_object_array_length(dcs) == 0)
	{
		c->dc_picker = dcs;
		return c->cfg->forced_datacenter && strcmp(c->cfg->forced_datacenter, "__list__") == 0
			? CHIAKI_ERR_CANCELED : CHIAKI_ERR_UNKNOWN;
	}
	if(!dcs || json_object_get_type(dcs) != json_type_array || json_object_array_length(dcs) == 0)
]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_EMPTY_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux empty discovery patch point not found")
  endif()
  string(REPLACE "${PV_EMPTY_OLD}" "${PV_EMPTY_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  set(PV_MISSING_DC_OLD [=[if(!match) { c->forced_dc_unavailable = true; json_object_put(dcs);]=])
  set(PV_MISSING_DC_NEW [=[if(!match) { c->forced_dc_unavailable = true; c->dc_picker = gk_build_picker(c, dcs); json_object_put(dcs);]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_MISSING_DC_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux missing selected server patch point not found")
  endif()
  string(REPLACE "${PV_MISSING_DC_OLD}" "${PV_MISSING_DC_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  set(PV_FORCE_OLD [=[if(!c->selected_ping) c->selected_ping = json_object_array_get_idx(c->ping_results, 0);]=])
  set(PV_FORCE_NEW [=[if(!c->selected_ping) return CHIAKI_ERR_UNKNOWN;]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_FORCE_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux strict datacenter patch point not found")
  endif()
  string(REPLACE "${PV_FORCE_OLD}" "${PV_FORCE_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  # Measure only the manually selected server. Do not send the upstream dummy
  # RTT/MTU values, and never select another server if this probe fails.
  set(PV_PING_OLD [=[
		// dummy ping (RTT 20, MTU 1454/1254); bypass pinging entirely.
		json_object_array_add(c->ping_results, gk_ping_obj(forced, 20, 1454, 1254,
			cc_json_int(match, "port"), cc_json_str(match, "publicIp"), cc_json_int(match, "maxBandwidth"), true));
		CHIAKI_LOGI(c->log, "[GAIKAI] forced datacenter %s (ping bypassed)", forced);
]=])
  set(PV_PING_NEW [=[
		int64_t rtt_us = -1;
		uint32_t mtu_in = 0, mtu_out = 0;
		gk_progress(c, "Pinging selected Datacenter - Step 8 of 10");
		if(gk_cancelled(c)) { json_object_put(dcs); return CHIAKI_ERR_CANCELED; }
		cc_ping_datacenter(c->log, cc_json_str(match, "publicIp"), cc_json_int(match, "port"),
			c->lock_session_key ? c->lock_session_key : "", c->cfg->service_type,
			&rtt_us, &mtu_in, &mtu_out);
		if(gk_cancelled(c)) { json_object_put(dcs); return CHIAKI_ERR_CANCELED; }
		if(rtt_us <= 0 || !mtu_in || !mtu_out) {
			c->ping_timeout = true;
			c->dc_picker = gk_build_picker(c, dcs);
			json_object_put(dcs);
			return CHIAKI_ERR_NETWORK;
		}
		json_object_array_add(c->ping_results, gk_ping_obj(forced, (int)((rtt_us + 999) / 1000), mtu_in, mtu_out,
			cc_json_int(match, "port"), cc_json_str(match, "publicIp"), cc_json_int(match, "maxBandwidth"), true));
]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_PING_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux selected server ping patch point not found")
  endif()
  string(REPLACE "${PV_PING_OLD}" "${PV_PING_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  # Con 0.5.2 (7910b068) switched its PS5 Cloud session envelope to the
  # PC configuration after the October 002.0011 regression. Keep cronos,
  # protocol 12, Sony-issued entitlement, PS5 OAuth and measured network.
  # This independently adapted compatibility experiment still requests AVC.
  # One provisioning worker owns the mode for the lifetime of its request.
  # This adds no device credentials and preserves Sony authorization.
  string(PREPEND PLUS_VITA_GAIKAI_TEXT "static int pv_portal_envelope = 1;\nvoid plus_vita_set_portal_envelope(int enabled) { pv_portal_envelope = enabled != 0; }\n")
  set(PV_PORTAL_CTX_OLD [=[	bool pscloud;]=])
  set(PV_PORTAL_CTX_NEW [=[	bool pscloud;
    bool portal_envelope;]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_PORTAL_CTX_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux Portal context patch point not found")
  endif()
  string(REPLACE "${PV_PORTAL_CTX_OLD}" "${PV_PORTAL_CTX_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  set(PV_PS5_CONFIG_OLD [=[c->pscloud ? "qlite" : "psnow", c->pscloud ? "qlite" : "PC"]=])
  set(PV_PS5_CONFIG_NEW [=[c->portal_envelope ? "qlite" : "psnow", c->portal_envelope ? "qlite" : "PC"]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_PS5_CONFIG_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux PS5 configuration patch point not found")
  endif()
  string(REPLACE "${PV_PS5_CONFIG_OLD}" "${PV_PS5_CONFIG_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  set(PV_PS5_SPEC_OLD [=[
		S_STR("model", "portal");
		S_STR("platform", "qlite");
		S_STR("gaikaiPlayer", "16.4.0");
		S_INT("protocolVersion", 12);
]=])
  set(PV_PS5_SPEC_NEW [=[
		S_STR("model", c->portal_envelope ? "portal" : "WINDOWS");
		S_STR("platform", c->portal_envelope ? "qlite" : "PC");
		S_STR("gaikaiPlayer", c->portal_envelope ? "16.4.0" : "12.5.0");
		S_INT("protocolVersion", 12);
		S_BOOL("audioUploadEnabled", false);
]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_PS5_SPEC_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux PS5 session envelope patch point not found")
  endif()
  string(REPLACE "${PV_PS5_SPEC_OLD}" "${PV_PS5_SPEC_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  # The HTTP identity is part of the same PC-format experiment; OAuth
  # redirect, scopes, device ID and client IDs remain the PS5 Cloud ones.
  set(PV_PS5_UA_OLD [=[c.user_agent = c.pscloud ? GK_UA_PSCLOUD : GK_UA_PSNOW;]=])
  set(PV_PS5_UA_NEW [=[c.portal_envelope = c.pscloud && pv_portal_envelope;
    c.user_agent = c.portal_envelope ? GK_UA_PSCLOUD : GK_UA_PSNOW;
    plus_vita_diagnostic_event("allocation.envelope_mode",c.pscloud?(c.portal_envelope?2:1):0);]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_PS5_UA_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux PS5 HTTP identity patch point not found")
  endif()
  string(REPLACE "${PV_PS5_UA_OLD}" "${PV_PS5_UA_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  # Con 0.5.2 uses the official PS5 OAuth service_logo parameter in both
  # code requests. Preserve the server-issued clients, redirect, and scopes.
  set(PV_PORTAL_OAUTH_OLD [=[&smcid=qlite&applicationId=qlite&mid=qlite"]=])
  set(PV_PORTAL_OAUTH_NEW [=[&smcid=qlite&applicationId=qlite&mid=qlite&service_logo=ps"]=])
  string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_PORTAL_OAUTH_OLD}" PV_POS)
  if(PV_POS EQUAL -1)
    message(FATAL_ERROR "Pylux PS5 OAuth service parameter patch point not found")
  endif()
  string(REPLACE "${PV_PORTAL_OAUTH_OLD}" "${PV_PORTAL_OAUTH_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  # Vita has no hardware HEVC decoder. Advertise only its supported AVC mode;
  # this is an experimental capability request, NOT a proven PS5 service profile.
  if(NOT PLUS_VITA_HEVC_REQUEST)
  foreach(PV_PROFILE IN ITEMS "hw5.0" "hevc_hw4")
    string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_PROFILE}" PV_POS)
    if(PV_POS EQUAL -1)
      message(FATAL_ERROR "Pylux PS5 codec patch point not found")
    endif()
    string(REPLACE "${PV_PROFILE}" "hw4.1" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
  endforeach()
  endif()
endif()
# Keep transport failures distinct from service rejection. Only the auth preflight
# can classify a confirmed credential rejection. Never write the server body.
set(PV_HTTP_OLD [=[
		CHIAKI_LOGE(c->log, "[GAIKAI] step0 client_ids http %ld", resp.status_code);
		cc_http_response_fini(&resp);
		return CHIAKI_ERR_UNKNOWN;
]=])
set(PV_HTTP_NEW [=[
		CHIAKI_LOGE(c->log, "[GAIKAI] step0 client_ids http %ld", resp.status_code);
		cc_http_response_fini(&resp);
		return e != CHIAKI_ERR_SUCCESS && e != CHIAKI_ERR_HTTP_NONOK ? e : CHIAKI_ERR_UNKNOWN;
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_HTTP_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux transport status patch point 1 not found")
endif()
string(REPLACE "${PV_HTTP_OLD}" "${PV_HTTP_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_HTTP_OLD [=[
		CHIAKI_LOGE(c->log, "[GAIKAI] step7 config http %ld", resp.status_code);
		cc_http_response_fini(&resp);
		return CHIAKI_ERR_UNKNOWN;
]=])
set(PV_HTTP_NEW [=[
		CHIAKI_LOGE(c->log, "[GAIKAI] step7 config http %ld", resp.status_code);
		cc_http_response_fini(&resp);
		return e != CHIAKI_ERR_SUCCESS && e != CHIAKI_ERR_HTTP_NONOK ? e : CHIAKI_ERR_UNKNOWN;
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_HTTP_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux transport status patch point 2 not found")
endif()
string(REPLACE "${PV_HTTP_OLD}" "${PV_HTTP_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_HTTP_OLD [=[
		CHIAKI_LOGE(c->log, "[GAIKAI] step8 start http %ld: %s", resp.status_code, resp.data ? resp.data : "");
		if(resp.data) { free(out->error_message); out->error_message = strdup(resp.data); }
		cc_http_response_fini(&resp);
		return CHIAKI_ERR_UNKNOWN;
]=])
set(PV_HTTP_NEW [=[
		CHIAKI_LOGE(c->log, "[GAIKAI] step8 start http %ld", resp.status_code);
		if(resp.data) { free(out->error_message); out->error_message = strdup(resp.data); }
		cc_http_response_fini(&resp);
		return e != CHIAKI_ERR_SUCCESS && e != CHIAKI_ERR_HTTP_NONOK ? e : CHIAKI_ERR_UNKNOWN;
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_HTTP_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux transport status patch point 3 not found")
endif()
string(REPLACE "${PV_HTTP_OLD}" "${PV_HTTP_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
# Vita-only response compatibility: accept service-issued IDs and known DC envelopes.
set(PV_COMPAT_OLD [=[#include "curl_http.h"]=])
set(PV_COMPAT_NEW [=[#include "curl_http.h"
#include "cloud_response.h"
#include "diagnostic_log.h"
#if PLUS_VITA_PORTAL_LAB
#include "portal_lab_audit.h"
#include <curl/curl.h>
#include <time.h>
#endif]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_COMPAT_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux response compatibility patch point 1 not found")
endif()
string(REPLACE "${PV_COMPAT_OLD}" "${PV_COMPAT_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_COMPAT_OLD [=[	if(j) { const char *sid = cc_json_str(j, "sessionId"); if(*sid) { free(c->gaikai_session_id); c->gaikai_session_id = strdup(sid); } json_object_put(j); }]=])
set(PV_COMPAT_NEW [=[	if(j) {
        const char *sid = cc_json_str(j, "sessionId");
        if(c->pscloud)vp_cloud_session_ids(j,c->gk_client_id,c->stream_server_client_id);
        if(*sid) { free(c->gaikai_session_id); c->gaikai_session_id = strdup(sid); }
        json_object_put(j);
    }]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_COMPAT_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux response compatibility patch point 2 not found")
endif()
string(REPLACE "${PV_COMPAT_OLD}" "${PV_COMPAT_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_COMPAT_OLD [=[	struct json_object *dcs = json_tokener_parse(resp.data);
	cc_http_response_fini(&resp);]=])
set(PV_COMPAT_NEW [=[	struct json_object *root = json_tokener_parse(resp.data);
    struct json_object *dcs = vp_cloud_dc_array(root);
    if(dcs) json_object_get(dcs);
    if(root) json_object_put(root);
    cc_http_response_fini(&resp);]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_COMPAT_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux response compatibility patch point 3 not found")
endif()
string(REPLACE "${PV_COMPAT_OLD}" "${PV_COMPAT_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_COMPAT_OLD [=[	ChiakiErrorCode e = cc_http_perform(c->log, &req, resp_out);
	free(h_ua);]=])
set(PV_COMPAT_NEW [=[	ChiakiErrorCode e = cc_http_perform(c->log, &req, resp_out);
    if(resp_out->status_code>=100 && resp_out->status_code<=599)
        plus_vita_diagnostic_event("allocation.http",(int)resp_out->status_code);
#if PLUS_VITA_PORTAL_LAB
    /* Passive response metadata only. No request changes, no token inspection,
     * no raw header/body persistence. Missing captured Date is UNKNOWN. */
    if(c->pscloud){
        char *date=vp_cloud_final_header(resp_out->headers,"Date");
        time_t remote=date?curl_getdate(date,NULL):(time_t)-1;
        free(date);
        time_t local=time(NULL);
        int clock_class=(remote==(time_t)-1||local==(time_t)-1)?0:pv_lab_clock_class(difftime(local,remote));
        plus_vita_diagnostic_event("lab.server_clock",clock_class);
        plus_vita_diagnostic_event("lab.response_shape",pv_lab_response_shape(resp_out->data));
        char *challenge=vp_cloud_final_header(resp_out->headers,"WWW-Authenticate");
        plus_vita_diagnostic_event("lab.challenge_present",challenge?2:resp_out->headers&&*resp_out->headers?1:0);
        free(challenge);
    }
#endif
    if(resp_out->status_code>=400){
        char *ev = c->pscloud ? vp_cloud_final_header(resp_out->headers,"x-gaikai-event") : gk_header_value(resp_out->headers,"x-gaikai-event");
        unsigned code=vp_cloud_event(ev);
        free(ev);
        if(!code)code=vp_cloud_event(resp_out->data);
        plus_vita_diagnostic_event("allocation.reason",(int)code);
        if(c->pscloud)plus_vita_diagnostic_event("allocation.component",(int)vp_cloud_component(resp_out->data));
    }
    free(h_ua);]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_COMPAT_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux response compatibility patch point 4 not found")
endif()
string(REPLACE "${PV_COMPAT_OLD}" "${PV_COMPAT_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_COMPAT_OLD [=[		CHIAKI_LOGE(c->log, "[GAIKAI] step9 authorize http %ld: %s", resp.status_code, resp.data ? resp.data : "");]=])
set(PV_COMPAT_NEW [=[		CHIAKI_LOGE(c->log, "[GAIKAI] step9 authorize http %ld", resp.status_code);]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_COMPAT_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux response compatibility patch point 5 not found")
endif()
string(REPLACE "${PV_COMPAT_OLD}" "${PV_COMPAT_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
# PS5 authorization interoperability: normalize the service-issued OAuth
# redirect code and accept an explicit session key from successful responses.
# PS3/PS4 behavior, entitlements, device identity and codec remain unchanged.
set(PV_AUTH_OLD [=[
	char *k = gk_header_value(resp->headers, "x-gaikai-session");
	if(k && *k) { free(c->config_key); c->config_key = k; }
	else free(k);
]=])
set(PV_AUTH_NEW [=[
	char *k = gk_header_value(resp->headers, "x-gaikai-session");
	if(c->pscloud) {
		char *final_key = vp_cloud_final_header(resp->headers, "x-gaikai-session");
        char *next = resp->status_code==200 ? vp_cloud_response_key(final_key,resp->data) : NULL;
        plus_vita_diagnostic_event("allocation.key_header",final_key?1:0);
        free(final_key);
		free(k);
		if(next) { plus_vita_diagnostic_event("allocation.key_updated",1); free(c->config_key); c->config_key = next; }
        else plus_vita_diagnostic_event("allocation.key_updated",0);
	} else if(k && *k) { free(c->config_key); c->config_key = k; }
	else free(k);
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_AUTH_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux authorization key rotation patch point missing")
endif()
string(REPLACE "${PV_AUTH_OLD}" "${PV_AUTH_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_AUTH_OLD [=[
	char *code = gk_query_param(loc, "code");
]=])
set(PV_AUTH_NEW [=[
    int callback_reason=0;
	char *code = c->pscloud ? vp_cloud_oauth_callback_ex(loc,GK_REDIR_PSCLOUD,&callback_reason) : gk_query_param(loc, "code");
    if(c->pscloud){
        plus_vita_diagnostic_event("allocation.oauth_callback",code?1:0);
        plus_vita_diagnostic_event("allocation.oauth_callback_reason",callback_reason);
    }
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_AUTH_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux OAuth redirect patch point missing")
endif()
string(REPLACE "${PV_AUTH_OLD}" "${PV_AUTH_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
# Record the HTTP status of the OAuth and pre-authorize calls as well.
# Do not record any redirect URL, authorization code, session key, or body.
set(PV_AUTH_OLD [=[
	ChiakiErrorCode e = cc_http_perform(c->log, &req, &resp);
	free(h_ua); free(cookie);
]=])
set(PV_AUTH_NEW [=[
	ChiakiErrorCode e = cc_http_perform(c->log, &req, &resp);
	if(c->pscloud && resp.status_code>=100 && resp.status_code<=599)
		plus_vita_diagnostic_event("allocation.http",(int)resp.status_code);
	free(h_ua); free(cookie);
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_AUTH_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux OAuth HTTP diagnostics patch point missing")
endif()
string(REPLACE "${PV_AUTH_OLD}" "${PV_AUTH_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_AUTH_READY_OLD [=[
	gk_progress(c, "Authorizing Session - Step 6 of 10");
	CCHttpResponse resp = { 0 };
]=])
set(PV_AUTH_READY_NEW [=[
	gk_progress(c, "Authorizing Session - Step 6 of 10");
    if(c->pscloud) {
        unsigned ready=(c->gaikai_session_id&&*c->gaikai_session_id?1u:0u)|
            (c->config_key&&*c->config_key?2u:0u)|
            (c->gk_cloud_auth_code&&*c->gk_cloud_auth_code?4u:0u)|
            (c->stream_server_auth_code&&*c->stream_server_auth_code?8u:0u);
        plus_vita_diagnostic_event("allocation.auth_ready",(int)ready);
        if(ready!=15u)return CHIAKI_ERR_INVALID_DATA;
    }
	CCHttpResponse resp = { 0 };
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_AUTH_READY_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "Pylux PS5 authorization readiness patch point missing")
endif()
string(REPLACE "${PV_AUTH_READY_OLD}" "${PV_AUTH_READY_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
# PS5: retain the exact server-issued key from the successful final config
# response, with the existing explicit configKey JSON taking precedence.
set(PV_CONFIG_OLD [=[
	req.method = "POST"; req.url = url; req.headers = hdrs; req.header_count = 3; req.body = body;
	CCHttpResponse resp = { 0 };
]=])
set(PV_CONFIG_NEW [=[
	req.method = "POST"; req.url = url; req.headers = hdrs; req.header_count = 3; req.body = body;
    if(c->pscloud)req.capture_headers = true;
	CCHttpResponse resp = { 0 };
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_CONFIG_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "PS5 config header capture patch point not found")
endif()
string(REPLACE "${PV_CONFIG_OLD}" "${PV_CONFIG_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
set(PV_CONFIG_OLD [=[
	if(j) { const char *ck = cc_json_str(j, "configKey"); if(*ck) { free(c->config_key); c->config_key = strdup(ck); } json_object_put(j); }
	cc_http_response_fini(&resp);
]=])
set(PV_CONFIG_NEW [=[
	if(j) { const char *ck = cc_json_str(j, "configKey"); if(*ck) { free(c->config_key); c->config_key = strdup(ck); } json_object_put(j); }
    if(c->pscloud){
        char *key=vp_cloud_final_header(resp.headers,"x-gaikai-session");
        plus_vita_diagnostic_event("allocation.config_key_source",c->config_key&&*c->config_key?1:key?2:0);
        if((!c->config_key||!*c->config_key)&&key){free(c->config_key);c->config_key=key;key=NULL;}
        free(key);
    }
	cc_http_response_fini(&resp);
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_CONFIG_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "PS5 config key patch point not found")
endif()
string(REPLACE "${PV_CONFIG_OLD}" "${PV_CONFIG_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
# Classify authorization rejection without retry or attempting to change
# the account, entitlement, service eligibility or device identity.
set(PV_DENIAL_OLD [=[
		CHIAKI_LOGE(c->log, "[GAIKAI] step9 authorize http %ld", resp.status_code);
		free(ev); cc_http_response_fini(&resp);
		return CHIAKI_ERR_UNKNOWN;
]=])
set(PV_DENIAL_NEW [=[
		CHIAKI_LOGE(c->log, "[GAIKAI] step9 authorize http %ld", resp.status_code);
        if(c->pscloud&&(resp.status_code==401||resp.status_code==403)){
            free(out->error_message);out->error_message=NULL;
            free(ev);cc_http_response_fini(&resp);return CHIAKI_ERR_UNKNOWN;
        }
		free(ev); cc_http_response_fini(&resp);
		return CHIAKI_ERR_UNKNOWN;
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_DENIAL_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "PS5 authorization denial patch point not found")
endif()
string(REPLACE "${PV_DENIAL_OLD}" "${PV_DENIAL_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
# Preserve the actual final Location header before any library URL normalization.
# Never accept a redirect to an unexpected callback or an explicit OAuth error.
set(PV_LOC_OLD [=[
	if(!loc) { loc_hdr = gk_header_value(resp.headers, "Location"); loc = loc_hdr; }
]=])
set(PV_LOC_NEW [=[
    if(c->pscloud){
        loc_hdr=vp_cloud_final_header(resp.headers,"Location");
        if(loc_hdr)loc=loc_hdr;
        plus_vita_diagnostic_event("allocation.oauth_location_source",loc_hdr?2:loc&&*loc?1:0);
    }else if(!loc) { loc_hdr = gk_header_value(resp.headers, "Location"); loc = loc_hdr; }
]=])
string(FIND "${PLUS_VITA_GAIKAI_TEXT}" "${PV_LOC_OLD}" PV_POS)
if(PV_POS EQUAL -1)
  message(FATAL_ERROR "PS5 OAuth Location patch point not found")
endif()
string(REPLACE "${PV_LOC_OLD}" "${PV_LOC_NEW}" PLUS_VITA_GAIKAI_TEXT "${PLUS_VITA_GAIKAI_TEXT}")
file(WRITE "${PLUS_VITA_GAIKAI_SOURCE}" "${PLUS_VITA_GAIKAI_TEXT}")

# Preserve a release and a new touch in one update when a contact slot is
# reused. Keep this patch in the generated Vita source, not the submodule.
set(PLUS_VITA_FEEDBACK_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/feedbacksender_vita.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${PYLUX_ROOT}/lib/src/feedbacksender.c")
file(READ "${PYLUX_ROOT}/lib/src/feedbacksender.c" PLUS_VITA_FEEDBACK_TEXT)
set(PLUS_VITA_FEEDBACK_SLOT_OLD [=[
		else if(state_now->touches[i].id >= 0
]=])
set(PLUS_VITA_FEEDBACK_SLOT_NEW [=[
		/* A new contact can reuse this slot in the same update. Send both its
		 * predecessor's release and its own down event. */
		if(state_now->touches[i].id >= 0
]=])
string(FIND "${PLUS_VITA_FEEDBACK_TEXT}" "${PLUS_VITA_FEEDBACK_SLOT_OLD}"
  PLUS_VITA_FEEDBACK_SLOT_OLD_POS)
if(NOT PLUS_VITA_FEEDBACK_SLOT_OLD_POS EQUAL -1)
  string(REPLACE "${PLUS_VITA_FEEDBACK_SLOT_OLD}" "${PLUS_VITA_FEEDBACK_SLOT_NEW}"
    PLUS_VITA_FEEDBACK_TEXT "${PLUS_VITA_FEEDBACK_TEXT}")
else()
  string(FIND "${PLUS_VITA_FEEDBACK_TEXT}" "${PLUS_VITA_FEEDBACK_SLOT_NEW}"
    PLUS_VITA_FEEDBACK_SLOT_NEW_POS)
  if(PLUS_VITA_FEEDBACK_SLOT_NEW_POS EQUAL -1)
    message(FATAL_ERROR "Pylux touch-slot patch point was not found")
  endif()
endif()
# For positional clicks, send contact position before the rising click edge.
# Keep falling edges before touch release. Fail if the pinned source changes.
set(PV_TOUCH_CLICK_OLD [=[
		if(prev != now)
		{
			ChiakiFeedbackHistoryEvent event;
]=])
set(PV_TOUCH_CLICK_NEW [=[
		if(prev != now)
		{
			if(button_id == CHIAKI_CONTROLLER_BUTTON_TOUCHPAD && now) continue;
			ChiakiFeedbackHistoryEvent event;
]=])
string(FIND "${PLUS_VITA_FEEDBACK_TEXT}" "${PV_TOUCH_CLICK_OLD}" PV_TOUCH_CLICK_POS)
if(PV_TOUCH_CLICK_POS EQUAL -1)
  message(FATAL_ERROR "Pylux positional touch click patch point missing")
endif()
string(REPLACE "${PV_TOUCH_CLICK_OLD}" "${PV_TOUCH_CLICK_NEW}" PLUS_VITA_FEEDBACK_TEXT "${PLUS_VITA_FEEDBACK_TEXT}")
set(PV_TOUCH_END_OLD [=[
	}
}

static bool state_cond_check(void *user)
]=])
set(PV_TOUCH_END_NEW [=[
	}
	if(!(buttons_prev & CHIAKI_CONTROLLER_BUTTON_TOUCHPAD) &&
	   (buttons_now & CHIAKI_CONTROLLER_BUTTON_TOUCHPAD))
	{
		ChiakiFeedbackHistoryEvent event;
		if(chiaki_feedback_history_event_set_button(&event, CHIAKI_CONTROLLER_BUTTON_TOUCHPAD, 0xff) == CHIAKI_ERR_SUCCESS)
		{
			chiaki_feedback_history_buffer_push(&feedback_sender->history_buf, &event);
			feedback_sender_send_history_packet(feedback_sender);
		}
	}
}

static bool state_cond_check(void *user)
]=])
string(FIND "${PLUS_VITA_FEEDBACK_TEXT}" "${PV_TOUCH_END_OLD}" PV_TOUCH_END_POS)
if(PV_TOUCH_END_POS EQUAL -1)
  message(FATAL_ERROR "Pylux positional touch event ordering patch point missing")
endif()
string(REPLACE "${PV_TOUCH_END_OLD}" "${PV_TOUCH_END_NEW}" PLUS_VITA_FEEDBACK_TEXT "${PLUS_VITA_FEEDBACK_TEXT}")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/feedback_latency.cmake")
file(WRITE "${PLUS_VITA_FEEDBACK_SOURCE}" "${PLUS_VITA_FEEDBACK_TEXT}")

# Generate a Vita-only curl transport copy which seeds CURLOPT_RESOLVE from a
# synchronous IPv4 lookup. This avoids VitaSDK libcurl's crashing threaded
# resolver cleanup while preserving TLS hostname verification.
set(PV_CA_INPUT "${CMAKE_CURRENT_LIST_DIR}/cacert.pem")
set(PV_CA_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/pv_embedded_ca.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PV_CA_INPUT}")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/embedded_ca.cmake")
set(PLUS_VITA_CURL_HTTP_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/curl_http_vita.c")
file(READ "${PYLUX_ROOT}/lib/src/curl_http.c" PLUS_VITA_CURL_HTTP_TEXT)
string(REPLACE "#include \"curl_http.h\""
  "#include \"curl_http.h\"\n#include \"curl_resolve.h\"\n #include \"request_cancel.h\"\n#include \"diagnostic_log.h\""
  PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
string(REPLACE "GrowBuffer header_buf = { 0 };"
  "GrowBuffer header_buf = { 0 };\n\tstruct curl_slist *resolve_list = NULL;"
  PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
set(PLUS_VITA_CURL_URL_OLD [=[
	curl_easy_setopt(curl, CURLOPT_URL, request->url);
]=])
set(PLUS_VITA_CURL_URL_NEW [=[
	curl_easy_setopt(curl, CURLOPT_URL, request->url);
	plus_vita_diagnostic_event("https.phase",1);
	CURLcode tls_options=plus_vita_curl_secure_options(curl);
	if(tls_options!=CURLE_OK){
		if(native_code)*native_code=(int)tls_options;
		err=CHIAKI_ERR_INVALID_RESPONSE;
		goto cleanup;
	}
	plus_vita_diagnostic_event("https.phase",2);
	CURLcode resolve_result = plus_vita_curl_prepare_resolve(curl, request->url, &resolve_list);
	if(resolve_result != CURLE_OK)
	{
		if(native_code)*native_code=(int)resolve_result;
		if(log)
			CHIAKI_LOGE(log, "cc_http_perform: synchronous DNS failed: %s", curl_easy_strerror(resolve_result));
		err = resolve_result == CURLE_COULDNT_RESOLVE_HOST ? CHIAKI_ERR_PARSE_ADDR : CHIAKI_ERR_NETWORK;
		goto cleanup;
	}
	plus_vita_diagnostic_event("https.phase",3);
	curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,12000L);
	curl_easy_setopt(curl,CURLOPT_SSL_SESSIONID_CACHE,0L);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, plus_vita_request_progress);
]=])
string(FIND "${PLUS_VITA_CURL_HTTP_TEXT}" "${PLUS_VITA_CURL_URL_OLD}" PLUS_VITA_CURL_URL_POS)
if(PLUS_VITA_CURL_URL_POS EQUAL -1)
  message(FATAL_ERROR "Pylux curl URL patch point was not found")
endif()
string(REPLACE "${PLUS_VITA_CURL_URL_OLD}" "${PLUS_VITA_CURL_URL_NEW}"
  PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
string(REPLACE "if(header_list)\n\t\tcurl_slist_free_all(header_list);"
  "if(header_list)\n\t\tcurl_slist_free_all(header_list);\n\tif(resolve_list)\n\t\tcurl_slist_free_all(resolve_list);"
  PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
# Add a per-call numeric diagnostic result, avoiding shared mutable error state.
set(PV_CURL_SIGNATURE_OLD [=[
CHIAKI_EXPORT ChiakiErrorCode cc_http_perform(
	ChiakiLog *log,
	const CCHttpRequest *request,
	CCHttpResponse *response)
{
]=])
set(PV_CURL_SIGNATURE_NEW [=[
ChiakiErrorCode plus_vita_curl_http_perform_detail(
	ChiakiLog *log,
	const CCHttpRequest *request,
	CCHttpResponse *response,
	int *native_code)
{
	if(native_code)*native_code=0;
]=])
string(FIND "${PLUS_VITA_CURL_HTTP_TEXT}" "${PV_CURL_SIGNATURE_OLD}" PV_CURL_SIGNATURE_POS)
if(PV_CURL_SIGNATURE_POS EQUAL -1)
  message(FATAL_ERROR "Pylux curl signature patch point missing")
endif()
string(REPLACE "${PV_CURL_SIGNATURE_OLD}" "${PV_CURL_SIGNATURE_NEW}" PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
set(PV_CURL_PERFORM_OLD [=[
	CURLcode res = curl_easy_perform(curl);
]=])
set(PV_CURL_PERFORM_NEW [=[
	plus_vita_diagnostic_event("https.phase",4);
	CURLcode res = curl_easy_perform(curl);
	plus_vita_diagnostic_event("https.curl",(int)res);
	plus_vita_diagnostic_event("https.phase",5);
	if(native_code)*native_code=(int)res;
]=])
string(FIND "${PLUS_VITA_CURL_HTTP_TEXT}" "${PV_CURL_PERFORM_OLD}" PV_CURL_PERFORM_POS)
if(PV_CURL_PERFORM_POS EQUAL -1)
  message(FATAL_ERROR "Pylux curl perform patch point missing")
endif()
string(REPLACE "${PV_CURL_PERFORM_OLD}" "${PV_CURL_PERFORM_NEW}" PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
# Preserve safe transport classification without logging URLs or response bodies.
set(PLUS_VITA_CURL_ERROR_OLD [=[
		err = CHIAKI_ERR_NETWORK;
		goto cleanup;
	}

	long status = 0;
]=])
set(PLUS_VITA_CURL_ERROR_NEW [=[
		switch(res) {
		case CURLE_COULDNT_RESOLVE_HOST: err = CHIAKI_ERR_PARSE_ADDR; break;
		case CURLE_COULDNT_CONNECT: err = CHIAKI_ERR_HOST_UNREACH; break;
		case CURLE_OPERATION_TIMEDOUT: err = CHIAKI_ERR_TIMEOUT; break;
		case CURLE_SSL_CONNECT_ERROR:
		case CURLE_PEER_FAILED_VERIFICATION:
		case CURLE_SSL_CACERT_BADFILE: err = CHIAKI_ERR_INVALID_RESPONSE; break;
		case CURLE_ABORTED_BY_CALLBACK: err = CHIAKI_ERR_CANCELED; break;
		default: err = CHIAKI_ERR_NETWORK; break;
		}
		goto cleanup;
	}

	long status = 0;
]=])
string(FIND "${PLUS_VITA_CURL_HTTP_TEXT}" "${PLUS_VITA_CURL_ERROR_OLD}" PLUS_VITA_CURL_ERROR_POS)
if(PLUS_VITA_CURL_ERROR_POS EQUAL -1)
  message(FATAL_ERROR "Pylux curl error patch point not found")
endif()
string(REPLACE "${PLUS_VITA_CURL_ERROR_OLD}" "${PLUS_VITA_CURL_ERROR_NEW}" PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
# Limit upstream callback allocations before realloc; fail cleanly on oversized responses.
set(PV_GROW_OLD [=[
	size_t realsize = size * nmemb;
	GrowBuffer *buf = (GrowBuffer *)userdata;
]=])
set(PV_GROW_NEW [=[
	GrowBuffer *buf = (GrowBuffer *)userdata;
	const size_t limit=8u*1024u*1024u;
	if(size && nmemb>limit/size)return 0;
	size_t realsize=size*nmemb;
	if(buf->size>limit||realsize>limit-buf->size)return 0;
]=])
string(FIND "${PLUS_VITA_CURL_HTTP_TEXT}" "${PV_GROW_OLD}" PV_GROW_POS)
if(PV_GROW_POS EQUAL -1)
  message(FATAL_ERROR "HTTP response limit patch point missing")
endif()
string(REPLACE "${PV_GROW_OLD}" "${PV_GROW_NEW}" PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
# Keep all lists and callback backing data alive through easy-handle cleanup.
set(PV_CLEANUP_OLD [=[
cleanup:
	free(body_buf.data);
	free(header_buf.data);
	if(header_list)
		curl_slist_free_all(header_list);
	if(resolve_list)
		curl_slist_free_all(resolve_list);
	curl_easy_cleanup(curl);
	return err;
]=])
set(PV_CLEANUP_NEW [=[
cleanup:
	plus_vita_diagnostic_event("https.phase",6);
	curl_easy_cleanup(curl);
	plus_vita_diagnostic_event("https.phase",7);
	free(body_buf.data);
	free(header_buf.data);
	if(header_list)
		curl_slist_free_all(header_list);
	if(resolve_list)
		curl_slist_free_all(resolve_list);
	return err;
]=])
string(FIND "${PLUS_VITA_CURL_HTTP_TEXT}" "${PV_CLEANUP_OLD}" PV_CLEANUP_POS)
if(PV_CLEANUP_POS EQUAL -1)
  message(FATAL_ERROR "HTTP cleanup patch point missing")
endif()
string(REPLACE "${PV_CLEANUP_OLD}" "${PV_CLEANUP_NEW}" PLUS_VITA_CURL_HTTP_TEXT "${PLUS_VITA_CURL_HTTP_TEXT}")
file(WRITE "${PLUS_VITA_CURL_HTTP_SOURCE}" "${PLUS_VITA_CURL_HTTP_TEXT}")

include("${CMAKE_CURRENT_LIST_DIR}/cmake/cloudsession_source.cmake")
set(PV_CATALOG_UNIFIED_SOURCE "${PYLUX_ROOT}/lib/src/cloudcatalog_unified.c")
set(PV_CATALOG_FETCH_SOURCE "${PYLUX_ROOT}/lib/src/cloudcatalog_fetch.c")
set(PV_CATALOG_MERGE_SOURCE "${PYLUX_ROOT}/lib/src/cloudcatalog_merge.c")
if(PLUS_VITA_BETA3)
  include("${CMAKE_CURRENT_LIST_DIR}/cmake/catalog_vita.cmake")
endif()

add_executable(${PROJECT_NAME}
  ${PLUS_VITA_ENTRY_SOURCE}
  src/platform/recovery_vita.c
  generated/takion.pb.c
  "${PYLUX_ROOT}/lib/src/audio.c"
  "${PYLUX_ROOT}/lib/src/base64.c"
  "${PYLUX_ROOT}/lib/src/bitstream.c"
  "${PYLUX_ROOT}/lib/src/controller.c"
  "${PYLUX_ROOT}/lib/src/feedback.c"
  "${PYLUX_ROOT}/lib/src/fec.c"
  "${PLUS_VITA_FEEDBACK_SOURCE}"
  "${PLUS_VITA_ECDH_SOURCE}"
  "${PLUS_VITA_GKCRYPT_SOURCE}"
  "${PYLUX_ROOT}/lib/src/cloudcatalog_consts.c"
  "${PYLUX_ROOT}/lib/src/cloudcatalog_cache.c"
  "${PV_CATALOG_FETCH_SOURCE}"
  "${PV_CATALOG_MERGE_SOURCE}"
  "${PYLUX_ROOT}/lib/src/cloudcatalog_util.c"
  "${PV_CATALOG_UNIFIED_SOURCE}"
  "${PLUS_VITA_CLOUD_SESSION_SOURCE}"
  "${PLUS_VITA_GAIKAI_SOURCE}"
  "${PYLUX_ROOT}/lib/src/cloudsession_kamaji.c"
  "${PYLUX_ROOT}/lib/src/cloudsession_ping.c"
  "${PLUS_VITA_CURL_HTTP_SOURCE}"
  "${PYLUX_ROOT}/lib/src/log.c"
  "${PLUS_VITA_REORDER_SOURCE}"
  "${PYLUX_ROOT}/lib/src/senkusha.c"
  "${PYLUX_ROOT}/lib/src/sock.c"
  src/platform/stoppipe_vita.c
  src/platform/socket_vita.c
  src/platform/h264_config.c
  src/platform/stream_probe.c
  src/platform/stream_info.c
  src/platform/video_fec.c
  src/platform/video_reorder.c
  src/platform/audio_playback_vita.c
  src/platform/video_decoder_vita.c
  src/platform/video_present_vita.c
  "${PLUS_VITA_TAKION_SOURCE}"
  "${PYLUX_ROOT}/lib/src/takionsendbuffer.c"
  "${PLUS_VITA_THREAD_SOURCE}"
  "${NANOPB_ROOT}/pb_common.c"
  "${NANOPB_ROOT}/pb_decode.c"
  "${NANOPB_ROOT}/pb_encode.c"
  src/platform/random.c
  src/platform/request_cancel.c
  src/platform/curl_resolve.c
  src/platform/diagnostic_log.c
  src/platform/latency_stats.c
  src/platform/input_vita.c
  src/platform/control_layout.c
  src/platform/controller_vita.c
  src/platform/auth_probe.c
  src/platform/catalog_fetch_guard.c
  src/platform/credential.c
  src/platform/credential_file.c
  src/platform/credential_ime.c
  src/platform/gkcrypt_unencrypted.c
  src/platform/network.c
  src/platform/provision_probe.c
  src/platform/secure_http.c
  src/platform/thread_compat.c
  src/platform/time.c
  src/platform/vita_cc_http.c
  "${VITASDK_COMMON}/debugScreen.c"
)

set_source_files_properties("${PYLUX_ROOT}/lib/src/bitstream.c" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=shift-negative-value;-Wno-error=sign-compare"
)
set_source_files_properties("${PYLUX_ROOT}/lib/src/fec.c" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=sign-compare"
)

# Pylux currently has one signed/unsigned comparison in its formatting path.
# Keep -Werror for our code and suppress only that upstream diagnostic.
set_source_files_properties("${PYLUX_ROOT}/lib/src/log.c" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=sign-compare"
)
set_source_files_properties("${PV_CATALOG_MERGE_SOURCE}" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=format-truncation"
)
if(PLUS_VITA_PS5_EXPERIMENTAL)
  set_source_files_properties("${PV_CATALOG_FETCH_SOURCE}" PROPERTIES
    COMPILE_OPTIONS "-Wno-error=unused-but-set-variable")
else()
set_source_files_properties("${PV_CATALOG_FETCH_SOURCE}" PROPERTIES
  COMPILE_DEFINITIONS
    "cc_fetch_psnow_native=plus_vita_disabled_psnow_native_impl;cc_fetch_imagic=plus_vita_disabled_imagic_impl;cc_imagic_result_fini=plus_vita_disabled_imagic_fini_impl;cc_fetch_owned=plus_vita_disabled_owned_impl"
  COMPILE_OPTIONS "-Wno-error=unused-but-set-variable"
)
endif()
set_source_files_properties("${PLUS_VITA_CLOUD_SESSION_SOURCE}" PROPERTIES
  COMPILE_OPTIONS "-include;arpa/inet.h"
)
set_source_files_properties("${PLUS_VITA_GAIKAI_SOURCE}" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=format-truncation"
)
set_source_files_properties("${PYLUX_ROOT}/lib/src/senkusha.c" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=unused-parameter;-Wno-error=unused-variable"
)
set_source_files_properties("${PLUS_VITA_TAKION_SOURCE}" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=unused-parameter;-Wno-error=unused-variable;-Wno-error=unused-but-set-variable;-Wno-error=sign-compare"
)
set_source_files_properties("${PYLUX_ROOT}/lib/src/takionsendbuffer.c" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=unused-but-set-variable"
)
set_source_files_properties("${PLUS_VITA_ECDH_SOURCE}" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=unused-parameter"
)
set_source_files_properties("${PLUS_VITA_GKCRYPT_SOURCE}" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=unused-parameter;-Wno-error=unused-variable;-Wno-error=sign-compare"
)
set_source_files_properties(
  "${CMAKE_CURRENT_LIST_DIR}/src/platform/stream_probe.c"
  "${CMAKE_CURRENT_LIST_DIR}/src/platform/stream_info.c" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=unused-parameter"
)
set_source_files_properties("${PLUS_VITA_CURL_HTTP_SOURCE}" PROPERTIES
  COMPILE_DEFINITIONS
    "cc_http_perform=plus_vita_curl_http_perform;cc_http_response_fini=plus_vita_curl_http_response_fini;cc_http_make_bearer_header=plus_vita_curl_make_bearer_header;cc_http_make_cookie_header=plus_vita_curl_make_cookie_header"
)

# This pure catalog module does not use json-c. Its private umbrella header
# includes json-c for sibling modules, so skip that header body for this source.
set_source_files_properties("${PYLUX_ROOT}/lib/src/cloudcatalog_consts.c" PROPERTIES
  COMPILE_DEFINITIONS "CHIAKI_CLOUDCATALOG_INTERNAL_H=1"
)

# Supply the Vita-only declaration/redirect for GNU pthread_clockjoin_np.
set_source_files_properties("${PYLUX_ROOT}/lib/src/thread.c" PROPERTIES
  COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/src/platform/thread_compat.h"
)

target_include_directories(${PROJECT_NAME} PRIVATE
	"${CMAKE_CURRENT_LIST_DIR}/src/platform/compat"
	"${CMAKE_CURRENT_LIST_DIR}/src/platform"
	"${CMAKE_CURRENT_LIST_DIR}/../external"
  "${PYLUX_ROOT}/lib/include"
  "${PYLUX_ROOT}/lib/src"
  "${NANOPB_ROOT}"
  "${CMAKE_CURRENT_LIST_DIR}/generated"
  "${CMAKE_CURRENT_BINARY_DIR}/generated"
  "${VITASDK_COMMON}"
)

if(PLUS_VITA_CURL_ROOT)
  if(NOT EXISTS "${PLUS_VITA_CURL_ROOT}/include/curl/curl.h" OR NOT EXISTS "${PLUS_VITA_CURL_ROOT}/lib/libcurl.a")
    message(FATAL_ERROR "Explicit Vita Mbed TLS curl installation is incomplete")
  endif()
  target_include_directories(${PROJECT_NAME} BEFORE PRIVATE "${PLUS_VITA_CURL_ROOT}/include")
  target_compile_definitions(${PROJECT_NAME} PRIVATE PLUS_VITA_REQUIRE_MBEDTLS_CURL=1)
endif()

target_compile_options(${PROJECT_NAME} PRIVATE
  -Wall
  -Wextra
  -Werror
  -ffunction-sections
  -fdata-sections
)

if(PLUS_VITA_INPUT_WORKER)
  target_sources(${PROJECT_NAME} PRIVATE src/platform/input_worker.c)
endif()

if(PLUS_VITA_BETA3)
  add_library(plus_vita_qr STATIC third_party/qrcodegen/qrcodegen.c)
  target_include_directories(plus_vita_qr PUBLIC third_party/qrcodegen)
  target_sources(${PROJECT_NAME} PRIVATE src/app/lan_login_vita.c)
  target_link_libraries(${PROJECT_NAME} PRIVATE plus_vita_qr)
elseif(PLUS_VITA_BETA2)
  add_library(plus_vita_qr STATIC third_party/quirc/quirc.c third_party/quirc/decode.c third_party/quirc/identify.c third_party/quirc/version_db.c third_party/qrcodegen/qrcodegen.c)
  target_include_directories(plus_vita_qr PUBLIC third_party/quirc third_party/qrcodegen)
  target_sources(${PROJECT_NAME} PRIVATE src/app/qr_pair_vita.c src/platform/qr_pair_crypto.c)
  target_link_libraries(${PROJECT_NAME} PRIVATE plus_vita_qr SceCamera_stub m)
endif()
target_compile_definitions(${PROJECT_NAME} PRIVATE
  PLUS_VITA_PORTAL_LAB=$<BOOL:${PLUS_VITA_PORTAL_LAB}>
  PLUS_VITA_QR_PAIRING=$<BOOL:${PLUS_VITA_BETA2}>
  PLUS_VITA_LAN_LOGIN=$<BOOL:${PLUS_VITA_BETA3}>
  PLUS_VITA_ADAPTIVE_STREAM=$<BOOL:${PLUS_VITA_BETA3}>
  PLUS_VITA_ACCOUNT_VAULT=$<BOOL:${PLUS_VITA_FINAL_002}>
  $<$<BOOL:${PLUS_VITA_BETA3}>:PLUS_VITA_CATALOG_REVISION=\"catalog-r3\">
  PLUS_VITA_FINAL_001=$<BOOL:${PLUS_VITA_FINAL_001}>
  PLUS_VITA_PS5_EXPERIMENTAL=$<BOOL:${PLUS_VITA_PS5_EXPERIMENTAL}>
  PLUS_VITA_DIRECT_UPDATER=$<AND:$<BOOL:${PLUS_VITA_FINAL_007}>,$<NOT:$<BOOL:${PLUS_VITA_TEST_007_B9}>>>
  PLUS_VITA_APP_VERSION="${PLUS_VITA_PUBLIC_VERSION}"
  $<$<OR:$<BOOL:${PLUS_VITA_TEST_006_B4}>,$<BOOL:${PLUS_VITA_FINAL_007}>>:PLUS_VITA_DISPLAY_VERSION=\"${PLUS_VITA_DISPLAY_VERSION}\">
  PLUS_VITA_PS3_STARTUP_SAMPLE=$<BOOL:${PLUS_VITA_PS3_STARTUP_SAMPLE}>
  PLUS_VITA_PS3_REPLAY=$<BOOL:${PLUS_VITA_PS3_REPLAY}>
  PLUS_VITA_PS3_LIVE=$<BOOL:${PLUS_VITA_PS3_LIVE}>
  PLUS_VITA_RELEASE_CANDIDATE=$<BOOL:${PLUS_VITA_RELEASE_CANDIDATE}>
  PLUS_VITA_RELEASE_PS3=$<BOOL:${PLUS_VITA_RELEASE_PS3}>
  PLUS_VITA_FONT_COMPARISON=$<AND:$<BOOL:${PLUS_VITA_FONT_COMPARISON}>,$<NOT:$<BOOL:${PLUS_VITA_DIAGNOSTIC_APP}>>>
  PLUS_VITA_FONT_DEFAULT_FREETYPE=$<AND:$<BOOL:${PLUS_VITA_FONT_DEFAULT_FREETYPE}>,$<NOT:$<BOOL:${PLUS_VITA_DIAGNOSTIC_APP}>>>
  PLUS_VITA_INPUT_WORKER=$<BOOL:${PLUS_VITA_INPUT_WORKER}>
  PLUS_VITA_DIAGNOSTIC_APP=$<BOOL:${PLUS_VITA_DIAGNOSTIC_APP}>
  PLUS_VITA_DEFERRED_LOG=$<OR:$<BOOL:${PLUS_VITA_DEFERRED_LOG}>,$<NOT:$<BOOL:${PLUS_VITA_DIAGNOSTIC_APP}>>>
  CHIAKI_LIB_ENABLE_MBEDTLS=1
  MBEDTLS_ALLOW_PRIVATE_ACCESS=1
)

if(PLUS_VITA_TLS_PROBE_URL)
  target_compile_definitions(${PROJECT_NAME} PRIVATE
    PLUS_VITA_TLS_PROBE_URL="${PLUS_VITA_TLS_PROBE_URL}"
  )
endif()

set(PLUS_VITA_VPK_FILES)
if(PLUS_VITA_BETA2)
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/third_party/quirc/LICENSE" "licenses/quirc.txt" FILE "${CMAKE_CURRENT_LIST_DIR}/third_party/qrcodegen/LICENSE" "licenses/qrcodegen.txt")
endif()
list(APPEND PLUS_VITA_VPK_FILES FILE
  "${CMAKE_CURRENT_LIST_DIR}/cacert.pem" "cacert.pem")
list(APPEND PLUS_VITA_VPK_FILES FILE
  "${CMAKE_CURRENT_LIST_DIR}/../external/opus-1.6.1/COPYING" "licenses/opus.txt")
list(APPEND PLUS_VITA_VPK_FILES FILE
  "${PLUS_VITA_GF_ROOT}/License.txt" "licenses/gf-complete.txt")
list(APPEND PLUS_VITA_VPK_FILES FILE
  "${PLUS_VITA_JERASURE_ROOT}/License.txt" "licenses/jerasure.txt")
if(NOT PLUS_VITA_DIAGNOSTIC_APP)
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/branding/icon0.png" "sce_sys/icon0.png")
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/branding/menu.pvi" "branding/menu.pvi")
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/branding/wordmark.pvi" "branding/wordmark.pvi")
  foreach(PLUS_VITA_LIVEAREA_FILE bg.png startup.png template.xml)
    list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/branding/livearea/${PLUS_VITA_LIVEAREA_FILE}" "sce_sys/livearea/contents/${PLUS_VITA_LIVEAREA_FILE}")
  endforeach()
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/branding/splash.pvi" "branding/splash.pvi")
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/third_party/stb-image-license.txt" "licenses/stb-image.txt")
endif()
if((PLUS_VITA_FONT_COMPARISON OR PLUS_VITA_FONT_DEFAULT_FREETYPE) AND NOT PLUS_VITA_DIAGNOSTIC_APP)
  set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
  set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
  set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
  set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
  set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
  add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../external/freetype" "${CMAKE_BINARY_DIR}/freetype" EXCLUDE_FROM_ALL)
  target_sources(${PROJECT_NAME} PRIVATE src/app/font_freetype.c)
  if(PLUS_VITA_FONT_COMPARISON)
    target_sources(${PROJECT_NAME} PRIVATE src/app/comparison_capture.c)
  endif()
  target_link_libraries(${PROJECT_NAME} PRIVATE freetype)
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/fonts/NotoSans-Regular.ttf" "fonts/NotoSans-Regular.ttf")
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/fonts/OFL.txt" "licenses/noto-sans.txt")
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/../external/freetype/docs/FTL.TXT" "licenses/freetype.txt")
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/fonts/NOTICE.txt" "licenses/font-notice.txt")
  list(APPEND PLUS_VITA_VPK_FILES FILE "${CMAKE_CURRENT_LIST_DIR}/assets/fonts/FreeType-ThirdParty.txt" "licenses/freetype-third-party.txt")
endif()
if(PLUS_VITA_TLS_TRUSTED_CA_FILE)
  if(NOT EXISTS "${PLUS_VITA_TLS_TRUSTED_CA_FILE}")
    message(FATAL_ERROR "Trusted test CA does not exist: ${PLUS_VITA_TLS_TRUSTED_CA_FILE}")
  endif()
  target_compile_definitions(${PROJECT_NAME} PRIVATE PLUS_VITA_TLS_TRUSTED_PROBE=1)
  list(APPEND PLUS_VITA_VPK_FILES FILE
    "${PLUS_VITA_TLS_TRUSTED_CA_FILE}" "local_probe_ca.der")
endif()
if(PLUS_VITA_PUBLIC_HTTPS_URL)
  target_compile_definitions(${PROJECT_NAME} PRIVATE
    PLUS_VITA_PUBLIC_HTTPS_URL="${PLUS_VITA_PUBLIC_HTTPS_URL}"
  )
endif()
if(PLUS_VITA_POST_ECHO_URL)
  target_compile_definitions(${PROJECT_NAME} PRIVATE
    PLUS_VITA_POST_ECHO_URL="${PLUS_VITA_POST_ECHO_URL}"
  )
endif()
if(PLUS_VITA_PUBLIC_APOLLO_TEST)
  target_compile_definitions(${PROJECT_NAME} PRIVATE
    PLUS_VITA_PUBLIC_APOLLO_TEST=1)
endif()

target_link_options(${PROJECT_NAME} PRIVATE
  -Wl,--gc-sections
)

# VitaSDK aligns the next load segment to 64 KiB. Reserve space for the
# SCE module/import metadata added by vita-elf-create after linking.
# The embedded CA bundle exposed a gap of less than the required 4196 bytes.
target_link_options(${PROJECT_NAME} PRIVATE "-Wl,--defsym=__sce_headroom=16384")

# Some VitaSDK distributions ship an OpenSSL-backed static libcurl, while the
# accepted Windows SDK uses mbedTLS. Resolve optional curl dependencies only
# inside the target SDK; never use the host computer's TLS libraries.
find_library(PLUS_VITA_CURL_SSL_LIBRARY NAMES ssl
  PATHS "$ENV{VITASDK}/arm-vita-eabi/lib" NO_DEFAULT_PATH)
find_library(PLUS_VITA_CURL_CRYPTO_LIBRARY NAMES crypto
  PATHS "$ENV{VITASDK}/arm-vita-eabi/lib" NO_DEFAULT_PATH)
set(PLUS_VITA_CURL_TLS_LIBRARIES)
set(PLUS_VITA_CURL_LIBRARY curl)
if(PLUS_VITA_CURL_ROOT)
  set(PLUS_VITA_CURL_LIBRARY "${PLUS_VITA_CURL_ROOT}/lib/libcurl.a")
elseif(PLUS_VITA_CURL_SSL_LIBRARY AND PLUS_VITA_CURL_CRYPTO_LIBRARY)
  list(APPEND PLUS_VITA_CURL_TLS_LIBRARIES
    "${PLUS_VITA_CURL_SSL_LIBRARY}" "${PLUS_VITA_CURL_CRYPTO_LIBRARY}")
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
	plus_vita_jerasure
	opus
	SceAudio_stub
	json-c
  ${PLUS_VITA_CURL_LIBRARY}
  ${PLUS_VITA_CURL_TLS_LIBRARIES}
  mbedtls
  mbedx509
  mbedcrypto
  z
  zstd
  pthread
  SceLibKernel_stub
  SceCtrl_stub
  SceMotion_stub
  SceTouch_stub
  SceDisplay_stub
  SceGxm_stub
  SceAppUtil_stub
  SceCommonDialog_stub
  SceKernelThreadMgr_stub
  SceKernelModulemgr_stub
  SceIofilemgr_stub
  SceProcessmgr_stub
  SceRtc_stub
  SceSysmem_stub
  SceNet_stub
  SceNetCtl_stub
  ScePower_stub
  SceHttp_stub
  SceSsl_stub
  SceSysmodule_stub
  ScePromoterUtil_stub
  SceAppMgr_stub
	ScePgf_stub
	ScePvf_stub
  SceVideodec_stub
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
  PLUS_VITA_HEVC_GXM=$<BOOL:${PLUS_VITA_TEST_007_B10}>
  PLUS_VITA_HEVC=$<BOOL:${PLUS_VITA_HEVC}>
  PLUS_VITA_HEVC_REQUEST=$<BOOL:${PLUS_VITA_HEVC_REQUEST}>)
if(PLUS_VITA_HEVC)
  target_sources(${PROJECT_NAME} PRIVATE src/platform/hevc_sw.c)
  target_include_directories(${PROJECT_NAME} PRIVATE "${PLUS_VITA_FFMPEG_ROOT}/include")
  target_link_libraries(${PROJECT_NAME} PRIVATE
    "${PLUS_VITA_FFMPEG_ROOT}/lib/libavcodec.a"
    "${PLUS_VITA_FFMPEG_ROOT}/lib/libswscale.a"
    "${PLUS_VITA_FFMPEG_ROOT}/lib/libavutil.a" pthread m z)
endif()

if(PLUS_VITA_TEST_007_B10)
  target_sources(${PROJECT_NAME} PRIVATE src/platform/hevc_gxm.c)
  set_target_properties(${PROJECT_NAME} PROPERTIES LINKER_LANGUAGE CXX)
  find_package(SDL2 CONFIG QUIET)
  if(TARGET SDL2::SDL2-static)
    set(PV_SDL SDL2::SDL2-static)
  elseif(TARGET SDL2::SDL2)
    set(PV_SDL SDL2::SDL2)
  else()
    set(PV_SDL SDL2)
  endif()
  target_link_libraries(${PROJECT_NAME} PRIVATE ${PV_SDL} pthread m z SceGxm_stub SceAudio_stub SceAudioIn_stub SceTouch_stub SceHid_stub SceMotion_stub SceSysmodule_stub SceAppMgr_stub SceAppUtil_stub SceCommonDialog_stub SceIme_stub SceRtc_stub SceDisplay_stub SceCtrl_stub ScePower_stub SceLibKernel_stub SceKernelThreadMgr_stub SceSysmem_stub SceProcessmgr_stub)
endif()
vita_create_self(${PROJECT_NAME}.self ${PROJECT_NAME} UNSAFE)
vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} ${PROJECT_NAME}.self
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  ${PLUS_VITA_VPK_FILES}
)
