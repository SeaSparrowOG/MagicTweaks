#pragma once

namespace Settings
{
    namespace JSON
    {
        class JSONHolder : public REX::TSingleton<JSONHolder>
        {
        public:
            [[nodiscard]] bool Preload() noexcept;

        private:
            struct PreProcessStatus {
                bool opened = true;
                std::string exception{};
                std::string breadcrumb{};
                std::string jsonParseErrors{};
                std::vector<std::string> multipleKeyDefinitions{};

                void               LogError() const noexcept;
                [[nodiscard]] bool HasError() const noexcept;
            };

            std::vector<std::pair<std::string, PreProcessStatus>> _configsStatuses{};

            struct DispelConfig {
                std::vector<std::string> _targets{};
            };

            std::vector<DispelConfig> _loadedDispelConfigs{};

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
    }
}