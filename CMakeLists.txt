cmake_minimum_required(VERSION 3.20)
project(SIXBODY VERSION 0.1.0 LANGUAGES CXX)

add_library(sixbody_dsp dsp/simulator.cpp)
target_include_directories(sixbody_dsp PUBLIC dsp)
target_compile_features(sixbody_dsp PUBLIC cxx_std_20)
set_target_properties(sixbody_dsp PROPERTIES CXX_EXTENSIONS OFF)

add_executable(sixbody-sim
    backends/simulator/main.cpp
    backends/simulator/pcm.cpp
    backends/simulator/render.cpp
)
target_link_libraries(sixbody-sim PRIVATE sixbody_dsp)
set_target_properties(sixbody-sim PROPERTIES CXX_EXTENSIONS OFF)

include(CTest)
if(BUILD_TESTING)
    add_executable(sixbody-tests tests/simulator.cpp)
    target_link_libraries(sixbody-tests PRIVATE sixbody_dsp)
    set_target_properties(sixbody-tests PROPERTIES CXX_EXTENSIONS OFF)
    add_test(NAME sixbody.routing COMMAND sixbody-tests routing)
    add_test(NAME sixbody.dsp COMMAND sixbody-tests dsp)
    add_test(NAME sixbody.faults COMMAND sixbody-tests faults)
endif()
