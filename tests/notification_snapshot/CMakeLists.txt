add_executable(notification_snapshot_test main.cpp
    ../../app/notificationsnapshot.cpp ../../app/notificationwatcher.cpp ../../app/logbus.cpp)
target_include_directories(notification_snapshot_test PRIVATE ${PROJECT_SOURCE_DIR}/app ${PROJECT_SOURCE_DIR})
target_link_libraries(notification_snapshot_test PRIVATE Qt6::Core)
set_target_properties(notification_snapshot_test PROPERTIES AUTOMOC ON)
add_test(NAME notification_snapshot COMMAND notification_snapshot_test)
