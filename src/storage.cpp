#include "storage.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

using model::RepeatFromKey;
using model::RepeatKey;

namespace {

struct JsonValue {
    enum class Type { Null, Bool, Int, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    int64_t integer = 0;
    std::string string;
    std::vector<JsonValue> array;
    std::vector<std::pair<std::string, JsonValue>> object;

    const JsonValue* Find(std::string_view key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& kv : object) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }
};

std::wstring Utf8ToWide(std::string_view text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                         static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring out(static_cast<size_t>(size), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                            static_cast<int>(text.size()), out.data(), size) <= 0) {
        return {};
    }
    return out;
}

bool IsValidUtf8(std::string_view text) {
    if (text.empty()) return true;
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                               static_cast<int>(text.size()), nullptr, 0) > 0;
}

std::string WideToUtf8(std::wstring_view text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
                                         static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
                        static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

class JsonParser {
public:
    explicit JsonParser(std::string_view text) : text_(text) {}

    bool Parse(JsonValue& out) {
        if (text_.size() >= 3 && static_cast<unsigned char>(text_[0]) == 0xEF &&
            static_cast<unsigned char>(text_[1]) == 0xBB &&
            static_cast<unsigned char>(text_[2]) == 0xBF) {
            pos_ = 3;
        }
        SkipWs();
        if (!ParseValue(out, 0)) return false;
        SkipWs();
        if (pos_ != text_.size()) {
            Fail(i18n::Tr(L"JSON 末尾存在多余内容", L"Extra content after JSON"));
            return false;
        }
        return true;
    }

    const std::wstring& error() const { return error_; }

private:
    std::string_view text_;
    size_t pos_ = 0;
    std::wstring error_;

    void Fail(const wchar_t* message) {
        if (error_.empty()) error_ = message;
    }

    void SkipWs() {
        while (pos_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[pos_]);
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool ParseValue(JsonValue& out, int depth) {
        if (depth > 48) {
            Fail(i18n::Tr(L"JSON 嵌套过深", L"JSON nesting too deep"));
            return false;
        }
        SkipWs();
        if (pos_ >= text_.size()) {
            Fail(i18n::Tr(L"JSON 意外结束", L"Unexpected end of JSON"));
            return false;
        }
        const char c = text_[pos_];
        if (c == '{') return ParseObject(out, depth);
        if (c == '[') return ParseArray(out, depth);
        if (c == '"') {
            out = JsonValue{};
            out.type = JsonValue::Type::String;
            return ParseString(out.string);
        }
        if (c == 't' && text_.substr(pos_, 4) == "true") {
            out = JsonValue{};
            out.type = JsonValue::Type::Bool;
            out.boolean = true;
            pos_ += 4;
            return true;
        }
        if (c == 'f' && text_.substr(pos_, 5) == "false") {
            out = JsonValue{};
            out.type = JsonValue::Type::Bool;
            out.boolean = false;
            pos_ += 5;
            return true;
        }
        if (c == 'n' && text_.substr(pos_, 4) == "null") {
            out = JsonValue{};
            out.type = JsonValue::Type::Null;
            pos_ += 4;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) return ParseInteger(out);
        Fail(i18n::Tr(L"JSON 中存在无法识别的值", L"Unrecognized JSON value"));
        return false;
    }

    bool ParseInteger(JsonValue& out) {
        const size_t start = pos_;
        bool neg = false;
        if (text_[pos_] == '-') {
            neg = true;
            ++pos_;
        }
        if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
            Fail(i18n::Tr(L"非法 JSON 数字", L"Invalid JSON number"));
            return false;
        }
        uint64_t value = 0;
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
            const unsigned digit = static_cast<unsigned>(text_[pos_] - '0');
            if (value > (static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) - digit) / 10) {
                Fail(i18n::Tr(L"JSON 整数超出范围", L"JSON integer out of range"));
                return false;
            }
            value = value * 10 + digit;
            ++pos_;
        }
        if (pos_ < text_.size() && (text_[pos_] == '.' || text_[pos_] == 'e' || text_[pos_] == 'E')) {
            Fail(i18n::Tr(L"这里只支持整数 JSON 字段", L"Only integer JSON fields are supported"));
            return false;
        }
        if (pos_ == start) {
            Fail(i18n::Tr(L"非法 JSON 数字", L"Invalid JSON number"));
            return false;
        }
        out = JsonValue{};
        out.type = JsonValue::Type::Int;
        out.integer = neg ? -static_cast<int64_t>(value) : static_cast<int64_t>(value);
        return true;
    }

    bool ParseHex4(uint32_t& out) {
        if (pos_ + 4 > text_.size()) {
            Fail(i18n::Tr(L"\\u 转义不完整", L"Incomplete \\u escape"));
            return false;
        }
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[pos_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<uint32_t>(c - 'A' + 10);
            else {
                Fail(i18n::Tr(L"\\u 转义包含非法十六进制字符", L"Invalid hex digit in \\u escape"));
                return false;
            }
        }
        out = value;
        return true;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= text_.size() || text_[pos_] != '"') {
            Fail(i18n::Tr(L"此处需要字符串", L"Expected a string"));
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[pos_++]);
            if (c == '"') return true;
            if (c < 0x20) {
                Fail(i18n::Tr(L"字符串中包含未转义的控制字符", L"Unescaped control character in string"));
                return false;
            }
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (pos_ >= text_.size()) {
                Fail(i18n::Tr(L"字符串转义不完整", L"Incomplete string escape"));
                return false;
            }
            const char esc = text_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!ParseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos_ + 2 > text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u') {
                            Fail(i18n::Tr(L"JSON 中的高代理项没有配对", L"Unpaired high surrogate"));
                            return false;
                        }
                        pos_ += 2;
                        uint32_t low = 0;
                        if (!ParseHex4(low)) return false;
                        if (low < 0xDC00 || low > 0xDFFF) {
                            Fail(i18n::Tr(L"JSON 中的代理项配对无效", L"Invalid surrogate pair"));
                            return false;
                        }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        Fail(i18n::Tr(L"JSON 中存在孤立的低代理项", L"Unpaired low surrogate"));
                        return false;
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default:
                    Fail(i18n::Tr(L"JSON 中存在未知转义", L"Unknown JSON escape"));
                    return false;
            }
        }
        Fail(i18n::Tr(L"JSON 字符串没有结束引号", L"Unterminated JSON string"));
        return false;
    }

    bool ParseArray(JsonValue& out, int depth) {
        out = JsonValue{};
        out.type = JsonValue::Type::Array;
        ++pos_; // [
        SkipWs();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (true) {
            JsonValue item;
            if (!ParseValue(item, depth + 1)) return false;
            out.array.push_back(std::move(item));
            SkipWs();
            if (pos_ >= text_.size()) {
                Fail(i18n::Tr(L"JSON 数组没有结束", L"Unterminated JSON array"));
                return false;
            }
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                return true;
            }
            Fail(i18n::Tr(L"JSON 数组中出现意外字符", L"Unexpected character in JSON array"));
            return false;
        }
    }

    bool ParseObject(JsonValue& out, int depth) {
        out = JsonValue{};
        out.type = JsonValue::Type::Object;
        ++pos_; // {
        SkipWs();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (true) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (pos_ >= text_.size() || text_[pos_] != ':') {
                Fail(i18n::Tr(L"JSON 对象缺少冒号", L"Missing colon in JSON object"));
                return false;
            }
            ++pos_;
            JsonValue value;
            if (!ParseValue(value, depth + 1)) return false;
            out.object.emplace_back(std::move(key), std::move(value));
            SkipWs();
            if (pos_ >= text_.size()) {
                Fail(i18n::Tr(L"JSON 对象没有结束", L"Unterminated JSON object"));
                return false;
            }
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                return true;
            }
            Fail(i18n::Tr(L"JSON 对象中出现意外字符", L"Unexpected character in JSON object"));
            return false;
        }
    }
};

