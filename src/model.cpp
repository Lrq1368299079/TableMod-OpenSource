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
#include <regex>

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
        case Repeat::Daily: return i18n::Tr(L"每天", L"Daily");
        case Repeat::Weekdays: return i18n::Tr(L"工作日", L"Weekdays");
        case Repeat::Weekly: return i18n::Tr(L"每周", L"Weekly");
        case Repeat::Monthly: return i18n::Tr(L"每月", L"Monthly");
        default: return i18n::Tr(L"不重复", L"None");
    }
}

std::wstring ScheduledRepeatLabel(Repeat repeat, int64_t due) {
    LocalDateTime dt{};
    if (repeat != Repeat::Weekly || !LocalFromEpoch(due, dt)) return RepeatLabel(repeat);
    // WeekdayLabel already follows the display language.
    return std::wstring(i18n::Tr(L"每", L"Every ")) + WeekdayLabel(dt.weekday);
}

namespace {

int ChineseNumber(const std::wstring& s) {
    if (s.empty()) return -1;
    if (s.size() <= 2 && s.find_first_not_of(L"0123456789") == std::wstring::npos)
        return std::stoi(s);
    const auto digit = [](wchar_t c) -> int {
        const std::wstring digits = L"零一二三四五六七八九";
        if (c == L'两') return 2;
        const auto p = digits.find(c);
        return p == std::wstring::npos ? -1 : static_cast<int>(p);
    };
    if (s.size() == 1) return s[0] == L'十' ? 10 : digit(s[0]);
    const size_t ten = s.find(L'十');
    if (ten == std::wstring::npos) {
        if (s.size() == 2 && digit(s[0]) == 0) return digit(s[1]);
        return -1;
    }
    if (ten > 1 || s.size() > ten + 2) return -1;
    const int tens = ten == 0 ? 1 : digit(s[0]);
    const int units = ten + 1 == s.size() ? 0 : digit(s[ten + 1]);
    return tens > 0 && units >= 0 ? tens * 10 + units : -1;
}

struct QuickDate {
    int offset = 0, weekday = -1;
    Repeat repeat = Repeat::None;
    bool exact = false;
    int year = 0, month = 0, day = 0;
};

bool ParseQuickDate(const std::wstring& date, QuickDate& result) {
    const auto s = ToLowerAscii(date);
    if (s == L"今天" || s == L"today") return true;
    if (s == L"明天" || s == L"tomorrow") { result.offset = 1; return true; }
    if (s == L"后天" || s == L"the day after tomorrow") { result.offset = 2; return true; }
    if (s == L"每天" || s == L"every day" || s == L"daily") { result.repeat = Repeat::Daily; return true; }
    if (s == L"工作日" || s == L"每个工作日" || s == L"weekdays" || s == L"every weekday") {
        result.repeat = Repeat::Weekdays; return true;
    }
    static const std::wregex iso(LR"(\d{4}-\d{1,2}-\d{1,2})");
    if (std::regex_match(s, iso)) {
        const size_t p = s.find(L'-', 5);
        result.year = std::stoi(s.substr(0, 4));
        result.month = std::stoi(s.substr(5, p - 5));
        result.day = std::stoi(s.substr(p + 1));
        result.exact = true;
        return result.year >= 1970 && result.year <= 2999 && result.month >= 1 && result.month <= 12 &&
               result.day >= 1 && result.day <= DaysInMonth(result.year, result.month);
    }
    std::wstring weekday = s;
    if (weekday.starts_with(L"每")) {
        result.repeat = Repeat::Weekly; weekday.erase(0, 1);
    } else if (weekday.starts_with(L"every ")) {
        result.repeat = Repeat::Weekly; weekday.erase(0, 6);
    }
    for (const auto* prefix : {L"星期", L"周"}) {
        if (weekday.starts_with(prefix)) {
            weekday.erase(0, wcslen(prefix));
            const auto p = std::wstring(L"日一二三四五六").find(weekday);
            if (weekday == L"天") result.weekday = 0;
            else if (weekday.size() == 1 && p != std::wstring::npos) result.weekday = static_cast<int>(p);
            return result.weekday >= 0;
        }
    }
    const wchar_t* names[] = {L"sunday", L"monday", L"tuesday", L"wednesday", L"thursday", L"friday", L"saturday"};
    for (int i = 0; i < 7; ++i) {
        if (weekday == names[i] || weekday == std::wstring(names[i]).substr(0, 3)) {
            result.weekday = i; return true;
        }
    }
    return false;
}

bool ParseQuickClock(const std::wstring& clock, int& hour, int& minute) {
    static const std::wregex zh(LR"(^(凌晨|早上|上午|中午|下午|傍晚|晚上)?\s*([0-9零一二两三四五六七八九十]{1,3})(?:[点時时](半|[0-9零一二两三四五六七八九十]{1,3}分?)?|[:：]([0-9]{1,2}))$)");
    static const std::wregex en(LR"(^(\d{1,2})(?::(\d{2}))?\s*(am|pm)?$)", std::regex::icase);
    std::wsmatch m;
    minute = 0;
    if (std::regex_match(clock, m, zh)) {
        hour = ChineseNumber(m[2].str());
        auto mins = m[3].str();
        if (mins == L"半") minute = 30;
        else if (!mins.empty()) {
            if (mins.back() == L'分') mins.pop_back();
            minute = ChineseNumber(mins);
        } else if (m[4].matched) minute = std::stoi(m[4].str());
        const auto period = m[1].str();
        if (!period.empty()) {
            if (hour < 1 || hour > 12) return false;
            if ((period == L"晚上" || period == L"傍晚") && hour == 12) return false; // ambiguous midnight
            if (period == L"下午" || period == L"傍晚" || period == L"晚上" || period == L"中午") {
                if (hour != 12) hour += 12;
            } else if (hour == 12) hour = 0;
        }
    } else if (std::regex_match(clock, m, en)) {
        hour = std::stoi(m[1].str());
        if (m[2].matched) minute = std::stoi(m[2].str());
        const auto period = ToLowerAscii(m[3].str());
        if (!period.empty()) {
            if (hour < 1 || hour > 12) return false;
            hour = hour % 12 + (period == L"pm" ? 12 : 0);
        } else if (!m[2].matched) return false; // require am/pm or HH:mm in English
    } else return false;
    return hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59;
}

} // namespace

