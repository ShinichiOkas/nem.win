# ビルドの版（commit・未コミットの変更の有無・日時）を generated/build_info.h に書く。毎回のビルドで走る（CMakeLists.txt の nem-build-info）。
# exe の版の情報（src/app/version.rc）と M-x version（src/features/version）が同じ値を使う。git が無くてもビルドは通り、commit は unknown。
#   cmake -DNEM_REPO=<リポジトリの根> -DNEM_OUT=<build_info.h> -DNEM_VERSION=<version.txt の番号> -DNEM_SPEC=<docs/spec/VERSION の版> -P build-info.cmake
set(commit "unknown")
find_program(NEM_GIT git)
if(NEM_GIT)
  # 別のリポジトリの中に置いたソースで、外側の commit を名乗らない
  execute_process(COMMAND "${NEM_GIT}" -C "${NEM_REPO}" ls-files --error-unmatch CMakeLists.txt
    RESULT_VARIABLE tracked OUTPUT_QUIET ERROR_QUIET)
  execute_process(COMMAND "${NEM_GIT}" -C "${NEM_REPO}" rev-parse --short HEAD
    RESULT_VARIABLE head_result OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  # 新しいファイル（CMake が拾う .cpp も）も未コミットの変更に数える
  execute_process(COMMAND "${NEM_GIT}" --no-optional-locks -C "${NEM_REPO}" status --porcelain
    RESULT_VARIABLE status_result OUTPUT_VARIABLE changes ERROR_QUIET)
  if(tracked EQUAL 0 AND head_result EQUAL 0 AND status_result EQUAL 0 AND head MATCHES "^[0-9a-f]+$")
    set(commit "${head}")
    if(NOT changes STREQUAL "")
      set(commit "${head}-dirty")
    endif()
  endif()
endif()
string(TIMESTAMP now "%Y-%m-%d %H:%M:%S")
string(SUBSTRING "${now}" 0 16 minute)
file(WRITE "${NEM_OUT}" "// cmake/build-info.cmake が毎回のビルドで書く
#define NEM_BUILD_COMMIT \"${commit}\"
#define NEM_BUILD_TIME \"${now}\"
#define NEM_BUILD_PRODUCT_VERSION \"${NEM_VERSION} (spec ${NEM_SPEC}, ${commit}, ${minute})\"
")
