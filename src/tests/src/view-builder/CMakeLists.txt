include(${CMAKE_SOURCE_DIR}/src/tests/macros.cmake)

add_boost_test(test-view-builder
    SRC test_view_builder.cpp
    LIBS
    Antares::view-builder
    antares-solver-variable
    Antares::antares-core
    Antares::modeler-lib
    test_utils_unit
    yaml-cpp::yaml-cpp)

add_boost_test(test-views-calendar
    SRC test_calendar.cpp
    LIBS
    Antares::view-builder
    Antares::antares-core
    Antares::result_writer)
