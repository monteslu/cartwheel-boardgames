# bolthaulers (Bolt Haulers): salvage crews bolt freighters together and fly them through rocks and raiders, for 2 to 4
# players (README.md, the Bolt Haulers section).
#   bolthaulers       the game
#   bolthaulers_auto  CPU crews on every seat, match after match: what cart-smoke runs
#   bolthaulers_rules_test   headless rules and CPU tests (native only; tests/bolthaulers-rules.mjs runs it)
set(BH_RULES_SRC src/rules.c src/cpu.c)
set(BH_SRC ${BH_RULES_SRC} src/game.c src/view.c src/sound.c src/main.c src/tips.c)
set(BH_DESC "Salvage crews bolt freighters together from a yard of scrap modules, then fly them past rocks, raiders and markets. Tiles knocked off can split a hull in two. Three rounds with bigger hulls, most credits wins. One to four players on one screen, computer crews at Easy, Normal and Hard")
bk_add_app(bolthaulers PLAYERS 4 SOURCES ${BH_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets ART art PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/bolthaulers.txt TITLE "Bolt Haulers"
           DESCRIPTION "${BH_DESC}" AUTHOR "Luis Montes")
bk_add_app(bolthaulers_auto SOURCES ${BH_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets ART art PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/bolthaulers.txt TITLE "Bolt Haulers Autoplay"
           DESCRIPTION "Bolt Haulers with computer crews on every seat" AUTHOR "Luis Montes")
target_compile_definitions(bolthaulers_auto PRIVATE BOLTHAULERS_AUTO=1)
foreach(_a bolthaulers bolthaulers_auto)
  target_include_directories(${_a} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
endforeach()
if(NOT CW_CART)
  add_executable(bolthaulers_rules_test tests/rules_test.c ${BH_RULES_SRC} ${BOARDKIT_RULES_SOURCES})
  target_include_directories(bolthaulers_rules_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${BOARDKIT_DIR}/..)
  target_link_libraries(bolthaulers_rules_test PRIVATE cartwheel m)
endif()
