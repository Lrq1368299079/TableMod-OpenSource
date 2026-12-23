#pragma once

#include "model.h"

#include <string>

enum class LoadOutcome {
    Ok,
    NotFound,
    RecoveredBackup,
    Error
};

// 将提醒与设置保存到 JSON 文件（原子替换，并保留一个 .bak 备份）。
bool SaveData(const std::wstring& path, const AppData& data, std::wstring& detail);

// 读取数据文件；主文件损坏时尝试同名 .bak。
LoadOutcome LoadData(const std::wstring& path, AppData& out, std::wstring& detail);

// 主要用于单元测试，也可作为导出/排错接口。
std::string SerializeData(const AppData& data);
bool DeserializeData(const std::string& text, AppData& out, std::wstring& detail);
