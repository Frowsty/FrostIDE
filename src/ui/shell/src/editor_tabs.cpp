// SPDX-License-Identifier: Apache-2.0
//
// EditorTabs and EditorTabBar (frost/ui/shell/editor_tabs.hpp).

#include "frost/ui/shell/editor_tabs.hpp"

#include "frost/ui/icon_ids.hpp"

#include "shell_util.hpp"
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <numeric>
#include <utility>

namespace frost::ui {

using shell_detail::fromUtf8;
using shell_detail::text;

namespace {

// Renders a crisp Rider-style colored file-type badge icon (16x16) for editor tabs.
QIcon fileTypeBadgeIcon(std::string_view path, const QIcon& fallback) {
    const QString fileName = QFileInfo(fromUtf8(path)).fileName();
    const QString ext = QFileInfo(fileName).suffix().toLower();

    QString label;
    QColor badgeColor;
    if (ext == QStringLiteral("cpp") || ext == QStringLiteral("cc") || ext == QStringLiteral("cxx") ||
        ext == QStringLiteral("c++") || ext == QStringLiteral("cppm") || ext == QStringLiteral("ixx")) {
        label = QStringLiteral("C+");
        badgeColor = QColor(0x35, 0x74, 0xF0); // Rider C++ Blue
    } else if (ext == QStringLiteral("h") || ext == QStringLiteral("hh") || ext == QStringLiteral("hpp") ||
               ext == QStringLiteral("hxx") || ext == QStringLiteral("inl")) {
        label = QStringLiteral("H");
        badgeColor = QColor(0x9C, 0x59, 0xD1); // Rider Header Purple
    } else if (ext == QStringLiteral("c")) {
        label = QStringLiteral("C");
        badgeColor = QColor(0x2A, 0xAC, 0xB8); // Rider C Cyan
    } else if (ext == QStringLiteral("cs") || ext == QStringLiteral("csx")) {
        label = QStringLiteral("C#");
        badgeColor = QColor(0x57, 0x96, 0x5C); // Rider C# Green
    } else if (fileName.compare(QStringLiteral("CMakeLists.txt"), Qt::CaseInsensitive) == 0 ||
               ext == QStringLiteral("cmake")) {
        label = QStringLiteral("CM");
        badgeColor = QColor(0x00, 0x96, 0x88); // CMake Teal
    } else if (ext == QStringLiteral("lua")) {
        label = QStringLiteral("LU");
        badgeColor = QColor(0x54, 0x8A, 0xF7); // Lua Blue
    } else if (ext == QStringLiteral("json")) {
        label = QStringLiteral("{}");
        badgeColor = QColor(0xD9, 0x77, 0x24); // JSON Amber
    } else if (ext == QStringLiteral("sln") || ext == QStringLiteral("slnx") || ext == QStringLiteral("vcxproj") ||
               ext == QStringLiteral("csproj")) {
        label = QStringLiteral("PR");
        badgeColor = QColor(0x7C, 0x4D, 0xFF); // Project Violet
    } else {
        return fallback;
    }

    QIcon icon;
    for (const int dpr : {1, 2}) {
        QPixmap pm(16 * dpr, 16 * dpr);
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(badgeColor);
        p.drawRoundedRect(QRectF(1.0, 2.0, 14.0, 12.0), 3.0, 3.0);
        QFont f;
        f.setBold(true);
        f.setPixelSize(label.size() > 1 ? 8 : 9);
        p.setFont(f);
        p.setPen(QColor(255, 255, 255));
        p.drawText(QRectF(1.0, 2.0, 14.0, 12.0), Qt::AlignCenter, label);
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

[[nodiscard]] QColor fileTypeBadgeColor(const QString& titleOrPath, QColor fallback) {
    QString clean = titleOrPath.trimmed();
    if (clean.startsWith(QLatin1Char('*'))) {
        clean.remove(0, 1);
    }
    const QFileInfo info(clean.trimmed());
    const QString ext = info.suffix().toLower();
    const QString fileName = info.fileName();
    if (ext == QStringLiteral("cpp") || ext == QStringLiteral("cc") || ext == QStringLiteral("cxx") ||
        ext == QStringLiteral("c++") || ext == QStringLiteral("ixx") || ext == QStringLiteral("cppm")) {
        return QColor(0x35, 0x74, 0xF0);
    }
    if (ext == QStringLiteral("h") || ext == QStringLiteral("hh") || ext == QStringLiteral("hpp") ||
        ext == QStringLiteral("hxx") || ext == QStringLiteral("inl")) {
        return QColor(0x9C, 0x59, 0xD1);
    }
    if (ext == QStringLiteral("c")) {
        return QColor(0x2A, 0xAC, 0xB8);
    }
    if (ext == QStringLiteral("cs") || ext == QStringLiteral("csx")) {
        return QColor(0x57, 0x96, 0x5C);
    }
    if (fileName.compare(QStringLiteral("CMakeLists.txt"), Qt::CaseInsensitive) == 0 ||
        ext == QStringLiteral("cmake")) {
        return QColor(0x00, 0x96, 0x88);
    }
    if (ext == QStringLiteral("lua")) {
        return QColor(0x54, 0x8A, 0xF7);
    }
    if (ext == QStringLiteral("json")) {
        return QColor(0xD9, 0x77, 0x24);
    }
    if (ext == QStringLiteral("sln") || ext == QStringLiteral("slnx") || ext == QStringLiteral("vcxproj") ||
        ext == QStringLiteral("csproj")) {
        return QColor(0x7C, 0x4D, 0xFF);
    }
    return fallback;
}

class EditorTabStripContainer final : public QWidget {
public:
    explicit EditorTabStripContainer(QWidget* parent = nullptr) : QWidget(parent) {}

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        const FrostStyle* frost = FrostStyle::current();
        const QColor bg =
            frost != nullptr ? frost->color(ColorKey::MainWindowBackground) : palette().color(QPalette::Window);
        const QColor sep = frost != nullptr ? frost->color(ColorKey::SeparatorColor) : palette().color(QPalette::Mid);
        const bool isDark = bg.lightness() < 128;
        painter.fillRect(rect(), bg);
        shell_detail::paintFrostedGlassSheen(painter, rect(), isDark, true);
        painter.fillRect(QRect(0, height() - 1, width(), 1), sep);
    }
};

} // namespace

EditorTabBar::EditorTabBar(QWidget* parent) : QTabBar(parent) {
    setObjectName(QStringLiteral("editorTabBar"));
    setTabsClosable(true);
    setMovable(true);
    setUsesScrollButtons(true);
    setElideMode(Qt::ElideNone);
    setExpanding(false);
    setDocumentMode(true);
}

void EditorTabBar::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton) {
        m_middlePressed = tabAt(event->position().toPoint());
        event->accept();
        return;
    }
    QTabBar::mousePressEvent(event);
}

