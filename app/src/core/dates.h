#ifndef DATES_H
#define DATES_H

#include <bb/utility/i18n/RelativeDateFormatter>
#include <QDate>
#include <QDateTime>
#include <QLocale>
#include <QString>

// BB10's labels are lower case in some languages.
inline QString capitalized(QString s)
{
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}

// Made at first use: making one is slow.
inline bb::utility::i18n::RelativeDateFormatter &dayFormatter()
{
    static bb::utility::i18n::RelativeDateFormatter *days = 0;
    if (!days) {
        days = new bb::utility::i18n::RelativeDateFormatter(bb::utility::i18n::RelativeDateFormat::NonTimeCritical);
        days->applyUserRegionLocale();
    }
    return *days;
}

// The formatter dates days 4-6 back wrongly for labels, so those use the weekday.
inline QString dayLabel(const QDateTime &when, const QDate &today, const QLocale &locale, bb::utility::i18n::RelativeDateFormatter &days)
{
    const QDate date = when.date();
    const int age = date.daysTo(today);
    return capitalized(age >= 2 && age < 7 ? locale.standaloneDayName(date.dayOfWeek())
                                           : days.format(when));
}

#endif
