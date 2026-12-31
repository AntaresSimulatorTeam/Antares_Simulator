include(${CMAKE_SOURCE_DIR}/src/tests/macros.cmake)

add_boost_test(test-intermediate
    SRC test_intermediate.cpp dummyVariable.h
  LIBS antares-solver-variable)

add_boost_test(test-surveyresults
  SRC test_surveyresults.cpp
  LIBS
  antares-solver-variable
  result_writer)

add_boost_test(test-residual-load
  SRC test_residual_load.cpp
  LIBS
  antares-solver-variable)

add_boost_test(test-near-price-cap
  SRC test_near_price_cap.cpp
  LIBS antares-solver-variable result_writer)

add_boost_test(test-congestion-probability
  SRC test_congestion_probability.cpp
  LIBS
  antares-solver-variable)

add_boost_test(test-marginal-cost
  SRC test_marginal_cost.cpp
  LIBS
  antares-solver-variable)

add_boost_test(test-dynamic-aggregation
    SRC test_dynamic.cpp
    LIBS
    antares-solver-variable
    in-memory-study)

add_boost_test(test-setofareas-reports
    SRC test_setofareas_reports.cpp
    LIBS
    antares-solver-variable
    result_writer)

add_boost_test(test-nodu-by-plant
    SRC test_NbOfDispatchedUnitsByPlant.cpp
    LIBS
    antares-solver-variable
    in-memory-study)

add_boost_test(test-ramping-cost-year-end
    SRC test_ramping_cost_year_end.cpp
    LIBS
    antares-solver-variable
    in-memory-study)
