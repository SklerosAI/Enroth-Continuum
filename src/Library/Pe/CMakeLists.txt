cmake_minimum_required(VERSION 3.27 FATAL_ERROR)

set(LIBRARY_PE_SOURCES
        PeImage.cpp)

set(LIBRARY_PE_HEADERS
        PeImage.h)

add_library(library_pe STATIC ${LIBRARY_PE_SOURCES} ${LIBRARY_PE_HEADERS})
target_link_libraries(library_pe PUBLIC utility)
target_check_style(library_pe)

if(OE_BUILD_TESTS)
    set(TEST_LIBRARY_PE_SOURCES
            Tests/PeImage_ut.cpp)

    add_library(test_library_pe OBJECT ${TEST_LIBRARY_PE_SOURCES})
    target_link_libraries(test_library_pe PUBLIC testing_unit library_pe)

    target_check_style(test_library_pe)

    target_link_libraries(OpenEnroth_UnitTest PUBLIC test_library_pe)
endif()
