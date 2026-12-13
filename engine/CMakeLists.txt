# The Baroque Consort engine. Plain C++17, no JUCE, no plugin code: the notes of the piece and the player
# (transport, own clock, note handling).

add_library(baroque_engine STATIC
    src/ColdSong.cpp
    src/Consort.cpp
    src/Player.cpp
)

target_include_directories(baroque_engine PUBLIC include)
target_compile_features(baroque_engine PUBLIC cxx_std_17)
# No fused multiply-adds: the sums come out the same on Apple silicon and Intel as in the Scripter script.
if(NOT MSVC)
    target_compile_options(baroque_engine PRIVATE -ffp-contract=off)
endif()

if(BAROQUE_BUILD_TESTS)
    add_executable(baroque_engine_test tests/engine_test.cpp)
    target_link_libraries(baroque_engine_test PRIVATE baroque_engine)
    add_test(NAME engine COMMAND baroque_engine_test)

    # Runs scenarios for tools/scripter/test/compare.js, which holds the plugin against the Scripter script.
    add_executable(baroque_dump tests/dump.cpp)
    target_link_libraries(baroque_dump PRIVATE baroque_engine)
    find_program(NODE_EXECUTABLE node)
    if(NODE_EXECUTABLE)
        add_test(NAME scripter_compare
                 COMMAND ${NODE_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/scripter/test/compare.js $<TARGET_FILE:baroque_dump>)
        add_test(NAME coldsong_data COMMAND ${NODE_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gen_coldsong.js --check)
    else()
        message(FATAL_ERROR "node is needed: the engine is tested against the Scripter script")
    endif()
endif()
