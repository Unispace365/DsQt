find_package(Qt6 6.12 REQUIRED COMPONENTS Test Quick Qml)
qt_add_executable(test_ds_mouse_touch tst_mousetouch.cpp)
target_link_libraries(test_ds_mouse_touch PRIVATE Qt6::Test Qt6::Quick Qt6::Qml Dsqt::Core)
set_target_properties(test_ds_mouse_touch PROPERTIES WIN32_EXECUTABLE FALSE)
add_test(NAME test_ds_mouse_touch COMMAND test_ds_mouse_touch)
set_tests_properties(test_ds_mouse_touch PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic"
    TIMEOUT 60)
