// NemWin: ジャンプリストの本体（JumpList.h。os-integration.md・W-25）。
//   ICustomDestinationList でタスク「新しい窓」と自動の「最近」を出す。最近使ったファイルは SHAddToRecentDocs。
#include "NemWin/JumpList.h"

#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <propvarutil.h>
#include <propkey.h>
#include <wrl/client.h>

#include <cstdio>
#include <string>

using Microsoft::WRL::ComPtr;

namespace nem::jumplist {

namespace {

std::wstring hex(HRESULT hr) {
    wchar_t buf[16] = {};
    swprintf_s(buf, L"0x%08X", static_cast<unsigned>(hr));
    return buf;
}

// COM をこのスレッドで使えるようにする。既に別のモードで初期化済み（RPC_E_CHANGED_MODE）でも使える。
struct ComScope {
    bool uninit = false;
    ComScope() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        uninit = SUCCEEDED(hr); // S_FALSE（既に初期化済み）でも対で CoUninitialize する
    }
    ~ComScope() { if (uninit) CoUninitialize(); }
};

// タスク 1 件の IShellLink: `"<exe>" <args>`、表示名 title。
HRESULT makeTask(const std::wstring& exePath, const std::wstring& args, const std::wstring& title,
                 ComPtr<IShellLinkW>& out) {
    ComPtr<IShellLinkW> link;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link));
    if (FAILED(hr)) return hr;
    hr = link->SetPath(exePath.c_str());
    if (FAILED(hr)) return hr;
    hr = link->SetArguments(args.c_str()); // W-25: 引数なし＝新しい窓。独自の `--…` は作らない
    if (FAILED(hr)) return hr;
    hr = link->SetIconLocation(exePath.c_str(), 0);
    if (FAILED(hr)) return hr;
    // 表示名は PKEY_Title（IPropertyStore）
    ComPtr<IPropertyStore> store;
    hr = link.As(&store);
    if (FAILED(hr)) return hr;
    PROPVARIANT pv;
    hr = InitPropVariantFromString(title.c_str(), &pv);
    if (FAILED(hr)) return hr;
    hr = store->SetValue(PKEY_Title, pv);
    PropVariantClear(&pv);
    if (FAILED(hr)) return hr;
    hr = store->Commit();
    if (FAILED(hr)) return hr;
    out = link;
    return S_OK;
}

} // namespace

bool setAppUserModelId() {
    return SUCCEEDED(SetCurrentProcessExplicitAppUserModelID(kAppUserModelId));
}

std::wstring rebuild(const std::wstring& exePath) {
    if (exePath.empty()) return L"ジャンプリスト: exe のパスが空";
    ComScope com;

    ComPtr<ICustomDestinationList> list;
    HRESULT hr = CoCreateInstance(CLSID_DestinationList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&list));
    if (FAILED(hr)) return L"ジャンプリスト: ICustomDestinationList を作れません " + hex(hr);
    hr = list->SetAppID(kAppUserModelId);
    if (FAILED(hr)) return L"ジャンプリスト: SetAppID " + hex(hr);

    UINT minSlots = 0;
    ComPtr<IObjectArray> removed;
    hr = list->BeginList(&minSlots, IID_PPV_ARGS(&removed));
    if (FAILED(hr)) return L"ジャンプリスト: BeginList " + hex(hr);

    // タスク: 「新しい窓」（引数なし・W-25）
    ComPtr<IObjectCollection> tasks;
    hr = CoCreateInstance(CLSID_EnumerableObjectCollection, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tasks));
    if (FAILED(hr)) { list->AbortList(); return L"ジャンプリスト: IObjectCollection を作れません " + hex(hr); }
    ComPtr<IShellLinkW> newWindow;
    hr = makeTask(exePath, L"", L"新しい窓", newWindow);
    if (FAILED(hr)) { list->AbortList(); return L"ジャンプリスト: タスクを作れません " + hex(hr); }
    tasks->AddObject(newWindow.Get());
    ComPtr<IObjectArray> taskArray;
    hr = tasks.As(&taskArray);
    if (FAILED(hr)) { list->AbortList(); return L"ジャンプリスト: IObjectArray " + hex(hr); }
    hr = list->AddUserTasks(taskArray.Get());
    if (FAILED(hr)) { list->AbortList(); return L"ジャンプリスト: AddUserTasks " + hex(hr); }

    // 自動の「最近」（SHAddToRecentDocs で足した物を OS が出す。関連付け〈FileAssoc〉が無いと出ない・W-24）
    hr = list->AppendKnownCategory(KDC_RECENT);
    if (FAILED(hr)) { list->AbortList(); return L"ジャンプリスト: AppendKnownCategory(KDC_RECENT) " + hex(hr); }

    hr = list->CommitList();
    if (FAILED(hr)) return L"ジャンプリスト: CommitList " + hex(hr);
    return L"";
}

void noteRecentFile(const std::wstring& path) {
    if (path.empty()) return;
    // 開く・保存するたび。関連付けの無い拡張子は OS が無視することがある（W-24 の測定の手掛かり）
    SHAddToRecentDocs(SHARD_PATHW, path.c_str());
}

void clearRecentFiles() {
    SHAddToRecentDocs(SHARD_PATHW, nullptr);
}

} // namespace nem::jumplist
