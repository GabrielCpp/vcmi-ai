add_executable(vanguard_sim_cli
	main.cpp
	setup.cpp
	inspect.cpp
	breed.cpp
	roll.cpp
	mornings.cpp
	guards.cpp
	replay.cpp
	wave_diag.cpp
)
set_target_properties(vanguard_sim_cli PROPERTIES OUTPUT_NAME vanguard_sim)
target_link_libraries(vanguard_sim_cli PRIVATE
	vanguard_domain
	vanguard_sim
	vanguard_bridge
	vanguard_planner_bred
	vanguard_planner_chooser
	vanguard_planner_wave
)
target_compile_options(vanguard_sim_cli PRIVATE -Wall -Wextra -Werror)
