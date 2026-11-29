# cupola: Cupola, building towers on a sunny island terrace for two to four players (README "Cupola").
#   cupola          the game
#   cupola_auto     the self-playing cart cart-smoke runs (CPU seats, rematches by themselves)
#   cupola_test_rules   the rules tests (native only; tests/cupola-rules.mjs runs them)
set(CU_SRC src/main.c src/game.c src/rules.c src/art.c src/sound.c)
set(CU_ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets)
bk_add_app(cupola SOURCES ${CU_SRC} ASSETS ${CU_ASSETS} ART ${CMAKE_CURRENT_SOURCE_DIR}/art TITLE "Cupola" DESCRIPTION "Step your builders up the white towers of a sunny island terrace and be first onto the third level, while your rivals cap the tops with blue cupolas. Two to four players, optional gifts that bend the rules." AUTHOR "Luis Montes")
bk_add_app(cupola_auto SOURCES ${CU_SRC} ASSETS ${CU_ASSETS} PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/cupola.txt TITLE "Cupola Self-Playing" DESCRIPTION "Cupola played by computer seats." AUTHOR "Luis Montes")
target_compile_definitions(cupola_auto PRIVATE CUPOLA_AUTO=1)
foreach(t cupola cupola_auto)
  target_include_directories(${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
endforeach()

if(NOT CW_CART)
  add_executable(cupola_test_rules tests/test_rules.c src/rules.c ${BOARDKIT_RULES_SOURCES})
  target_include_directories(cupola_test_rules PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${BOARDKIT_DIR}/..)
  target_link_libraries(cupola_test_rules PRIVATE cartwheel m)
endif()
