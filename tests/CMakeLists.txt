if (NOT SS4S_ENABLE_TESTS)
    return()
endif ()

enable_testing()

message(STATUS "Configuring SS4S tests")
set(TEST_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../include ${CMAKE_CURRENT_SOURCE_DIR}/../src)
set(TEST_LIBRARIES pthread)

function(ss4s_add_test NAME)
    cmake_parse_arguments(TEST "" "" "SOURCES;ARGS;LIBRARIES" ${ARGN})
    set(SS4S_TEST_CASE "ss4s_test_${NAME}")
    add_executable(${SS4S_TEST_CASE} ${TEST_SOURCES})
    add_test(${NAME} ${SS4S_TEST_CASE} ${TEST_ARGS})
    target_include_directories(${SS4S_TEST_CASE} PRIVATE ${TEST_INCLUDES})
    target_link_libraries(${SS4S_TEST_CASE} PRIVATE ss4s ${TEST_LIBRARIES})
    set_target_properties(${SS4S_TEST_CASE} PROPERTIES
            BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH_USE_LINK_PATH TRUE
            INSTALL_RPATH "${SS4S_MODULE_LIBRARY_OUTPUT_DIRECTORY}")
    set_tests_properties(${NAME} PROPERTIES SKIP_RETURN_CODE 127)
    set(SS4S_TEST_CASE ${SS4S_TEST_CASE} PARENT_SCOPE)
endfunction()

configure_file(../samples/av-threaded/sample.pcm ${CMAKE_CURRENT_BINARY_DIR} COPYONLY)
configure_file(../samples/av-threaded/sample.h264 ${CMAKE_CURRENT_BINARY_DIR} COPYONLY)

ss4s_add_test(initialization SOURCES test_initialization.c)

ss4s_add_test(feed_guard SOURCES test_feed_guard.c)
ss4s_add_test(ndl_render_stats_sampling SOURCES test_ndl_render_stats_sampling.c)
ss4s_add_test(video_stats_enabled SOURCES test_video_stats_enabled.c)
set_tests_properties(video_stats_enabled PROPERTIES TIMEOUT 15)
target_include_directories(${SS4S_TEST_CASE} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../modules/interface/include)
ss4s_add_test(ndl_bench_stats SOURCES test_ndl_bench_stats.c)

if (TARGET ss4s-webos-utils)
    ss4s_add_test(webos_end_of_sequence SOURCES test_webos_end_of_sequence.c)
    target_link_libraries(${SS4S_TEST_CASE} PRIVATE ss4s-webos-utils)
    target_compile_definitions(${SS4S_TEST_CASE} PRIVATE _GNU_SOURCE)
endif ()

ss4s_add_test(video_concurrent_lifecycle_dummy SOURCES test_video_concurrent_lifecycle.c ARGS dummy)

# A driver that runs the test's hooks from inside its calls, for tests that need a call to be in progress
add_library(ss4s-test-driver SHARED test_driver_module.c)
set_target_properties(ss4s-test-driver PROPERTIES PREFIX "")
target_link_libraries(ss4s-test-driver PRIVATE ss4s-module-api)

# For a test that opens ss4s-test-driver. It loads the module by path first, so ss4s finds it by name afterwards.
macro(ss4s_add_driver_test NAME)
    ss4s_add_test(${NAME} ${ARGN})
    set_tests_properties(${NAME} PROPERTIES TIMEOUT 15)
    add_dependencies(${SS4S_TEST_CASE} ss4s-test-driver)
    target_link_libraries(${SS4S_TEST_CASE} PRIVATE ss4s-module-api ${CMAKE_DL_LIBS})
    target_compile_definitions(${SS4S_TEST_CASE} PRIVATE TEST_DRIVER_MODULE="$<TARGET_FILE:ss4s-test-driver>")
endmacro()

ss4s_add_driver_test(audio_capabilities SOURCES test_audio_capabilities.c)
ss4s_add_driver_test(video_stats_during_open_close SOURCES test_video_stats_during_open_close.c)
ss4s_add_driver_test(feed_during_audio_open_close_shared SOURCES test_feed_during_audio_open_close.c ARGS shared)
ss4s_add_driver_test(feed_during_audio_open_close_independent
        SOURCES test_feed_during_audio_open_close.c ARGS independent)
ss4s_add_driver_test(player_close_open_streams_shared SOURCES test_player_close_open_streams.c ARGS shared)
ss4s_add_driver_test(player_close_open_streams_independent
        SOURCES test_player_close_open_streams.c ARGS independent)

ss4s_add_test(ndl_pts SOURCES test_ndl_pts.c)
target_include_directories(${SS4S_TEST_CASE} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../modules/webos/ndl/webos5)

set(SMP_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../modules/webos/smp/src)
ss4s_add_test(smp_video_info SOURCES test_smp_video_info.c ${SMP_SRC_DIR}/smp_video_info.c)
target_include_directories(${SS4S_TEST_CASE} PRIVATE ${SMP_SRC_DIR})
target_compile_definitions(${SS4S_TEST_CASE} PRIVATE _GNU_SOURCE)

