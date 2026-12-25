get_filename_component(TH07_SOURCE_DIR
  "${CMAKE_CURRENT_LIST_DIR}/../third_party/eagler-touhou" ABSOLUTE)
get_filename_component(TH07_IOS_PATCH
  "${CMAKE_CURRENT_LIST_DIR}/../patches/th07-ios-native.patch" ABSOLUTE)

execute_process(
  COMMAND git -C "${TH07_SOURCE_DIR}" apply --unidiff-zero --reverse --check "${TH07_IOS_PATCH}"
  RESULT_VARIABLE TH07_IOS_PATCH_ALREADY_APPLIED
  OUTPUT_QUIET
  ERROR_QUIET)

if(TH07_IOS_PATCH_ALREADY_APPLIED EQUAL 0)
  return()
endif()

execute_process(
  COMMAND git -C "${TH07_SOURCE_DIR}" apply --unidiff-zero --check "${TH07_IOS_PATCH}"
  RESULT_VARIABLE TH07_IOS_PATCH_CHECK
  OUTPUT_VARIABLE TH07_IOS_PATCH_OUTPUT
  ERROR_VARIABLE TH07_IOS_PATCH_ERROR)
if(NOT TH07_IOS_PATCH_CHECK EQUAL 0)
  message(FATAL_ERROR
    "The TH07 iOS compatibility patch does not apply to the checked-out source.\n"
    "${TH07_IOS_PATCH_OUTPUT}${TH07_IOS_PATCH_ERROR}")
endif()

execute_process(
  COMMAND git -C "${TH07_SOURCE_DIR}" apply --unidiff-zero "${TH07_IOS_PATCH}"
  RESULT_VARIABLE TH07_IOS_PATCH_RESULT
  OUTPUT_VARIABLE TH07_IOS_PATCH_OUTPUT
  ERROR_VARIABLE TH07_IOS_PATCH_ERROR)
if(NOT TH07_IOS_PATCH_RESULT EQUAL 0)
  message(FATAL_ERROR
    "Failed to apply the TH07 iOS compatibility patch.\n"
    "${TH07_IOS_PATCH_OUTPUT}${TH07_IOS_PATCH_ERROR}")
endif()
