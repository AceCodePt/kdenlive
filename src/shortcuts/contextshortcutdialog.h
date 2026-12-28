/*
    SPDX-FileCopyrightText: 2026 Kdenlive contributors
    SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QDialog>

class ContextShortcutManager;
class KKeySequenceWidget;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * @brief Minimal editor for context-specific (pane/state) shortcut overrides.
 */
class ContextShortcutDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ContextShortcutDialog(ContextShortcutManager *manager, QWidget *parent = nullptr);

protected:
    void accept() override;
    void reject() override;

private Q_SLOTS:
    void onContextChanged();
    void onSelectionChanged();
    void onSearchChanged(const QString &text);
    void onKeySequenceChanged(const QKeySequence &sequence);
    void inheritGlobal();
    void disableInContext();
    void resetCurrentContext();

private:
    void populateContexts();
    void populateActions();
    void updateDetails();
    void updateRow(QTreeWidgetItem *item);
    QString currentContext() const;
    QString currentActionId() const;
    QTreeWidgetItem *currentItem() const;
    QString stateText(const QString &contextId, const QString &actionId) const;

    ContextShortcutManager *m_manager{nullptr};
    QComboBox *m_contextCombo{nullptr};
    QLineEdit *m_search{nullptr};
    QTreeWidget *m_actions{nullptr};
    QLabel *m_status{nullptr};
    KKeySequenceWidget *m_keyWidget{nullptr};
    QPushButton *m_inheritButton{nullptr};
    QPushButton *m_disableButton{nullptr};
    QPushButton *m_resetContextButton{nullptr};
    bool m_updating{false};
};