QuickParseResult ParseQuickReminder(std::wstring_view sentence, int64_t now, Reminder& draft) {
    using Result = QuickParseResult;
    const std::wstring original = Trim(sentence);
    std::wstring s = original;
    // Normalize common full-width input for matching, not for the task title.
    for (auto& c : s) {
        if (c >= L'０' && c <= L'９') c = static_cast<wchar_t>(L'0' + c - L'０');
        else if (c == L'：') c = L':';
        else if (c == L'　') c = L' ';
    }
    if (s.empty() || s.size() > 300 || s.find_first_of(L"\r\n") != std::wstring::npos) return Result::Unrecognized;
    // Match only complete, supported sentence forms. Keep the task text verbatim,
    // including case and spaces, rather than removing time-like words globally.
    static const std::wstring dateZh = LR"((今天|明天|后天|每天|每个工作日|工作日|每?(?:星期|周)[一二三四五六日天]|\d{4}-\d{1,2}-\d{1,2}))";
    static const std::wstring clockZh = LR"(((?:凌晨|早上|上午|中午|下午|傍晚|晚上)?\s*[0-9零一二两三四五六七八九十]{1,3}(?:[点時时](?:半|[0-9零一二两三四五六七八九十]{1,3}分?)?|[:：][0-9]{1,2})))";
    static const std::wstring dateEn = LR"((the day after tomorrow|tomorrow|today|every day|daily|every weekday|weekdays|(?:every )?(?:monday|tuesday|wednesday|thursday|friday|saturday|sunday|mon|tue|wed|thu|fri|sat|sun)|\d{4}-\d{1,2}-\d{1,2}))";
    static const std::wstring clockEn = LR"((\d{1,2}(?::\d{2})?(?:\s*(?:am|pm))?))";
    static const std::wstring marker = LR"(\s*[,，]?\s*(?:提醒我\s*)?)";
    // Record the explicit delimiter after the clock so a number at the
    // beginning of a task is allowed when it cannot be part of the clock.
    static const std::wregex zh(L"^" + marker + dateZh + marker + clockZh +
                               LR"(\s*([,，]?\s*提醒我\s*|[,，]\s*)?(.+)$)");
    static const std::wregex enFront(L"^(?:remind me (?:to )?)?(?:on )?" + dateEn + L"\\s+(?:at\\s+)?" + clockEn + L"\\s+(?:remind me (?:to )?|to )?(.+)$", std::regex::icase);
    static const std::wregex enFrontReverse(L"^remind me (?:at )?" + clockEn + L"\\s+(?:on )?" + dateEn + L"\\s+(?:to )?(.+)$", std::regex::icase);
    static const std::wregex enBack(L"^remind me (?:to )?(.+?)\\s+(?:on\\s+)?" + dateEn + L"\\s+(?:at\\s+)?" + clockEn + L"$", std::regex::icase);
    static const std::wregex enBackReverse(L"^remind me (?:to )?(.+?)\\s+at\\s+" + clockEn + L"\\s+" + dateEn + L"$", std::regex::icase);
    std::wsmatch m;
    std::wstring date, clock, title;
    const auto task = [&](int group) { return Trim(original.substr(m.position(group), m.length(group))); };
    bool undelimitedZh = false;
    if (std::regex_match(s, m, zh)) {
        date = m[1].str(); clock = m[2].str(); title = task(4); undelimitedZh = !m[3].matched;
    } else if (std::regex_match(s, m, enFront)) {
        date = m[1].str(); clock = m[2].str(); title = task(3);
    } else if (std::regex_match(s, m, enFrontReverse)) {
        clock = m[1].str(); date = m[2].str(); title = task(3);
    } else if (std::regex_match(s, m, enBack)) {
        title = task(1); date = m[2].str(); clock = m[3].str();
    } else if (std::regex_match(s, m, enBackReverse)) {
        title = task(1); clock = m[2].str(); date = m[3].str();
    } else return Result::Unrecognized;
    const auto lowerTitle = ToLowerAscii(title);
    if (title.empty() || title.size() > 100 || title == L"提醒我" ||
        lowerTitle == L"remind me" || lowerTitle == L"to" || lowerTitle == L"am" || lowerTitle == L"pm" ||
        lowerTitle == L"remind me to") return Result::InvalidTitle;
    // Reject an incomplete/overflowing Chinese time token instead of treating
    // its leftover numeric text as the reminder title.
    if (undelimitedZh && !title.empty() &&
        std::wstring(L"0123456789０１２３４５６７８９零一二两三四五六七八九十半分点時时:：").find(title[0]) != std::wstring::npos)
        return Result::Unrecognized;
    QuickDate spec;
    int hour = 0, minute = 0;
    if (!ParseQuickDate(date, spec) || !ParseQuickClock(clock, hour, minute)) return Result::InvalidTime;
    LocalDateTime dt{};
    if (!LocalFromEpoch(now, dt)) return Result::InvalidTime;
    if (spec.exact) { dt.year = spec.year; dt.month = spec.month; dt.day = spec.day; }
    else if (spec.weekday >= 0) dt.day += (spec.weekday - dt.weekday + 7) % 7;
    else dt.day += spec.offset;
    dt.hour = hour; dt.minute = minute; dt.second = 0;
    // Check the date separately (including month/year rollover) before
    // converting the requested clock, so DST gaps cannot silently shift it.
    for (int attempt = 0; attempt < 8; ++attempt) {
        LocalDateTime noon = dt; noon.hour = 12; noon.minute = 0;
        LocalDateTime day{};
        if (!LocalFromEpoch(EpochFromLocal(noon), day)) return Result::InvalidTime;
        dt.year = day.year; dt.month = day.month; dt.day = day.day;
        const int64_t due = EpochFromLocal(dt);
        LocalDateTime actual{};
        if (!LocalFromEpoch(due, actual) || !SameDate(actual, dt) || actual.hour != hour || actual.minute != minute)
            return Result::InvalidTime;
        const bool weekdayAllowed = spec.repeat != Repeat::Weekdays || (actual.weekday >= 1 && actual.weekday <= 5);
        if (due > now && weekdayAllowed) {
            Reminder result;
            result.title = title; result.due = due; result.repeat = spec.repeat; result.leadMinutes = 0;
            draft = std::move(result);
            return Result::Ok;
        }
        if (spec.weekday >= 0) dt.day += 7;
        else if (spec.repeat == Repeat::Daily || spec.repeat == Repeat::Weekdays) ++dt.day;
        else return Result::PastTime;
    }
    return Result::InvalidTime;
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
    if (i18n::English() && minutes > 0) {
        const int days = minutes / 1440, hours = minutes % 1440 / 60, mins = minutes % 60;
        std::wstring label;
        auto append = [&](int value, const wchar_t* unit) {
            if (!value) return;
            if (!label.empty()) label += L" ";
            label += Num(value) + unit;
        };
        append(days, L"d"); append(hours, L"h"); append(mins, L" min");
        return label + L" early";
    }
    if (minutes <= 0) return i18n::Tr(L"准时", L"On time");
    if (minutes % 1440 == 0) return L"提前 " + Num(minutes / 1440) + i18n::Tr(L" 天", L"d");
    if (minutes % 60 == 0) return L"提前 " + Num(minutes / 60) + i18n::Tr(L" 小时", L"h");
    if (minutes > 60) {
        return L"提前 " + Num(minutes / 60) + L" 小时 " + Num(minutes % 60) + i18n::Tr(L" 分钟", L" min");
    }
    return L"提前 " + Num(minutes) + i18n::Tr(L" 分钟", L" min");
}

