# northlightfair (Northlight Fair): a far-north trading fair of public bids for 2 to 4 players (README.md, the
# Northlight Fair section).
#   northlightfair        the game
#   northlightfair_auto   CPU seats on every seat, match after match: what cart-smoke runs
#   northlightfair_rules_test, northlightfair_cpu_test   headless tests (native only; tests/northlightfair-rules.mjs runs them)
set(NF_RULES src/rules.c src/cpu.c)
set(NF_SRC ${NF_RULES} src/game.c src/art.c src/main.c)
set(NF_DESC "A trading fair in the far north over three seasons, for one to four players on one screen. Draw goods onto the row or ring the bell, then bid with numbered seal stones in the open. Hazards cost the winner, northern lights end the season. Computer traders at Easy, Normal and Hard")
bk_add_app(northlightfair PLAYERS 4 SOURCES ${NF_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets ART art PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/northlightfair.txt
           TITLE "Northlight Fair" DESCRIPTION "${NF_DESC}" AUTHOR "Luis Montes")
bk_add_app(northlightfair_auto SOURCES ${NF_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets ART art PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/northlightfair.txt
           TITLE "Northlight Fair Autoplay" DESCRIPTION "Northlight Fair with computer traders on every seat" AUTHOR "Luis Montes")
target_compile_definitions(northlightfair_auto PRIVATE NF_AUTO=1)
foreach(_a northlightfair northlightfair_auto)
  target_include_directories(${_a} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
endforeach()
if(NOT CW_CART)
  foreach(_t rules cpu)
    add_executable(northlightfair_${_t}_test tests/${_t}_test.c ${NF_RULES} ${BOARDKIT_RULES_SOURCES})
    target_include_directories(northlightfair_${_t}_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${BOARDKIT_DIR}/..)
    target_link_libraries(northlightfair_${_t}_test PRIVATE cartwheel m)
  endforeach()
  add_custom_target(northlightfair_tests) # tests/northlightfair-rules.mjs builds and runs them
  add_dependencies(northlightfair_tests northlightfair_rules_test northlightfair_cpu_test)
endif()
