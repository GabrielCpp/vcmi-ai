add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core ${CMAKE_BINARY_DIR}/vanguard-core)

set(Vanguard_SRCS
		main.cpp
		StdInc.cpp
		Busy.cpp
		Foes.cpp
		Handover.cpp
		Survey.cpp
		Troops.cpp
		VanguardAI.cpp
		VcmiGame.cpp
		Mechanics.cpp
		Outfit.cpp
)

set(Vanguard_HEADERS
		StdInc.h
		Busy.h
		Foes.h
		Handover.h
		Survey.h
		Outfit.h
		Troops.h
		VanguardAI.h
		VcmiGame.h
		Mechanics.h
)

add_library(Vanguard SHARED ${Vanguard_SRCS} ${Vanguard_HEADERS})
install(TARGETS Vanguard RUNTIME DESTINATION ${AI_LIB_DIR} LIBRARY DESTINATION ${AI_LIB_DIR})

target_include_directories(Vanguard PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR})
target_link_libraries(Vanguard PRIVATE vcmi vanguard_core TBB::tbb)

vcmi_set_output_dir(Vanguard "AI")
enable_pch(Vanguard)
