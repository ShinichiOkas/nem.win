#include "ShellMenuDark.h"

namespace nem::shell {

namespace {

constexpr UINT kUahDrawMenu = 0x0091;
constexpr UINT kUahDrawMenuItem = 0x0092;

// uxtheme が上の 2 つのメッセージで渡す構造体の頭の部分（使う所まで）
struct UahMenu {
  HMENU menu;
  HDC dc;
  DWORD flags;
};
struct UahDrawMenuItem {
  DRAWITEMSTRUCT draw;
  UahMenu menu;
  int position;
};

constexpr COLORREF kBar = RGB(0x20, 0x20, 0x20);  // 暗いタイトルバーの地に合わせる
constexpr COLORREF kHot = RGB(0x3D, 0x3D, 0x3D);
constexpr COLORREF kText = RGB(0xE6, 0xE6, 0xE6);
constexpr COLORREF kDimText = RGB(0x8A, 0x8A, 0x8A);

void fillColor(HDC dc, const RECT& r, COLORREF color) {
  const HBRUSH brush = CreateSolidBrush(color);
  FillRect(dc, &r, brush);
  DeleteObject(brush);
}

// 帯の下の 1px は OS が明るい色で引くので、地の色で塗り直す
void coverBottomLine(HWND hwnd) {
  MENUBARINFO info{sizeof(info)};
  if (!GetMenuBarInfo(hwnd, OBJID_MENU, 0, &info)) return;
  RECT client{}, window{};
  GetClientRect(hwnd, &client);
  MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&client), 2);
  GetWindowRect(hwnd, &window);
  OffsetRect(&client, -window.left, -window.top);
  const RECT line{client.left, client.top - 1, client.right, client.top};
  if (const HDC dc = GetWindowDC(hwnd)) {
    fillColor(dc, line, kBar);
    ReleaseDC(hwnd, dc);
  }
}

}  // namespace

void setMenuTheme(bool dark) {
  using SetMode = int(WINAPI*)(int);
  using Flush = void(WINAPI*)();
  static const HMODULE uxtheme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!uxtheme) return;
  static const auto setMode = reinterpret_cast<SetMode>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
  static const auto flush = reinterpret_cast<Flush>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136)));
  if (setMode) setMode(dark ? 2 : 3);  // ForceDark / ForceLight
  if (flush) flush();
}

bool paintDarkMenuBar(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, bool dark, LRESULT* result) {
  if (!dark) return false;
  switch (msg) {
    case kUahDrawMenu: {
      const auto* m = reinterpret_cast<const UahMenu*>(lp);
      MENUBARINFO info{sizeof(info)};
      if (!m || !GetMenuBarInfo(hwnd, OBJID_MENU, 0, &info)) return false;
      RECT window{};
      GetWindowRect(hwnd, &window);
      RECT bar = info.rcBar;
      OffsetRect(&bar, -window.left, -window.top);
      fillColor(m->dc, bar, kBar);
      *result = TRUE;
      return true;
    }
    case kUahDrawMenuItem: {
      const auto* item = reinterpret_cast<const UahDrawMenuItem*>(lp);
      if (!item) return false;
      wchar_t text[128] = {};
      MENUITEMINFOW mi{sizeof(mi)};
      mi.fMask = MIIM_STRING;
      mi.dwTypeData = text;
      mi.cch = ARRAYSIZE(text) - 1;
      if (!GetMenuItemInfoW(item->menu.menu, static_cast<UINT>(item->position), TRUE, &mi)) return false;
      const UINT state = item->draw.itemState;
      RECT r = item->draw.rcItem;
      fillColor(item->draw.hDC, r, (state & (ODS_HOTLIGHT | ODS_SELECTED)) ? kHot : kBar);
      SetBkMode(item->draw.hDC, TRANSPARENT);
      SetTextColor(item->draw.hDC, (state & (ODS_INACTIVE | ODS_GRAYED | ODS_DISABLED)) ? kDimText : kText);
      DrawTextW(item->draw.hDC, text, -1, &r,
                DT_CENTER | DT_SINGLELINE | DT_VCENTER | ((state & ODS_NOACCEL) ? DT_HIDEPREFIX : 0));
      *result = TRUE;
      return true;
    }
    case WM_NCPAINT:
    case WM_NCACTIVATE:
      *result = DefWindowProcW(hwnd, msg, wp, lp);
      coverBottomLine(hwnd);
      return true;
    default:
      return false;
  }
}

}  // namespace nem::shell
