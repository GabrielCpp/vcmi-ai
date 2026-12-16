cmake_minimum_required(VERSION 3.16)

set(VANGUARD_TOP_LEVEL OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
	set(VANGUARD_TOP_LEVEL ON)
	project(vanguard_core LANGUAGES CXX)
endif()

add_library(vanguard_core STATIC
	src/sight.cpp
	src/judgement.cpp
	src/intent.cpp
	src/kingdom.cpp
	src/foresight.cpp
	src/books.cpp
	src/bestiary.cpp
	src/outfit.cpp
	src/regroup.cpp
	src/passage.cpp
	src/sim/army.cpp
	src/sim/start.cpp
	src/sim/odds.cpp
	src/sim/growth.cpp
	src/sim/atlas.cpp
	src/sim/position.cpp
	src/sim/rulebook.cpp
	src/sim/campaign.cpp
	src/sim/herald.cpp
	src/sim/breeder.cpp
	src/sim/worth.cpp
	src/sim/trial.cpp
	src/sim/campaigner.cpp
	src/sim/objective.cpp
	src/sim/chooser.cpp
	src/sim/land.cpp
	src/sim/morning.cpp
	src/sim/stage.cpp
	src/sim/beyond.cpp
	src/sim/sightings.cpp
	src/sim/rivalry.cpp
	src/sim/hazard.cpp
	src/sim/scorer.cpp
	src/sim/legs.cpp
)
target_include_directories(vanguard_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(vanguard_core PUBLIC cxx_std_20)
set_target_properties(vanguard_core PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS OFF)
target_compile_options(vanguard_core PRIVATE -Wall -Wextra -Werror)

if(VANGUARD_TOP_LEVEL)
	set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
	add_subdirectory(${GTEST_DIR} gtest EXCLUDE_FROM_ALL)
	add_executable(vanguard_core_tests
		tests/scripted_game.cpp
		tests/test_sight.cpp
		tests/test_judgement.cpp
		tests/test_intent.cpp
		tests/test_kingdom.cpp
		tests/test_foresight.cpp
		tests/test_bestiary.cpp
		tests/test_outfit.cpp
		tests/test_regroup.cpp
		tests/test_passage.cpp
		tests/sim/test_army.cpp
		tests/sim/test_start.cpp
		tests/sim/test_odds.cpp
		tests/sim/test_growth.cpp
		tests/sim/test_atlas.cpp
		tests/sim/test_rulebook.cpp
		tests/sim/test_raid.cpp
		tests/sim/test_campaign.cpp
		tests/sim/test_capture.cpp
		tests/sim/test_refit.cpp
		tests/sim/test_works.cpp
		tests/sim/test_output.cpp
		tests/sim/test_breeder.cpp
		tests/sim/test_trial.cpp
		tests/sim/test_campaigner.cpp
		tests/sim/test_objective.cpp
		tests/sim/test_land.cpp
		tests/sim/test_morning.cpp
		tests/sim/test_stage.cpp
		tests/sim/test_beyond.cpp
		tests/sim/test_sightings.cpp
		tests/sim/test_rivalry.cpp
		tests/sim/test_hazard.cpp
		tests/sim/test_scorer.cpp
		tests/sim/test_chooser.cpp
		tests/sim/test_legs.cpp
	)
	target_link_libraries(vanguard_core_tests PRIVATE vanguard_core gtest gtest_main)
	target_include_directories(vanguard_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
	target_compile_options(vanguard_core_tests PRIVATE -Wall -Wextra -Werror)
	add_executable(vanguard_sim tools/vanguard_sim.cpp tools/replay.cpp tools/guards.cpp)
	target_link_libraries(vanguard_sim PRIVATE vanguard_core)
	target_compile_options(vanguard_sim PRIVATE -Wall -Wextra -Werror)
	enable_testing()
	add_test(NAME vanguard_core_tests COMMAND vanguard_core_tests)
endif()
