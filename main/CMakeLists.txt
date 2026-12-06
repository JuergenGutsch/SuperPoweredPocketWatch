idf_component_register(SRCS "main.cpp"
                            "build_time.cpp"
                            "time_sync.cpp"
                            "pmic_axp2101.cpp"
                            "audio.cpp"
                            "wake_word.cpp"
                            "display.cpp"
                            "voice_session.cpp"
                            "wifi_link.cpp"
                            "deepgram_agent.cpp"
                            "ai_smoke_test.cpp"
                            "cpu_monitor.cpp"
                       PRIV_REQUIRES watch_core watch_face
                                     esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_spi esp_lcd
                                     esp_wifi esp_netif esp_event nvs_flash esp_timer mbedtls
                       INCLUDE_DIRS "")

# Touch build_time.cpp on every build so __DATE__/__TIME__ are always fresh
# (the clock starts from the build time until Wi-Fi sync).
add_custom_target(refresh_build_time ALL
                  COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_CURRENT_LIST_DIR}/build_time.cpp)
add_dependencies(${COMPONENT_LIB} refresh_build_time)
