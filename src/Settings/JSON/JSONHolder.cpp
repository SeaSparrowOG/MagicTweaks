#include "JSONHolder.hpp"

#include "Common/FormUtils.hpp"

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
        res.resize(str.size());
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

    Settings::JSON::RawDispelConfig ProcessDispelObject(const Json::Value& obj, 
        std::string& breadcrumb) noexcept 
    {
        Settings::JSON::RawDispelConfig config{};

        if (obj.isString()) {
            config.ParseString(obj.asString(), breadcrumb);
        }
        else if (obj.isArray()) {
            const size_t trimTo = breadcrumb.size();
            for (Json::ArrayIndex i = 0; i < obj.size(); ++i) {
                breadcrumb.resize(trimTo);
                breadcrumb += "[" + std::to_string(i) + "]";

                if (!obj[i].isString()) {
                    config.invalidObjects.emplace_back(breadcrumb, json_type_to_string(obj[i].type()));
                    continue;
                }
                config.ParseString(obj[i].asString(), breadcrumb);
            }
            breadcrumb.resize(trimTo);
        }
        else {
            config.invalidObjects.emplace_back(breadcrumb, json_type_to_string(obj.type()));
        }
        return config;
    }

    Settings::JSON::RawDescriptionConfig ProcessDescriptionObject(const Json::Value& obj, 
        std::string& breadcrumb) noexcept 
    {
        (void)obj;
        (void)breadcrumb;

        return Settings::JSON::RawDescriptionConfig{};
    }

    void ProcessObject(const Json::Value& obj, Settings::JSON::Config& config) noexcept {
        assert(obj.isObject());
        const auto keys = obj.getMemberNames();
        if (keys.empty()) {
            // ...?
            return;
        }

        std::unordered_set<std::string> seen{};
        std::string lower{};
        lower.reserve(32u);

        const size_t trimTo = config.breadcrumb.size();
        for (const auto& key : keys) {
            config.breadcrumb.resize(trimTo);
            config.breadcrumb += "[" + key + "]";
            lower = str_to_ascii_lower(key);
            if (seen.contains(lower)) {
                config.multipleKeyDefinitions.emplace_back(config.breadcrumb);
                continue;
            }
            seen.insert(lower);
            const auto& member = obj[key];

            // Dispel config.
            if (lower == "dispelonsheath") {
                config._dispelConfigs.emplace_back(
                    ProcessDispelObject(member, config.breadcrumb)
                );
            }
            // Description config.
            else if (lower == "modifydescription") {
                config._descriptionConfigs.emplace_back(
                    ProcessDescriptionObject(member, config.breadcrumb)
                );
            }
            else {
                config.unknownKeys.emplace_back(config.breadcrumb);
            }
        }
    }
}

namespace Settings::JSON {
    void JSONHolder::Clear() noexcept {
        _configs.clear();
        _rawDispelConfigs.clear();
        _rawDescriptionConfigs.clear();
        _initialized = false;
    }

