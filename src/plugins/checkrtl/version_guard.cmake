# Writes the version line of the yosys the plugin is built for
# (`yosys -V`) as a C++ string literal: version_guard.h compares it with
# the yosys that loads the plugin.
#   cmake -DYOSYS=<yosys> -DOUT=<dir>/yosys_built_for.inc -P version_guard.cmake
execute_process(COMMAND ${YOSYS} -V OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "version_guard.cmake: `${YOSYS} -V` failed")
endif()
set(text "R\"CHECKRTL_V(${version})CHECKRTL_V\"\n")
if(EXISTS ${OUT})
  file(READ ${OUT} old)
endif()
if(NOT "${old}" STREQUAL "${text}")
  file(WRITE ${OUT} "${text}")
endif()