# Builds the SMP module sources against stand-ins for Starfish, and a stub of pbnjson, which the host doesn't have
if (TARGET ss4s-webos-utils)
    # smp_reload_new_player is built as for the modules that use new player objects for each load
    foreach (SMP_TEST smp_reload smp_reload_new_player)
        ss4s_add_test(${SMP_TEST} SOURCES test_smp_reload.c ${SMP_SRC_DIR}/smp_player.c ${SMP_SRC_DIR}/smp_video.c
                ${SMP_SRC_DIR}/smp_audio.c ${SMP_SRC_DIR}/smp_video_info.c)
        set_tests_properties(${SMP_TEST} PROPERTIES TIMEOUT 15)
        target_include_directories(${SS4S_TEST_CASE} PRIVATE stubs ${SMP_SRC_DIR} ${SMP_SRC_DIR}/../wrapper)
        target_link_libraries(${SS4S_TEST_CASE} PRIVATE ss4s-module-api ss4s-webos-utils)
        target_compile_definitions(${SS4S_TEST_CASE} PRIVATE _GNU_SOURCE)
    endforeach ()
    target_compile_definitions(ss4s_test_smp_reload_new_player PRIVATE SS4S_SMP_NEW_PLAYER_PER_LOAD)
endif ()

ss4s_add_test(pcm_playback_sdl SOURCES test_pcm_playback.c ARGS sdl)
ss4s_add_test(pcm_playback_alsa SOURCES test_pcm_playback.c ARGS alsa)
ss4s_add_test(pcm_playback_pulse SOURCES test_pcm_playback.c ARGS pulse)

ss4s_add_test(pcm_playback_mmal SOURCES test_h264_playback.c ARGS mmal)

ss4s_add_test(h264_playback_lgnc SOURCES test_h264_playback.c ARGS lgnc)

# Builds the module sources against an NDL with a real callback thread, which the shared mock does not have
if (TARGET ss4s-module-ndl-webos4)
    set(NDL_WEBOS4_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../modules/webos/ndl/webos4)
    ss4s_add_test(ndl_webos4_close SOURCES test_ndl_webos4_close.c ${NDL_WEBOS4_DIR}/ndl_module.c
            ${NDL_WEBOS4_DIR}/ndl_player.c ${NDL_WEBOS4_DIR}/ndl_audio.c ${NDL_WEBOS4_DIR}/ndl_video.c)
    set_tests_properties(ndl_webos4_close PROPERTIES TIMEOUT 15)
    target_include_directories(${SS4S_TEST_CASE} PRIVATE ${NDL_WEBOS4_DIR})
    target_include_directories(${SS4S_TEST_CASE} SYSTEM PRIVATE ${NDL_DIRECTMEDIA_INCLUDE_DIRS})
    target_link_libraries(${SS4S_TEST_CASE} PRIVATE ss4s-module-api ss4s-webos-utils ${CMAKE_DL_LIBS})
endif ()

# The ndl-webos5 tunnel mode fix interposes a function of the Realtek GStreamer libraries, so it needs a mock of one
if (TARGET ss4s-module-ndl-webos5 AND TARGET gstrtkaudio-mock)
    set(NDL_WEBOS5_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../modules/webos/ndl/webos5)
    add_library(ss4s-test-ndl-webos5-tunnel-fix MODULE ndl_webos5_tunnel_fix_module.c)
    target_include_directories(ss4s-test-ndl-webos5-tunnel-fix PRIVATE ${NDL_WEBOS5_DIR})
    target_include_directories(ss4s-test-ndl-webos5-tunnel-fix SYSTEM PRIVATE ${NDL_DIRECTMEDIA_INCLUDE_DIRS})
    target_link_libraries(ss4s-test-ndl-webos5-tunnel-fix PRIVATE ss4s-module-api ${CMAKE_DL_LIBS})
    target_compile_definitions(ss4s-test-ndl-webos5-tunnel-fix PRIVATE NDL_DIRECTMEDIA_API_VERSION=2 _GNU_SOURCE)

    ss4s_add_test(ndl_webos5_tunnel_fix SOURCES test_ndl_webos5_tunnel_fix.c)
    add_dependencies(${SS4S_TEST_CASE} ss4s-test-ndl-webos5-tunnel-fix gstrtkaudio-mock)
    target_include_directories(${SS4S_TEST_CASE} SYSTEM PRIVATE ${NDL_DIRECTMEDIA_INCLUDE_DIRS})
    target_link_libraries(${SS4S_TEST_CASE} PRIVATE ${CMAKE_DL_LIBS})
    target_compile_definitions(${SS4S_TEST_CASE} PRIVATE NDL_DIRECTMEDIA_API_VERSION=2
            TUNNEL_FIX_MODULE="$<TARGET_FILE:ss4s-test-ndl-webos5-tunnel-fix>"
            GSTRTKAUDIO_MOCK="$<TARGET_FILE:gstrtkaudio-mock>")
endif ()

if (TARGET ss4s-module-ndl-webos5)
    set(NDL_WEBOS5_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../modules/webos/ndl/webos5)
    ss4s_add_test(ndl_webos5_opus_layout SOURCES test_ndl_webos5_opus_layout.c ${NDL_WEBOS5_DIR}/ndl_module.c
            ${NDL_WEBOS5_DIR}/ndl_player.c ${NDL_WEBOS5_DIR}/ndl_audio.c ${NDL_WEBOS5_DIR}/ndl_video.c
            ${NDL_WEBOS5_DIR}/ndl_tunnel_fix.c)
    target_include_directories(${SS4S_TEST_CASE} PRIVATE ${NDL_WEBOS5_DIR})
    target_include_directories(${SS4S_TEST_CASE} SYSTEM PRIVATE ${NDL_DIRECTMEDIA_INCLUDE_DIRS})
    target_link_libraries(${SS4S_TEST_CASE} PRIVATE ss4s-module-api ss4s-opus-empty ss4s-webos-utils ${CMAKE_DL_LIBS})
    target_compile_definitions(${SS4S_TEST_CASE} PRIVATE NDL_DIRECTMEDIA_API_VERSION=2 _GNU_SOURCE)
endif ()
