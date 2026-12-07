bundle_app(TARGET_NAME test_library)
add_test(NAME library_round_trip COMMAND test_library "${ASSETS_PATH}/test_lib/test.json")
set_tests_properties(library_round_trip PROPERTIES LABELS cpu TIMEOUT 120)
