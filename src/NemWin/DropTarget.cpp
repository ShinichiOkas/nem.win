// NemWin: ドラッグ＆ドロップの本体（DropTarget.h。os-integration.md・AD-2）。
//   IDropTarget の最小の実装。CF_HDROP だけ受け、落とされたパスを OpenRequest にして open（find-file のコマンド呼び出し）へ渡す。
#include "NemWin/DropTarget.h"

#include "NemCore/FileIO.h"

#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>

#include <atomic>
#include <string>
#include <vector>

namespace nem::drop {

// IDropTarget。参照数は自前（WRL の RuntimeClass は使わず、依存を増やさない）。
class DropTarget final : public IDropTarget {
public:
    explicit DropTarget(std::function<void(const launch::OpenRequest&)> open) : open_(std::move(open)) {}

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDropTarget) { *ppv = static_cast<IDropTarget*>(this); AddRef(); return S_OK; }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG n = --refs_;
        if (n == 0) delete this;
        return n;
    }

    // IDropTarget
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
        hasFiles_ = hasHDrop(data);
        if (effect) *effect = hasFiles_ ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override {
        if (effect) *effect = hasFiles_ ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override { hasFiles_ = false; return S_OK; }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
        if (effect) *effect = DROPEFFECT_NONE;
        if (!data || !hasHDrop(data)) return S_OK;
        FORMATETC fmt{ CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM med{};
        HRESULT hr = data->GetData(&fmt, &med);
        if (FAILED(hr)) return S_OK;
        HDROP hdrop = static_cast<HDROP>(GlobalLock(med.hGlobal));
        std::vector<std::wstring> paths;
        if (hdrop) { paths = pathsFromHDrop(hdrop); GlobalUnlock(med.hGlobal); }
        ReleaseStgMedium(&med);
        // AD-2: 落とされた物は find-file のコマンド呼び出しで開く（ディレクトリも同じ口。§4.1）
        for (const auto& p : paths) {
            launch::OpenRequest r;
            r.path = absolutePath(p, L"");
            if (open_) open_(r);
        }
        if (effect) *effect = paths.empty() ? DROPEFFECT_NONE : DROPEFFECT_COPY;
        hasFiles_ = false;
        return S_OK;
    }

private:
    static bool hasHDrop(IDataObject* data) {
        if (!data) return false;
        FORMATETC fmt{ CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        return data->QueryGetData(&fmt) == S_OK;
    }

    std::atomic<ULONG> refs_{1};
    bool hasFiles_ = false;
    std::function<void(const launch::OpenRequest&)> open_;
};

std::vector<std::wstring> pathsFromHDrop(void* hdropRaw) {
    std::vector<std::wstring> out;
    HDROP hdrop = static_cast<HDROP>(hdropRaw);
    if (!hdrop) return out;
    UINT count = DragQueryFileW(hdrop, 0xFFFFFFFF, nullptr, 0);
    for (UINT i = 0; i < count; ++i) {
        UINT len = DragQueryFileW(hdrop, i, nullptr, 0); // 終端を含まない長さ
        if (len == 0) continue;
        std::wstring buf(len + 1, L'\0');
        UINT got = DragQueryFileW(hdrop, i, buf.data(), len + 1);
        if (got == 0) continue;
        buf.resize(got);
        out.push_back(std::move(buf));
    }
    return out;
}

DropTarget* attach(void* hwndRaw, std::function<void(const launch::OpenRequest&)> open) {
    HWND hwnd = static_cast<HWND>(hwndRaw);
    if (!hwnd) return nullptr;
    DropTarget* dt = new DropTarget(std::move(open)); // refs_=1 は窓が持つ分
    HRESULT hr = RegisterDragDrop(hwnd, dt);           // RegisterDragDrop が AddRef する
    if (FAILED(hr)) { dt->Release(); return nullptr; }  // 要 OleInitialize（CoInitialize では足りない）
    return dt;
}

void detach(void* hwndRaw, DropTarget* dt) {
    HWND hwnd = static_cast<HWND>(hwndRaw);
    if (hwnd) RevokeDragDrop(hwnd);
    if (dt) dt->Release();
}

} // namespace nem::drop
