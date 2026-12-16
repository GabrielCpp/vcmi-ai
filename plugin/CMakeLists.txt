add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core ${CMAKE_BINARY_DIR}/vanguard-core)

set(Vanguard_SRCS
		main.cpp
		StdInc.cpp
		Busy.cpp
		Foes.cpp
		Handover.cpp
		Keepsake.cpp
		Survey.cpp
		Troops.cpp
		VanguardAI.cpp
		VcmiGame.cpp
		Mechanics.cpp
		BattleLog.cpp
		Outfit.cpp
		Seasoned.cpp
)

set(Vanguard_HEADERS
		StdInc.h
		Busy.h
		Foes.h
		Handover.h
		Keepsake.h
		Survey.h
		BattleLog.h
		Outfit.h
		Seasoned.h
		Troops.h
		VanguardAI.h
		VcmiGame.h
		Mechanics.h
)

get_target_property(NULLKILLER_DIR Nullkiller2 SOURCE_DIR)
get_target_property(NULLKILLER_SOURCES Nullkiller2 SOURCES)
list(FILTER NULLKILLER_SOURCES EXCLUDE REGEX "(^|/)(main|StdInc|Settings)\\.cpp$")
list(FILTER NULLKILLER_SOURCES INCLUDE REGEX "\\.cpp$")
list(TRANSFORM NULLKILLER_SOURCES PREPEND "${NULLKILLER_DIR}/")
add_library(VanguardNullkiller OBJECT ${NULLKILLER_SOURCES} Tuning.cpp)
set_target_properties(VanguardNullkiller PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(VanguardNullkiller PUBLIC ${NULLKILLER_DIR})
target_link_libraries(VanguardNullkiller PUBLIC vcmi fuzzylite::fuzzylite TBB::tbb)

add_library(Vanguard SHARED ${Vanguard_SRCS} ${Vanguard_HEADERS})
install(TARGETS Vanguard RUNTIME DESTINATION ${AI_LIB_DIR} LIBRARY DESTINATION ${AI_LIB_DIR})

target_include_directories(Vanguard PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR})
target_link_libraries(Vanguard PRIVATE vcmi vanguard_core VanguardNullkiller TBB::tbb)

vcmi_set_output_dir(Vanguard "AI")
enable_pch(Vanguard)

get_target_property(BATTLE_DIR BattleAI SOURCE_DIR)
get_target_property(BATTLE_SOURCES BattleAI SOURCES)
list(FILTER BATTLE_SOURCES INCLUDE REGEX "\\.cpp$")
list(FILTER BATTLE_SOURCES EXCLUDE REGEX "(^|/)(StdInc|BattleAI)\\.cpp$")
list(TRANSFORM BATTLE_SOURCES PREPEND "${BATTLE_DIR}/")
file(READ "${BATTLE_DIR}/BattleAI.cpp" BATTLE_MAIN)
string(REPLACE "return startInfo->difficulty < 4 ? 2 : 10;" "return 10;" BATTLE_KING "${BATTLE_MAIN}")
if(BATTLE_KING STREQUAL BATTLE_MAIN)
	message(FATAL_ERROR "BattleAI no longer sets its simulation turns where VanguardBattle expects")
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/VanguardBattle.cpp" "${BATTLE_KING}")
add_library(VanguardBattle SHARED ${BATTLE_SOURCES} "${CMAKE_CURRENT_BINARY_DIR}/VanguardBattle.cpp")
target_include_directories(VanguardBattle PRIVATE ${BATTLE_DIR})
target_link_libraries(VanguardBattle PRIVATE vcmi)
vcmi_set_output_dir(VanguardBattle "AI")
add_dependencies(Vanguard VanguardBattle)
