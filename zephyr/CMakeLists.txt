# SPDX-License-Identifier: AGPL-3.0-or-later

if(CONFIG_AIFES)
  set(AIFES_SRC ${ZEPHYR_CURRENT_MODULE_DIR}/src)

  zephyr_library_named(aifes)

  # Public headers: #include <aifes.h>
  zephyr_include_directories(${AIFES_SRC})

  file(GLOB_RECURSE AIFES_BASIC_SRCS
    ${AIFES_SRC}/basic/base/*.c
    ${AIFES_SRC}/basic/default/*.c
    ${AIFES_SRC}/basic/express/*.c
  )
  zephyr_library_sources(${AIFES_BASIC_SRCS})

  if(CONFIG_AIFES_CNN)
    file(GLOB_RECURSE AIFES_CNN_SRCS ${AIFES_SRC}/cnn/*.c)
    zephyr_library_sources(${AIFES_CNN_SRCS})
  endif()

  if(CONFIG_AIFES_CMSIS_F32)
    zephyr_library_sources(
      ${AIFES_SRC}/basic/cmsis/aimath/aimath_f32_cmsis.c
      ${AIFES_SRC}/basic/cmsis/ailayer/ailayer_dense_cmsis.c
    )
    # AIfES includes "CMSIS/DSP/Include/arm_math.h"; the shim forwards it to
    # the arm_math.h of Zephyr's cmsis-dsp module.
    zephyr_library_include_directories(${CMAKE_CURRENT_LIST_DIR}/include)
  endif()

  if(CONFIG_AIFES_PRINTING)
    zephyr_library_sources(${CMAKE_CURRENT_LIST_DIR}/aifes_zephyr_print.c)
  endif()

  # Upstream AIfES style (void* arithmetic, float literals, unused locals) and
  # maybe-uninitialized false positives in the CNN dimension selection loops.
  # Only affects the AIfES library, not the application.
  zephyr_library_compile_options(
    -Wno-pointer-arith
    -Wno-double-promotion
    -Wno-unused-variable
    -Wno-maybe-uninitialized
  )

  # AVR (avr_pgm) and Arduino-only sources are not built.
endif()
