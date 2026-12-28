/*
    SPDX-FileCopyrightText: 2026 Kdenlive contributors
    SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "timecodejumpdialog.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <limits>

namespace {
constexpr qint64 kMaxQint64 = std::numeric_limits<qint64>::max();
}

TimestampInput parseTimestampInput(const QString &text)
{
    TimestampInput result;
    QString input = text.trimmed();
    if (input.isEmpty()) {
        result.error = i18n("Enter a timestamp.");
        return result;
    }

    if (input.startsWith(QLatin1Char('+')) || input.startsWith(QLatin1Char('-'))) {
        result.relative = true;
        result.negative = input.startsWith(QLatin1Char('-'));
        input.remove(0, 1);
    }
    if (input.isEmpty()) {
        result.error = i18n("Enter a timestamp after the sign.");
        return result;
    }

    const QStringList parts = input.split(QLatin1Char(':'));
    if (parts.size() > 3) {
        result.error = i18n("Invalid timestamp. Use seconds (12), minutes (1:30), or hours (1:02:03).");
        return result;
    }

    QList<qint64> values;
    for (const QString &part : parts) {
        if (part.isEmpty()) {
            result.error = i18n("Invalid timestamp. Use seconds (12), minutes (1:30), or hours (1:02:03).");
            return result;
        }
        for (const QChar character : part) {
            if (character < QLatin1Char('0') || character > QLatin1Char('9')) {
                result.error = i18n("Invalid timestamp. Use seconds (12), minutes (1:30), or hours (1:02:03).");
                return result;
            }
        }
        bool ok = false;
        const qint64 value = part.toLongLong(&ok, 10);
        if (!ok) {
            result.error = i18n("Timestamp is too large.");
            return result;
        }
        values.append(value);
    }

    if (values.size() == 1) {
        result.seconds = values.at(0);
    } else if (values.size() == 2) {
        if (values.at(1) > 59) {
            result.error = i18n("Seconds must be between 0 and 59.");
            return result;
        }
        if (values.at(0) > (kMaxQint64 - values.at(1)) / 60) {
            result.error = i18n("Timestamp is too large.");
            return result;
        }
        result.seconds = values.at(0) * 60 + values.at(1);
    } else {
        if (values.at(1) > 59) {
            result.error = i18n("Minutes must be between 0 and 59.");
            return result;
        }
        if (values.at(2) > 59) {
            result.error = i18n("Seconds must be between 0 and 59.");
            return result;
        }
        const qint64 minutesAndSeconds = values.at(1) * 60 + values.at(2);
        if (values.at(0) > (kMaxQint64 - minutesAndSeconds) / 3600) {
            result.error = i18n("Timestamp is too large.");
            return result;
        }
        result.seconds = values.at(0) * 3600 + minutesAndSeconds;
    }

    result.valid = true;
    return result;
}

TimecodeJumpDialog::TimecodeJumpDialog(const QString &targetName, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("Go to Timestamp — %1", targetName));
    setModal(true);

    auto *layout = new QVBoxLayout(this);
    auto *prompt = new QLabel(i18n("Timestamp for %1:", targetName), this);
    layout->addWidget(prompt);

    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(i18n("12  ·  1:30  ·  1:02:03  ·  +5  ·  -1:30"));
    m_input->setMinimumWidth(360);
    prompt->setBuddy(m_input);
    layout->addWidget(m_input);

    auto *hint = new QLabel(i18n("Seconds (12), minutes (1:30), or hours (1:02:03). Prefix with + or - to move relative to the current position."), this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_error = new QLabel(this);
    m_error->setWordWrap(true);
    m_error->hide();
    layout->addWidget(m_error);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttonBox);

    connect(m_input, &QLineEdit::textChanged, this, [this]() { m_error->hide(); });
    connect(m_input, &QLineEdit::returnPressed, this, &TimecodeJumpDialog::accept);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &TimecodeJumpDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    if (parent) {
        adjustSize();
        const QRect anchor(parent->mapToGlobal(QPoint(0, 0)), parent->size());
        move(anchor.center() - rect().center());
    }
}

TimestampInput TimecodeJumpDialog::parsedInput() const
{
    return m_parsed;
}

void TimecodeJumpDialog::accept()
{
    const TimestampInput parsed = parseTimestampInput(m_input->text());
    if (!parsed.valid) {
        m_error->setText(parsed.error);
        m_error->show();
        m_input->setFocus(Qt::OtherFocusReason);
        m_input->selectAll();
        return;
    }
    m_parsed = parsed;
    QDialog::accept();
}
