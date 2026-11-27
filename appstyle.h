#pragma once

// 全局 QSS：色值与 easemob-demo-vue3 的截图 / themes.scss 对齐
// （页面衬底 #f5f6f7、卡片白、主色 #009eff、选中底 #ebf7ff、未读红 #ff0055、
// 导航选中态淡紫底 + 紫色图标）。由 MainWindow 统一设置，子控件继承。
inline const char kAppStyleSheet[] = R"(
QMainWindow, QWidget#central { background: #f5f6f7; }

QFrame#rail { background: #ffffff; border-radius: 6px; }
QFrame#card { background: #ffffff; border-radius: 8px; }

QToolButton#navButton { border: none; border-radius: 10px; background: transparent; }
QToolButton#navButton:hover { background: #f5f6f7; }
QToolButton#navButton:checked { background: #f1ecfe; }

QLabel#panelTitle { font-size: 16px; font-weight: 600; color: #1f2329; background: transparent; }
QLabel#statusLabel { font-size: 12px; color: #6b7280; background: transparent; }

QPushButton#addButton {
    border: 1px solid #d9d9d9; border-radius: 11px; background: transparent;
    color: #4b5563; font-size: 16px; padding: 0; padding-bottom: 2px;
}
QPushButton#addButton:hover { background: #f5f6f7; }

QPushButton#filterChip {
    background: #f5f6f7; color: #6b7280; border: none; border-radius: 14px;
    padding: 5px 14px; font-size: 13px;
}
QPushButton#filterChip:hover { background: #eef0f2; }
QPushButton#filterChip:checked { background: #ebf7ff; color: #009eff; }

QLineEdit#searchEdit {
    background: #f5f6f7; border: 1px solid transparent; border-radius: 8px;
    padding: 8px 12px; font-size: 13px; color: #1f2329;
    selection-background-color: #009eff;
}
QLineEdit#searchEdit:focus { background: #ffffff; border: 1px solid #009eff; }

QListWidget { background: transparent; border: none; outline: 0; }
QListWidget::item { border: none; padding: 0; }
QListWidget::item:selected { background: transparent; }

QFrame#convRow { background: transparent; border-radius: 8px; }
QFrame#convRow[selected="true"] { background: #ebf7ff; }
QFrame#contactRow { background: transparent; border-radius: 8px; }
QLabel#convName { font-size: 15px; font-weight: 500; color: #1f2329; background: transparent; }
QLabel#convPreview { font-size: 13px; color: #999999; background: transparent; }
QLabel#convTime { font-size: 12px; color: #b7c1c7; background: transparent; }

QFrame#chatHeader { border-bottom: 1px solid #f0f0f0; }
QLabel#chatTitle { font-size: 18px; font-weight: 600; color: #1f2329; background: transparent; }
QLabel#chatStatus { font-size: 12px; color: #00b578; background: transparent; }
QLabel#chatTypeHint { font-size: 12px; color: #999999; background: transparent; }
QToolButton#moreButton { border: none; border-radius: 14px; background: transparent; color: #6b7280; }
QToolButton#moreButton:hover { background: #f5f6f7; }

QLabel#bubbleSelf {
    background: #009eff; color: #ffffff; border-radius: 8px;
    font-size: 14px; padding: 10px 14px;
}
QLabel#bubblePeer {
    background: #f2f3f5; color: #1f2329; border-radius: 8px;
    font-size: 14px; padding: 10px 14px;
}
QLabel#timeSeparator {
    background: #f2f3f5; color: #999999; border-radius: 10px;
    font-size: 12px; padding: 2px 10px;
}
QLabel#typingLabel { font-size: 12px; color: #00b578; background: transparent; }
QLabel#msgStatus { font-size: 11px; color: #b7c1c7; background: transparent; }
QLabel#msgStatus[failed="true"] { color: #f53f3f; }
QLabel#peerName { font-size: 11px; color: #999999; background: transparent; }
QLabel#emptyTitle { font-size: 18px; color: #999999; background: transparent; }
QLabel#emptySubtitle { font-size: 12px; color: #cccccc; background: transparent; }
QLabel#emptyHint { font-size: 14px; color: #cccccc; background: transparent; }

QFrame#composer { background: #ffffff; border: 1px solid #e5e6eb; border-radius: 8px; }
QFrame#composer[focused="true"] { border: 1px solid #009eff; }
QToolButton#toolButton { border: none; border-radius: 6px; background: transparent; }
QToolButton#toolButton:hover { background: #f5f6f7; }

QPlainTextEdit#inputEdit {
    background: transparent; border: none; padding: 2px 4px;
    font-size: 14px; color: #1f2329;
    selection-background-color: #009eff;
}

QFrame#attachSelf { background: #009eff; border-radius: 8px; }
QFrame#attachPeer { background: #f2f3f5; border-radius: 8px; }
QLabel#attachTitle { font-size: 14px; color: #1f2329; background: transparent; }
QLabel#attachTitleOnDark { font-size: 14px; color: #ffffff; background: transparent; }
QLabel#attachSub { font-size: 12px; color: #999999; background: transparent; }
QLabel#attachSubOnDark { font-size: 12px; color: rgba(255, 255, 255, 0.78); background: transparent; }
QLabel#imagePreview { background: transparent; border-radius: 8px; }

QPushButton#sendButton {
    background: #009eff; color: #ffffff; border: none; border-radius: 8px;
    font-size: 14px; font-weight: 600; padding: 9px 24px;
}
QPushButton#sendButton:hover { background: #1aa9ff; }
QPushButton#sendButton:pressed { background: #008de6; }
QPushButton#sendButton:disabled { background: rgba(0, 158, 255, 0.4); }
)";
