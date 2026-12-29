/*
    SPDX-FileCopyrightText: 2026 Kdenlive contributors
    SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "contextshortcutdialog.h"
#include "contextshortcutmanager.h"

#include <KKeySequenceRecorder>
#include <KKeySequenceWidget>
#include <KLocalizedString>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

ContextShortcutDialog::ContextShortcutDialog(ContextShortcutManager *manager, QWidget *parent)
    : QDialog(parent)
    , m_manager(manager)
{
    setWindowTitle(i18n("Configure Context Shortcuts"));
    resize(860, 620);

    auto *layout = new QVBoxLayout(this);
    auto *intro = new QLabel(
        i18n("Context shortcuts apply while the selected pane or state is active and shadow global shortcuts. Unset actions inherit their global shortcut."),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *contextRow = new QHBoxLayout;
    auto *contextLabel = new QLabel(i18n("Context:"), this);
    m_contextCombo = new QComboBox(this);
    m_contextCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_contextCombo->setMinimumContentsLength(32);
    contextLabel->setBuddy(m_contextCombo);
    contextRow->addWidget(contextLabel);
    contextRow->addWidget(m_contextCombo, 1);
    layout->addLayout(contextRow);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(i18n("Filter actions…"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);

    m_actions = new QTreeWidget(this);
    m_actions->setColumnCount(3);
    m_actions->setHeaderLabels({i18n("Action"), i18n("Global"), i18n("This context")});
    m_actions->setRootIsDecorated(false);
    m_actions->setAlternatingRowColors(true);
    m_actions->setSelectionMode(QAbstractItemView::SingleSelection);
    m_actions->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_actions->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_actions->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(m_actions, 1);

    auto *editGroup = new QGroupBox(i18n("Selected action"), this);
    auto *editLayout = new QVBoxLayout(editGroup);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    editLayout->addWidget(m_status);
    auto *keyRow = new QHBoxLayout;
    m_keyWidget = new KKeySequenceWidget(this);
    m_keyWidget->setMultiKeyShortcutsAllowed(false);
    m_keyWidget->setClearButtonShown(false);
    m_keyWidget->setCheckForConflictsAgainst(KKeySequenceWidget::None);
    m_keyWidget->setPatterns(KKeySequenceRecorder::Key | KKeySequenceRecorder::ModifierAndKey);
    m_inheritButton = new QPushButton(i18n("Inherit Global"), this);
    m_disableButton = new QPushButton(i18n("Disable in Context"), this);
    keyRow->addWidget(new QLabel(i18n("Shortcut:"), this));
    keyRow->addWidget(m_keyWidget);
    keyRow->addWidget(m_inheritButton);
    keyRow->addWidget(m_disableButton);
    keyRow->addStretch(1);
    editLayout->addLayout(keyRow);
    layout->addWidget(editGroup);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_resetContextButton = buttonBox->addButton(i18n("Reset This Context"), QDialogButtonBox::ResetRole);
    layout->addWidget(buttonBox);

    populateContexts();
    populateActions();

    connect(m_contextCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ContextShortcutDialog::onContextChanged);
    connect(m_search, &QLineEdit::textChanged, this, &ContextShortcutDialog::onSearchChanged);
    connect(m_actions, &QTreeWidget::currentItemChanged, this, &ContextShortcutDialog::onSelectionChanged);
    connect(m_keyWidget, &KKeySequenceWidget::keySequenceChanged, this, &ContextShortcutDialog::onKeySequenceChanged);
    connect(m_inheritButton, &QPushButton::clicked, this, &ContextShortcutDialog::inheritGlobal);
    connect(m_disableButton, &QPushButton::clicked, this, &ContextShortcutDialog::disableInContext);
    connect(m_resetContextButton, &QPushButton::clicked, this, &ContextShortcutDialog::resetCurrentContext);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &ContextShortcutDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &ContextShortcutDialog::reject);

    onContextChanged();
}

void ContextShortcutDialog::populateContexts()
{
    m_contextCombo->clear();
    for (const auto &context : m_manager->contexts()) {
        m_contextCombo->addItem(context.label, context.id);
    }
    // Start on Timeline when available.
    const int timelineIndex = m_contextCombo->findData(QStringLiteral("timeline"));
    if (timelineIndex >= 0) {
        m_contextCombo->setCurrentIndex(timelineIndex);
    }
}

void ContextShortcutDialog::populateActions()
{
    m_updating = true;
    m_actions->clear();
    const auto actions = m_manager->configurableActions();
    for (QAction *action : actions) {
        auto *item = new QTreeWidgetItem(m_actions);
        item->setText(0, KLocalizedString::removeAcceleratorMarker(action->text()));
        item->setData(0, Qt::UserRole, action->objectName());
        item->setData(0, Qt::UserRole + 1, KLocalizedString::removeAcceleratorMarker(action->text()));
        updateRow(item);
    }
    m_updating = false;
}

QString ContextShortcutDialog::currentContext() const
{
    return m_contextCombo->currentData().toString();
}

QTreeWidgetItem *ContextShortcutDialog::currentItem() const
{
    return m_actions->currentItem();
}

QString ContextShortcutDialog::currentActionId() const
{
    const QTreeWidgetItem *item = currentItem();
    return item ? item->data(0, Qt::UserRole).toString() : QString();
}

QString ContextShortcutDialog::stateText(const QString &contextId, const QString &actionId) const
{
    const ContextShortcutManager::Binding binding = m_manager->binding(contextId, actionId);
    if (!binding.isSet()) {
        return i18n("Inherits global");
    }
    const bool overridden = m_manager->hasOverride(contextId, actionId);
    if (binding.disabled) {
        return overridden ? i18n("Disabled") : i18n("Disabled by default");
    }
    const QString keys = QKeySequence::listToString(binding.sequences);
    return overridden ? keys : i18n("Default: %1", keys);
}

void ContextShortcutDialog::updateRow(QTreeWidgetItem *item)
{
    if (!item) {
        return;
    }
    const QString actionId = item->data(0, Qt::UserRole).toString();
    const QKeySequence global = m_manager->logicalShortcut(actionId);
    item->setText(1, global.toString(QKeySequence::NativeText));
    item->setText(2, stateText(currentContext(), actionId));
}

void ContextShortcutDialog::onContextChanged()
{
    const QString contextId = currentContext();
    m_updating = true;
    for (int i = 0; i < m_actions->topLevelItemCount(); ++i) {
        updateRow(m_actions->topLevelItem(i));
    }
    m_updating = false;
    updateDetails();
    m_actions->setCurrentItem(m_actions->currentItem());
}

void ContextShortcutDialog::onSearchChanged(const QString &text)
{
    const QString needle = text.trimmed();
    for (int i = 0; i < m_actions->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_actions->topLevelItem(i);
        const QString label = item->data(0, Qt::UserRole + 1).toString();
        const QString actionId = item->data(0, Qt::UserRole).toString();
        const bool visible = needle.isEmpty() || label.contains(needle, Qt::CaseInsensitive) || actionId.contains(needle, Qt::CaseInsensitive);
        item->setHidden(!visible);
    }
}

void ContextShortcutDialog::onSelectionChanged()
{
    updateDetails();
}

void ContextShortcutDialog::updateDetails()
{
    const QString actionId = currentActionId();
    const bool hasAction = !actionId.isEmpty();
    m_keyWidget->setEnabled(hasAction);
    m_inheritButton->setEnabled(hasAction);
    m_disableButton->setEnabled(hasAction);
    m_resetContextButton->setEnabled(!currentContext().isEmpty());
    if (!hasAction) {
        m_status->setText(i18n("Select an action to edit its context shortcut."));
        QSignalBlocker blocker(m_keyWidget);
        m_keyWidget->setKeySequence(QKeySequence());
        return;
    }
    const QString contextId = currentContext();
    const ContextShortcutManager::Binding binding = m_manager->binding(contextId, actionId);
    const ContextShortcutManager::Binding defaultBinding = m_manager->defaultBinding(contextId, actionId);
    const bool overridden = m_manager->hasOverride(contextId, actionId);
    if (!binding.isSet()) {
        m_status->setText(i18n("Inherits the global shortcut. Record a shortcut or choose “Disable in Context” to override."));
    } else if (!overridden && defaultBinding.isSet()) {
        m_status->setText(i18n("Uses the built-in context default. Record a shortcut or choose “Disable in Context” to override it."));
    } else if (binding.disabled) {
        m_status->setText(i18n("Disabled in this context. Global shortcut is suppressed here."));
    } else if (defaultBinding.isSet()) {
        m_status->setText(i18n("Overrides the built-in context default."));
    } else {
        m_status->setText(i18n("Overrides the global shortcut in this context."));
    }
    QSignalBlocker blocker(m_keyWidget);
    if (binding.isSet() && !binding.disabled) {
        m_keyWidget->setKeySequence(binding.sequences.value(0));
    } else {
        m_keyWidget->setKeySequence(m_manager->logicalShortcut(actionId));
    }
    m_inheritButton->setText(defaultBinding.isSet() ? i18n("Reset to Default") : i18n("Inherit Global"));
    m_inheritButton->setEnabled(overridden);
}

void ContextShortcutDialog::onKeySequenceChanged(const QKeySequence &sequence)
{
    if (m_updating) {
        return;
    }
    const QString actionId = currentActionId();
    if (actionId.isEmpty() || sequence.isEmpty()) {
        return;
    }
    const QString contextId = currentContext();
    const QString conflict = m_manager->conflictForBinding(contextId, actionId, {sequence});
    if (!conflict.isEmpty()) {
        QMessageBox::warning(this, i18n("Shortcut conflict"),
                             i18n("The shortcut %1 is already used by the action “%2” in this context.", sequence.toString(QKeySequence::NativeText),
                                  m_manager->actionLabel(conflict)));
        updateDetails();
        return;
    }
    ContextShortcutManager::Binding binding;
    binding.sequences = {sequence};
    m_manager->setBinding(contextId, actionId, binding);
    if (QTreeWidgetItem *item = currentItem()) {
        updateRow(item);
    }
    updateDetails();
}

void ContextShortcutDialog::inheritGlobal()
{
    const QString actionId = currentActionId();
    if (actionId.isEmpty()) {
        return;
    }
    const QString contextId = currentContext();
    m_manager->removeBinding(contextId, actionId);
    if (QTreeWidgetItem *item = currentItem()) {
        updateRow(item);
    }
    updateDetails();
}

void ContextShortcutDialog::disableInContext()
{
    const QString actionId = currentActionId();
    if (actionId.isEmpty()) {
        return;
    }
    const QString contextId = currentContext();
    ContextShortcutManager::Binding binding;
    binding.disabled = true;
    m_manager->setBinding(contextId, actionId, binding);
    if (QTreeWidgetItem *item = currentItem()) {
        updateRow(item);
    }
    updateDetails();
}

void ContextShortcutDialog::resetCurrentContext()
{
    const QString contextId = currentContext();
    if (contextId.isEmpty()) {
        return;
    }
    m_manager->clearContext(contextId);
    for (int i = 0; i < m_actions->topLevelItemCount(); ++i) {
        updateRow(m_actions->topLevelItem(i));
    }
    updateDetails();
}

void ContextShortcutDialog::accept()
{
    m_manager->saveConfig();
    QDialog::accept();
}

void ContextShortcutDialog::reject()
{
    m_manager->loadConfig();
    QDialog::reject();
}
