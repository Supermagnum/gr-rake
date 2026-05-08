function(gr_rake4_add_ut name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(
    ${name}
    PRIVATE gnuradio4::gnuradio-options gnuradio4::gnuradio-core gnuradio4::gnuradio-blocklib-core
            gnuradio4::gr-rake ut)
  add_test(NAME ${name} COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:${name}>)
endfunction()

gr_rake4_add_ut(qa_RakeReceiverCc)
gr_rake4_add_ut(qa_GpsParser)
