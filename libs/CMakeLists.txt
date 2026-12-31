cmake_minimum_required(VERSION 3.16)

get_filename_component(VANGUARD_LIBS_PARENT "${CMAKE_CURRENT_SOURCE_DIR}" DIRECTORY)
set(VANGUARD_LIBS_STANDALONE OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR OR CMAKE_SOURCE_DIR STREQUAL VANGUARD_LIBS_PARENT)
	set(VANGUARD_LIBS_STANDALONE ON)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
	project(vanguard_libs LANGUAGES CXX)
endif()

function(vanguard_configure_library target)
	target_compile_features(${target} PUBLIC cxx_std_20)
	set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS OFF)
	target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
endfunction()

add_subdirectory(domain)
add_subdirectory(sim)
add_subdirectory(bridge)
add_subdirectory(planners/kingdom)
add_subdirectory(planners/bred)
add_subdirectory(planners/chooser)
add_subdirectory(planners/marshal)
add_subdirectory(planners/wave)
add_subdirectory(planners/random)
add_subdirectory(planners/utility)
add_subdirectory(planners/rhea)
add_subdirectory(planners/htn)
add_subdirectory(planners/flow)
add_subdirectory(planners/mcts)

if(VANGUARD_LIBS_STANDALONE AND DEFINED GTEST_DIR)
	set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
	add_subdirectory(${GTEST_DIR} gtest EXCLUDE_FROM_ALL)

	add_library(vanguard_testing STATIC
		testing/scripted_game.cpp
	)
	target_include_directories(vanguard_testing PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/testing)
	target_link_libraries(vanguard_testing PUBLIC vanguard_domain vanguard_planner_kingdom)
	vanguard_configure_library(vanguard_testing)

	add_executable(vanguard_core_tests
		domain/tests/test_bestiary.cpp
		domain/tests/test_outfit.cpp
		domain/tests/test_regroup.cpp
		domain/tests/test_passage.cpp
		domain/tests/test_retreat.cpp
		domain/tests/test_skill.cpp
		planners/kingdom/tests/test_sight.cpp
		planners/kingdom/tests/test_judgement.cpp
		planners/kingdom/tests/test_intent.cpp
		planners/kingdom/tests/test_kingdom.cpp
		planners/kingdom/tests/test_kingdom_generality.cpp
		planners/kingdom/tests/test_foresight.cpp
		sim/tests/test_army.cpp
		sim/tests/test_start.cpp
		sim/tests/test_odds.cpp
		sim/tests/test_growth.cpp
		sim/tests/test_atlas.cpp
		sim/tests/test_rulebook.cpp
		sim/tests/test_raid.cpp
		sim/tests/test_campaign.cpp
		sim/tests/test_capture.cpp
		sim/tests/test_refit.cpp
		sim/tests/test_works.cpp
		sim/tests/test_output.cpp
		sim/tests/test_land.cpp
		sim/tests/test_morning.cpp
		sim/tests/test_beyond.cpp
		sim/tests/test_sightings.cpp
		sim/tests/test_rivalry.cpp
		sim/tests/test_hazard.cpp
		sim/tests/test_loan.cpp
		sim/tests/test_legs.cpp
		sim/tests/test_war.cpp
		bridge/tests/test_stage.cpp
		bridge/tests/test_trial.cpp
		planners/bred/tests/test_breeder.cpp
		planners/bred/tests/test_objective.cpp
		planners/bred/tests/test_campaigner.cpp
		planners/chooser/tests/test_scorer.cpp
		planners/chooser/tests/test_chooser.cpp
		planners/marshal/tests/test_marshal.cpp
		planners/wave/tests/test_wave.cpp
		planners/wave/tests/test_wave_generality.cpp
		planners/random/tests/test_random.cpp
		planners/utility/tests/test_curves.cpp
		planners/utility/tests/test_profiles.cpp
		planners/utility/tests/test_utility.cpp
		planners/utility/tests/test_utility_generality.cpp
		planners/rhea/tests/test_rhea.cpp
		planners/rhea/tests/test_rhea_generality.cpp
		planners/htn/tests/test_htn.cpp
		planners/htn/tests/test_htn_generality.cpp
		planners/flow/tests/test_flow.cpp
		planners/flow/tests/test_flow_generality.cpp
		planners/mcts/tests/test_mcts.cpp
		planners/mcts/tests/test_mcts_generality.cpp
	)
	target_include_directories(vanguard_core_tests PRIVATE
		${CMAKE_CURRENT_SOURCE_DIR}/sim/tests
		${CMAKE_CURRENT_SOURCE_DIR}/bridge/tests
	)
	target_link_libraries(vanguard_core_tests PRIVATE
		vanguard_testing
		vanguard_domain
		vanguard_sim
		vanguard_bridge
		vanguard_planner_kingdom
		vanguard_planner_bred
		vanguard_planner_chooser
		vanguard_planner_marshal
		vanguard_planner_wave
		vanguard_planner_random
		vanguard_planner_utility
		vanguard_planner_rhea
		vanguard_planner_htn
		vanguard_planner_flow
		vanguard_planner_mcts
		gtest
		gtest_main
	)
	target_compile_options(vanguard_core_tests PRIVATE -Wall -Wextra -Werror)
	enable_testing()
	add_test(NAME vanguard_core_tests COMMAND vanguard_core_tests)
endif()
