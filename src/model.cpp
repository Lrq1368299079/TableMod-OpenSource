#include "model.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cwchar>
#include <random>

namespace model {

namespace {

bool FillLocalTm(int64_t epoch, std::tm& out) {
    std::tm t{};
    __time64_t tt = static_cast<__time64_t>(epoch);
    if (_localtime64_s(&t, &tt) != 0) return false;
    out = t;
    return true;
}

int64_t MktimeLocal(std::tm& t) {
    t.tm_isdst = -1;
    return static_cast<int64_t>(_mktime64(&t));
}

int DaysInMonth(int year, int month) {
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2) {
        const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
        return leap ? 29 : 28;
    }
    if (month < 1 || month > 12) return 30;
    return kDays[month - 1];
}

int64_t DaysFromCivil(int year, int month, int day) {
    // Howard Hinnant's proleptic Gregorian civil date -> day count.
    const int y = year - (month <= 2 ? 1 : 0);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = static_cast<unsigned>((153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

int64_t DateSerial(const LocalDateTime& v) {
    return DaysFromCivil(v.year, v.month, v.day);
}

std::wstring Num(int64_t value) {
    return std::to_wstring(value);
}

} // namespace

int64_t NowMillis() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

int64_t NowSeconds() {
    return NowMillis() / 1000;
}

bool LocalFromEpoch(int64_t epoch, LocalDateTime& out) {
    std::tm t{};
    if (!FillLocalTm(epoch, t)) return false;
    out.year = t.tm_year + 1900;
    out.month = t.tm_mon + 1;
    out.day = t.tm_mday;
    out.hour = t.tm_hour;
    out.minute = t.tm_min;
    out.second = t.tm_sec;
    out.weekday = t.tm_wday;
    return true;
}

int64_t EpochFromLocal(const LocalDateTime& dt) {
    std::tm t{};
    t.tm_year = dt.year - 1900;
    t.tm_mon = dt.month - 1;
    t.tm_mday = dt.day;
    t.tm_hour = dt.hour;
    t.tm_min = dt.minute;
    t.tm_sec = dt.second;
    t.tm_isdst = -1;
    return static_cast<int64_t>(_mktime64(&t));
}

bool SameDate(const LocalDateTime& a, const LocalDateTime& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

std::wstring Trim(std::wstring_view text) {
    size_t begin = 0;
    size_t end = text.size();
    auto isSpace = [](wchar_t c) {
        return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0x3000 ||
               c == 0x00A0 || c == 0xFEFF;
    };
    while (begin < end && isSpace(text[begin])) ++begin;
    while (end > begin && isSpace(text[end - 1])) --end;
    return std::wstring(text.substr(begin, end - begin));
}

std::wstring ToLowerAscii(std::wstring text) {
    for (auto& ch : text) {
        if (ch >= L'A' && ch <= L'Z') ch = static_cast<wchar_t>(ch - L'A' + L'a');
    }
    return text;
}

const wchar_t* RepeatKey(Repeat repeat) {
    switch (repeat) {
        case Repeat::Daily: return L"daily";
        case Repeat::Weekdays: return L"weekdays";
        case Repeat::Weekly: return L"weekly";
        case Repeat::Monthly: return L"monthly";
        default: return L"none";
    }
}

Repeat RepeatFromKey(std::wstring_view key) {
    if (key == L"daily") return Repeat::Daily;
    if (key == L"weekdays") return Repeat::Weekdays;
    if (key == L"weekly") return Repeat::Weekly;
    if (key == L"monthly") return Repeat::Monthly;
    return Repeat::None;
}

std::wstring RepeatLabel(Repeat repeat) {
    switch (repeat) {
        case Repeat::Daily: return L"每天";
        case Repeat::Weekdays: return L"工作日";
        case Repeat::Weekly: return L"每周";
        case Repeat::Monthly: return L"每月";
        default: return L"不重复";
    }
}

bool IsRepeating(const Reminder& reminder) {
    return !reminder.undated && reminder.repeat != Repeat::None;
}

void ClearSchedule(Reminder& reminder) {
    reminder.due = 0;
    reminder.repeat = Repeat::None;
    reminder.leadMinutes = 0;
    reminder.lastNotifiedDue = 0;
    reminder.snoozeUntil = 0;
    reminder.snoozeForDue = 0;
}

const std::vector<int>& LeadOptions() {
    static const std::vector<int> kOptions = {0, 5, 15, 30, 60, 120, 1440};
    return kOptions;
}

bool IsValidLead(int minutes) {
    const auto& options = LeadOptions();
    return std::find(options.begin(), options.end(), minutes) != options.end();
}

std::wstring LeadLabel(int minutes) {
    if (minutes <= 0) return L"准时";
    if (minutes % 1440 == 0) return L"提前 " + Num(minutes / 1440) + L" 天";
    if (minutes % 60 == 0) return L"提前 " + Num(minutes / 60) + L" 小时";
    if (minutes > 60) {
        return L"提前 " + Num(minutes / 60) + L" 小时 " + Num(minutes % 60) + L" 分钟";
    }
    return L"提前 " + Num(minutes) + L" 分钟";
}

std::wstring LeadOptionLabel(int minutes) {
    if (minutes <= 0) return L"到点提醒";
    return LeadLabel(minutes);
}

int64_t NextOccurrenceAfter(const Reminder& r, int64_t t) {
    if (r.undated) return 0;
    if (r.repeat == Repeat::None) {
        return r.due > t ? r.due : 0;
    }
    if (r.due > t) return r.due;

    LocalDateTime base{};
    if (!LocalFromEpoch(r.due, base)) return 0;

    if (r.repeat == Repeat::Monthly) {
        for (int64_t step = 1; step < 120000; ++step) {
            const int64_t total = static_cast<int64_t>(base.month - 1) + step;
            const int y = base.year + static_cast<int>(total / 12);
            const int m = static_cast<int>(total % 12) + 1;
            if (base.day > DaysInMonth(y, m)) continue;
            LocalDateTime cand = base;
            cand.year = y;
            cand.month = m;
            cand.day = base.day;
            const int64_t epoch = EpochFromLocal(cand);
            if (epoch > t) return epoch;
        }
        return 0;
    }

    const int64_t dayStep = (r.repeat == Repeat::Weekly) ? 7 : 1;
    for (int64_t step = 1; step < 2500000; ++step) {
        LocalDateTime cand = base;
        const int64_t addDays = step * dayStep;
        cand.day = base.day + static_cast<int>(addDays);
        // 让 mktime 规范化溢出日期；先粗略设置月份以不超出 tm 字段范围。
        // 直接以 base 的 y/m 构造，tm_mday 可安全地接受几千以内的加法。
        if (addDays > 3500000) return 0;
        const int64_t epoch = EpochFromLocal(cand);
        if (epoch <= r.due) continue; // 夏令时异常保护
        if (r.repeat == Repeat::Weekdays) {
            LocalDateTime actual{};
            if (!LocalFromEpoch(epoch, actual)) continue;
            if (actual.weekday == 0 || actual.weekday == 6) continue;
        }
        if (epoch > t) return epoch;
    }
    return 0;
}

int64_t NextOccurrenceAfterDue(const Reminder& r) {
    if (!IsRepeating(r)) return 0;
    return NextOccurrenceAfter(r, r.due);
}

bool NormalizeFutureDue(Reminder& r, int64_t now) {
    if (r.undated) return false;
    if (r.due > now) {
        r.lastNotifiedDue = 0;
        r.snoozeUntil = 0;
        r.snoozeForDue = 0;
        return true;
    }
    if (r.repeat == Repeat::None) return false;
    const int64_t next = NextOccurrenceAfter(r, now);
    if (next <= 0) return false;
    r.due = next;
    r.lastNotifiedDue = 0;
    r.snoozeUntil = 0;
    r.snoozeForDue = 0;
    return true;
}

int64_t NextAfterHandling(const Reminder& r, int64_t now) {
    if (!IsRepeating(r)) return 0;
    const int64_t threshold = std::max(r.due, now);
    return NextOccurrenceAfter(r, threshold);
}

std::wstring NewId() {
    GUID g{};
    if (SUCCEEDED(CoCreateGuid(&g))) {
        wchar_t buf[40]{};
        swprintf_s(buf, L"%08lx%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x",
                   g.Data1, g.Data2, g.Data3,
                   g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
                   g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
        return std::wstring(buf);
    }
    std::mt19937_64 rng(static_cast<uint64_t>(NowMillis()) ^ reinterpret_cast<uintptr_t>(&g));
    wchar_t buf[48]{};
    swprintf_s(buf, L"%016llx%08llx", static_cast<unsigned long long>(rng()),
               static_cast<unsigned long long>(NowMillis() & 0xffffffffLL));
    return std::wstring(buf);
}

std::wstring Pad2(int value) {
    wchar_t buf[8]{};
    swprintf_s(buf, L"%02d", value);
    return std::wstring(buf);
}

std::wstring WeekdayLabel(int weekday) {
    static const wchar_t* kNames[] = {L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六"};
    if (weekday < 0 || weekday > 6) return L"";
    return kNames[weekday];
}

std::wstring FormatClock(int64_t epoch) {
    LocalDateTime t{};
    if (!LocalFromEpoch(epoch, t)) return L"--:--";
    return Pad2(t.hour) + L":" + Pad2(t.minute);
}

std::wstring FormatDateText(int64_t epoch, int64_t now) {
    LocalDateTime t{}, n{};
    if (!LocalFromEpoch(epoch, t)) return L"";
    if (!LocalFromEpoch(now, n)) return FormatFullDateTime(epoch);
    const int64_t diff = DateSerial(t) - DateSerial(n);
    const std::wstring clock = Pad2(t.hour) + L":" + Pad2(t.minute);
    if (diff == 0) return L"今天 " + clock;
    if (diff == 1) return L"明天 " + clock;
    if (diff == 2) return L"后天 " + clock;
    if (t.year == n.year) {
        return Num(t.month) + L"月" + Num(t.day) + L"日 " + WeekdayLabel(t.weekday) + L" " + clock;
    }
    return Num(t.year) + L"年" + Num(t.month) + L"月" + Num(t.day) + L"日 " + WeekdayLabel(t.weekday) + L" " + clock;
}

std::wstring FormatFullDateTime(int64_t epoch) {
    LocalDateTime t{};
    if (!LocalFromEpoch(epoch, t)) return L"";
    return Num(t.year) + L"年" + Num(t.month) + L"月" + Num(t.day) + L"日 " +
           WeekdayLabel(t.weekday) + L" " + Pad2(t.hour) + L":" + Pad2(t.minute);
}

std::wstring FormatShortDateTime(int64_t epoch) {
    LocalDateTime t{};
    if (!LocalFromEpoch(epoch, t)) return L"";
    return Num(t.month) + L"月" + Num(t.day) + L"日 " + Pad2(t.hour) + L":" + Pad2(t.minute);
}

std::wstring FormatMonthDayClock(int64_t epoch) {
    return FormatShortDateTime(epoch);
}

std::wstring HumanDuration(int64_t seconds) {
    if (seconds < 0) seconds = -seconds;
    if (seconds < 60) return L"不到 1 分钟";
    // 向上取整到分钟，避免倒计时过早显示为 0。
    const int64_t totalMinutes = (seconds + 59) / 60;
    const int64_t days = totalMinutes / 1440;
    const int64_t hours = (totalMinutes % 1440) / 60;
    const int64_t minutes = totalMinutes % 60;

    if (days > 0) {
        std::wstring out = Num(days) + L" 天";
        if (hours > 0) out += L" " + Num(hours) + L" 小时";
        return out;
    }
    if (hours > 0) {
        std::wstring out = Num(hours) + L" 小时";
        if (minutes > 0) out += L" " + Num(minutes) + L" 分钟";
        return out;
    }
    if (minutes > 0) return Num(minutes) + L" 分钟";
    return L"不到 1 分钟";
}

std::wstring HumanCountdown(int64_t target, int64_t now) {
    if (target > now) return L"还有 " + HumanDuration(target - now);
    if (target == now) return L"现在到期";
    return L"已逾期 " + HumanDuration(now - target);
}

} // namespace model
