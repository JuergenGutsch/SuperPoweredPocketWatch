idf_component_register(SRCS "main.cpp" "build_time.cpp"
                       PRIV_REQUIRES watch_core watch_face
                       INCLUDE_DIRS "")

# Touch build_time.cpp on every build so __DATE__/__TIME__ are always fresh
# (the clock starts from the build time until Wi-Fi sync exists).
add_custom_target(refresh_build_time ALL
                  COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_LIST_DIR}/build_time.cpp)
add_dependencies(${COMPONENT_LIB} refresh_build_time)
