find_package(Qt6 6.12 REQUIRED COMPONENTS Test Quick Qml)
qt_add_executable(test_ds_sizing quicktest.cpp)
target_link_libraries(test_ds_sizing PRIVATE
    Qt6::Test Qt6::Quick Qt6::Qml Dsqt::Waffles Dsqt::Core)
set_target_properties(test_ds_sizing PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME test_ds_sizing COMMAND test_ds_sizing
    -o "${CMAKE_CURRENT_BINARY_DIR}/sizing-results.xml,junitxml" -o -,txt)
set_tests_properties(test_ds_sizing PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic"
    TIMEOUT 120)
