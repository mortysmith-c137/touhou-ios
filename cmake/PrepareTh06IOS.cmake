get_filename_component(TH06_SOURCE_DIR
  "${CMAKE_CURRENT_LIST_DIR}/../third_party/eagler-touhou" ABSOLUTE)
get_filename_component(TH06_IOS_PATCH
  "${CMAKE_CURRENT_LIST_DIR}/../patches/th06-ios-native.patch" ABSOLUTE)

execute_process(
  COMMAND git -C "${TH06_SOURCE_DIR}" apply --unidiff-zero --reverse --check "${TH06_IOS_PATCH}"
  RESULT_VARIABLE TH06_IOS_PATCH_ALREADY_APPLIED
  OUTPUT_QUIET
  ERROR_QUIET)

if(TH06_IOS_PATCH_ALREADY_APPLIED EQUAL 0)
  return()
endif()

execute_process(
  COMMAND git -C "${TH06_SOURCE_DIR}" apply --unidiff-zero --check "${TH06_IOS_PATCH}"
  RESULT_VARIABLE TH06_IOS_PATCH_CHECK
  OUTPUT_VARIABLE TH06_IOS_PATCH_OUTPUT
  ERROR_VARIABLE TH06_IOS_PATCH_ERROR)
if(NOT TH06_IOS_PATCH_CHECK EQUAL 0)
  message(FATAL_ERROR
    "The TH06 iOS compatibility patch does not apply to the checked-out source.\n"
    "${TH06_IOS_PATCH_OUTPUT}${TH06_IOS_PATCH_ERROR}")
endif()

execute_process(
  COMMAND git -C "${TH06_SOURCE_DIR}" apply --unidiff-zero "${TH06_IOS_PATCH}"
  RESULT_VARIABLE TH06_IOS_PATCH_RESULT
  OUTPUT_VARIABLE TH06_IOS_PATCH_OUTPUT
  ERROR_VARIABLE TH06_IOS_PATCH_ERROR)
if(NOT TH06_IOS_PATCH_RESULT EQUAL 0)
  message(FATAL_ERROR
    "Failed to apply the TH06 iOS compatibility patch.\n"
    "${TH06_IOS_PATCH_OUTPUT}${TH06_IOS_PATCH_ERROR}")
endif()
