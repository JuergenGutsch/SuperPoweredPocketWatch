# watch_core: hardware-independent logic. Must not depend on any ESP-IDF
# component, so the same sources also build in tests/host on the PC.
idf_component_register(SRCS "src/clock_math.cpp"
                       INCLUDE_DIRS "include")
