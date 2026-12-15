# libgstrtkaudio has no header. Like modules/webos/ndl/fakelib, the linker script aliases the functions the module
# looks for to a dummy, which is all the library needs to be found by its name.
add_library(gstrtkaudio-mock SHARED dummy.c)
set_target_properties(gstrtkaudio-mock PROPERTIES OUTPUT_NAME gstrtkaudio-1.0 SOVERSION 0)
target_link_options(gstrtkaudio-mock PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gstrtkaudio.lds)
