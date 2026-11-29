# bolthaulers (Bolt Haulers): salvage crews bolt freighters together and fly them through rocks and raiders, for 2 to 4
# players (README.md, the Bolt Haulers section).
#   bolthaulers       the game
#   bolthaulers_auto  CPU crews on every seat, match after match: what cart-smoke runs
#   bolthaulers_rules_test   headless rules and CPU tests (native only; tests/bolthaulers-rules.mjs runs it)
set(BH_RULES_SRC src/rules.c src/cpu.c)
if(NOT CW_CART)
  add_executable(bolthaulers_rules_test tests/rules_test.c ${BH_RULES_SRC} ${BOARDKIT_RULES_SOURCES})
  target_include_directories(bolthaulers_rules_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${BOARDKIT_DIR}/..)
  target_link_libraries(bolthaulers_rules_test PRIVATE cartwheel m)
endif()
