# libgstrtkaudio has no header. The functions here are the ones the Realtek GStreamer plugins import from it.
add_library(gstrtkaudio-mock SHARED gstrtkaudio.c)
set_target_properties(gstrtkaudio-mock PROPERTIES OUTPUT_NAME gstrtkaudio-1.0 SOVERSION 0)

# Stands in for libgstomx and libgstrtkalsa. Like them it is a plugin: loaded with dlopen, and libgstrtkaudio is
# only in its local scope.
add_library(gstrtk-plugins-mock MODULE gstrtk_plugins.c)
target_link_libraries(gstrtk-plugins-mock PRIVATE gstrtkaudio-mock)
