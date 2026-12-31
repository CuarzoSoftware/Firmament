#include <Menus/DeskMenus.h>
#include <Nodes/MenuRow.h>
#include <Models/MenuModel.h>

DeskMenus::DeskMenus() noexcept
{
    // File
    auto *file { newMenu("File") };
    topbar.insertMenu(file, nullptr);
    addAction(file, "New", "⌃N");
    addAction(file, "Open…", "⌃O");
    auto *recent { addSubMenu(file, "Open Recent") };
    addAction(recent, "document.txt");
    addAction(recent, "report.pdf");
    addDivider(recent);
    addAction(recent, "Clear Menu");
    addDivider(file);
    addAction(file, "Save", "⌃S");
    addAction(file, "Close", "⌃W");

    // Edit
    auto *edit { newMenu("Edit") };
    topbar.insertMenu(edit, nullptr);
    addAction(edit, "Undo", "⌃Z");
    addAction(edit, "Redo", "⌃⇧Z");
    addDivider(edit);
    addAction(edit, "Cut", "⌃X");
    addAction(edit, "Copy", "⌃C");
    addAction(edit, "Paste", "⌃V");

    // View
    auto *view { newMenu("View") };
    topbar.insertMenu(view, nullptr);
    addToggle(view, "Show Sidebar", true);
    addToggle(view, "Show Status Bar");
    addDivider(view);
    addAction(view, "Enter Full Screen", "⌃F");

    // Go
    auto *go { newMenu("Go") };
    topbar.insertMenu(go, nullptr);
    addAction(go, "Back", "⌃[");
    addAction(go, "Forward", "⌃]");

    // Window
    auto *window { newMenu("Window") };
    topbar.insertMenu(window, nullptr);
    addAction(window, "Minimize", "⌃M");
    addAction(window, "Zoom");

    // Help
    auto *help { newMenu("Help") };
    topbar.insertMenu(help, nullptr);
    addAction(help, "Desk Help");
}
