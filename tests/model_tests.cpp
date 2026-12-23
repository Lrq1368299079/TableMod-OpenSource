#include "../src/model.h"
#include "../src/storage.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace model;

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(expr)                                                          \
    do {                                                                     \
        if (!(expr)) {                                                       \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #expr);      \
            ++g_failed;                                                      \
        } else {                                                             \
            ++g_passed;                                                      \
        }                                                                    \
    } while (0)

#define CHECK_EQ_LL(a, b)                                                    \
    do {                                                                     \
        const long long va = static_cast<long long>(a);                      \
        const long long vb = static_cast<long long>(b);                      \
        if (va != vb) {                                                      \
            std::printf("FAIL %s:%d  %s (%lld) != %s (%lld)\n", __FILE__,    \
                        __LINE__, #a, va, #b, vb);                           \
            ++g_failed;                                                      \
        } else {                                                             \
            ++g_passed;                                                      \
        }                                                                    \
    } while (0)

#define CHECK_EQ_STR(a, b)                                                   \
    do {                                                                     \
        const std::wstring va = (a);                                         \
        const std::wstring vb = (b);                                         \
        if (va != vb) {                                                      \
            std::printf("FAIL %s:%d  mismatch\n", __FILE__, __LINE__);       \
            std::wprintf(L"  got     : [%s]\n  expected: [%s]\n", va.c_str(), vb.c_str()); \
            ++g_failed;                                                      \
        } else {                                                             \
            ++g_passed;                                                      \
        }                                                                    \
    } while (0)

static int64_t LocalEpoch(int y, int mo, int d, int h, int mi, int s = 0) {
    LocalDateTime dt{};
    dt.year = y; dt.month = mo; dt.day = d; dt.hour = h; dt.minute = mi; dt.second = s;
    return EpochFromLocal(dt);
}

static void TestTimeBasics() {
    LocalDateTime dt{};
    CHECK(LocalFromEpoch(LocalEpoch(2026, 12, 19, 21, 30), dt));
    CHECK_EQ_LL(dt.year, 2026);
    CHECK_EQ_LL(dt.month, 12);
    CHECK_EQ_LL(dt.day, 19);
    CHECK_EQ_LL(dt.hour, 21);
    CHECK_EQ_LL(dt.minute, 30);
    CHECK_EQ_LL(dt.weekday, 6); // 2026-12-19 is Saturday

    CHECK_EQ_STR(WeekdayLabel(6), L"周六");
    CHECK_EQ_STR(LeadOptionLabel(0), L"到点提醒");
    CHECK_EQ_STR(LeadLabel(0), L"准时");
    CHECK_EQ_STR(LeadLabel(5), L"提前 5 分钟");
    CHECK_EQ_STR(LeadLabel(60), L"提前 1 小时");
    CHECK_EQ_STR(LeadLabel(120), L"提前 2 小时");
    CHECK_EQ_STR(LeadLabel(1440), L"提前 1 天");
    CHECK_EQ_STR(HumanDuration(59), L"不到 1 分钟");
    CHECK_EQ_STR(HumanDuration(60), L"1 分钟");
    CHECK_EQ_STR(HumanDuration(3600), L"1 小时");
    CHECK_EQ_STR(HumanDuration(3900), L"1 小时 5 分钟");
    CHECK_EQ_STR(HumanDuration(86400), L"1 天");
    CHECK_EQ_STR(HumanDuration(90000), L"1 天 1 小时");
    CHECK_EQ_STR(HumanCountdown(1000, 940), L"还有 1 分钟");
    CHECK_EQ_STR(HumanCountdown(1000, 1000), L"现在到期");
    CHECK_EQ_STR(HumanCountdown(1000, 1120), L"已逾期 2 分钟");

    const int64_t now = LocalEpoch(2026, 12, 19, 20, 0);
    CHECK_EQ_STR(FormatDateText(LocalEpoch(2026, 12, 19, 21, 0), now), L"今天 21:00");
    CHECK_EQ_STR(FormatDateText(LocalEpoch(2026, 12, 20, 9, 5), now), L"明天 09:05");
    CHECK_EQ_STR(FormatDateText(LocalEpoch(2026, 12, 21, 9, 5), now), L"后天 09:05");
    CHECK_EQ_STR(FormatDateText(LocalEpoch(2026, 12, 25, 9, 5), now), L"12月25日 周五 09:05");
    CHECK_EQ_STR(FormatDateText(LocalEpoch(2027, 1, 3, 9, 5), now), L"2027年1月3日 周日 09:05");
    CHECK_EQ_STR(FormatFullDateTime(LocalEpoch(2026, 12, 20, 9, 5)), L"2026年12月20日 周日 09:05");
}

static void TestQuickEntry() {
    using R = QuickParseResult;
    const int64_t now = LocalEpoch(2026, 12, 23, 14, 0); // Wednesday
    const auto verify = [&](const wchar_t* sentence, const wchar_t* title, int64_t due, Repeat repeat,
                            int64_t reference = 0) {
        Reminder result;
        CHECK(ParseQuickReminder(sentence, reference ? reference : now, result) == R::Ok);
        CHECK_EQ_STR(result.title, title);
        CHECK_EQ_LL(result.due, due);
        CHECK(result.repeat == repeat && result.leadMinutes == 0 && !result.undated);
    };
    verify(L"明天提醒我十点交作业", L"交作业", LocalEpoch(2026,12,24,10,0), Repeat::None);
    verify(L"每周五早上八点提醒我上课", L"上课", LocalEpoch(2026,12,25,8,0), Repeat::Weekly);
    verify(L"提醒我明天下午三点半开会", L"开会", LocalEpoch(2026,12,24,15,30), Repeat::None);
    verify(L"后天上午九点二十五分提醒我提交报告", L"提交报告", LocalEpoch(2026,12,25,9,25), Repeat::None);
    verify(L"每天18:30提醒我阅读", L"阅读", LocalEpoch(2026,12,23,18,30), Repeat::Daily);
    verify(L"工作日早上八点提醒我上班", L"上班", LocalEpoch(2026,12,28,8,0), Repeat::Weekdays,
           LocalEpoch(2026,12,25,17,0));
    verify(L"每星期五早上八点提醒我上课", L"上课", LocalEpoch(2027,1,1,8,0), Repeat::Weekly,
           LocalEpoch(2026,12,25,9,0));
    verify(L"每周五早上八点提醒我上课", L"上课", LocalEpoch(2026,12,25,8,0), Repeat::Weekly,
           LocalEpoch(2026,12,25,7,0));
    verify(L"Remind me to submit homework tomorrow at 10 am", L"submit homework", LocalEpoch(2026,12,24,10,0), Repeat::None);
    verify(L"Every Friday at 8 am remind me to Attend Class", L"Attend Class", LocalEpoch(2026,12,25,8,0), Repeat::Weekly);
    verify(L"Remind me to Call Mom at 8:15 pm tomorrow", L"Call Mom", LocalEpoch(2026,12,24,20,15), Repeat::None);
    verify(L"Remind me tomorrow at 10 am to submit homework", L"submit homework", LocalEpoch(2026,12,24,10,0), Repeat::None);
    verify(L"Remind me at 10 am tomorrow to submit homework", L"submit homework", LocalEpoch(2026,12,24,10,0), Repeat::None);
    verify(L"明天８：３０，提醒我３号作业", L"３号作业", LocalEpoch(2026,12,24,8,30), Repeat::None);
    verify(L"Remind me to renew passport on 2027-01-02 at 09:30", L"renew passport", LocalEpoch(2027,1,2,9,30), Repeat::None);
    verify(L"明天提醒我十点交作业", L"交作业", LocalEpoch(2027,1,1,10,0), Repeat::None,
           LocalEpoch(2026,12,31,22,0));
    verify(L"明天凌晨十二点提醒我记录", L"记录", LocalEpoch(2026,12,24,0,0), Repeat::None);
    verify(L"Remind me to check in tomorrow at 12 pm", L"check in", LocalEpoch(2026,12,24,12,0), Repeat::None);
    verify(L"Remind me to check in tomorrow at 12 am", L"check in", LocalEpoch(2026,12,24,0,0), Repeat::None);
    for (const auto* bad : {L"", L"提醒我交作业", L"明天提醒我", L"明天25:00提醒我上课",
                            L"明天十点六十分提醒我上课", L"2027-02-30 10:00提醒我上课",
                            L"今天十点提醒我交作业", L"明天十点提醒我",
                            L"Remind me to call tomorrow at 13 pm", L"Remind me to call tomorrow at 08:75",
                            L"Remind me to call tomorrow at 8", L"tomorrow at 10:00 am"}) {
        Reminder unchanged; unchanged.title = L"existing"; unchanged.due = 123; unchanged.repeat = Repeat::Monthly;
        CHECK(ParseQuickReminder(bad, now, unchanged) != R::Ok);
        CHECK(unchanged.title == L"existing" && unchanged.due == 123 && unchanged.repeat == Repeat::Monthly);
    }
    Reminder weekly;
    CHECK(ParseQuickReminder(L"每周五早上八点提醒我上课", now, weekly) == R::Ok);
    CHECK_EQ_LL(NextOccurrenceAfterDue(weekly), LocalEpoch(2027,1,1,8,0));
    CHECK_EQ_STR(ScheduledRepeatLabel(weekly.repeat, weekly.due), L"每周五");
    {
        i18n::ScopedLanguage en(UiLanguage::English);
        CHECK_EQ_STR(ScheduledRepeatLabel(weekly.repeat, weekly.due), L"Every Fri");
        CHECK(ParseQuickReminder(L"明天提醒我十点交作业", now, weekly) == R::Ok);
    }
}

static void TestLanguage() {
    AppData data;
    data.settings.language = UiLanguage::English;
    Reminder r;
    r.id = L"lang-test";
    r.title = L"中文 reminder";
    r.note = L"原始备注";
    data.reminders.push_back(r);
    AppData restored;
    std::wstring error;
    CHECK(DeserializeData(SerializeData(data), restored, error));
    CHECK(restored.settings.language == UiLanguage::English);
    CHECK_EQ_STR(restored.reminders[0].title, r.title);
    CHECK_EQ_STR(restored.reminders[0].note, r.note);
    CHECK(DeserializeData("{\"settings\":{}}", restored, error));
    CHECK(restored.settings.language == UiLanguage::Chinese);
    CHECK(DeserializeData("{\"settings\":{\"language\":\"invalid\"}}", restored, error));
    CHECK(restored.settings.language == UiLanguage::Chinese);
    CHECK(DeserializeData("{\"settings\":{\"language\":42}}", restored, error));
    CHECK(restored.settings.language == UiLanguage::Chinese);
    {
        i18n::ScopedLanguage lang(UiLanguage::English);
        CHECK_EQ_STR(WeekdayLabel(1), L"Mon");
        CHECK_EQ_STR(WeekdayLabel(6), L"Sat");
        CHECK_EQ_STR(MonthLabel(12), L"Dec");
        CHECK_EQ_STR(RepeatLabel(Repeat::Weekdays), L"Weekdays");
        CHECK_EQ_STR(LeadLabel(15), L"15 min early");
        CHECK_EQ_STR(LeadLabel(1440), L"1d early");
        CHECK_EQ_STR(HumanDuration(3900), L"1h 5 min");
        CHECK_EQ_STR(HumanCountdown(1000, 1000), L"Due now");
        CHECK_EQ_STR(HumanCountdown(1000, 1120), L"Late 2 min");
        const int64_t now = LocalEpoch(2026, 12, 19, 20, 0);
        CHECK_EQ_STR(FormatDateText(LocalEpoch(2026, 12, 20, 9, 5), now), L"Tomorrow 09:05");
        CHECK_EQ_STR(FormatDateText(LocalEpoch(2026, 12, 25, 9, 5), now), L"Dec 25 Fri 09:05");
        CHECK_EQ_STR(FormatDateText(LocalEpoch(2027, 1, 3, 9, 5), now), L"2027-01-03 Sun 09:05");
        CHECK_EQ_STR(FormatFullDateTime(LocalEpoch(2026, 12, 21, 9, 5)), L"2026-12-21 Mon 09:05");
        CHECK_EQ_STR(FormatShortDateTime(LocalEpoch(2026, 12, 21, 9, 5)), L"Dec 21 09:05");
        CHECK_EQ_STR(RepeatKey(Repeat::Weekly), L"weekly");
    }
    CHECK_EQ_STR(WeekdayLabel(1), L"周一");
}

static void TestRecurrence() {
    Reminder daily;
    daily.due = LocalEpoch(2026, 12, 19, 9, 0);
    daily.repeat = Repeat::Daily;
    CHECK_EQ_LL(NextOccurrenceAfter(daily, daily.due - 100), daily.due);
    CHECK_EQ_LL(NextOccurrenceAfter(daily, daily.due), LocalEpoch(2026, 12, 20, 9, 0));
    CHECK_EQ_LL(NextOccurrenceAfter(daily, LocalEpoch(2026, 12, 21, 10, 0)), LocalEpoch(2026, 12, 22, 9, 0));

    Reminder once;
    once.due = LocalEpoch(2026, 12, 19, 9, 0);
    CHECK_EQ_LL(NextOccurrenceAfter(once, once.due - 100), once.due);
    CHECK_EQ_LL(NextOccurrenceAfter(once, once.due), 0);
    CHECK_EQ_LL(NextOccurrenceAfterDue(once), 0);

    Reminder weekly = daily;
    weekly.repeat = Repeat::Weekly;
    CHECK_EQ_LL(NextOccurrenceAfter(weekly, weekly.due), LocalEpoch(2026, 12, 26, 9, 0));
    CHECK_EQ_LL(NextOccurrenceAfter(weekly, LocalEpoch(2027, 1, 3, 0, 0)), LocalEpoch(2027, 1, 9, 9, 0));

    Reminder weekdays = daily;
    weekdays.repeat = Repeat::Weekdays;
    // 2026-12-18 is Friday. Next weekday occurrence after Friday 09:00 is Monday 09:00.
    weekdays.due = LocalEpoch(2026, 12, 18, 9, 0);
    const int64_t next = NextOccurrenceAfter(weekdays, weekdays.due);
    CHECK_EQ_LL(next, LocalEpoch(2026, 12, 21, 9, 0));
    LocalDateTime wd{};
    CHECK(LocalFromEpoch(next, wd));
    CHECK_EQ_LL(wd.weekday, 1);

    Reminder monthly;
    monthly.due = LocalEpoch(2026, 1, 31, 8, 30);
    monthly.repeat = Repeat::Monthly;
    CHECK_EQ_LL(NextOccurrenceAfter(monthly, monthly.due), LocalEpoch(2026, 3, 31, 8, 30));
    CHECK_EQ_LL(NextOccurrenceAfter(monthly, LocalEpoch(2026, 3, 31, 8, 30)), LocalEpoch(2026, 5, 31, 8, 30));
    CHECK_EQ_LL(NextOccurrenceAfter(monthly, LocalEpoch(2026, 12, 31, 9, 0)), LocalEpoch(2027, 1, 31, 8, 30));

    Reminder feb = monthly;
    feb.due = LocalEpoch(2028, 1, 29, 8, 30); // leap year
    CHECK_EQ_LL(NextOccurrenceAfter(feb, feb.due), LocalEpoch(2028, 2, 29, 8, 30));

    // Handling early: always advance to the next cycle after the current due.
    Reminder early = daily;
    early.due = LocalEpoch(2026, 12, 19, 9, 0);
    CHECK_EQ_LL(NextAfterHandling(early, LocalEpoch(2026, 12, 19, 8, 55)), LocalEpoch(2026, 12, 20, 9, 0));
    CHECK_EQ_LL(NextAfterHandling(early, LocalEpoch(2026, 12, 21, 10, 0)), LocalEpoch(2026, 12, 22, 9, 0));

    Reminder normalize = daily;
    normalize.due = LocalEpoch(2026, 12, 10, 9, 0);
    normalize.lastNotifiedDue = normalize.due;
    normalize.snoozeUntil = 123;
    CHECK(NormalizeFutureDue(normalize, LocalEpoch(2026, 12, 19, 8, 0)));
    CHECK_EQ_LL(normalize.due, LocalEpoch(2026, 12, 19, 9, 0));
    CHECK_EQ_LL(normalize.lastNotifiedDue, 0);
    CHECK_EQ_LL(normalize.snoozeUntil, 0);

    Reminder missed = daily;
    missed.due = LocalEpoch(2026, 12, 10, 9, 0);
    CHECK(NormalizeFutureDue(missed, LocalEpoch(2026, 12, 19, 10, 0)));
    CHECK_EQ_LL(missed.due, LocalEpoch(2026, 12, 20, 9, 0));

    Reminder pastOnce;
    pastOnce.due = LocalEpoch(2026, 12, 10, 9, 0);
    CHECK(!NormalizeFutureDue(pastOnce, LocalEpoch(2026, 12, 19, 10, 0)));

    const std::wstring id = NewId();
    CHECK(id.size() >= 16);
    CHECK(NewId() != id);
}

static void TestStorage() {
    AppData data;
    data.settings.widgetX = 321;
    data.settings.widgetY = -45;
    data.settings.widgetPosSet = true;
    data.settings.widgetTopmost = false;
    data.settings.soundEnabled = false;
    data.settings.autoStart = true;
    data.settings.appearance = {528, 350, 0, 0, 64, 255, L"SimSun"};

    Reminder r;
    r.id = L"id-001";
    r.title = L"提交周报 \"Q4\" \\ 终稿";
    r.note = L"第一行\n第二行\temoji 😀";
    r.due = 1797500000;
    r.repeat = Repeat::Weekdays;
    r.leadMinutes = 30;
    r.completed = true;
    r.completedAt = 1797500001;
    r.createdAt = 1797400000;
    r.updatedAt = 1797500002;
    r.lastNotifiedDue = 1797500000;
    r.snoozeUntil = 0;
    r.snoozeForDue = 0;
    data.reminders.push_back(r);

    const std::string json = SerializeData(data);
    CHECK(json.find("\\\"Q4\\\"") != std::string::npos);
    CHECK(json.find("\"repeat\": \"weekdays\"") != std::string::npos);
    AppData restored;
    std::wstring error;
    CHECK(DeserializeData(json, restored, error));
    CHECK_EQ_LL(restored.settings.widgetX, 321);
    CHECK_EQ_LL(restored.settings.widgetY, -45);
    CHECK(restored.settings.widgetPosSet);
    CHECK(!restored.settings.widgetTopmost);
    CHECK(!restored.settings.soundEnabled);
    CHECK(restored.settings.autoStart);
    CHECK(restored.settings.appearance == data.settings.appearance);
    CHECK_EQ_LL(restored.reminders.size(), 1);
    if (!restored.reminders.empty()) {
        const Reminder& rr = restored.reminders[0];
        CHECK_EQ_STR(rr.title, r.title);
        CHECK_EQ_STR(rr.note, r.note);
        CHECK(!rr.undated);
        CHECK_EQ_LL(rr.due, r.due);
        CHECK(rr.repeat == Repeat::Weekdays);
        CHECK_EQ_LL(rr.leadMinutes, 30);
        CHECK(rr.completed);
        CHECK_EQ_LL(rr.completedAt, r.completedAt);
    }

    AppData undated;
    Reminder task = r;
    task.id = L"todo";
    task.undated = true;
    task.snoozeUntil = r.due + 600;
    task.snoozeForDue = r.due;
    undated.reminders.push_back(task);
    CHECK(!model::IsRepeating(task));
    CHECK_EQ_LL(model::NextOccurrenceAfter(task, r.due - 60), 0);
    CHECK(!model::NormalizeFutureDue(task, r.due - 60));
    const auto undatedJson = SerializeData(undated);
    CHECK(undatedJson.find("\"undated\": true") != std::string::npos);
    CHECK(DeserializeData(undatedJson, restored, error));
    CHECK_EQ_LL(restored.reminders.size(), 1);
    if (!restored.reminders.empty()) {
        const Reminder& todo = restored.reminders.front();
        CHECK(todo.undated && todo.completed);
        CHECK_EQ_STR(todo.title, task.title);
        CHECK_EQ_STR(todo.note, task.note);
        CHECK_EQ_LL(todo.completedAt, task.completedAt);
        CHECK(todo.due == 0 && todo.leadMinutes == 0 && todo.repeat == Repeat::None);
        CHECK(todo.lastNotifiedDue == 0 && todo.snoozeUntil == 0 && todo.snoozeForDue == 0);
    }

    AppData unicode;
    Reminder u;
    u.id = L"u1";
    u.title = L"\u4e2d\u6587\u63d0\u9192";
    u.note = L"a\u00a0b\u3000c";
    u.due = 1900000000;
    unicode.reminders.push_back(u);
    AppData u2;
    CHECK(DeserializeData(SerializeData(unicode), u2, error));
    CHECK_EQ_STR(u2.reminders[0].title, u.title);
    CHECK_EQ_STR(u2.reminders[0].note, u.note);

    std::string escaped = "{\"version\":1,\"settings\":{},\"reminders\":[{\"id\":\"u\",\"title\":\"\\u4e2d\\ud83d\\ude00\",\"due\":1,\"repeat\":\"daily\"}]}";
    AppData esc;
    CHECK(DeserializeData(escaped, esc, error));
    CHECK(esc.settings.appearance == WidgetAppearance{});
    AppData appearance;
    CHECK(DeserializeData(R"({"settings":{"widgetWidth":4294967746,"widgetHeight":247,"widgetRadius":65,
                             "widgetBgR":-1,"widgetBgG":"90","widgetBgB":256,"soundEnabled":false}})", appearance, error));
    CHECK(appearance.settings.appearance == WidgetAppearance{});
    CHECK(!appearance.settings.soundEnabled);
    CHECK(DeserializeData(R"({"settings":{"widgetWidth":320,"widgetHeight":0,"widgetRadius":64,
                             "widgetBgR":255,"widgetBgG":0,"widgetBgB":200}})", appearance, error));
    CHECK((appearance.settings.appearance == WidgetAppearance{320, 0, 64, 255, 0, 200}));
    CHECK(DeserializeData(R"({"settings":{"fontFamily":"  Microsoft YaHei  "}})", appearance, error));
    CHECK_EQ_STR(appearance.settings.appearance.fontFamily, L"Microsoft YaHei");
    for (const auto* invalid : {R"({"settings":{"fontFamily":123}})", R"({"settings":{"fontFamily":""}})",
                               R"({"settings":{"fontFamily":"invalid\nfont"}})",
                               R"({"settings":{"fontFamily":"123456789012345678901234567890123456"}})"}) {
        CHECK(DeserializeData(invalid, appearance, error));
        CHECK_EQ_STR(appearance.settings.appearance.fontFamily, WidgetAppearance::defaultFont);
    }
    CHECK_EQ_STR(esc.reminders[0].title, L"\u4e2d\U0001F600");

    AppData bad;
    CHECK(!DeserializeData("{\"version\":1,", bad, error));
    CHECK(!DeserializeData("not json", bad, error));
    CHECK(!DeserializeData("{\"reminders\":{}}", bad, error));
    CHECK(!DeserializeData("[]", bad, error));
    CHECK(!DeserializeData("{\"reminders\":[{\"title\":\"x\",\"due\":1.5}]}", bad, error));

    // 文件含 BOM、未知字段与空白也能加载。
    std::string withBom = "\xEF\xBB\xBF\n  " + SerializeData(unicode);
    AppData bom;
    CHECK(DeserializeData(withBom, bom, error));
    CHECK_EQ_LL(bom.reminders.size(), 1);

    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring base = std::wstring(tempDir) + L"TableModModelTests";
    CreateDirectoryW(base.c_str(), nullptr);
    const std::wstring path = base + L"\\state.json";
    DeleteFileW(path.c_str());
    DeleteFileW((path + L".bak").c_str());
    DeleteFileW((path + L".tmp").c_str());

    AppData empty;
    std::wstring detail;
    CHECK(LoadData(path, empty, detail) == LoadOutcome::NotFound);
    CHECK(SaveData(path, data, detail));
    AppData loaded;
    CHECK(LoadData(path, loaded, detail) == LoadOutcome::Ok);
    CHECK(loaded.settings.appearance == data.settings.appearance);
    CHECK_EQ_LL(loaded.reminders.size(), 1);
    CHECK_EQ_STR(loaded.reminders[0].title, data.reminders[0].title);

    // 保存新版本后，上一版进入 .bak；破坏主文件后可自动恢复。
    AppData data2 = data;
    data2.reminders[0].title = L"第二版";
    CHECK(SaveData(path, data2, detail));
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(h != INVALID_HANDLE_VALUE);
    if (h != INVALID_HANDLE_VALUE) {
        const char broken[] = "{ not valid json";
        DWORD written = 0;
        WriteFile(h, broken, sizeof(broken) - 1, &written, nullptr);
        CloseHandle(h);
    }
    AppData recovered;
    detail.clear();
    CHECK(LoadData(path, recovered, detail) == LoadOutcome::RecoveredBackup);
    CHECK_EQ_LL(recovered.reminders.size(), 1);
    if (!recovered.reminders.empty()) CHECK_EQ_STR(recovered.reminders[0].title, data.reminders[0].title);

    // 无主文件时也能从 .bak 恢复。
    DeleteFileW(path.c_str());
    AppData fromBackup;
    CHECK(LoadData(path, fromBackup, detail) == LoadOutcome::RecoveredBackup);

    DeleteFileW(path.c_str());
    DeleteFileW((path + L".bak").c_str());
    DeleteFileW((path + L".tmp").c_str());
    RemoveDirectoryW(base.c_str());
}

int main() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    TestTimeBasics();
    TestQuickEntry();
    TestLanguage();
    TestRecurrence();
    TestStorage();
    CoUninitialize();
    std::printf("Model tests: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