int64_t GetInt(const JsonValue* obj, std::string_view key, int64_t fallback) {
    if (!obj) return fallback;
    const JsonValue* v = obj->Find(key);
    if (!v || v->type != JsonValue::Type::Int) return fallback;
    return v->integer;
}

bool GetBool(const JsonValue* obj, std::string_view key, bool fallback) {
    if (!obj) return fallback;
    const JsonValue* v = obj->Find(key);
    if (!v || v->type != JsonValue::Type::Bool) return fallback;
    return v->boolean;
}

std::wstring GetWideString(const JsonValue* obj, std::string_view key, const std::wstring& fallback = L"") {
    if (!obj) return fallback;
    const JsonValue* v = obj->Find(key);
    if (!v || v->type != JsonValue::Type::String) return fallback;
    return Utf8ToWide(v->string);
}

void AppendEscapedJson(std::string& out, const std::wstring& text) {
    out.push_back('"');
    const std::string utf8 = WideToUtf8(text);
    static const wchar_t* kHex = L"0123456789abcdef";
    for (const unsigned char c : utf8) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out.push_back(static_cast<char>(kHex[(c >> 4) & 0xF]));
                    out.push_back(static_cast<char>(kHex[c & 0xF]));
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
}

void AppendInt(std::string& out, int64_t value) {
    out += std::to_string(value);
}

