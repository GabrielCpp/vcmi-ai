add_library(vanguard_bridge STATIC
	src/herald.cpp
	src/stage.cpp
	src/trial.cpp
)
target_include_directories(vanguard_bridge PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(vanguard_bridge PUBLIC vanguard_domain vanguard_sim)
vanguard_configure_library(vanguard_bridge)
