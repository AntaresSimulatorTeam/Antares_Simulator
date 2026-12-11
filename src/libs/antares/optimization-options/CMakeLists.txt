set(PROJ optimization-options)

set(SRC
    include/antares/optimization-options/options.h
    include/antares/optimization-options/extract_QP_params.h
    extract_QP_params.cpp
    options.cpp
)

add_library(${PROJ} ${SRC})

target_link_libraries(${PROJ}
        PUBLIC
        ortools::ortools
        PRIVATE
        Boost::headers
)

target_include_directories(${PROJ}
        PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

add_library(Antares::${PROJ} ALIAS ${PROJ})

install(DIRECTORY   include/antares
        DESTINATION "include")
