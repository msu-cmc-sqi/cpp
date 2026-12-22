#include <cstdio>
#include <ctime>
#include <string>

#include "schedule.h"

using std::string;

namespace {

bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) return 0;
    if (month == 2 && isLeapYear(year)) return 29;
    return days[month - 1];
}

bool parseDate(const string& s, int& year, int& month, int& day) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i == 4 || i == 7) continue;
        if (s[i] < '0' || s[i] > '9') return false;
    }
    year  = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
    month = (s[5] - '0') * 10 + (s[6] - '0');
    day   = (s[8] - '0') * 10 + (s[9] - '0');
    if (month < 1 || month > 12) return false;
    if (day < 1 || day > daysInMonth(year, month)) return false;
    return true;
}

string formatDate(int year, int month, int day) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year, month, day);
    return string(buf);
}

// Дни от 1970-01-01 (алгоритм Howard Hinnant, без зависимости от часового пояса).
long long daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<long long>(era) * 146097 + static_cast<long long>(doe) - 719468;
}

void civilFromDays(long long z, int& y, unsigned& m, unsigned& d) {
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe) + static_cast<int>(era) * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += (m <= 2);
}

} // namespace

string todayDate() {
    std::time_t now = std::time(nullptr);
    std::tm t{};
    localtime_r(&now, &t);
    return formatDate(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
}

string dateAfterDays(int days) {
    return addDaysToDate(todayDate(), days);
}

bool isValidDate(const string& date) {
    int y = 0, m = 0, d = 0;
    return parseDate(date, y, m, d);
}

string addDaysToDate(const string& date, int days) {
    int y = 0, m = 0, d = 0;
    if (!parseDate(date, y, m, d)) return "";

    long long z = daysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d));
    z += days;

    int ny = 0;
    unsigned nm = 0, nd = 0;
    civilFromDays(z, ny, nm, nd);
    if (ny < 0 || ny > 9999) return "";
    return formatDate(ny, static_cast<int>(nm), static_cast<int>(nd));
}

bool isDueOn(const string& next_review, const string& today) {
    if (!isValidDate(next_review)) return true;
    string current_day = isValidDate(today) ? today : todayDate();
    return next_review <= current_day;
}

int intervalDaysForScore(int score) {
    return score <= 2 ? BAD_SCORE_INTERVAL_DAYS : GOOD_SCORE_INTERVAL_DAYS;
}

string nextReviewForScore(int score, const string& today) {
    return addDaysToDate(today, intervalDaysForScore(score));
}