void EditorTabBar::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton) {
        const int index = tabAt(event->position().toPoint());
        const int pressed = std::exchange(m_middlePressed, -1);
        if (index >= 0 && index == pressed) {
            emit tabCloseRequested(index);
        }
        event->accept();
        return;
    }
    QTabBar::mouseReleaseEvent(event);
}

void EditorTabBar::contextMenuEvent(QContextMenuEvent* event) {
    const int index = tabAt(event->pos());
    if (index >= 0) {
        emit contextMenuRequested(index, event->globalPos());
        event->accept();
    }
}

void EditorTabBar::paintEvent(QPaintEvent* event) {
    const FrostStyle* frost = FrostStyle::current();
    const auto themeColor = [frost](ColorKey key, QColor fallback) {
        return frost != nullptr ? QColor::fromRgba(frost->theme().color(key).argb) : fallback;
    };

    {
        QPainter bgPainter(this);
        const QColor stripBg = themeColor(ColorKey::MainWindowBackground, palette().color(QPalette::Window));
        bgPainter.fillRect(rect(), stripBg);
        shell_detail::paintFrostedGlassSheen(bgPainter, rect(), stripBg.lightness() < 128, true);
    }

    QTabBar::paintEvent(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QColor stripBg = themeColor(ColorKey::MainWindowBackground, palette().color(QPalette::Window));
    const bool isDark = stripBg.lightness() < 128;
    const QColor border = themeColor(ColorKey::SeparatorColor, palette().color(QPalette::Mid));
    painter.fillRect(QRect(0, height() - 1, width(), 1), border);

    const QColor accent = themeColor(ColorKey::TabbedPaneUnderlineColor,
                                     themeColor(ColorKey::ComponentFocusColor, QColor(0x35, 0x74, 0xF0)));
    const int current = currentIndex();
    for (int i = 0; i < count(); ++i) {
        const QRect tRect = tabRect(i);
        if (!tRect.isValid()) {
            continue;
        }
        const QColor badgeCol = fileTypeBadgeColor(tabToolTip(i).isEmpty() ? tabText(i) : tabToolTip(i), accent);
        painter.save();
        painter.setClipRect(tRect);
        if (i == current) {
            // Active tab: soft color spill from the file-type badge on the left + upward glow from the #3574F0
            // underline.
            shell_detail::paintEllipticalGlow(painter, QPointF(tRect.left() + 18.0, tRect.center().y()), 72.0,
                                              tRect.height() * 1.4, badgeCol, isDark ? 34 : 20);
            shell_detail::paintEllipticalGlow(painter, QPointF(tRect.center().x(), tRect.bottom()),
                                              tRect.width() * 0.65, 22.0, accent, isDark ? 42 : 24);
            painter.fillRect(QRect(tRect.left(), tRect.top(), tRect.width(), 1),
                             isDark ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 70));
        } else {
            shell_detail::paintEllipticalGlow(painter, QPointF(tRect.left() + 18.0, tRect.center().y()), 54.0,
                                              tRect.height() * 1.2, badgeCol, isDark ? 18 : 10);
        }
        painter.restore();
    }
    if (current >= 0 && current < count()) {
        const QRect activeRect = tabRect(current);
        painter.fillRect(QRect(activeRect.left(), height() - 3, activeRect.width(), 3), accent);
    }

    // Rider modified indicator dot on dirty tabs.
    for (int i = 0; i < count(); ++i) {
        if (tabText(i).startsWith(QLatin1Char('*'))) {
            const QRect rect = tabRect(i);
            int dotRight = rect.right() - 8;
            for (const QTabBar::ButtonPosition side : {QTabBar::RightSide, QTabBar::LeftSide}) {
                if (const QWidget* btn = tabButton(i, side); btn != nullptr && btn->isVisible()) {
                    dotRight = std::min(dotRight, btn->geometry().left() - 4);
                }
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(accent);
            painter.drawEllipse(QRectF(dotRight - 6.0, rect.center().y() - 3.0, 6.0, 6.0));
        }
    }
}

EditorTabGroup::EditorTabGroup(IEditorFactory& factory, QWidget* parent)
    : QWidget(parent), m_factory(factory), m_bar(new EditorTabBar(this)), m_listButton(new QToolButton(this)),
      m_closeGroupButton(new QToolButton(this)), m_stack(new QStackedWidget(this)), m_empty(new QLabel(m_stack)) {
    setObjectName(QStringLiteral("editorTabs"));
    m_listButton->setObjectName(QStringLiteral("tabListButton"));
    m_listButton->setAutoRaise(true);
    m_listButton->setToolTip(text("Show All Tabs"));
    m_listButton->setPopupMode(QToolButton::InstantPopup);
    const QIcon chevron = shell_detail::themedIcon(icons::kNavChevronDown);
    if (chevron.isNull()) {
        m_listButton->setText(QStringLiteral("â–¾"));
    } else {
        m_listButton->setIcon(chevron);
    }
    auto* listMenu = new QMenu(m_listButton);
    listMenu->setObjectName(QStringLiteral("tabListMenu"));
    connect(listMenu, &QMenu::aboutToShow, this, [this, listMenu] { populateTabList(*listMenu); });
    m_listButton->setMenu(listMenu);
    m_listButton->hide();
    m_closeGroupButton->setObjectName(QStringLiteral("closeEditorGroup"));
    const QIcon closeIcon = shell_detail::themedIcon(icons::kActionsClose);
    if (closeIcon.isNull())
        m_closeGroupButton->setText(QStringLiteral("x"));
    else
        m_closeGroupButton->setIcon(closeIcon);
    m_closeGroupButton->setToolTip(text("Close Editor Group"));
    m_closeGroupButton->setAccessibleName(text("Close Editor Group"));
    m_closeGroupButton->setAutoRaise(true);
    m_closeGroupButton->hide();
    connect(m_closeGroupButton, &QToolButton::clicked, this, &EditorTabGroup::closeGroupRequested);

    // The empty state names the way in (the M0 window's placeholder label keeps its object name).
    m_empty->setObjectName(QStringLiteral("placeholder"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setText(text("No files are open"));
    m_stack->addWidget(m_empty);

    auto* stripContainer = new EditorTabStripContainer(this);
    auto* strip = new QHBoxLayout(stripContainer);
    strip->setContentsMargins(0, 0, 4, 0);
    strip->setSpacing(2);
    strip->addWidget(m_bar, 1);
    strip->addWidget(m_listButton);
    strip->addWidget(m_closeGroupButton);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(stripContainer);
    layout->addWidget(m_stack, 1);
    m_bar->hide();

    connect(m_bar, &QTabBar::currentChanged, this, &EditorTabGroup::onBarCurrentChanged);
    connect(m_bar, &QTabBar::tabMoved, this, [this](int from, int to) {
        if (!m_syncing) {
            moveTab(from, to);
        }
    });
    connect(m_bar, &QTabBar::tabCloseRequested, this, [this](int index) { static_cast<void>(close(index)); });
    connect(m_bar, &EditorTabBar::contextMenuRequested, this, &EditorTabGroup::showContextMenu);
}

EditorTabGroup::~EditorTabGroup() {
    // Views delete their widgets; take them out of the stack first so the stack never sees a
    // dangling child.
    for (Tab& tab : m_tabs) {
        if (QWidget* widget = tab.editor->widget(); widget != nullptr) {
            m_stack->removeWidget(widget);
        }
        tab.editor.reset();
    }
}

Result<int> EditorTabGroup::open(const std::string& requested, bool activateTab) {
    const std::string path = m_factory.canonicalPath(requested);
    if (const int existing = indexOf(path); existing >= 0) {
        if (activateTab) {
            activate(existing);
        }
        return existing;
    }
    auto editor = m_factory.open(path, *this);
    if (!editor) {
        return std::unexpected(std::move(editor.error()));
    }
    m_stack->addWidget((*editor)->widget());
    m_tabs.push_back(Tab{std::move(*editor), false, 0});
    const int index = count() - 1;
    syncBar(activateTab ? index : std::max(currentIndex(), 0));
    if (activateTab || count() == 1) {
        activate(activateTab ? index : 0);
    }
    emit tabCountChanged(count());
    return index;
}

void EditorTabGroup::setEmptyStateWidget(QWidget* widget) {
    if (widget != nullptr && m_stack->indexOf(widget) < 0) {
        m_stack->addWidget(widget);
    }
    m_emptyWidget = widget;
    if (m_tabs.empty()) {
        m_stack->setCurrentWidget(emptyStateWidget());
    }
}

QWidget* EditorTabGroup::emptyStateWidget() const noexcept {
    return m_emptyWidget != nullptr ? m_emptyWidget : static_cast<QWidget*>(m_empty);
}

int EditorTabGroup::currentIndex() const { return m_tabs.empty() ? -1 : m_bar->currentIndex(); }

int EditorTabGroup::indexOf(const std::string& path) const {
    for (int i = 0; i < count(); ++i) {
        if (m_tabs[static_cast<std::size_t>(i)].editor->path() == path) {
            return i;
        }
    }
    // Another spelling of an open document ("foo.cpp" for "Foo.cpp" on Windows).
    if (const std::string canonical = m_factory.canonicalPath(path); canonical != path) {
        for (int i = 0; i < count(); ++i) {
            if (m_tabs[static_cast<std::size_t>(i)].editor->path() == canonical) {
                return i;
            }
        }
    }
    return -1;
}

IEditorView* EditorTabGroup::editor(int index) const {
    if (index < 0 || index >= count()) {
        return nullptr;
    }
    return m_tabs[static_cast<std::size_t>(index)].editor.get();
}

QString EditorTabGroup::tabText(int index) const {
    const IEditorView* view = editor(index);
    if (view == nullptr) {
        return {};
    }
    const QString name = QFileInfo(fromUtf8(view->path())).fileName();
    return view->status().dirty ? QStringLiteral("*") + name : name;
}

void EditorTabGroup::activate(int index) {
    if (index < 0 || index >= count()) {
        return;
    }
    if (m_bar->currentIndex() == index) {
        onBarCurrentChanged(index);
    } else {
        m_bar->setCurrentIndex(index);
    }
}

void EditorTabGroup::activateNext() {
    if (count() > 1) {
        activate((currentIndex() + 1) % count());
    }
}

void EditorTabGroup::activatePrevious() {
    if (count() > 1) {
        activate((currentIndex() + count() - 1) % count());
    }
}

bool EditorTabGroup::close(int index) {
    IEditorView* view = editor(index);
    if (view == nullptr || !view->requestClose()) {
        return false;
    }
    const bool wasCurrent = index == currentIndex();
    std::unique_ptr<IEditorView> closing = std::move(m_tabs[static_cast<std::size_t>(index)].editor);
    m_tabs.erase(m_tabs.begin() + index);
    m_stack->removeWidget(closing->widget());
    closing.reset();

    // The most recently used remaining tab takes over, as in the IntelliJ platform.
    int next = -1;
    if (!m_tabs.empty()) {
        const std::vector<int> order = mruOrder();
        next = wasCurrent ? order.front()
                          : std::clamp(m_bar->currentIndex() - (m_bar->currentIndex() > index ? 1 : 0), 0, count() - 1);
    }
    syncBar(next);
    if (next >= 0) {
        activate(next);
    } else {
        m_stack->setCurrentWidget(emptyStateWidget());
        emit currentEditorChanged(nullptr);
    }
    emit tabCountChanged(count());
    return true;
}

void EditorTabGroup::closeOthers(int index) {
    IEditorView* keep = editor(index);
    if (keep == nullptr) {
        return;
    }
    for (int i = count() - 1; i >= 0; --i) {
        if (editor(i) != keep && !isPinned(i)) {
            static_cast<void>(close(i));
        }
    }
    activate(indexOfEditor(keep));
}

void EditorTabGroup::closeAll() {
    for (int i = count() - 1; i >= 0; --i) {
        static_cast<void>(close(i));
    }
}

void EditorTabGroup::closeAllButPinned() {
    for (int i = count() - 1; i >= 0; --i) {
        if (!isPinned(i)) {
            static_cast<void>(close(i));
        }
    }
}

void EditorTabGroup::closeTabsToLeft(int index) {
    if (index <= 0 || index >= count()) {
        return;
    }
    IEditorView* keep = editor(index);
    for (int i = index - 1; i >= 0; --i) {
        if (!isPinned(i)) {
            static_cast<void>(close(i));
        }
    }
    if (keep != nullptr) {
        activate(indexOfEditor(keep));
    }
}

void EditorTabGroup::closeTabsToRight(int index) {
    if (index < 0 || index >= count() - 1) {
        return;
    }
    IEditorView* keep = editor(index);
    for (int i = count() - 1; i > index; --i) {
        if (!isPinned(i)) {
            static_cast<void>(close(i));
        }
    }
    if (keep != nullptr) {
        activate(indexOfEditor(keep));
    }
}

void EditorTabGroup::setPinned(int index, bool pinned) {
    if (index < 0 || index >= count() || isPinned(index) == pinned) {
        return;
    }
    const IEditorView* current = currentEditor();
    const int pinnedBefore = pinnedCount();
    m_tabs[static_cast<std::size_t>(index)].pinned = pinned;
    // Pinning moves the tab to the end of the pinned group; unpinning to the start of the others.
    moveTab(index, pinned ? pinnedBefore : pinnedBefore - 1);
    syncBar(indexOfEditor(current));
}

bool EditorTabGroup::isPinned(int index) const {
    return index >= 0 && index < count() && m_tabs[static_cast<std::size_t>(index)].pinned;
}

bool EditorTabGroup::isDirty(int index) const {
    const IEditorView* view = editor(index);
    return view != nullptr && view->status().dirty;
}

std::vector<int> EditorTabGroup::mruOrder() const {
    std::vector<int> order(m_tabs.size());
    std::iota(order.begin(), order.end(), 0);
    std::ranges::stable_sort(order, [this](int a, int b) {
        return m_tabs[static_cast<std::size_t>(a)].lastActivated > m_tabs[static_cast<std::size_t>(b)].lastActivated;
    });
    return order;
}

void EditorTabGroup::populateTabList(QMenu& menu) {
    menu.clear();
    for (int i = 0; i < count(); ++i) {
        QAction* action = menu.addAction(escapeMnemonics(tabText(i)));
        action->setCheckable(true);
        action->setChecked(i == currentIndex());
        IEditorView* view = editor(i);
        connect(action, &QAction::triggered, this, [this, view] { activate(indexOfEditor(view)); });
    }
}

bool EditorTabGroup::isOverflowing() const {
    return !m_tabs.empty() && m_bar->isVisible() && m_bar->sizeHint().width() > m_bar->width();
}

void EditorTabGroup::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updateOverflow();
}

void EditorTabGroup::editorStatusChanged(IEditorView& view) {
    const int index = indexOfEditor(&view);
    if (index < 0) {
        return;
    }
    updateTabText(index);
    emit statusUpdated(&view);
}

int EditorTabGroup::indexOfEditor(const IEditorView* view) const {
    for (int i = 0; i < count(); ++i) {
        if (m_tabs[static_cast<std::size_t>(i)].editor.get() == view) {
            return i;
        }
    }
    return -1;
}

void EditorTabGroup::syncBar(int current) {
    m_syncing = true;
    while (m_bar->count() > 0) {
        m_bar->removeTab(m_bar->count() - 1);
    }
    const QIcon pin = shell_detail::themedIcon(icons::kActionsPin);
    const QIcon codeIcon = shell_detail::themedIcon(icons::kNodesFileCode);
    for (int i = 0; i < count(); ++i) {
        m_bar->addTab(QString());
        updateTabText(i);
        const Tab& tab = m_tabs[static_cast<std::size_t>(i)];
        m_bar->setTabToolTip(i, QDir::toNativeSeparators(fromUtf8(tab.editor->path())));
        m_bar->setTabIcon(i, tab.pinned ? pin : fileTypeBadgeIcon(tab.editor->path(), codeIcon));
        for (const QTabBar::ButtonPosition side : {QTabBar::LeftSide, QTabBar::RightSide}) {
            if (QWidget* button = m_bar->tabButton(i, side); button != nullptr) {
                button->setVisible(!tab.pinned);
            }
        }
    }
    if (current >= 0 && current < count()) {
        m_bar->setCurrentIndex(current);
    }
    m_bar->setVisible(count() > 0);
    m_syncing = false;
    updateOverflow();
}

void EditorTabGroup::updateTabText(int index) {
    if (index < 0 || index >= m_bar->count()) {
        return;
    }
    const std::string& path = m_tabs[static_cast<std::size_t>(index)].editor->path();
    m_bar->setTabText(index, escapeMnemonics(tabText(index)));
    m_bar->setTabToolTip(index, QDir::toNativeSeparators(fromUtf8(path)));
    std::optional<QColor> color;
    if (m_titleColors) {
        color = m_titleColors(path);
    }
    m_bar->setTabTextColor(index, color.value_or(QColor()));
}

void EditorTabGroup::setTitleColorProvider(TitleColorProvider provider) {
    m_titleColors = std::move(provider);
    refreshTitleColors();
}

void EditorTabGroup::refreshTitleColors() {
    for (int i = 0; i < m_bar->count(); ++i) {
        updateTabText(i);
    }
}

void EditorTabGroup::setGroupCloseVisible(bool visible) { m_closeGroupButton->setVisible(visible); }

QColor EditorTabGroup::titleColor(int index) const {
    return index >= 0 && index < m_bar->count() ? m_bar->tabTextColor(index) : QColor();
}

void EditorTabGroup::onBarCurrentChanged(int index) {
    if (m_syncing) {
        return;
    }
    IEditorView* view = editor(index);
    if (view == nullptr) {
        m_stack->setCurrentWidget(emptyStateWidget());
        emit currentEditorChanged(nullptr);
        return;
    }
    m_tabs[static_cast<std::size_t>(index)].lastActivated = ++m_activationClock;
    m_stack->setCurrentWidget(view->widget());
    emit currentEditorChanged(view);
}

void EditorTabGroup::showContextMenu(int index, QPoint globalPos) {
    IEditorView* view = editor(index);
    if (view == nullptr) {
        return;
    }
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("editorTabContextMenu"));
    const auto at = [this, view] { return indexOfEditor(view); };
    connect(menu.addAction(text("Close")), &QAction::triggered, this, [this, at] { static_cast<void>(close(at())); });
    connect(menu.addAction(text("Close Other Tabs")), &QAction::triggered, this, [this, at] { closeOthers(at()); });
    connect(menu.addAction(text("Close All Tabs")), &QAction::triggered, this, [this] { closeAll(); });
    connect(menu.addAction(text("Close All but Pinned")), &QAction::triggered, this, [this] { closeAllButPinned(); });
    connect(menu.addAction(text("Close Unmodified")), &QAction::triggered, this, [this] {
        for (int i = count() - 1; i >= 0; --i) {
            if (!isPinned(i) && !isDirty(i)) {
                static_cast<void>(close(i));
            }
        }
    });
    QAction* closeLeft = menu.addAction(text("Close Tabs to the Left"));
    closeLeft->setEnabled(index > 0);
    connect(closeLeft, &QAction::triggered, this, [this, at] { closeTabsToLeft(at()); });
    QAction* closeRight = menu.addAction(text("Close Tabs to the Right"));
    closeRight->setEnabled(index + 1 < count());
    connect(closeRight, &QAction::triggered, this, [this, at] { closeTabsToRight(at()); });
    menu.addSeparator();
    connect(menu.addAction(text("Split Right")), &QAction::triggered, this, [this, at] {
        activate(at());
        emit splitRequested(Qt::Horizontal);
    });
    connect(menu.addAction(text("Split Down")), &QAction::triggered, this, [this, at] {
        activate(at());
        emit splitRequested(Qt::Vertical);
    });
    connect(menu.addAction(text("Close Editor Group")), &QAction::triggered, this,
            [this] { emit closeGroupRequested(); });
    connect(menu.addAction(text("Move Editor Group to Separate Window / Dock")), &QAction::triggered, this,
            [this] { emit floatGroupRequested(); });
    menu.addSeparator();
    const bool pinned = isPinned(index);
    connect(menu.addAction(pinned ? text("Unpin Tab") : text("Pin Tab")), &QAction::triggered, this,
            [this, at, pinned] { setPinned(at(), !pinned); });
    menu.addSeparator();
    connect(menu.addAction(text("Copy Path")), &QAction::triggered, this, [this, view] {
        if (indexOfEditor(view) >= 0) {
            if (QClipboard* clipboard = QApplication::clipboard()) {
                clipboard->setText(QDir::toNativeSeparators(fromUtf8(view->path())));
            }
        }
    });
    connect(menu.addAction(text("Copy File Name")), &QAction::triggered, this, [this, view] {
        if (indexOfEditor(view) >= 0) {
            if (QClipboard* clipboard = QApplication::clipboard()) {
                clipboard->setText(QFileInfo(fromUtf8(view->path())).fileName());
            }
        }
    });
    menu.addSeparator();
    connect(menu.addAction(text("Select Next Tab")), &QAction::triggered, this, [this] { activateNext(); });
    connect(menu.addAction(text("Select Previous Tab")), &QAction::triggered, this, [this] { activatePrevious(); });
    menu.exec(globalPos);
}

void EditorTabGroup::updateOverflow() { m_listButton->setVisible(isOverflowing()); }

void EditorTabGroup::moveTab(int from, int to) {
    if (from == to || from < 0 || to < 0 || from >= count() || to >= count()) {
        return;
    }
    Tab moving = std::move(m_tabs[static_cast<std::size_t>(from)]);
    m_tabs.erase(m_tabs.begin() + from);
    m_tabs.insert(m_tabs.begin() + to, std::move(moving));
}

int EditorTabGroup::pinnedCount() const { return static_cast<int>(std::ranges::count_if(m_tabs, &Tab::pinned)); }

EditorTabs::EditorTabs(IEditorFactory& factory, QWidget* parent)
    : QWidget(parent), m_factory(factory), m_root(new QSplitter(Qt::Horizontal, this)) {
    setObjectName(QStringLiteral("editorTabs"));
    m_root->setObjectName(QStringLiteral("editorGroups"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_root);
    // makeGroup uses m_groups and m_titleColors, declared after m_active.
    // NOLINTNEXTLINE(cppcoreguidelines-prefer-member-initializer): Later members must exist first.
    m_active = makeGroup();
    m_root->addWidget(m_active);
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
        if (!now)
            return;
        for (EditorTabGroup* group : m_groups) {
            if (group == now || group->isAncestorOf(now)) {
                setActiveGroup(group);
                break;
            }
        }
    });
}

