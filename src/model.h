#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "i18n.h"

// ---------------------------------------------------------------------------
// TableMod · 数据模型与时间/重复规则
// 所有时间戳均为 Unix 秒；日期时间按本机本地时区解释。
// ---------------------------------------------------------------------------

enum class Repeat {
    None = 0,
    Daily,
    Weekdays,
    Weekly,
    Monthly
};

struct Reminder {
    std::wstring id;
    std::wstring title;
    std::wstring note;

    // 未定日期的待办没有调度信息。
    bool undated = false;
    // 当前这一次（下一次）目标时间。重复提醒在每次到期/完成后推进到下一周期。
    int64_t due = 0;
    Repeat repeat = Repeat::None;

    // 在目标时间之前多少分钟弹出提醒；0 表示到点提醒。
    int leadMinutes = 15;

    bool completed = false;
    int64_t completedAt = 0;

    int64_t createdAt = 0;
    int64_t updatedAt = 0;

    // 防止同一周期重复弹窗；记录已经提示过的周期 due。
    int64_t lastNotifiedDue = 0;

    // 稍后提醒：到 snoozeUntil 时再提示 snoozeForDue 这一周期。
    int64_t snoozeUntil = 0;
    int64_t snoozeForDue = 0;
};

struct WidgetAppearance {
    // 窗口尺寸和圆角用 96 DPI 下的逻辑像素保存。
    static constexpr int minWidth = 320, maxWidth = 1000;
    static constexpr int minHeight = 248, maxHeight = 1000;
    static constexpr int maxRadius = 64;

    int width = 400;
    int height = 0; // 0 表示按提醒数量自动调整
    int radius = 18;
    int red = 245, green = 241, blue = 233;
    static constexpr wchar_t defaultFont[] = L"Microsoft YaHei UI";
    std::wstring fontFamily = defaultFont;

    bool operator==(const WidgetAppearance&) const = default;
};

struct Settings {
    int widgetX = 0;
    int widgetY = 0;
    bool widgetPosSet = false;
    bool widgetVisible = true;
    bool widgetTopmost = true;
    bool soundEnabled = true;
    bool autoStart = false;
    WidgetAppearance appearance;
    UiLanguage language = UiLanguage::Chinese;
};

struct AppData {
    int version = 1;
    Settings settings;
    std::vector<Reminder> reminders;
};

namespace model {

// 重复提醒错过后仍可补提醒的时间窗口；超过后直接推进到下一次，避免堆积旧提醒。
constexpr int64_t kRepeatCatchUpSeconds = 24LL * 60 * 60;
constexpr int kSnoozeMinutes = 10;

struct LocalDateTime {
    int year = 1970;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int weekday = 0; // 0 = 周日, 1 = 周一 ... 6 = 周六
};

int64_t NowMillis();
int64_t NowSeconds();

bool LocalFromEpoch(int64_t epoch, LocalDateTime& out);
int64_t EpochFromLocal(const LocalDateTime& dt);

bool SameDate(const LocalDateTime& a, const LocalDateTime& b);
std::wstring Trim(std::wstring_view text);
std::wstring ToLowerAscii(std::wstring text);

const wchar_t* RepeatKey(Repeat repeat);
Repeat RepeatFromKey(std::wstring_view key);
std::wstring RepeatLabel(Repeat repeat);
bool IsRepeating(const Reminder& reminder);
void ClearSchedule(Reminder& reminder);

const std::vector<int>& LeadOptions();
bool IsValidLead(int minutes);
std::wstring LeadLabel(int minutes);        // “提前 15 分钟” / “准时”
std::wstring LeadOptionLabel(int minutes);  // “提前 15 分钟” / “到点提醒”

// 在 t 之后（严格大于 t）最早的一次提醒时间；None 且已经过期返回 0。
// 传入的 reminder.due 视为重复序列中的当前一次。
int64_t NextOccurrenceAfter(const Reminder& reminder, int64_t t);
int64_t NextOccurrenceAfterDue(const Reminder& reminder);

// 为新建/编辑后的提醒规范化 due：重复提醒若当前时间已过，则推进到未来最近一次。
// 若无法得到未来时间，返回 false。
bool NormalizeFutureDue(Reminder& reminder, int64_t now);

// Quick entry uses local calendar time and the existing weekly date anchor.
// A failed parse leaves the supplied draft unchanged.
enum class QuickParseResult { Ok, Unrecognized, InvalidTime, PastTime, InvalidTitle };
QuickParseResult ParseQuickReminder(std::wstring_view sentence, int64_t now, Reminder& draft);
std::wstring ScheduledRepeatLabel(Repeat repeat, int64_t due);

// 完成本次后的下一次：始终跳过当前周期；若当前周期已过期，则推进到 now 之后。
int64_t NextAfterHandling(const Reminder& reminder, int64_t now);

std::wstring NewId();

// ---- 展示辅助 ----
std::wstring Pad2(int value);
std::wstring MonthLabel(int month); // Jan ... Dec in English
std::wstring WeekdayLabel(int weekday); // 周日/周一...
std::wstring FormatClock(int64_t epoch);                // 20:45
std::wstring FormatDateText(int64_t epoch, int64_t now);   // 今天 20:45 / 明天 09:00 / 12月25日 周五 09:00
std::wstring FormatFullDateTime(int64_t epoch);          // 2026年12月20日 周日 09:00
std::wstring FormatShortDateTime(int64_t epoch);         // 12月20日 09:00
std::wstring FormatMonthDayClock(int64_t epoch);          // 12月20日 09:00
std::wstring HumanDuration(int64_t seconds);
std::wstring HumanCountdown(int64_t target, int64_t now); // 还有 1 小时 5 分钟 / 已逾期 3 分钟 / 现在到期

} // namespace model
