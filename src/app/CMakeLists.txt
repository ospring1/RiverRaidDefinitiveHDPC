add_executable(RiverRaidLauncher WIN32
  main.cpp
  app.cpp
  ui.cpp
  game_session.cpp
  coop.cpp
  renderer.cpp
  audio.cpp
  input.cpp
  config.cpp
  i18n.cpp
  paths.cpp
  gl.cpp
  log.cpp
)
target_compile_definitions(RiverRaidLauncher PRIVATE RR_VERSION="${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
if(WIN32)
  target_sources(RiverRaidLauncher PRIVATE app.rc)
endif()
target_include_directories(RiverRaidLauncher PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(RiverRaidLauncher PRIVATE rr_core rr_imgui SDL3::SDL3-static)

# Headless co-op test: runs GameSession with scripted input and logs events.
if(RR_BUILD_TOOLS)
  add_executable(rr_cooptest ${PROJECT_SOURCE_DIR}/tools/coop_test.cpp game_session.cpp coop.cpp)
  target_include_directories(rr_cooptest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(rr_cooptest PRIVATE rr_core SDL3::SDL3-static)
endif()

# Copy the portable folder skeleton next to the executable.
add_custom_command(TARGET RiverRaidLauncher POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:RiverRaidLauncher>/game
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:RiverRaidLauncher>/mods
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:RiverRaidLauncher>/texture
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:RiverRaidLauncher>/save
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/dist/game/README.txt $<TARGET_FILE_DIR:RiverRaidLauncher>/game/README.txt
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/dist/mods/README.txt $<TARGET_FILE_DIR:RiverRaidLauncher>/mods/README.txt
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/dist/texture/README.txt $<TARGET_FILE_DIR:RiverRaidLauncher>/texture/README.txt
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/dist/save/README.txt $<TARGET_FILE_DIR:RiverRaidLauncher>/save/README.txt
)
