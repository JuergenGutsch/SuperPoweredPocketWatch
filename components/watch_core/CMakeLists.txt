# watch_core: hardware-independent logic. Must not depend on any ESP-IDF
# component, so the same sources also build in tests/host on the PC.
idf_component_register(SRCS "src/clock_math.cpp"
                            "src/gear_train.cpp"
                            "src/build_time.cpp"
                            "src/civil_time.cpp"
                            "src/display_policy.cpp"
                            "src/button_gesture.cpp"
                            "src/screen_controller.cpp"
                            "src/axp2101_regs.cpp"
                            "src/audio_dsp.cpp"
                            "src/conversation.cpp"
                            "src/ai_visuals.cpp"
                            "src/wifi_demand.cpp"
                            "src/device_status.cpp"
                            "src/deepgram_protocol.cpp"
                       INCLUDE_DIRS "include")
