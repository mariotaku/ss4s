if (NOT SS4S_TARGET_WEBOS AND NOT SS4S_ENABLE_TESTS)
    return()
endif ()

add_subdirectory(utils)

# The libplayerAPIs wrapper is shared by the SMP modules and ndl-webos5
find_package(PkgConfig REQUIRED)
if (NOT LIBPLAYERAPIS_FOUND)
    pkg_check_modules(LIBPLAYERAPIS libplayerAPIs)
endif ()
if (LIBPLAYERAPIS_FOUND)
    add_subdirectory(smp/wrapper)
endif ()

add_subdirectory(ndl)
add_subdirectory(lgnc)
add_subdirectory(smp)