EditorTabs::~EditorTabs() {
    disconnect(qApp, nullptr, this, nullptr);
    m_active = nullptr;
    for (auto& floating : m_floating) {
        floating.host->removeEventFilter(this);
        floating.group->setParent(this);
        delete floating.host;
    }
    m_floating.clear();
    const auto groups = std::exchange(m_groups, {});
    for (EditorTabGroup* group : groups)
        disconnect(group, nullptr, this, nullptr);
    for (EditorTabGroup* group : groups)
        delete group;
}

EditorTabGroup* EditorTabs::makeGroup() {
    auto* group = new EditorTabGroup(m_factory);
    group->setTitleColorProvider(m_titleColors);
    m_groups.push_back(group);
    connect(group, &EditorTabGroup::currentEditorChanged, this, [this, group](IEditorView* editor) {
        if (group == m_active)
            emit currentEditorChanged(editor);
    });
    connect(group, &EditorTabGroup::statusUpdated, this, &EditorTabs::statusUpdated);
    connect(group, &EditorTabGroup::tabCountChanged, this, [this](int) { emit tabCountChanged(totalCount()); });
    connect(group, &EditorTabGroup::splitRequested, this, [this, group](Qt::Orientation orientation) {
        setActiveGroup(group);
        (void)split(orientation);
    });
    connect(group, &EditorTabGroup::closeGroupRequested, this, [this, group] {
        setActiveGroup(group);
        (void)closeGroup();
    });
    connect(group, &EditorTabGroup::floatGroupRequested, this, [this, group] {
        setActiveGroup(group);
        (void)setGroupFloating(group, !isGroupFloating(group));
    });
    return group;
}