void AppendIndent(std::string& out, int spaces) {
    out.append(static_cast<size_t>(spaces), ' ');
}

void SerializeReminder(std::string& out, const Reminder& r) {
    out += "    {\n";
    out += "      \"id\": "; AppendEscapedJson(out, r.id); out += ",\n";
    out += "      \"title\": "; AppendEscapedJson(out, r.title); out += ",\n";
    out += "      \"note\": "; AppendEscapedJson(out, r.note); out += ",\n";
    if (r.undated) out += "      \"undated\": true,\n";
    out += "      \"due\": "; AppendInt(out, r.due); out += ",\n";
    out += "      \"repeat\": "; AppendEscapedJson(out, RepeatKey(r.repeat)); out += ",\n";
    out += "      \"leadMinutes\": "; AppendInt(out, r.leadMinutes); out += ",\n";
    out += "      \"completed\": "; out += r.completed ? "true" : "false"; out += ",\n";
    out += "      \"completedAt\": "; AppendInt(out, r.completedAt); out += ",\n";
    out += "      \"createdAt\": "; AppendInt(out, r.createdAt); out += ",\n";
    out += "      \"updatedAt\": "; AppendInt(out, r.updatedAt); out += ",\n";
    out += "      \"lastNotifiedDue\": "; AppendInt(out, r.lastNotifiedDue); out += ",\n";
    out += "      \"snoozeUntil\": "; AppendInt(out, r.snoozeUntil); out += ",\n";
    out += "      \"snoozeForDue\": "; AppendInt(out, r.snoozeForDue); out += "\n";
    out += "    }";
}

bool ReadAllBytes(const std::wstring& path, std::string& out, DWORD& errorCode) {
    errorCode = ERROR_SUCCESS;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        errorCode = GetLastError();
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size)) {
        errorCode = GetLastError();
        CloseHandle(file);
        return false;
    }
    if (size.QuadPart < 0 || size.QuadPart > 32LL * 1024 * 1024) {
        errorCode = ERROR_FILE_TOO_LARGE;
        CloseHandle(file);
        return false;
    }
    out.resize(static_cast<size_t>(size.QuadPart));
    size_t done = 0;
    while (done < out.size()) {
        DWORD got = 0;
        if (!ReadFile(file, out.data() + done, static_cast<DWORD>(out.size() - done), &got, nullptr)) {
            errorCode = GetLastError();
            CloseHandle(file);
            return false;
        }
        if (got == 0) break;
        done += got;
    }
    out.resize(done);
    CloseHandle(file);
    return true;
}

bool WriteAllBytes(const std::wstring& path, const std::string& bytes, std::wstring& detail) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        detail = i18n::Tr(L"无法写入临时数据文件（错误 ", L"Cannot write temporary data file (error ") + std::to_wstring(GetLastError()) + i18n::Tr(L"）", L")");
        return false;
    }
    size_t done = 0;
    bool ok = true;
    while (done < bytes.size()) {
        DWORD wrote = 0;
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(bytes.size() - done, 1 << 20));
        if (!WriteFile(file, bytes.data() + done, chunk, &wrote, nullptr) || wrote == 0) {
            ok = false;
            detail = i18n::Tr(L"写入数据失败（错误 ", L"Could not write data (error ") + std::to_wstring(GetLastError()) + i18n::Tr(L"）", L")");
            break;
        }
        done += wrote;
    }
    if (ok && !FlushFileBuffers(file)) {
        ok = false;
        detail = i18n::Tr(L"刷新数据到磁盘失败（错误 ", L"Could not flush data to disk (error ") + std::to_wstring(GetLastError()) + i18n::Tr(L"）", L")");
    }
    CloseHandle(file);
    return ok;
}

} // namespace

