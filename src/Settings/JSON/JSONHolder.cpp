#include "JSONHolder.hpp"

#include <json/json.h>

namespace {
    [[nodiscard]]
    inline constexpr std::string json_type_to_string(const Json::ValueType type) noexcept {
        switch (type) {
            case Json::ValueType::arrayValue: return "Array";
            case Json::ValueType::intValue: return "Int";
            case Json::ValueType::booleanValue: return "Bool";
            case Json::ValueType::nullValue: return "Null";
            case Json::ValueType::objectValue: return "Object";
            case Json::ValueType::realValue: return "Float";
            case Json::ValueType::stringValue: return "String";
            case Json::ValueType::uintValue: return "Unsigned Int";
            default: std::unreachable();
        }
    }

    [[nodiscard]]
    char chr_to_ascii_lower(const char chr) noexcept {
        constexpr char diff = 'a' - 'A';
        if (chr <= 'Z' && chr >= 'A') {
            return chr + diff;
        }
        return chr;
    }

    [[nodiscard]]
    std::string str_to_ascii_lower(const std::string_view str) {
        std::string res{};
        res.reserve(str.size());
        std::ranges::transform(str, res.begin(), chr_to_ascii_lower);
        return res;
    }

    [[nodiscard]] bool is_json(const std::filesystem::path& file) noexcept {
        const std::string ext = str_to_ascii_lower(file.extension().string());
        return ext == ".json";
    }

    [[nodiscard]]
    bool strings_ascii_lowercase_equal(const std::string_view str1, const std::string_view str2) noexcept {
        const auto size = str1.size();
        if (size != str2.size()) {
            return false;
        }
        // std::ranges::views::zip always tries to find a lower bound, so this generates less assembly.
        // I wonder if that's intentional, since the bound checking is handled above.
        for (size_t i = 0u; i < size; ++i) {
            if (chr_to_ascii_lower(str1[i]) != chr_to_ascii_lower(str2[i])) {
                return false;
            }
        }
        return true;
    }
}

namespace Settings::JSON {
    bool JSONHolder::Preload() noexcept {
        std::string jsonFolder = fmt::format(R"(.\Data\SKSE\Plugins\{})"sv, Plugin::NAME);
        jsonFolder = str_to_ascii_lower(jsonFolder); // potentially support case-sensitive lookups

        REX::INFO("  - Settings folder: {}."sv, jsonFolder);
        if (!std::filesystem::exists(jsonFolder) ||
            !std::filesystem::is_directory(jsonFolder)) {
            REX::INFO("    >No settings found - folder was missing."sv);
            return true;
        }
        if (jsonFolder.empty()) {
            REX::INFO("    >No settings found within settings folder."sv);
            return true;
        }
        std::vector<std::filesystem::path> paths{};
        const auto trimFrom = jsonFolder.size() + 1u;
        paths.reserve(16u); // this is a reasonable size start, source is "trust me".

        for (const auto& it : std::filesystem::directory_iterator(jsonFolder)) {
            const auto& path = it.path();
            if (!it.is_regular_file()) {
                std::string name = path.string().substr(trimFrom);
                REX::WARN("    >Discarding {} - not a file."sv, name);
                continue;
            }
            if (!is_json(path)) {
                std::string name = path.string().substr(trimFrom);
                REX::WARN("    >Discarding {} - not a json file.", name);
                continue;
            }
            paths.emplace_back(path);
        }

        if (paths.empty()) {
            REX::INFO("  - No configuration files found."sv);
            return true;
        }

        std::ranges::sort(paths);
        const auto fileCount = paths.size();
        REX::INFO("  - Found {} configuration files", fileCount);

        for (const auto& path : paths) {
            std::string name = path.string().substr(trimFrom);
            REX::INFO("    >Pre-processing {}..."sv, name);
            PreprocessConfig(path);
        }

        return std::ranges::none_of(_configsStatuses, 
            [](const auto& pair) { return pair.second.HasError(); }
        );
    }

    void JSONHolder::PreprocessConfig(const std::filesystem::path &path) noexcept {
        (void)path;
    }

    void JSONHolder::PreProcessStatus::LogError() const noexcept {
        if (!opened) {
            REX::WARN("      - Failed to open file."sv);
            return;
        }
        if (!exception.empty()) {
            REX::WARN("      - Encountered this exception when parsing the file: {}", exception);
        }
        if (!multipleKeyDefinitions.empty()) {
            REX::WARN("      - The following keys were defined more than once:"sv);
            for (const auto& key : multipleKeyDefinitions) {
                REX::WARN("        >{}"sv, key);
            }
        }
    }

    [[nodiscard]] bool JSONHolder::PreProcessStatus::HasError() const noexcept {
        return !opened ||
            !exception.empty() ||
                !jsonParseErrors.empty() ||
                    !multipleKeyDefinitions.empty();
    }
}