// 入力法（nem では OS の入力ソース。TSF の入力処理プロファイル）の一覧と切り替え。
// Emacs の toggle-input-method・set-input-method（C-\・C-x RET C-\）・isearch の C-\ と C-^ が呼ぶ。nem の入力法は OS の IME・キーボード配列だけ（独自の入力法は持たない）
#include <windows.h>
#include <msctf.h>
#include <wrl/client.h>

#include <vector>

#include "InputMethods.h"

namespace nem::shell {
namespace {

using Microsoft::WRL::ComPtr;

struct ComScope {
  bool inited = false;
  ComScope() { inited = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)); }
  ~ComScope() {
    if (inited) CoUninitialize();
  }
};

struct Entry {
  std::wstring name;
  TF_INPUTPROCESSORPROFILE profile;
};

std::vector<Entry> enumerate(ComPtr<ITfInputProcessorProfileMgr>& mgr) {
  std::vector<Entry> out;
  if (FAILED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&mgr)))) return out;
  ComPtr<ITfInputProcessorProfiles> profiles;
  mgr.As(&profiles);
  ComPtr<IEnumTfInputProcessorProfiles> en;
  if (FAILED(mgr->EnumProfiles(0, &en)) || !en) return out;
  TF_INPUTPROCESSORPROFILE p{};
  ULONG got = 0;
  while (en->Next(1, &p, &got) == S_OK && got == 1) {
    if (!(p.dwFlags & TF_IPP_FLAG_ENABLED)) continue;
    std::wstring name;
    if (p.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR) {
      BSTR desc = nullptr;
      if (profiles && SUCCEEDED(profiles->GetLanguageProfileDescription(p.clsid, p.langid, p.guidProfile, &desc)) && desc) {
        name = desc;
        SysFreeString(desc);
      }
    } else {
      WCHAR loc[LOCALE_NAME_MAX_LENGTH] = {};
      WCHAR disp[128] = {};
      if (LCIDToLocaleName(MAKELCID(p.langid, SORT_DEFAULT), loc, LOCALE_NAME_MAX_LENGTH, 0) &&
          GetLocaleInfoEx(loc, LOCALE_SLOCALIZEDDISPLAYNAME, disp, 128))
        name = std::wstring(disp) + L" (keyboard)";
    }
    if (name.empty()) continue;
    out.push_back({name, p});
  }
  return out;
}

}  // namespace

std::vector<std::wstring> listInputMethods() {
  ComScope com;
  ComPtr<ITfInputProcessorProfileMgr> mgr;
  std::vector<std::wstring> names;
  for (const Entry& e : enumerate(mgr)) {
    bool dup = false;
    for (const std::wstring& n : names) dup = dup || n == e.name;
    if (!dup) names.push_back(e.name);
  }
  return names;
}

bool selectInputMethod(const std::wstring& name) {
  ComScope com;
  ComPtr<ITfInputProcessorProfileMgr> mgr;
  for (const Entry& e : enumerate(mgr)) {
    if (e.name != name) continue;
    const TF_INPUTPROCESSORPROFILE& p = e.profile;
    return SUCCEEDED(mgr->ActivateProfile(p.dwProfileType, p.langid, p.clsid, p.guidProfile, p.hkl, TF_IPPMF_FORPROCESS));
  }
  return false;
}

}  // namespace nem::shell