std::string SerializeData(const AppData& data) {
    std::string out;
    out.reserve(1024);
    out += "{\n";
    out += "  \"version\": "; AppendInt(out, 1); out += ",\n";
    out += "  \"settings\": {\n";
    out += "    \"widgetX\": "; AppendInt(out, data.settings.widgetX); out += ",\n";
    out += "    \"widgetY\": "; AppendInt(out, data.settings.widgetY); out += ",\n";
    out += "    \"widgetPosSet\": "; out += data.settings.widgetPosSet ? "true" : "false"; out += ",\n";
    out += "    \"widgetVisible\": "; out += data.settings.widgetVisible ? "true" : "false"; out += ",\n";
    out += "    \"widgetTopmost\": "; out += data.settings.widgetTopmost ? "true" : "false"; out += ",\n";
    const auto& a = data.settings.appearance;
    out += "    \"widgetWidth\": "; AppendInt(out, a.width); out += ",\n";
    out += "    \"widgetHeight\": "; AppendInt(out, a.height); out += ",\n";
    out += "    \"widgetRadius\": "; AppendInt(out, a.radius); out += ",\n";
    out += "    \"widgetBgR\": "; AppendInt(out, a.red); out += ",\n";
    out += "    \"widgetBgG\": "; AppendInt(out, a.green); out += ",\n";
    out += "    \"widgetBgB\": "; AppendInt(out, a.blue); out += ",\n";
    out += "    \"fontFamily\": "; AppendEscapedJson(out, a.fontFamily); out += ",\n";
    out += "    \"language\": "; AppendEscapedJson(out, data.settings.language == UiLanguage::English ? L"en" : L"zh"); out += ",\n";
    out += "    \"soundEnabled\": "; out += data.settings.soundEnabled ? "true" : "false"; out += ",\n";
    out += "    \"autoStart\": "; out += data.settings.autoStart ? "true" : "false"; out += "\n";
    out += "  },\n";
    out += "  \"reminders\": [\n";
    for (size_t i = 0; i < data.reminders.size(); ++i) {
        SerializeReminder(out, data.reminders[i]);
        if (i + 1 < data.reminders.size()) out += ",";
        out += "\n";
    }
    out += "  ]\n";
    out += "}\n";
    return out;
}

bool DeserializeData(const std::string& text, AppData& out, std::wstring& detail) {
    JsonValue root;
    JsonParser parser(text);
    if (!parser.Parse(root)) {
        detail = parser.error();
        return false;
    }
    if (root.type != JsonValue::Type::Object) {
        detail = i18n::Tr(L"数据文件根节点不是对象", L"Data file root is not an object");
        return false;
    }

    AppData data{};
    data.version = 1;

    const JsonValue* settings = root.Find("settings");
    if (settings && settings->type == JsonValue::Type::Object) {
        Settings s{};
        s.widgetX = static_cast<int>(GetInt(settings, "widgetX", 0));
        s.widgetY = static_cast<int>(GetInt(settings, "widgetY", 0));
        s.widgetPosSet = GetBool(settings, "widgetPosSet", false);
        s.widgetVisible = GetBool(settings, "widgetVisible", true);
        s.widgetTopmost = GetBool(settings, "widgetTopmost", true);
        // 旧版没有外观字段。缺失、类型错误或越界时只回退对应字段。
        auto readSetting = [&](const char* key, int& value, int low, int high) {
            const int64_t n = GetInt(settings, key, value);
            if (n >= low && n <= high) value = static_cast<int>(n);
        };
        auto& a = s.appearance;
        readSetting("widgetWidth", a.width, a.minWidth, a.maxWidth);
        readSetting("widgetHeight", a.height, a.minHeight, a.maxHeight);
        readSetting("widgetRadius", a.radius, 0, a.maxRadius);
        readSetting("widgetBgR", a.red, 0, 255);
        readSetting("widgetBgG", a.green, 0, 255);
        readSetting("widgetBgB", a.blue, 0, 255);
        const std::wstring family = model::Trim(GetWideString(settings, "fontFamily", a.fontFamily));
        // LOGFONT face names are at most 31 UTF-16 units; do not preserve control characters.
        if (!family.empty() && family.size() < 32 && family.find_first_of(L"\r\n\t") == std::wstring::npos &&
            std::none_of(family.begin(), family.end(), [](wchar_t c) { return c < 32; })) a.fontFamily = family;
        s.language = GetWideString(settings, "language", L"zh") == L"en" ? UiLanguage::English : UiLanguage::Chinese;
        s.soundEnabled = GetBool(settings, "soundEnabled", true);
        s.autoStart = GetBool(settings, "autoStart", false);
        data.settings = s;
    }

    const JsonValue* reminders = root.Find("reminders");
    if (reminders) {
        if (reminders->type != JsonValue::Type::Array) {
            detail = i18n::Tr(L"reminders 字段不是数组", L"The reminders field is not an array");
            return false;
        }
        for (const auto& item : reminders->array) {
            if (item.type != JsonValue::Type::Object) {
                detail = i18n::Tr(L"reminders 中存在非对象条目", L"Non-object item in reminders");
                return false;
            }
            Reminder r{};
            r.id = GetWideString(&item, "id");
            r.title = GetWideString(&item, "title");
            r.note = GetWideString(&item, "note");
            r.undated = GetBool(&item, "undated", false);
            r.due = GetInt(&item, "due", 0);
            r.repeat = RepeatFromKey(GetWideString(&item, "repeat", L"none"));
            int64_t lead = GetInt(&item, "leadMinutes", 15);
            if (lead < 0) lead = 0;
            if (lead > 525600) lead = 525600;
            r.leadMinutes = static_cast<int>(lead);
            r.completed = GetBool(&item, "completed", false);
            r.completedAt = GetInt(&item, "completedAt", 0);
            r.createdAt = GetInt(&item, "createdAt", 0);
            r.updatedAt = GetInt(&item, "updatedAt", 0);
            r.lastNotifiedDue = GetInt(&item, "lastNotifiedDue", 0);
            r.snoozeUntil = GetInt(&item, "snoozeUntil", 0);
            r.snoozeForDue = GetInt(&item, "snoozeForDue", 0);
            if (r.undated) model::ClearSchedule(r);
            data.reminders.push_back(std::move(r));
        }
    }

    out = std::move(data);
    return true;
}