void EditorTabs::setActiveGroup(EditorTabGroup* group) {
    if (group == m_active || std::ranges::find(m_groups, group) == m_groups.end())
        return;
    m_active = group;
    emit currentEditorChanged(group->currentEditor());
}

bool EditorTabs::isGroupFloating(EditorTabGroup* group) const {
    return std::ranges::any_of(m_floating, [group](const auto& item) { return item.group == group; });
}

QWidget* EditorTabs::floatingGroupWindow(EditorTabGroup* group) const {
    const auto it = std::ranges::find(m_floating, group, &FloatingGroup::group);
    return it == m_floating.end() ? nullptr : it->host;
}

bool EditorTabs::setGroupFloating(EditorTabGroup* group, bool floating) {
    if (std::ranges::find(m_groups, group) == m_groups.end())
        return false;
    auto it = std::ranges::find(m_floating, group, &FloatingGroup::group);
    if ((it != m_floating.end()) == floating)
        return true;
    if (floating) {
        auto* splitter = qobject_cast<QSplitter*>(group->parentWidget());
        if (!splitter)
            return false;
        const auto sizes = splitter->sizes();
        auto* slot = new QWidget;
        auto* layout = new QVBoxLayout(slot);
        auto* dock = new QPushButton(text("Dock Editor Group"), slot);
        layout->addWidget(dock);
        layout->addStretch();
        splitter->replaceWidget(splitter->indexOf(group), slot);
        splitter->setSizes(sizes);
        auto* host = new QWidget(this, Qt::Window);
        host->setWindowTitle(text("FrostIDE — Editor"));
        auto* hostLayout = new QVBoxLayout(host);
        hostLayout->setContentsMargins(0, 0, 0, 0);
        hostLayout->addWidget(group);
        host->resize(900, 650);
        host->installEventFilter(this);
        m_floating.push_back({group, slot, host});
        connect(dock, &QPushButton::clicked, this, [this, group] { (void)setGroupFloating(group, false); });
        host->show();
    } else {
        const auto entry = *it;
        auto* splitter = qobject_cast<QSplitter*>(entry.slot->parentWidget());
        if (!splitter)
            return false;
        const auto sizes = splitter->sizes();
        entry.host->removeEventFilter(this);
        splitter->replaceWidget(splitter->indexOf(entry.slot), group);
        splitter->setSizes(sizes);
        group->show();
        m_floating.erase(it);
        delete entry.slot;
        entry.host->hide();
        entry.host->deleteLater();
    }
    return true;
}

