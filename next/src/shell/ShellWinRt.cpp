// Windows の通知と共有（ShellWinRt.h）。
#include "ShellWinRt.h"

#include <shobjidl_core.h>

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>

namespace nem::shell {

namespace {
namespace transfer = winrt::Windows::ApplicationModel::DataTransfer;
namespace xml = winrt::Windows::Data::Xml::Dom;
namespace notifications = winrt::Windows::UI::Notifications;
}  // namespace

bool showToast(const std::wstring& appId, const std::wstring& title, const std::wstring& body) {
  try {
    xml::XmlDocument doc;
    doc.LoadXml(L"<toast><visual><binding template=\"ToastGeneric\"><text/><text/></binding></visual></toast>");
    const auto texts = doc.GetElementsByTagName(L"text");
    texts.Item(0).InnerText(winrt::hstring(title));  // 字は節に入れる（XML の中に組み立てない）
    texts.Item(1).InnerText(winrt::hstring(body));
    notifications::ToastNotificationManager::CreateToastNotifier(winrt::hstring(appId)).Show(notifications::ToastNotification(doc));
    return true;
  } catch (const winrt::hresult_error&) {
    return false;
  }
}

bool showShareText(HWND window, const std::wstring& title, const std::wstring& text) {
  // 受け手は 1 つだけ置く（前の物は外す）。UI のスレッドだけが触る
  static transfer::DataTransferManager manager{nullptr};
  static winrt::event_token token{};
  try {
    const auto interop = winrt::get_activation_factory<transfer::DataTransferManager, IDataTransferManagerInterop>();
    if (manager) manager.DataRequested(token);
    manager = nullptr;
    winrt::check_hresult(interop->GetForWindow(window, winrt::guid_of<transfer::DataTransferManager>(), winrt::put_abi(manager)));
    token = manager.DataRequested([title, text](const auto&, const transfer::DataRequestedEventArgs& args) {
      const auto data = args.Request().Data();
      data.Properties().Title(winrt::hstring(title.empty() ? std::wstring(L"nem") : title));
      data.SetText(winrt::hstring(text));
    });
    winrt::check_hresult(interop->ShowShareUIForWindow(window));
    return true;
  } catch (const winrt::hresult_error&) {
    return false;
  }
}

}  // namespace nem::shell
