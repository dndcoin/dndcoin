# DNDcoin: yespower 1.0.1 by Openwall (Alexander Peslyak), BSD-2-Clause.
# Source: https://www.openwall.com/yespower/yespower-1.0.1.tar.gz
#   sha256 of the tarball: 0e1eb612e3fa23a0b19aa5bbe944000b501b17d8bbb38cfa383a1f4376ead029
# Used only as the proof-of-work hash (CBlockHeader::GetPoWHash). Block ids stay SHA-256d.
#
# yespower-platform.c is #included by yespower-opt.c and must not be compiled on its own.
# The C language is already enabled for the whole src/ tree by cmake/secp256k1.cmake.

add_library(dndcoin_yespower STATIC EXCLUDE_FROM_ALL
  yespower-opt.c
  sha256.c
)

set_target_properties(dndcoin_yespower PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS ON
  POSITION_INDEPENDENT_CODE ON
)

if(NOT MSVC)
  # Flags recommended by the upstream Makefile; warnings in third-party code are not ours to fix.
  target_compile_options(dndcoin_yespower PRIVATE -O2 -fomit-frame-pointer -w
    "-fmacro-prefix-map=${PROJECT_SOURCE_DIR}/src=.") # keep the path of the build folder out of the program
endif()
