idf_component_register(SRCS "watch_core.c" "watch_draw.c" "font12.c" INCLUDE_DIRS "include")
target_compile_features(${COMPONENT_LIB} PRIVATE c_std_17)
