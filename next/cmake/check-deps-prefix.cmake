# cmake --build を build.ps1 を通さず直接呼んだときの守り（next/build.ps1 の Test-NemDepsPrefix と同じ確かめ）。
# cl の /showIncludes の前置きが rules.ninja の msvc_deps_prefix と合わないと、ninja はヘッダーの依存を取れない。
# 黙って古い .obj を残さないで、コンパイルの前に止める。
#   cmake -DNEM_BUILD_DIR=<dir> -DNEM_CL=<cl.exe> -P check-deps-prefix.cmake
set(probe "${NEM_BUILD_DIR}/deps-guard")
file(MAKE_DIRECTORY "${probe}")
file(WRITE "${probe}/probe.h" "// probe\n")
file(WRITE "${probe}/probe.cpp" "#include \"probe.h\"\n")
execute_process(COMMAND "${NEM_CL}" /nologo /showIncludes /Zs probe.cpp WORKING_DIRECTORY "${probe}"
  OUTPUT_FILE "${probe}/out.txt" ERROR_FILE "${probe}/out.txt" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
  return()  # cl が動かない環境の誤りは、コンパイルがそのまま出す
endif()
file(READ "${NEM_BUILD_DIR}/CMakeFiles/rules.ninja" rules HEX)
string(FIND "${rules}" "6d7376635f646570735f707265666978203d20" at)  # "msvc_deps_prefix = "
if(at LESS 0)
  return()
endif()
math(EXPR at "${at} + 38")
string(SUBSTRING "${rules}" ${at} 600 tail)
string(REGEX MATCHALL ".." bytes "${tail}")
set(prefix "")
foreach(b IN LISTS bytes)
  if(b STREQUAL "0d" OR b STREQUAL "0a")
    break()
  endif()
  string(APPEND prefix "${b}")
endforeach()
file(READ "${probe}/out.txt" out HEX)
string(FIND "${out}" "0a${prefix}" found)
if(found LESS 0)
  message(FATAL_ERROR "msvc_deps_prefix does not match cl /showIncludes: the console code page differs from the one used at "
    "configure time, so ninja would miss header dependencies. Build with next\\build.ps1 (it pins the code page and repairs this tree).")
endif()
