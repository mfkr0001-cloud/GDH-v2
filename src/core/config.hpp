
#pragma once

#include <Geode/Geode.hpp>
#include <map>
#include <string>
#include <json.hpp>
#include <fstream>
#include <cstdio>
#include <unordered_map>
#include <variant>
#include <type_traits>
#include <filesystem>
#include <system_error>
#include <asp/fs.hpp>

inline asp::fs::Path getFolderPath() {
    return geode::Mod::get()->getSaveDir();
}

inline asp::fs::Path getFolderMacroPath() {
    return getFolderPath() / "Macros";
}

inline asp::fs::Path getFolderPresetsPath() {
    return getFolderPath() / "Presets";
}

inline asp::fs::Path getFolderShowcasesPath() {
    return getFolderPath() / "Showcases";
}

inline asp::fs::Path getFileDataPath() {
    return getFolderPath() / "config3.json";
}

inline asp::fs::Path getLabelsDataPath() {
    return getFolderPath() / "labels.json";
}

inline asp::fs::Path getColorsDataPath() {
    return getFolderPath() / "colors.txt";
}

inline asp::fs::Path getKeybindsDataPath() {
    return getFolderPath() / "keybinds.json";
}

template <typename T>
struct requires_ref {
    static constexpr auto size = sizeof(T);
    static constexpr auto ptr_size = sizeof(T*);
    static constexpr bool value = size > ptr_size;
};

template <typename T>
constexpr bool requires_ref_v = requires_ref<T>::value;

template <typename T>
using optional_ref = std::conditional_t<
    requires_ref_v<T>,
    T const&,
    T
>;

template <typename T, typename U = std::remove_cvref_t<std::decay_t<T>>>
constexpr bool is_valid_type =
    std::is_same_v<U, bool> ||
    std::is_same_v<U, float> ||
    std::is_same_v<U, int> ||
    std::is_same_v<U, std::string>;

class Config {
public:
    static Config& get() {
        static Config instance;
        return instance;
    }

    Config(const Config&) = delete;
    Config& operator=(const Config&) = delete;

    nlohmann::json constructJson() const {
        nlohmann::json json;

        for (const auto& [key, value] : m_values) {
            if (std::holds_alternative<bool>(value)) {
                json[key] = std::get<bool>(value);
            }
            else if (std::holds_alternative<float>(value)) {
                json[key] = std::get<float>(value);
            }
            else if (std::holds_alternative<int>(value)) {
                json[key] = std::get<int>(value);
            }
            else if (std::holds_alternative<std::string>(value)) {
                json[key] = std::get<std::string>(value);
            }
        }

        return json;
    }

    void loadFromJson(const nlohmann::json& json) {
        for (auto it = json.begin(); it != json.end(); ++it) {
            const auto& key = it.key();
            const auto& value = it.value();

            if (value.is_boolean()) {
                m_values[key] = value.get<bool>();
            }
            else if (value.is_number_float()) {
                m_values[key] = value.get<float>();
            }
            else if (value.is_number_integer()) {
                m_values[key] = value.get<int>();
            }
            else if (value.is_string()) {
                m_values[key] = value.get<std::string>();
            }
        }
    }

    // NOTE: Config::get() is first called from static initializers (Hack::addHookPtr),
    // so C stdio is used here instead of iostreams: std::ifstream/std::ofstream crash
    // (ios_base destructor) when used that early on Android.
    void load(const asp::fs::Path& filepath) {
        std::FILE* inFile = std::fopen(filepath.string().c_str(), "rb");
        if (!inFile) return;

        std::string file_contents;
        char buffer[4096];
        size_t read = 0;
        while ((read = std::fread(buffer, 1, sizeof(buffer), inFile)) > 0) {
            file_contents.append(buffer, read);
        }
        std::fclose(inFile);

        nlohmann::json json =
            nlohmann::json::parse(file_contents, nullptr, false);

        if (json.is_discarded()) {
            return;
        }

        loadFromJson(json);
    }

    void save(const asp::fs::Path& filepath) const {
        std::FILE* outFile = std::fopen(filepath.string().c_str(), "wb");
        if (!outFile) return;

        std::string data = constructJson().dump(
            4,
            ' ',
            false,
            nlohmann::json::error_handler_t::replace
        );

        std::fwrite(data.data(), 1, data.size(), outFile);
        std::fclose(outFile);
    }

    template <typename T>
    requires is_valid_type<T>
    void set(std::string key, T value) {
        m_values.insert_or_assign(
            std::move(key),
            std::move(value)
        );
    }

    template <typename T, typename R = optional_ref<T>>
    requires is_valid_type<T>
    R get(std::string_view key, const T& defaultValue) {
        if (!inited) {
            auto CheckDir = [](const asp::fs::Path& path) {
                std::error_code ec;

                std::filesystem::path nativePath(path.string());

                if (!std::filesystem::is_directory(nativePath, ec)) {
                    ec.clear();
                    std::filesystem::create_directories(nativePath, ec);
                }
            };

            CheckDir(getFolderMacroPath());
            CheckDir(getFolderShowcasesPath());
            CheckDir(getFolderPresetsPath());

            this->load(getFileDataPath());
            inited = true;
        }

        if (auto it = m_values.find(key); it != m_values.end()) {
            if (auto* ptr = std::get_if<T>(&it->second)) {
                return *ptr;
            }
        }

        return defaultValue;
    }

private:
    using Value = std::variant<bool, int, float, std::string>;

    Config() = default;

    geode::utils::StringMap<Value> m_values {};

    bool inited = false;
};