bool EditorTabs::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Close) {
        const auto it = std::ranges::find(m_floating, watched, &FloatingGroup::host);
        if (it != m_floating.end()) {
            auto* group = it->group;
            static_cast<QCloseEvent*>(event)->ignore();
            (void)setGroupFloating(group, false);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
bool EditorTabs::split(Qt::Orientation orientation) {
    if (isGroupFloating(m_active))
        (void)setGroupFloating(m_active, false);
    IEditorView* current = currentEditor();
    if (!current)
        return false;
    const std::string path = current->path();
    const EditorViewState state = current->viewState();
    EditorTabGroup* group = makeGroup();
    auto opened = group->open(path);
    if (!opened) {
        std::erase(m_groups, group);
        delete group;
        return false;
    }
    group->currentEditor()->restoreViewState(state);
    auto* parent = qobject_cast<QSplitter*>(m_active->parentWidget());
    if (!parent) {
        std::erase(m_groups, group);
        delete group;
        return false;
    }
    const int index = parent->indexOf(m_active);
    if (parent->count() == 1 || parent->orientation() == orientation) {
        parent->setOrientation(orientation);
        parent->insertWidget(index + 1, group);
    } else {
        auto* nested = new QSplitter(orientation);
        parent->replaceWidget(index, nested);
        nested->addWidget(m_active);
        nested->addWidget(group);
    }
    for (auto* pane : m_groups)
        pane->setGroupCloseVisible(true);
    setActiveGroup(group);
    group->currentEditor()->widget()->setFocus(Qt::OtherFocusReason);
    return true;
}

bool EditorTabs::closeGroup() {
    if (m_groups.size() <= 1)
        return false;
    if (isGroupFloating(m_active))
        (void)setGroupFloating(m_active, false);
    EditorTabGroup* closing = m_active;
    closing->closeAll();
    if (closing->count() != 0)
        return false;
    QWidget* welcome = closing->emptyStateWidget();
    if (welcome == closing->emptyState())
        welcome = nullptr;
    const bool wasFirst = closing == m_groups.front();
    std::erase(m_groups, closing);
    if (m_groups.size() == 1)
        m_groups.front()->setGroupCloseVisible(false);
    if (wasFirst && welcome)
        m_groups.front()->setEmptyStateWidget(welcome);
    m_active = nullptr;
    setActiveGroup(m_groups.front());
    auto* branch = qobject_cast<QSplitter*>(closing->parentWidget());
    closing->hide();
    closing->setParent(this);
    closing->deleteLater();
    while (branch && branch != m_root && branch->count() <= 1) {
        auto* parent = qobject_cast<QSplitter*>(branch->parentWidget());
        if (!parent)
            break;
        const int index = parent->indexOf(branch);
        const QList<int> sizes = parent->sizes();
        if (branch->count() == 1) {
            QWidget* remaining = branch->widget(0);
            remaining->setParent(nullptr);
            parent->replaceWidget(index, remaining);
        } else {
            branch->setParent(nullptr);
        }
        branch->setParent(this);
        branch->deleteLater();
        parent->setSizes(sizes);
        branch = parent;
    }
    if (IEditorView* editor = currentEditor())
        editor->widget()->setFocus(Qt::OtherFocusReason);
    return true;
}

std::string EditorTabs::saveLayout() const {
    const std::function<QJsonObject(QWidget*)> encode = [&](QWidget* widget) -> QJsonObject {
        for (const auto& floating : m_floating)
            if (widget == floating.slot) {
                auto it = std::ranges::find(m_groups, floating.group);
                return {{QStringLiteral("group"), static_cast<int>(it - m_groups.begin())},
                        {QStringLiteral("floating"), true},
                        {QStringLiteral("geometry"), QString::fromLatin1(floating.host->saveGeometry().toBase64())}};
            }
        if (auto* group = qobject_cast<EditorTabGroup*>(widget)) {
            auto it = std::ranges::find(m_groups, group);
            return {{QStringLiteral("group"), static_cast<int>(it - m_groups.begin())}};
        }
        auto* splitter = qobject_cast<QSplitter*>(widget);
        if (!splitter)
            return {};
        QJsonArray children;
        for (int i = 0; i < splitter->count(); ++i)
            children.append(encode(splitter->widget(i)));
        QJsonArray sizes;
        for (int size : splitter->sizes())
            sizes.append(size);
        return {{QStringLiteral("vertical"), splitter->orientation() == Qt::Vertical},
                {QStringLiteral("children"), children},
                {QStringLiteral("sizes"), sizes}};
    };
    return QJsonDocument(encode(m_root)).toJson(QJsonDocument::Compact).toStdString();
}

bool EditorTabs::restoreLayout(const std::string& layout) {
    if (totalCount() != 0 || layout.empty() || layout.size() > 65536)
        return false;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray::fromStdString(layout), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return false;
    std::vector<int> ids;
    const std::function<bool(const QJsonObject&, int)> valid = [&](const QJsonObject& node, int depth) {
        if (depth > 16)
            return false;
        if (node.contains(QStringLiteral("group"))) {
            const QJsonValue value = node.value(QStringLiteral("group"));
            const int id = value.toInt(-1);
            if (!value.isDouble() || id < 0 || id >= 64 || std::ranges::find(ids, id) != ids.end())
                return false;
            if (node.contains(QStringLiteral("floating")) && !node.value(QStringLiteral("floating")).isBool())
                return false;
            if (node.contains(QStringLiteral("geometry")) &&
                (!node.value(QStringLiteral("geometry")).isString() ||
                 node.value(QStringLiteral("geometry")).toString().size() > 8192))
                return false;
            ids.push_back(id);
            return true;
        }
        const QJsonValue childrenValue = node.value(QStringLiteral("children"));
        if (!childrenValue.isArray())
            return false;
        const QJsonArray children = childrenValue.toArray();
        if (children.empty() || children.size() > 64)
            return false;
        for (const auto& child : children)
            if (!child.isObject() || !valid(child.toObject(), depth + 1))
                return false;
        return true;
    };
    if (!valid(document.object(), 0) || ids.empty())
        return false;
    std::ranges::sort(ids);
    for (int i = 0; i < static_cast<int>(ids.size()); ++i)
        if (ids[static_cast<std::size_t>(i)] != i)
            return false;

    while (!m_floating.empty())
        (void)setGroupFloating(m_floating.front().group, false);
    QWidget* welcome = m_groups.front()->emptyStateWidget();
    if (welcome == m_groups.front()->emptyState())
        welcome = nullptr;
    if (welcome)
        welcome->setParent(this);
    m_active = nullptr;
    while (!m_groups.empty()) {
        EditorTabGroup* group = m_groups.back();
        m_groups.pop_back();
        delete group;
    }
    while (m_root->count())
        delete m_root->widget(0);
    std::vector<EditorTabGroup*> ordered(ids.size());
    std::vector<std::pair<int, QString>> detached;
    const std::function<QWidget*(const QJsonObject&)> build = [&](const QJsonObject& node) -> QWidget* {
        if (node.contains(QStringLiteral("group"))) {
            auto* group = makeGroup();
            ordered[static_cast<std::size_t>(node.value(QStringLiteral("group")).toInt())] = group;
            if (node.value(QStringLiteral("floating")).toBool())
                detached.emplace_back(node.value(QStringLiteral("group")).toInt(),
                                      node.value(QStringLiteral("geometry")).toString());
            return group;
        }
        auto* splitter = new QSplitter(node.value(QStringLiteral("vertical")).toBool() ? Qt::Vertical : Qt::Horizontal);
        for (const auto& child : node.value(QStringLiteral("children")).toArray())
            splitter->addWidget(build(child.toObject()));
        QList<int> sizes;
        for (const auto& size : node.value(QStringLiteral("sizes")).toArray())
            sizes.push_back(std::max(0, size.toInt()));
        if (sizes.size() == splitter->count())
            splitter->setSizes(sizes);
        return splitter;
    };
    const QJsonObject rootNode = document.object();
    if (rootNode.contains(QStringLiteral("group"))) {
        m_root->addWidget(build(rootNode));
    } else {
        m_root->setOrientation(rootNode.value(QStringLiteral("vertical")).toBool() ? Qt::Vertical : Qt::Horizontal);
        for (const auto& child : rootNode.value(QStringLiteral("children")).toArray())
            m_root->addWidget(build(child.toObject()));
        QList<int> sizes;
        for (const auto& size : rootNode.value(QStringLiteral("sizes")).toArray())
            sizes.push_back(std::max(0, size.toInt()));
        if (sizes.size() == m_root->count())
            m_root->setSizes(sizes);
    }
    m_groups = std::move(ordered);
    for (auto* pane : m_groups)
        pane->setGroupCloseVisible(m_groups.size() > 1);
    m_active = m_groups.front();
    for (const auto& [index, geometry] : detached) {
        auto* group = m_groups[static_cast<std::size_t>(index)];
        (void)setGroupFloating(group, true);
        if (auto* host = floatingGroupWindow(group); host && !geometry.isEmpty())
            host->restoreGeometry(QByteArray::fromBase64(geometry.toLatin1()));
    }
    if (welcome)
        m_active->setEmptyStateWidget(welcome);
    emit currentEditorChanged(nullptr);
    return true;
}

Result<int> EditorTabs::open(const std::string& path, bool activate) { return m_active->open(path, activate); }
int EditorTabs::count() const noexcept { return m_active ? m_active->count() : 0; }
int EditorTabs::totalCount() const noexcept {
    int n = 0;
    for (auto* group : m_groups)
        n += group->count();
    return n;
}
int EditorTabs::groupCount() const noexcept { return static_cast<int>(m_groups.size()); }
int EditorTabs::currentIndex() const { return m_active ? m_active->currentIndex() : -1; }
int EditorTabs::indexOf(const std::string& path) const { return m_active->indexOf(path); }
IEditorView* EditorTabs::editor(int index) const { return m_active->editor(index); }
IEditorView* EditorTabs::currentEditor() const { return m_active ? m_active->currentEditor() : nullptr; }
QString EditorTabs::tabText(int index) const { return m_active->tabText(index); }
void EditorTabs::activate(int index) { m_active->activate(index); }
void EditorTabs::activateNext() { m_active->activateNext(); }
void EditorTabs::activatePrevious() { m_active->activatePrevious(); }
bool EditorTabs::close(int index) { return m_active->close(index); }
void EditorTabs::closeOthers(int index) { m_active->closeOthers(index); }
void EditorTabs::closeAll() {
    for (auto* group : m_groups)
        group->closeAll();
}
void EditorTabs::closeAllButPinned() { m_active->closeAllButPinned(); }
void EditorTabs::closeTabsToLeft(int index) { m_active->closeTabsToLeft(index); }
void EditorTabs::closeTabsToRight(int index) { m_active->closeTabsToRight(index); }
void EditorTabs::setPinned(int index, bool pinned) { m_active->setPinned(index, pinned); }
bool EditorTabs::isPinned(int index) const { return m_active->isPinned(index); }
bool EditorTabs::isDirty(int index) const { return m_active->isDirty(index); }
std::vector<int> EditorTabs::mruOrder() const { return m_active->mruOrder(); }
EditorTabBar* EditorTabs::tabBar() const noexcept { return m_active->tabBar(); }
QToolButton* EditorTabs::tabListButton() const noexcept { return m_active->tabListButton(); }
void EditorTabs::populateTabList(QMenu& menu) { m_active->populateTabList(menu); }
bool EditorTabs::isOverflowing() const { return m_active->isOverflowing(); }
QLabel* EditorTabs::emptyState() const noexcept { return m_active->emptyState(); }
void EditorTabs::setEmptyStateWidget(QWidget* widget) { m_groups.front()->setEmptyStateWidget(widget); }
QWidget* EditorTabs::emptyStateWidget() const noexcept { return m_groups.front()->emptyStateWidget(); }
void EditorTabs::setTitleColorProvider(TitleColorProvider provider) {
    m_titleColors = std::move(provider);
    for (auto* group : m_groups)
        group->setTitleColorProvider(m_titleColors);
}
void EditorTabs::refreshTitleColors() {
    for (auto* group : m_groups)
        group->refreshTitleColors();
}
QColor EditorTabs::titleColor(int index) const { return m_active->titleColor(index); }

} // namespace frost::ui
