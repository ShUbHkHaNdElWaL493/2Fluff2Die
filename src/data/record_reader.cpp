#include "data/record_reader.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <limits>
#include <utility>

namespace ns_2f2d
{
    std::string escapePointerToken(std::string_view token)
    {
        std::string out;
        out.reserve(token.size());
        for (const char c : token)
        {
            if (c == '~')
                out += "~0";
            else if (c == '/')
                out += "~1";
            else
                out += c;
        }
        return out;
    }

    RecordReader::RecordReader(const nlohmann::json& object, std::string file, std::string path, DataErrors& errors)
        : file_name(std::move(file)), object_path(std::move(path)), errors(&errors)
    {
        if (object.is_object())
            json = &object;
        else
            errors.add(file_name, object_path, "must be an object");
    }

    std::string RecordReader::fieldOf(std::string_view key) const
    {
        return object_path + "/" + escapePointerToken(key);
    }

    const nlohmann::json* RecordReader::take(std::string_view key)
    {
        if (json == nullptr) return nullptr;
        read_keys.emplace(key);
        const auto it = json->find(std::string(key));
        return it == json->end() ? nullptr : &*it;
    }

    void RecordReader::missing(std::string_view key)
    {
        if (json != nullptr) errors->add(file_name, fieldOf(key), "is required");
    }

    void RecordReader::wrongType(std::string_view key, const char* expected)
    {
        errors->add(file_name, fieldOf(key), std::string("must be ") + expected);
    }

    void RecordReader::fail(std::string_view key, std::string message)
    {
        errors->add(file_name, fieldOf(key), std::move(message));
    }

    std::string RecordReader::string(std::string_view key)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr)
        {
            missing(key);
            return {};
        }
        if (!value->is_string())
        {
            wrongType(key, "a string");
            return {};
        }
        return value->get<std::string>();
    }

    std::string RecordReader::string(std::string_view key, const std::string& fallback)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr) return fallback;
        if (!value->is_string())
        {
            wrongType(key, "a string");
            return fallback;
        }
        return value->get<std::string>();
    }

    namespace
    {
        // Safe value to hand back after an error: 0 pulled into the allowed range
        template <typename T> T safeValue(T min, T max)
        {
            return std::clamp<T>(T{}, min, max);
        }
    } // namespace

    std::int64_t RecordReader::integer(std::string_view key, std::int64_t min, std::int64_t max)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr)
        {
            missing(key);
            return safeValue(min, max);
        }
        return integer(key, min, max, safeValue(min, max));
    }

    std::int64_t RecordReader::integer(std::string_view key, std::int64_t min, std::int64_t max, std::int64_t fallback)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr) return fallback;
        if (!value->is_number_integer())
        {
            wrongType(key, "an integer");
            return fallback;
        }
        const bool too_big =
            value->is_number_unsigned() &&
            value->get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
        const std::int64_t number = too_big ? max : value->get<std::int64_t>();
        if (too_big || number < min || number > max)
        {
            fail(key, "must be between " + std::to_string(min) + " and " + std::to_string(max));
            return fallback;
        }
        return number;
    }

    double RecordReader::number(std::string_view key, double min, double max)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr)
        {
            missing(key);
            return safeValue(min, max);
        }
        return number(key, min, max, safeValue(min, max));
    }

    double RecordReader::number(std::string_view key, double min, double max, double fallback)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr) return fallback;
        if (!value->is_number())
        {
            wrongType(key, "a number");
            return fallback;
        }
        const double number = value->get<double>();
        if (number < min || number > max)
        {
            fail(key, "must be between " + nlohmann::json(min).dump() + " and " + nlohmann::json(max).dump());
            return fallback;
        }
        return number;
    }

    bool RecordReader::boolean(std::string_view key)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr)
        {
            missing(key);
            return false;
        }
        return boolean(key, false);
    }

    bool RecordReader::boolean(std::string_view key, bool fallback)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr) return fallback;
        if (!value->is_boolean())
        {
            wrongType(key, "true or false");
            return fallback;
        }
        return value->get<bool>();
    }

    std::optional<RecordReader> RecordReader::object(std::string_view key, bool required)
    {
        const nlohmann::json* value = take(key);
        if (value == nullptr)
        {
            if (required) missing(key);
            return std::nullopt;
        }
        if (!value->is_object())
        {
            wrongType(key, "an object");
            return std::nullopt;
        }
        return RecordReader(*value, file_name, fieldOf(key), *errors);
    }

    std::vector<RecordReader> RecordReader::objectArray(std::string_view key, bool required)
    {
        std::vector<RecordReader> readers;
        const nlohmann::json* value = take(key);
        if (value == nullptr)
        {
            if (required) missing(key);
            return readers;
        }
        if (!value->is_array())
        {
            wrongType(key, "an array");
            return readers;
        }
        const std::string base = fieldOf(key);
        for (std::size_t i = 0; i < value->size(); ++i)
        {
            // A non-object element is reported by the RecordReader constructor
            readers.emplace_back((*value)[i], file_name, base + "/" + std::to_string(i), *errors);
        }
        return readers;
    }

    std::vector<std::string> RecordReader::stringArray(std::string_view key, bool required)
    {
        std::vector<std::string> strings;
        const nlohmann::json* value = take(key);
        if (value == nullptr)
        {
            if (required) missing(key);
            return strings;
        }
        if (!value->is_array())
        {
            wrongType(key, "an array");
            return strings;
        }
        const std::string base = fieldOf(key);
        for (std::size_t i = 0; i < value->size(); ++i)
        {
            const nlohmann::json& element = (*value)[i];
            if (element.is_string())
                strings.push_back(element.get<std::string>());
            else
                errors->add(file_name, base + "/" + std::to_string(i), "must be a string");
        }
        return strings;
    }

    void RecordReader::finish()
    {
        if (json == nullptr) return;
        for (const auto& item : json->items())
        {
            if (read_keys.find(item.key()) == read_keys.end())
                errors->add(file_name, fieldOf(item.key()), "unknown key");
        }
    }
} // namespace ns_2f2d
