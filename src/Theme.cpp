#include "Theme.h"

#include <QApplication>

namespace RainShell {

QPalette lightPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#ffffff"));
    palette.setColor(QPalette::WindowText, QColor("#1f1f1f"));
    palette.setColor(QPalette::Base, QColor("#ffffff"));
    palette.setColor(QPalette::AlternateBase, QColor("#f3f3f3"));
    palette.setColor(QPalette::ToolTipBase, QColor("#ffffff"));
    palette.setColor(QPalette::ToolTipText, QColor("#1f1f1f"));
    palette.setColor(QPalette::Text, QColor("#1f1f1f"));
    palette.setColor(QPalette::Button, QColor("#f3f3f3"));
    palette.setColor(QPalette::ButtonText, QColor("#1f1f1f"));
    palette.setColor(QPalette::BrightText, QColor("#d13438"));
    palette.setColor(QPalette::Highlight, QColor("#007acc"));
    palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    return palette;
}

QString lightStyleSheet()
{
    return R"(
QMainWindow, QWidget {
    background: #ffffff;
    color: #1f1f1f;
    font-family: "Segoe UI";
    font-size: 12px;
}
QToolBar {
    background: #f3f3f3;
    border: 0;
    border-bottom: 1px solid #e5e5e5;
    spacing: 4px;
}
QToolButton, QPushButton {
    background: #f3f3f3;
    border: 1px solid #d0d0d0;
    border-radius: 3px;
    padding: 4px 8px;
}
QToolButton:hover, QPushButton:hover {
    background: #e8e8e8;
}
QToolButton:pressed, QPushButton:pressed {
    background: #dcdcdc;
}
QLineEdit, QComboBox, QPlainTextEdit, QTreeWidget, QListWidget {
    background: #ffffff;
    border: 1px solid #d0d0d0;
    selection-background-color: #add6ff;
    selection-color: #000000;
}
QLineEdit, QComboBox {
    min-height: 24px;
    padding: 2px 5px;
}
QTabWidget::pane {
    border: 1px solid #d0d0d0;
}
QTabBar::tab {
    background: #ececec;
    border: 1px solid #d0d0d0;
    border-bottom: 0;
    padding: 6px 12px;
}
QTabBar::tab:selected {
    background: #ffffff;
}
QHeaderView::section {
    background: #f3f3f3;
    border: 0;
    border-right: 1px solid #d0d0d0;
    border-bottom: 1px solid #d0d0d0;
    padding: 4px;
}
QSplitter::handle {
    background: #e5e5e5;
}
QStatusBar {
    background: #007acc;
    color: #ffffff;
}
#ActivityBar {
    background: #f8f8f8;
    border-right: 1px solid #e5e5e5;
}
#SidePanel {
    background: #f3f3f3;
    border-right: 1px solid #e5e5e5;
}
#SideTitle {
    color: #424242;
    font-weight: 600;
    letter-spacing: 0;
}
#TerminalOutput, #TerminalInput, #TerminalPrompt, #TerminalState {
    background: #ffffff;
    color: #333333;
    font-family: Consolas, "Courier New", monospace;
    font-size: 12px;
}
#TerminalInputBar {
    background: #ffffff;
    border-top: 1px solid #d0d0d0;
    border-left: 4px solid transparent;
}
#TerminalInputBar[active="true"] {
    border-top: 2px solid #007acc;
    border-left: 4px solid #007acc;
}
#TerminalInput {
    border: 0;
    min-height: 28px;
    padding: 4px 2px;
    selection-background-color: #add6ff;
    selection-color: #000000;
}
#TerminalPrompt {
    color: #007acc;
    font-weight: 600;
    min-width: 28px;
}
#TerminalPrompt[active="true"] {
    color: #005a9e;
}
#TerminalState {
    color: #777777;
    min-width: 72px;
}
#TerminalState[active="true"] {
    color: #007acc;
    font-weight: 600;
}
)";
}

}