std::wstring LeadOptionLabel(int minutes) {
    if (minutes <= 0) return i18n::Tr(L"到点提醒", L"On time");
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

std::wstring MonthLabel(int month) {
    static const wchar_t* names[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    if (month < 1 || month > 12) return L"";
    return i18n::English() ? std::wstring(names[month - 1]) : Num(month) + L"月";
}

std::wstring WeekdayLabel(int weekday) {
    static const wchar_t* kNames[] = {L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六"};
    if (weekday < 0 || weekday > 6) return L"";
    static const wchar_t* en[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    return i18n::English() ? en[weekday] : kNames[weekday];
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
    if (diff == 0) return i18n::Tr(L"今天 ", L"Today ") + clock;
    if (diff == 1) return i18n::Tr(L"明天 ", L"Tomorrow ") + clock;
    if (diff == 2) return i18n::Tr(L"后天 ", L"In 2 days ") + clock;
    if (i18n::English()) {
        const std::wstring date = MonthLabel(t.month) + L" " + Num(t.day);
        return (t.year == n.year ? date : Num(t.year) + L"-" + Pad2(t.month) + L"-" + Pad2(t.day)) +
            L" " + WeekdayLabel(t.weekday) + L" " + clock;
    }
    if (t.year == n.year) {
        return Num(t.month) + L"月" + Num(t.day) + L"日 " + WeekdayLabel(t.weekday) + L" " + clock;
    }
    return Num(t.year) + L"年" + Num(t.month) + L"月" + Num(t.day) + L"日 " + WeekdayLabel(t.weekday) + L" " + clock;
}

std::wstring FormatFullDateTime(int64_t epoch) {
    LocalDateTime t{};
    if (!LocalFromEpoch(epoch, t)) return L"";
    if (i18n::English()) return Num(t.year) + L"-" + Pad2(t.month) + L"-" + Pad2(t.day) +
        L" " + WeekdayLabel(t.weekday) + L" " + Pad2(t.hour) + L":" + Pad2(t.minute);
    return Num(t.year) + L"年" + Num(t.month) + L"月" + Num(t.day) + L"日 " +
           WeekdayLabel(t.weekday) + L" " + Pad2(t.hour) + L":" + Pad2(t.minute);
}

std::wstring FormatShortDateTime(int64_t epoch) {
    LocalDateTime t{};
    if (!LocalFromEpoch(epoch, t)) return L"";
    if (i18n::English()) return MonthLabel(t.month) + L" " + Num(t.day) + L" " + Pad2(t.hour) + L":" + Pad2(t.minute);
    return Num(t.month) + L"月" + Num(t.day) + L"日 " + Pad2(t.hour) + L":" + Pad2(t.minute);
}

std::wstring FormatMonthDayClock(int64_t epoch) {
    return FormatShortDateTime(epoch);
}

std::wstring HumanDuration(int64_t seconds) {
    if (seconds < 0) seconds = -seconds;
    if (seconds < 60) return i18n::Tr(L"不到 1 分钟", L"<1 min");
    // 向上取整到分钟，避免倒计时过早显示为 0。
    const int64_t totalMinutes = (seconds + 59) / 60;
    const int64_t days = totalMinutes / 1440;
    const int64_t hours = (totalMinutes % 1440) / 60;
    const int64_t minutes = totalMinutes % 60;

    if (days > 0) {
        std::wstring out = Num(days) + i18n::Tr(L" 天", L"d");
        if (hours > 0) out += L" " + Num(hours) + i18n::Tr(L" 小时", L"h");
        return out;
    }
    if (hours > 0) {
        std::wstring out = Num(hours) + i18n::Tr(L" 小时", L"h");
        if (minutes > 0) out += L" " + Num(minutes) + i18n::Tr(L" 分钟", L" min");
        return out;
    }
    if (minutes > 0) return Num(minutes) + i18n::Tr(L" 分钟", L" min");
    return i18n::Tr(L"不到 1 分钟", L"<1 min");
}

std::wstring HumanCountdown(int64_t target, int64_t now) {
    if (target > now) return i18n::Tr(L"还有 ", L"In ") + HumanDuration(target - now);
    if (target == now) return i18n::Tr(L"现在到期", L"Due now");
    return i18n::Tr(L"已逾期 ", L"Late ") + HumanDuration(now - target);
}

} // namespace model
