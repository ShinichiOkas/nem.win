// テキストとファイルのドラッグ＆ドロップ（ShellDrop.h）。
#include "ShellDrop.h"

#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <cstring>

namespace nem::shell {

namespace {

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

FORMATETC format(CLIPFORMAT cf) { return FORMATETC{cf, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL}; }

bool has(IDataObject* data, CLIPFORMAT cf) {
  FORMATETC f = format(cf);
  return data && data->QueryGetData(&f) == S_OK;
}

class Target final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IDropTarget> {
 public:
  explicit Target(DropCallbacks cb) : cb_(std::move(cb)) {}
  HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
    accept_ = has(data, CF_HDROP) || has(data, CF_UNICODETEXT);
    *effect = choose(*effect);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override {
    *effect = choose(*effect);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE DragLeave() override {
    accept_ = false;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL pt, DWORD* effect) override {
    *effect = choose(*effect);
    accept_ = false;
    if (has(data, CF_HDROP)) takeFiles(data);
    else if (has(data, CF_UNICODETEXT)) takeText(data, POINT{pt.x, pt.y});
    else *effect = DROPEFFECT_NONE;
    return S_OK;
  }

 private:
  // いつもコピー（出した側の文字やファイルを消させない）
  DWORD choose(DWORD allowed) const {
    if (!accept_) return DROPEFFECT_NONE;
    if (allowed & DROPEFFECT_COPY) return DROPEFFECT_COPY;
    return (allowed & DROPEFFECT_LINK) ? DROPEFFECT_LINK : DROPEFFECT_NONE;
  }
  void takeFiles(IDataObject* data) {
    FORMATETC f = format(CF_HDROP);
    STGMEDIUM m{};
    if (FAILED(data->GetData(&f, &m))) return;
    std::vector<std::wstring> paths;
    const HDROP drop = static_cast<HDROP>(m.hGlobal);
    const UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    for (UINT i = 0; i < n; ++i) {
      const UINT len = DragQueryFileW(drop, i, nullptr, 0);
      std::wstring path(len + 1, L'\0');
      DragQueryFileW(drop, i, path.data(), len + 1);
      path.resize(len);
      paths.push_back(std::move(path));
    }
    ReleaseStgMedium(&m);
    if (cb_.files && !paths.empty()) cb_.files(paths);
  }
  void takeText(IDataObject* data, POINT pt) {
    FORMATETC f = format(CF_UNICODETEXT);
    STGMEDIUM m{};
    if (FAILED(data->GetData(&f, &m))) return;
    std::wstring text;
    if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(m.hGlobal))) {
      const size_t max = GlobalSize(m.hGlobal) / sizeof(wchar_t);
      for (size_t i = 0; i < max && p[i] != L'\0'; ++i) {
        if (p[i] == L'\r' && i + 1 < max && p[i + 1] == L'\n') continue;
        text += p[i];
      }
      GlobalUnlock(m.hGlobal);
    }
    ReleaseStgMedium(&m);
    if (cb_.text && !text.empty()) cb_.text(pt, text);
  }

  DropCallbacks cb_;
  bool accept_ = false;
};

class Source final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IDropSource> {
 public:
  HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escape, DWORD keys) override {
    if (escape || (keys & MK_RBUTTON)) return DRAGDROP_S_CANCEL;
    return (keys & MK_LBUTTON) ? S_OK : DRAGDROP_S_DROP;
  }
  HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
};

}  // namespace

IDropTarget* createDropTarget(DropCallbacks callbacks) { return Make<Target>(std::move(callbacks)).Detach(); }

IDataObject* createFilesData(const std::vector<std::wstring>& paths) {
  // DROPFILES の後ろに、NUL 区切り・二重 NUL 終わりの UTF-16 のパスの列
  size_t chars = 1;
  for (const auto& p : paths) chars += p.size() + 1;
  const size_t bytes = sizeof(DROPFILES) + chars * sizeof(wchar_t);
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
  if (!mem) return nullptr;
  auto* df = static_cast<DROPFILES*>(GlobalLock(mem));
  if (!df) {
    GlobalFree(mem);
    return nullptr;
  }
  df->pFiles = sizeof(DROPFILES);
  df->fWide = TRUE;
  wchar_t* w = reinterpret_cast<wchar_t*>(reinterpret_cast<BYTE*>(df) + sizeof(DROPFILES));
  for (const auto& p : paths) {
    std::memcpy(w, p.c_str(), p.size() * sizeof(wchar_t));
    w += p.size() + 1;
  }
  GlobalUnlock(mem);
  ComPtr<IDataObject> data;
  if (FAILED(SHCreateDataObject(nullptr, 0, nullptr, nullptr, IID_PPV_ARGS(&data)))) {
    GlobalFree(mem);
    return nullptr;
  }
  FORMATETC f = format(CF_HDROP);
  STGMEDIUM m{};
  m.tymed = TYMED_HGLOBAL;
  m.hGlobal = mem;
  if (FAILED(data->SetData(&f, &m, TRUE))) {
    GlobalFree(mem);
    return nullptr;
  }
  return data.Detach();
}
IDataObject* createTextData(const std::wstring& text) {
  std::wstring crlf;
  crlf.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == L'\n' && (i == 0 || text[i - 1] != L'\r')) crlf += L'\r';
    crlf += text[i];
  }
  ComPtr<IDataObject> data;
  if (FAILED(SHCreateDataObject(nullptr, 0, nullptr, nullptr, IID_PPV_ARGS(&data)))) return nullptr;
  const size_t bytes = (crlf.size() + 1) * sizeof(wchar_t);
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (!mem) return nullptr;
  void* p = GlobalLock(mem);
  if (!p) {
    GlobalFree(mem);
    return nullptr;
  }
  std::memcpy(p, crlf.c_str(), bytes);
  GlobalUnlock(mem);
  FORMATETC f = format(CF_UNICODETEXT);
  STGMEDIUM m{};
  m.tymed = TYMED_HGLOBAL;
  m.hGlobal = mem;
  if (FAILED(data->SetData(&f, &m, TRUE))) {  // 成功すれば持ち主はデータに移る
    GlobalFree(mem);
    return nullptr;
  }
  return data.Detach();
}

void dragTextOut(const std::wstring& text) {
  ComPtr<IDataObject> data;
  data.Attach(createTextData(text));
  if (!data) return;
  ComPtr<Source> source = Make<Source>();
  DWORD effect = DROPEFFECT_NONE;
  DoDragDrop(data.Get(), source.Get(), DROPEFFECT_COPY, &effect);
}

}  // namespace nem::shell
