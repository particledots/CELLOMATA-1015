# The CELLOMATA engine. Plain C++17, no JUCE, no plugin code: the 16 cells (Grid.h), the scales (Scales.h), the CC stream
# (CcStream, from Func Tione) and the whole engine: song position, seeds, notes, values (Engine).

add_library(cello_engine STATIC
    src/CcStream.cpp
    src/Engine.cpp
)

target_include_directories(cello_engine PUBLIC include)
target_compile_features(cello_engine PUBLIC cxx_std_17)

if(CELLO_BUILD_TESTS)
    add_executable(cello_engine_test tests/engine_test.cpp)
    target_link_libraries(cello_engine_test PRIVATE cello_engine)
    add_test(NAME engine COMMAND cello_engine_test)

    # Songs made with 0.1.0 sound the same: today's engine against a frozen copy of the 0.1.0 one.
    add_executable(cello_unchanged_test tests/unchanged_test.cpp tests/frozen-0.1.0/Engine.cpp tests/frozen-0.1.0/CcStream.cpp)
    target_include_directories(cello_unchanged_test PRIVATE tests/frozen-0.1.0)
    target_link_libraries(cello_unchanged_test PRIVATE cello_engine)
    add_test(NAME unchanged COMMAND cello_unchanged_test)

    # Writes the engine's real MIDI stream to stdout; the mapper test (Node.js) feeds it through the Scripter mapper.
    add_executable(cello_ccdump tests/ccdump.cpp)
    target_link_libraries(cello_ccdump PRIVATE cello_engine)

    find_program(NODE_EXE node)
    if(NODE_EXE)
        add_test(NAME mapper
                 COMMAND ${CMAKE_COMMAND} -E env
                         CELLO_CCDUMP=$<TARGET_FILE:cello_ccdump>
                         ${NODE_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mapper_test.js
                         ${CMAKE_SOURCE_DIR}/tools/mapper/Cellomata-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/FuncTione-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Ogdoad-Mapper.js)
    endif()
endif()
