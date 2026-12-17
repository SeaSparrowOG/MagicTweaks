#pragma once

#include "Common/FormUtils.hpp"

namespace Settings
{
    namespace JSON
    {
        struct RawDispelConfig {
            std::vector<std::pair<std::string, std::string>>              invalidObjects{};
            std::vector<std::pair<std::string, FormUtils::FailureReason>> parseFailures{};
            
            std::vector<FormUtils::ParsedString> _data{};

            bool HasError() const noexcept;
            void LogError() const noexcept;

            void ParseString(const std::string_view str, const std::string_view breadcrumb) noexcept;
        };

        struct RawDescriptionConfig {
            bool HasError() const noexcept;
            void LogError() const noexcept;
        };

        struct Config {
            bool opened = true;
            bool invalidRoot = false;
            std::string filename{};
            std::string exception{};
            std::string breadcrumb{};
            std::string jsonParseErrors{};
            std::vector<std::string> unknownKeys{};
            std::vector<std::string> nonObjectArrayElements{};
            std::vector<std::string> multipleKeyDefinitions{};

            std::vector<RawDispelConfig>      _dispelConfigs{};
            std::vector<RawDescriptionConfig> _descriptionConfigs{};

            void               LogError() const noexcept;
            [[nodiscard]] bool HasError() const noexcept;
        };

        class JSONHolder : public REX::TSingleton<JSONHolder>
        {
        public:
            void Clear() noexcept;

            [[nodiscard]] bool Preload() noexcept;

            [[nodiscard]]
            const std::vector<RawDispelConfig>& GetRawDispelConfigs() const noexcept {
                return _rawDispelConfigs;
            }

            [[nodiscard]]
            const std::vector<RawDescriptionConfig>& GetRawDescriptionConfigs() const noexcept {
                return _rawDescriptionConfigs;
            }

        private:
            bool                              _initialized{false};
            std::vector<Config>               _configs{};
            std::vector<RawDispelConfig>      _rawDispelConfigs{};
            std::vector<RawDescriptionConfig> _rawDescriptionConfigs{};

            void PreprocessConfig(const std::filesystem::path& path) noexcept;
        };

        [[nodiscard]] inline bool Preload() {
            REX::INFO("  - Preloading JSON Settings..."sv);

            auto* holder = JSONHolder::GetSingleton();
            if (!holder) {
                REX::CRITICAL("    >Failed to retrieve internal JSON settings holder and reader."sv);
                return false;
            }
            return holder->Preload();
        }

        [[nodiscard]] inline bool Clear() {
            REX::INFO("  - Clearing data..."sv);
            auto* holder = JSONHolder::GetSingleton();
            if (!holder) {
                REX::CRITICAL("    >Failed to retrieve internal JSON settings holder and reader."sv);
                return false;
            }
            holder->Clear();
            return true;
        }
    }
}