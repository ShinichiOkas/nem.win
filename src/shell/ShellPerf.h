// 速さの測定の口（scripts\perf.ps1）。環境変数 NEM_PERF_LOG があり、窓が試験の形（画面の外・非アクティブ）の時だけ働く。
// 無いときの費用は旗の判定 1 つ。時刻は GetSystemTimePreciseAsFileTime（100ns。プロセスの開始の時刻と比べられる）。
//   P <seq> <時刻>                                  打鍵（差し込み・WM_CHAR）を中核の列へ積んだ
//   D <processedSeq> <描き始め> <描き終わり> <題>   写しを描いた（EndDraw・Present の後）
// 差し込み: 窓へ WM_COPYDATA（dwData は kKey = キー名・kText = 確定文字列。中身は UTF-16）
#pragma once
#include <windows.h>

#include <cstdio>
#include <string>

namespace nem::shell {

struct ShellPerf {
  static constexpr ULONG_PTR kKey = 0x4E454D4B, kText = 0x4E454D54;
  FILE* file = nullptr;

  ShellPerf() = default;
  ShellPerf(const ShellPerf&) = delete;
  ShellPerf& operator=(const ShellPerf&) = delete;
  ~ShellPerf() {
    if (file) fclose(file);
  }
  void open(const std::wstring& path) {
    if (path.empty()) return;
    file = _wfsopen(path.c_str(), L"wb", _SH_DENYNO);  // 測る側が走っている間に読む
  }
  bool on() const { return file != nullptr; }
  static unsigned long long now() {
    FILETIME t;
    GetSystemTimePreciseAsFileTime(&t);
    return (static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
  }
  void pushed(unsigned long long seq) {
    if (!file) return;
    fprintf(file, "P %llu %llu\n", seq, now());
    fflush(file);
  }
  void drawn(unsigned long long seq, unsigned long long begin, const std::wstring& title) {
    if (!file) return;
    const unsigned long long end = now();
    char t[512]{};
    WideCharToMultiByte(CP_UTF8, 0, title.c_str(), -1, t, sizeof(t) - 1, nullptr, nullptr);
    fprintf(file, "D %llu %llu %llu %s\n", seq, begin, end, t);
    fflush(file);
  }
};

}  // namespace nem::shell
