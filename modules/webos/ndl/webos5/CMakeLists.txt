ss4s_add_module(ndl-webos5 FOR_AUDIO FOR_VIDEO IN_GROUP ndl DISPLAY_NAME "webOS NDL"
        SOURCES ndl_module.c ndl_player.c ndl_audio.c ndl_video.c
        WEIGHT 50 CONFLICTS lgnc OS_VERSION ">=5")
if (NOT SS4S_MODULE_TARGET)
    return()
endif ()

if (NOT OPUS_FOUND)
    pkg_check_modules(OPUS opus)
endif ()
if (NOT OPUS_FOUND)
    include(ExternalOPUS)
endif ()

add_library(ss4s-opus-empty STATIC opus_empty.c)
target_include_directories(ss4s-opus-empty PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(ss4s-opus-empty PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        C_VISIBILITY_PRESET hidden)

add_library(ss4s-opus-fix STATIC opus_fix.c)
target_include_directories(ss4s-opus-fix PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} SYSTEM PRIVATE ${OPUS_INCLUDE_DIRS})
target_link_libraries(ss4s-opus-fix PUBLIC ${OPUS_LIBRARIES} PRIVATE ss4s-module-api)
set_target_properties(ss4s-opus-fix PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        C_VISIBILITY_PRESET hidden)


target_include_directories(${SS4S_MODULE_TARGET} SYSTEM PRIVATE ${NDL_DIRECTMEDIA_INCLUDE_DIRS} ${OPUS_INCLUDE_DIRS})
target_link_libraries(${SS4S_MODULE_TARGET} PRIVATE ${NDL_DIRECTMEDIA_V2_LIBRARIES} ${OPUS_LIBRARIES}
        pthread dl ss4s-opus-empty ss4s-opus-fix ss4s-webos-utils)
target_compile_definitions(${SS4S_MODULE_TARGET} PRIVATE NDL_DIRECTMEDIA_API_VERSION=2 _GNU_SOURCE)
target_compile_options(${SS4S_MODULE_TARGET} PRIVATE -Wno-error=attributes)

# On webOS 5, NDL downmixes multichannel audio when it is loaded together with video. Playing video in a separate
# Starfish player keeps all channels; it needs the SMP module's libplayerAPIs wrapper and SDL's exported windows.
enable_language(CXX OPTIONAL)
if (NOT LIBPLAYERAPIS_FOUND)
    pkg_check_modules(LIBPLAYERAPIS libplayerAPIs)
endif ()
if (NOT SDL2_FOUND)
    pkg_check_modules(SDL2 sdl2)
endif ()
if (LIBPLAYERAPIS_FOUND AND SDL2_FOUND)
    # Built here rather than shared with the SMP module, which is configured after this one
    set(SMP_WRAPPER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../smp/wrapper)
    add_library(ss4s-ndl-playerapis STATIC ${SMP_WRAPPER_DIR}/StarfishMediaAPIs_C.cpp)
    set_target_properties(ss4s-ndl-playerapis PROPERTIES CXX_STANDARD 11 POSITION_INDEPENDENT_CODE ON
            CXX_VISIBILITY_PRESET hidden)
    target_include_directories(ss4s-ndl-playerapis PUBLIC ${SMP_WRAPPER_DIR}
            SYSTEM PRIVATE ${LIBPLAYERAPIS_INCLUDE_DIRS})
    target_link_libraries(ss4s-ndl-playerapis PUBLIC ${LIBPLAYERAPIS_LIBRARIES} stdc++)

    target_sources(${SS4S_MODULE_TARGET} PRIVATE ndl_split_video.c)
    target_include_directories(${SS4S_MODULE_TARGET} SYSTEM PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(${SS4S_MODULE_TARGET} PRIVATE ss4s-ndl-playerapis ${SDL2_LIBRARIES})
    target_compile_definitions(${SS4S_MODULE_TARGET} PRIVATE SS4S_NDL_SPLIT_VIDEO=1)
else ()
    message(STATUS "ndl-webos5: libplayerAPIs or SDL2 not found, video with multichannel audio will downmix it")
endif ()