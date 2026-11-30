# 包みの JS を exe に埋める（MSVC の文字列の長さの上限を避けて、バイトの配列にする）。
# cmake -DIN_DIR=<js の場所> -DOUT=<出力の .h> -P embed.cmake
set(text "// 生成物（next/js/embed.cmake）。直さない。\n#pragma once\n")
foreach(pair "worker.js:kWorkerJs" "relay.js:kRelayJs")
  string(REPLACE ":" ";" parts "${pair}")
  list(GET parts 0 file)
  list(GET parts 1 name)
  file(READ "${IN_DIR}/${file}" hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  string(APPEND text "static const unsigned char ${name}[] = {${bytes}0x00};\n")
endforeach()
file(WRITE "${OUT}" "${text}")
