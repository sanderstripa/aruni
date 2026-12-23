#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MENU_WIN_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MENU_WIN_H_
#include <windows.h>
#include <string>
#include <vector>

namespace aruni {
enum class MenuItemType { Action, Separator, Check, Radio, Submenu };
struct MenuItem {
  int command = 0;
  std::wstring label;
  std::wstring accelerator;
  bool enabled = true;
  bool checked = false;
  MenuItemType type = MenuItemType::Action;
  std::vector<MenuItem> children;
  static MenuItem Separator() { MenuItem item; item.type=MenuItemType::Separator; return item; }
};
using MenuModel = std::vector<MenuItem>;
struct MenuAppearance { bool dark=false; };
// Owns a copied model for the entire popup session. Zero means dismissed.
int ShowAruniMenu(HWND owner, POINT anchor, MenuModel model, MenuAppearance appearance);
void DismissAruniMenus(HWND owner);
std::wstring MenuLabel(const std::wstring& mnemonicLabel);
}

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MENU_WIN_H_
