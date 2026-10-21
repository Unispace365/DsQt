cmake_minimum_required(VERSION 3.29)

# Unit tests for the generic list models: dsqt::model::DiffListModel (Core) and, when the Bridge module is enabled,
# dsqt::model::DsRecordListModel (Bridge). Both are checked with QAbstractItemModelTester.
#
# Enabled by -DDSQT_BUILD_TESTS=ON (see Library/CMakeLists.txt and run-tests.ps1).

project(test_ds_models VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.9 REQUIRED COMPONENTS Core Test)
qt_standard_project_setup(REQUIRES 6.9)

enable_testing()

function(add_model_test NAME)
    qt_add_executable(${NAME} ${NAME}.cpp)
    target_link_libraries(${NAME} PRIVATE ${ARGN} Qt6::Test)
    set_target_properties(${NAME} PROPERTIES WIN32_EXECUTABLE FALSE)
    add_test(NAME ${NAME} COMMAND ${NAME}
        -o "${CMAKE_CURRENT_BINARY_DIR}/${NAME}.xml,junitxml"
        -o -,txt
    )
    set_tests_properties(${NAME} PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

add_model_test(tst_difflistmodel Dsqt::Core)

if(TARGET Dsqt::Bridge)
    add_model_test(tst_recordlistmodel Dsqt::Bridge)
endif()
