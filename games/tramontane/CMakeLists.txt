# tramontane: Tramontane, two fleets on a chart table sailing by the winds they hold (README "Tramontane").
#   tramontane        the game
#   tramontane_auto   the self-playing cart cart-smoke runs (CPU Hard against CPU Normal, rematches by itself)
#   tramontane_test_rules   the rules tests (native only; tests/tramontane-rules.mjs runs them)
set(TM_SRC src/main.c src/match.c src/rules.c src/art.c src/sound.c src/tips.c)
set(TM_ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets)
bk_add_app(tramontane PLAYERS 2 SOURCES ${TM_SRC} ASSETS ${TM_ASSETS} ART ${CMAKE_CURRENT_SOURCE_DIR}/art TITLE "Tramontane" DESCRIPTION "Two fleets on a chart table, five wind cards between them: sail by a wind you hold, then pass it on. Sink the other flagship or take its harbour." AUTHOR "Luis Montes")
bk_add_app(tramontane_auto SOURCES ${TM_SRC} ASSETS ${TM_ASSETS} PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/tramontane.txt TITLE "Tramontane Self-Playing" DESCRIPTION "Tramontane played by two CPU seats." AUTHOR "Luis Montes")
target_compile_definitions(tramontane_auto PRIVATE TRAMONTANE_AUTO=1)
foreach(t tramontane tramontane_auto)
  target_include_directories(${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
endforeach()

if(NOT CW_CART)
  add_executable(tramontane_test_rules tests/test_rules.c src/rules.c ${BOARDKIT_RULES_SOURCES})
  target_include_directories(tramontane_test_rules PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${BOARDKIT_DIR}/..)
  target_link_libraries(tramontane_test_rules PRIVATE cartwheel m)
endif()