LoadOutcome LoadData(const std::wstring& path, AppData& out, std::wstring& detail) {
    detail.clear();
    const std::wstring backupPath = path + L".bak";

    std::string text;
    DWORD readError = ERROR_SUCCESS;
    const bool primaryRead = ReadAllBytes(path, text, readError);
    if (primaryRead) {
        std::wstring parseError;
        if (DeserializeData(text, out, parseError)) {
            return LoadOutcome::Ok;
        }
        // 主文件损坏时尝试备份，避免一次坏写入就丢失全部提醒。
        std::string backupText;
        DWORD backupError = ERROR_SUCCESS;
        if (ReadAllBytes(backupPath, backupText, backupError)) {
            AppData recovered;
            std::wstring backupParseError;
            if (DeserializeData(backupText, recovered, backupParseError)) {
                out = std::move(recovered);
                i18n::ScopedLanguage language(out.settings.language);
                AppData unused;
                DeserializeData(text, unused, parseError);
                detail = i18n::Tr(L"主数据文件无法解析（", L"Cannot parse the main data file (") + parseError + i18n::Tr(L"），已从备份恢复。", L"). Restored from backup.");
                return LoadOutcome::RecoveredBackup;
            }
        }
        detail = i18n::Tr(L"数据文件格式错误：", L"Invalid data file: ") + parseError;
        return LoadOutcome::Error;
    }

    if (readError == ERROR_FILE_NOT_FOUND || readError == ERROR_PATH_NOT_FOUND) {
        std::string backupText;
        DWORD backupError = ERROR_SUCCESS;
        if (ReadAllBytes(backupPath, backupText, backupError)) {
            AppData recovered;
            std::wstring backupParseError;
            if (DeserializeData(backupText, recovered, backupParseError)) {
                out = std::move(recovered);
                i18n::ScopedLanguage language(out.settings.language);
                detail = i18n::Tr(L"主数据文件不存在，已从备份恢复。", L"Main data file missing. Restored from backup.");
                return LoadOutcome::RecoveredBackup;
            }
        }
        return LoadOutcome::NotFound;
    }

    detail = i18n::Tr(L"无法读取数据文件（错误 ", L"Could not read data file (error ") + std::to_wstring(readError) + i18n::Tr(L"）", L")");
    return LoadOutcome::Error;
}

bool SaveData(const std::wstring& path, const AppData& data, std::wstring& detail) {
    detail.clear();
    const std::string bytes = SerializeData(data);
    const std::wstring tempPath = path + L".tmp";
    const std::wstring backupPath = path + L".bak";

    if (!WriteAllBytes(tempPath, bytes, detail)) {
        DeleteFileW(tempPath.c_str());
        return false;
    }

    // 仅当旧文件存在时保留上一份有效版本；复制失败不阻断主流程。
    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        CopyFileW(path.c_str(), backupPath.c_str(), FALSE);
    }

    if (!MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        detail = i18n::Tr(L"替换数据文件失败（错误 ", L"Could not replace data file (error ") + std::to_wstring(GetLastError()) + i18n::Tr(L"）", L")");
        DeleteFileW(tempPath.c_str());
        return false;
    }
    return true;
}
