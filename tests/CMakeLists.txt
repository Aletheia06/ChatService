add_executable(chat_config_test
  config_test.cc
)
target_link_libraries(chat_config_test PRIVATE chat_common)

add_test(NAME chat_config_test COMMAND chat_config_test)

add_executable(chat_protocol_test
  protocol_test.cc
)
target_link_libraries(chat_protocol_test PRIVATE chat_common)

add_test(NAME chat_protocol_test COMMAND chat_protocol_test)

add_executable(chat_call_manager_test
  call_manager_test.cc
  ${PROJECT_SOURCE_DIR}/server/CallManager.cc
)
target_include_directories(chat_call_manager_test PRIVATE
  ${PROJECT_SOURCE_DIR}
  ${PROJECT_SOURCE_DIR}/muduo
)
target_link_libraries(chat_call_manager_test PRIVATE muduo_base)

add_test(NAME chat_call_manager_test COMMAND chat_call_manager_test)

add_executable(chat_server_metrics_test
  server_metrics_test.cc
  ${PROJECT_SOURCE_DIR}/server/ServerMetrics.cc
)
target_include_directories(chat_server_metrics_test PRIVATE
  ${PROJECT_SOURCE_DIR}
  ${PROJECT_SOURCE_DIR}/muduo
)
target_link_libraries(chat_server_metrics_test PRIVATE muduo_base)

add_test(NAME chat_server_metrics_test COMMAND chat_server_metrics_test)

add_executable(chat_auth_storage_test
  auth_storage_test.cc
)
target_link_libraries(chat_auth_storage_test PRIVATE chat_storage)

add_test(NAME chat_auth_storage_test COMMAND chat_auth_storage_test)

add_executable(chat_message_lifecycle_storage_test
  message_lifecycle_storage_test.cc
)
target_link_libraries(chat_message_lifecycle_storage_test PRIVATE chat_storage)

add_test(NAME chat_message_lifecycle_storage_test
  COMMAND chat_message_lifecycle_storage_test)

add_executable(chat_room_persistence_storage_test
  room_persistence_storage_test.cc
)
target_link_libraries(chat_room_persistence_storage_test PRIVATE chat_storage)

add_test(NAME chat_room_persistence_storage_test
  COMMAND chat_room_persistence_storage_test)

add_executable(chat_history_search_storage_test
  history_search_storage_test.cc
)
target_link_libraries(chat_history_search_storage_test PRIVATE chat_storage)

add_test(NAME chat_history_search_storage_test
  COMMAND chat_history_search_storage_test)
