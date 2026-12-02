// SPDX-License-Identifier: Apache-2.0
// Qt text accessibility over actual editor snapshots; offsets are UTF-16, edits retain undo/read-only rules.
#include "editor_accessibility.hpp"

#include "frost/ui/editor/editor_view.hpp"

#include <QAccessible>
#include <QAccessibleWidget>
#include <QScrollBar>
#include <QStringList>

#include <algorithm>
#include <limits>
#include <utility>

namespace frost::ui {
namespace {
constexpr int kMaxAccessibleValueChars = 4096;

int units(const text::Snapshot& snapshot, ByteOffset offset) {
    return static_cast<int>(std::min<std::uint64_t>(snapshot.utf16At(offset).value(), std::numeric_limits<int>::max()));
}
class AccessibleEditor final : public QAccessibleWidget,
                               public QAccessibleTextInterface,
                               public QAccessibleEditableTextInterface {
public:
    explicit AccessibleEditor(EditorView* view) : QAccessibleWidget(view, QAccessible::EditableText) {}
    void* interface_cast(QAccessible::InterfaceType type) override {
        EditorView* v = editorView();
        if (!v)
            return QAccessibleWidget::interface_cast(type);
        if (type == QAccessible::TextInterface)
            return static_cast<QAccessibleTextInterface*>(this);
        if (type == QAccessible::EditableTextInterface)
            return v->isReadOnly() ? nullptr : static_cast<QAccessibleEditableTextInterface*>(this);
        return QAccessibleWidget::interface_cast(type);
    }
    QAccessible::State state() const override {
        auto result = QAccessibleWidget::state();
        EditorView* v = editorView();
        if (!v)
            return result;
        result.editable = !v->isReadOnly();
        result.readOnly = v->isReadOnly();
        result.selectableText = true;
        result.multiLine = true;
        return result;
    }
    QString text(QAccessible::Text type) const override {
        EditorView* v = editorView();
        if (!v)
            return {};
        if (type == QAccessible::Name)
            return v->path().empty() ? QStringLiteral("Text editor") : QString::fromStdString(v->path());
        if (type == QAccessible::Value) {
            const int count = characterCount();
            return text(0, std::min(count, kMaxAccessibleValueChars));
        }
        if (type == QAccessible::Description) {
            QStringList messages;
            const auto caret = v->editor().state().primary().head;
            for (const auto& diagnostic : v->diagnostics()) {
                if (diagnostic.range.begin <= caret &&
                    (caret < diagnostic.range.end ||
                     (diagnostic.range.begin == diagnostic.range.end && caret == diagnostic.range.begin)))
                    messages.append(diagnosticText(diagnostic));
            }
            return messages.join(QLatin1Char('\n'));
        }
        return QAccessibleWidget::text(type);
    }
    QStringList actionNames() const override {
        auto actions = QAccessibleWidget::actionNames();
        actions.append(QStringLiteral("nextDiagnostic"));
        actions.append(QStringLiteral("previousDiagnostic"));
        return actions;
    }
    QString localizedActionName(const QString& name) const override {
        if (name == QStringLiteral("nextDiagnostic"))
            return QStringLiteral("Next diagnostic");
        if (name == QStringLiteral("previousDiagnostic"))
            return QStringLiteral("Previous diagnostic");
        return QAccessibleWidget::localizedActionName(name);
    }
    void doAction(const QString& name) override {
        EditorView* v = editorView();
        if (!v)
            return;
        if (name == QStringLiteral("nextDiagnostic")) {
            (void)v->gotoNextProblem(true);
            return;
        }
        if (name == QStringLiteral("previousDiagnostic")) {
            (void)v->gotoNextProblem(false);
            return;
        }
        QAccessibleWidget::doAction(name);
    }
    QStringList keyBindingsForAction(const QString& name) const override {
        // Shortcuts are customizable; advertise no binding rather than a stale default.
        if (name == QStringLiteral("nextDiagnostic") || name == QStringLiteral("previousDiagnostic"))
            return {};
        return QAccessibleWidget::keyBindingsForAction(name);
    }
    int characterCount() const override {
        EditorView* v = editorView();
        if (!v)
            return 0;
        const auto& snap = v->editor().text();
        return units(snap, snap.size());
    }
    int cursorPosition() const override {
        EditorView* v = editorView();
        if (!v)
            return 0;
        return units(v->editor().text(), v->editor().state().primary().head);
    }
    void setCursorPosition(int position) override {
        EditorView* v = editorView();
        if (!v || position < 0 || position > characterCount())
            return;
        v->setState(text::EditorState::caretAt(byte(*v, position)));
    }
    QString text(int start, int end) const override {
        EditorView* v = editorView();
        if (!v)
            return {};
        const auto& snap = v->editor().text();
        const int count = units(snap, snap.size());
        if (end == -1)
            end = count;
        if (start < 0 || end < start || end > count)
            return {};
        const auto beginByte = byte(*v, start);
        // Include a complete surrogate pair at either edge, then slice by UTF-16 units.
        const auto endByte = byte(*v, std::min(count, end + (end < count ? 1 : 0)));
        const auto utf8 = snap.text({beginByte, endByte});
        return QString::fromUtf8(utf8.data(), static_cast<qsizetype>(utf8.size()))
            .mid(start - units(snap, beginByte), end - start);
    }
    int selectionCount() const override {
        EditorView* v = editorView();
        return v ? static_cast<int>(selected(*v).size()) : 0;
    }
    void selection(int index, int* start, int* end) const override {
        if (start)
            *start = -1;
        if (end)
            *end = -1;
        EditorView* v = editorView();
        if (!v)
            return;
        const auto ranges = selected(*v);
        if (index < 0 || static_cast<std::size_t>(index) >= ranges.size())
            return;
        const auto range = ranges[static_cast<std::size_t>(index)].range();
        const auto& snap = v->editor().text();
        if (start)
            *start = units(snap, range.begin);
        if (end)
            *end = units(snap, range.end);
    }
    void addSelection(int start, int end) override {
        EditorView* v = editorView();
        if (!v || !validRange(start, end))
            return;
        auto ranges = selected(*v);
        ranges.push_back({byte(*v, start), byte(*v, end)});
        setSelections(*v, ranges);
    }
    void setSelection(int index, int start, int end) override {
        EditorView* v = editorView();
        if (!v || !validRange(start, end))
            return;
        auto ranges = selected(*v);
        if (index < 0 || static_cast<std::size_t>(index) > ranges.size())
            return;
        const text::Selection range{byte(*v, start), byte(*v, end)};
        // Qt's AT-SPI bridge implements AddSelection as setSelection(selectionCount(), ...).
        if (static_cast<std::size_t>(index) == ranges.size())
            ranges.push_back(range);
        else
            ranges[static_cast<std::size_t>(index)] = range;
        setSelections(*v, ranges);
    }
    void removeSelection(int index) override {
        EditorView* v = editorView();
        if (!v)
            return;
        auto ranges = selected(*v);
        if (index < 0 || static_cast<std::size_t>(index) >= ranges.size())
            return;
        const auto caret = ranges[static_cast<std::size_t>(index)].head;
        ranges.erase(ranges.begin() + index);
        if (ranges.empty())
            v->setState(text::EditorState::caretAt(caret));
        else
            setSelections(*v, ranges);
    }
    QRect characterRect(int offset) const override {
        EditorView* v = editorView();
        const int count = characterCount();
        if (!v || offset < 0 || offset > count)
            return {};
        auto result = v->globalCaretRect(byte(*v, offset));
        int next = std::min(count, offset + (offset < count ? 1 : 0));
        if (next < count && byte(*v, next) == byte(*v, offset))
            ++next;
        const auto nextRect = v->globalCaretRect(byte(*v, next));
        if (nextRect.top() == result.top())
            result.setWidth(std::max(1, nextRect.left() - result.left()));
        return result;
    }
    int offsetAtPoint(const QPoint& point) const override {
        EditorView* v = editorView();
        if (!v || !v->viewport()->rect().contains(v->viewport()->mapFromGlobal(point)))
            return -1;
        return units(v->editor().text(), v->offsetAt(v->viewport()->mapFromGlobal(point)));
    }
    QString attributes(int offset, int* start, int* end) const override {
        if (start)
            *start = -1;
        if (end)
            *end = -1;
        EditorView* v = editorView();
        const int count = characterCount();
        if (!v || offset < 0 || offset > count)
            return {};
        const auto& snap = v->editor().text();
        int begin = 0, finish = count;
        bool invalid = false;
        for (const auto& diagnostic : v->diagnostics()) {
            const int from = units(snap, diagnostic.range.begin);
            const int to = units(snap, diagnostic.range.end);
            // Every boundary splits a run, including overlapping diagnostics. Point diagnostics
            // have no text run and are exposed by the caret description instead.
            if (from == to)
                continue;
            for (const int boundary : {from, to}) {
                if (boundary <= offset)
                    begin = std::max(begin, boundary);
                else
                    finish = std::min(finish, boundary);
            }
            invalid = invalid || (from <= offset && offset < to && diagnostic.severity == InsightSeverity::Error);
        }
        if (start)
            *start = begin;
        if (end)
            *end = finish;
        return invalid ? QStringLiteral("invalid:true;") : QString{};
    }
    void scrollToSubstring(int start, int end) override {
        EditorView* v = editorView();
        if (!v || !validRange(start, end))
            return;
        const auto offset = byte(*v, start);
        v->revealFoldAt(offset);
        v->verticalScrollBar()->setValue(static_cast<int>(v->editor().display().toDisplayPoint(offset).row.value()));
        const auto caret = v->globalCaretRect(offset);
        const auto local = v->viewport()->mapFromGlobal(caret.topLeft());
        const int overflow =
            local.x() < 0 ? local.x() : std::max(0, local.x() - v->viewport()->width() + caret.width());
        v->horizontalScrollBar()->setValue(v->horizontalScrollBar()->value() + overflow);
    }
    void deleteText(int start, int end) override { replaceText(start, end, {}); }
    void insertText(int offset, const QString& value) override { replaceText(offset, offset, value); }
    void replaceText(int start, int end, const QString& value) override {
        EditorView* v = editorView();
        if (!v || v->isReadOnly() || !validRange(start, end))
            return;
        const text::Selection range{byte(*v, start), byte(*v, end)};
        v->setState(text::EditorState::from(text::SelectionSet::fromSelections(std::span(&range, 1), 0)));
        const auto utf8 = value.toUtf8();
        (void)v->pasteText(std::string_view(utf8.constData(), static_cast<std::size_t>(utf8.size())));
    }

private:
    EditorView* editorView() const { return qobject_cast<EditorView*>(object()); }
    static QString diagnosticText(const ActiveDiagnostic& diagnostic) {
        QString severity;
        switch (diagnostic.severity) {
        case InsightSeverity::Error: severity = QStringLiteral("Error"); break;
        case InsightSeverity::Warning: severity = QStringLiteral("Warning"); break;
        case InsightSeverity::WeakWarning: severity = QStringLiteral("Weak warning"); break;
        case InsightSeverity::Info: severity = QStringLiteral("Information"); break;
        }
        return severity + QStringLiteral(": ") + QString::fromStdString(diagnostic.message);
    }
    bool validRange(int start, int end) const { return start >= 0 && end >= start && end <= characterCount(); }
    static ByteOffset byte(const EditorView& v, int offset) {
        return v.editor().text().offsetAtUtf16(Utf16Offset{static_cast<std::uint64_t>(offset)}).value();
    }
    static std::vector<text::Selection> selected(const EditorView& v) {
        std::vector<text::Selection> result;
        for (const auto& range : v.editor().state().selections.all())
            if (!range.empty())
                result.push_back(range);
        return result;
    }
    static void setSelections(EditorView& v, const std::vector<text::Selection>& ranges) {
        v.setState(text::EditorState::from(text::SelectionSet::fromSelections(ranges, ranges.size() - 1)));
    }
};
QAccessibleInterface* editorFactory(const QString&, QObject* object) {
    if (auto* view = qobject_cast<EditorView*>(object))
        return new AccessibleEditor(view);
    return nullptr;
}
} // namespace
void initializeEditorAccessibility(EditorView& view) {
    static const bool installed = [] {
        QAccessible::installFactory(editorFactory);
        return true;
    }();
    (void)installed;
    QObject::connect(&view, &EditorView::statusChanged, &view, [&view] {
        if (!QAccessible::isActive())
            return;
        const auto range = view.editor().state().primary().range();
        QAccessibleTextSelectionEvent event(&view, units(view.editor().text(), range.begin),
                                            units(view.editor().text(), range.end));
        QAccessible::updateAccessibility(&event);
        QAccessibleEvent description(&view, QAccessible::DescriptionChanged);
        QAccessible::updateAccessibility(&description);
    });
    QObject::connect(&view, &EditorView::documentEdited, &view,
                     [&view, before = view.editor().text()](quint64) mutable {
                         const auto after = view.editor().text();
                         if (QAccessible::isActive()) {
                             // Large replacements invalidate the accessible value without materializing a huge event
                             // payload.
                             if (before.size().value() + after.size().value() <= 131072) {
                                 QAccessibleTextUpdateEvent event(&view, 0, QString::fromStdString(before.text()),
                                                                  QString::fromStdString(after.text()));
                                 QAccessible::updateAccessibility(&event);
                             } else {
                                 QAccessibleEvent event(&view, QAccessible::VisibleDataChanged);
                                 QAccessible::updateAccessibility(&event);
                             }
                         }
                         before = after;
                     });
}
} // namespace frost::ui
