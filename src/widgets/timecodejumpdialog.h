/*
    SPDX-FileCopyrightText: 2026 Kdenlive contributors
    SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

class QLabel;
class QLineEdit;

struct TimestampInput
{
    bool valid{false};
    bool relative{false};
    bool negative{false};
    qint64 seconds{0};
    QString error;
};

/** @brief Parse a timestamp using seconds, minutes:seconds, or hours:minutes:seconds.
 *
 * A leading '+' or '-' makes the timestamp relative to the current playhead.
 */
TimestampInput parseTimestampInput(const QString &text);

/** @brief Small dialog used by the contextual timestamp/marker jump action. */
class TimecodeJumpDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TimecodeJumpDialog(const QString &targetName, QWidget *parent = nullptr, const QStringList &markerNames = {}, bool allowMarkerSearch = false);
    TimestampInput parsedInput() const;
    bool isMarkerSearch() const;
    QString markerQuery() const;

public Q_SLOTS:
    void accept() override;

private:
    QLineEdit *m_input;
    QLabel *m_error;
    TimestampInput m_parsed;
    QStringList m_markerNames;
    QString m_markerQuery;
    bool m_allowMarkerSearch{false};
    bool m_markerSearch{false};
};
