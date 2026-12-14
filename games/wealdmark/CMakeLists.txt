# wealdmark (title: Wealdmark): lay land tiles into one growing landscape and stand wardens on its lanes, towns,
# chapels and meadows.
#   wealdmark             the game
#   wealdmark_auto        the self-playing cart (CPU seats on every seat, cart-smoke runs it)
#   wealdmark_rules_test  the rules, the CPU levels and full CPU games headless (native only; tests/wealdmark-rules.mjs)
set(WM_RULES src/tiles.c src/rules.c src/cpu.c)
set(WM_SRC src/main.c src/game.c src/view.c src/art.c src/tips.c ${WM_RULES})
set(WM_META TITLE "Wealdmark" DESCRIPTION "Draw land tiles and lay them into one growing countryside of lanes, walled towns, chapels and meadows, then stand your wardens on them to score, against friends or the computer." AUTHOR "Luis Montes")
set(WM_PROGRAMS PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/wealdmark.txt)
bk_add_app(wealdmark PLAYERS 4 SOURCES ${WM_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets ART ${CMAKE_CURRENT_SOURCE_DIR}/art ${WM_PROGRAMS} ${WM_META})
bk_add_app(wealdmark_auto SOURCES ${WM_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets ${WM_PROGRAMS} ${WM_META})
target_compile_definitions(wealdmark_auto PRIVATE WEALDMARK_AUTOPILOT=1)
if(NOT CW_CART)
  add_executable(wealdmark_rules_test tests/rules_test.c src/art.c ${WM_RULES} ${BOARDKIT_RULES_SOURCES})
  target_include_directories(wealdmark_rules_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${BOARDKIT_DIR}/..)
  target_link_libraries(wealdmark_rules_test PRIVATE cartwheel m)
endif()
