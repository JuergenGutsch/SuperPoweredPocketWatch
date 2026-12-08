# watch_face: the analog watch face (LVGL). Hardware/graphics code, so it is
# not part of the host unit tests; its math lives in watch_core.
#
# assets/ and generated/ are produced by tools/render_watchface.py (clock)
# and tools/render_oscilloscope.py (Nova's AI-mode screen, scope_*).
idf_component_register(SRCS "src/watch_face.cpp"
                            "src/ai_face.cpp"
                            "src/status_face.cpp"
                       INCLUDE_DIRS "include"
                       PRIV_INCLUDE_DIRS "generated"
                       REQUIRES watch_core
                       EMBED_FILES "assets/dial.bin"
                                   "assets/gear_overlay.bin"
                                   "assets/gear_large.bin"
                                   "assets/gear_small.bin"
                                   "assets/gear_mid.bin"
                                   "assets/hand_hour.bin"
                                   "assets/hand_hour_shadow.bin"
                                   "assets/hand_minute.bin"
                                   "assets/hand_minute_shadow.bin"
                                   "assets/hand_second.bin"
                                   "assets/hand_second_shadow.bin"
                                   "assets/boss_center.bin"
                                   "assets/boss_sub.bin"
                                   "assets/scope_background.bin"
                                   "assets/scope_lamp_lit.bin")