    bool JSONHolder::Preload() noexcept {
        if (_initialized) {
            REX::CRITICAL("Attempted to initialize JSON Holder without clearing data."sv);
            return false;
        }
        _initialized = true;

        std::string jsonFolder = fmt::format(R"(.\Data\SKSE\Plugins\{})"sv, Plugin::NAME);
        jsonFolder = str_to_ascii_lower(jsonFolder); // potentially support case-sensitive lookups

        REX::INFO("  - Settings folder: {}."sv, jsonFolder);
        if (!std::filesystem::exists(jsonFolder) ||
            !std::filesystem::is_directory(jsonFolder)) {
            REX::INFO("    >No settings found - folder was missing."sv);
            return true;
        }

        std::vector<std::filesystem::path> paths{};
        paths.reserve(16u); // this is a reasonable size start, source is "trust me".

        for (const auto& it : std::filesystem::directory_iterator(jsonFolder)) {
            const auto& path = it.path();
            if (!it.is_regular_file()) {
                std::string name = path.filename().string();
                REX::WARN("    >Discarding {} - not a file."sv, name);
                continue;
            }
            if (!is_json(path)) {
                std::string name = path.filename().string();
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
            std::string name = path.filename().string();
            REX::INFO("    >Pre-processing {}..."sv, name);
            PreprocessConfig(path);
        }

        std::vector<Config> errors{};
        for (auto& config : _configs) {
            if (config.HasError()) {
                errors.emplace_back(std::move(config));
                continue;
            }
            if (!config._dispelConfigs.empty()) {
                for (auto& dispelConfig : config._dispelConfigs) {
                    _rawDispelConfigs.emplace_back(std::move(dispelConfig));
                }
            }
            if (!config._descriptionConfigs.empty()) {
                for (auto& descriptionConfig : config._descriptionConfigs) {
                    _rawDescriptionConfigs.emplace_back(std::move(descriptionConfig));
                }
            }
        }

        _configs.clear();
        if (!errors.empty()) {
            REX::WARN("  - Encountered errors while preloading configuration files.");
            for (const auto& error : errors) {
                error.LogError();
            }
            return false;
        }
        return true;
    }

    void RawDispelConfig::ParseString(const std::string_view str, 
                                        const std::string_view breadcrumb) noexcept 
    {
        auto parseRes = FormUtils::get_parsed_string(str);
        if (parseRes) {
            _data.emplace_back(std::move(parseRes.value()));
            return;
        }

        switch (parseRes.error()) {
            case FormUtils::FailureReason::MalformedString:
            case FormUtils::FailureReason::NoFormID:
                parseFailures.emplace_back(breadcrumb, parseRes.error());
                break;
            default:
                break;
        }
    }

    void JSONHolder::PreprocessConfig(const std::filesystem::path &path) noexcept {
        Config config{};
        config.filename = path.filename().string();

        std::ifstream stream(path, std::ifstream::binary);
        if (!stream.is_open()) {
            config.opened = false;
            _configs.emplace_back(std::move(config));
            return;
        }

        std::string errs{};
        Json::Value json{};
        Json::CharReaderBuilder builder{};
        builder["allowComments"] = true;
        builder["collectComments"] = false;

        try {
            if (!Json::parseFromStream(builder, stream, &json, &errs)) {
                config.jsonParseErrors = std::move(errs);
                _configs.emplace_back(std::move(config));
                return;
            }
        }
        catch (std::exception& e) {
            config.exception = e.what();
            _configs.emplace_back(std::move(config));
            return;
        }

        if (json.isObject()) {
            ProcessObject(json, config);
            _configs.emplace_back(std::move(config));
            return;
        }
        else if (json.isArray()) {
            const size_t trimTo = config.breadcrumb.size();
            for (Json::ArrayIndex i = 0; i < json.size(); ++i) {
                config.breadcrumb.resize(trimTo);
                config.breadcrumb += "[" + std::to_string(i) + "]";

                if (!json[i].isObject()) {
                    config.nonObjectArrayElements.emplace_back(config.breadcrumb);
                    continue;
                }
                ProcessObject(json[i], config);
            }
            _configs.emplace_back(std::move(config));
            return;
        }

        config.invalidRoot = true;
        _configs.emplace_back(std::move(config));
    }

    void Config::LogError() const noexcept {
        if (!opened) {
            REX::WARN("      - Failed to open file."sv);
            return;
        }
        if (invalidRoot) {
            REX::WARN("      - Root object is not an Object or an Array of Objects."sv);
            return;
        }
        if (!exception.empty()) {
            REX::WARN("      - This exception was thrown during the parsing process: {}", exception);
        }
        if (!jsonParseErrors.empty()) {
            REX::WARN("      - Encountered this error while parsing the file: {}"sv, jsonParseErrors);
        }
        
        if (!unknownKeys.empty()) {
            REX::WARN("      - Encountered the following unknown keys on the top level:"sv);
            for (const auto& key : unknownKeys) {
                REX::WARN("        >{}"sv, key);
            }
        }
        if (!nonObjectArrayElements.empty()) {
            REX::WARN("      - The following elements in the top level array were not objects or an array of objects:"sv);
            for (const auto& key : nonObjectArrayElements) {
                REX::WARN("        >{}"sv, key);
            }
        }
        if (!multipleKeyDefinitions.empty()) {
            REX::WARN("      - The following keys were defined more than once:"sv);
            for (const auto& key : multipleKeyDefinitions) {
                REX::WARN("        >{}"sv, key);
            }
        }

        if (!_dispelConfigs.empty()) {
            REX::WARN("      - The following errors were encountered while parsing a \"Dispel on Sheath\" config:"sv);
            for (const auto& element : _dispelConfigs) {
                element.LogError();
            }
        }
        if (!_descriptionConfigs.empty()) {
            REX::WARN("      - The following errors were encountered while parsing an \"Effect Description\" config:"sv);
            for (const auto& element : _descriptionConfigs) {
                element.LogError();
            }
        }
    }

    void RawDispelConfig::LogError() const noexcept {
        if (!invalidObjects.empty()) {
            REX::WARN("    - The following objects were invalid. Expected a String or an Array of Strings."sv);
            for (const auto& err : invalidObjects) {
                REX::WARN("      >{}: {}"sv, err.first, err.second);
            }
        }

        if (!parseFailures.empty()) {
            REX::WARN("    - Failed to parse the following strings. Expected <Modname>|<LocalFormID> or <EditorID>."sv);
            for (const auto& err : parseFailures) {
                REX::WARN("      >{}: {}"sv, err.first, FormUtils::failure_to_string(err.second));
            }
        }
    }

    void RawDescriptionConfig::LogError() const noexcept {

    }

    [[nodiscard]] bool Config::HasError() const noexcept {
        const bool hasTopError = !opened || invalidRoot || 
            !exception.empty() ||
            !jsonParseErrors.empty() ||
            !unknownKeys.empty() ||
            !nonObjectArrayElements.empty() ||
            !multipleKeyDefinitions.empty();
        if (hasTopError) {
            return true;
        }

        const bool hasDispelError = !_dispelConfigs.empty() &&
            std::ranges::any_of(_dispelConfigs, [](const auto& config) {
                    return config.HasError();
                }
            );
        if (hasDispelError) {
            return true;
        }

        const bool hasDescriptionError = !_descriptionConfigs.empty() &&
            std::ranges::any_of(_descriptionConfigs, [](const auto& config) {
                    return config.HasError();
                }
            );
        return hasDescriptionError;
    }

    bool RawDispelConfig::HasError() const noexcept {
        return !invalidObjects.empty() ||
                !parseFailures.empty();
    }

    bool RawDescriptionConfig::HasError() const noexcept {
        return true;
    }
}