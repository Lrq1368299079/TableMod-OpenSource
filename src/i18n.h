#pragma once

// Presentation language only; persisted data and scheduling keys are independent.
enum class UiLanguage { Chinese, English };

namespace i18n {
inline thread_local UiLanguage current = UiLanguage::Chinese;
inline bool English() { return current == UiLanguage::English; }
inline const wchar_t* Tr(const wchar_t* zh, const wchar_t* en) { return English() ? en : zh; }
inline void SetLanguage(UiLanguage language) { current = language; }

// Used only for synchronous preview drawing, never around a message loop.
class ScopedLanguage {
    UiLanguage previous_;
public:
    explicit ScopedLanguage(UiLanguage language) : previous_(current) { SetLanguage(language); }
    ~ScopedLanguage() { SetLanguage(previous_); }
    ScopedLanguage(const ScopedLanguage&) = delete;
    ScopedLanguage& operator=(const ScopedLanguage&) = delete;
};
}
