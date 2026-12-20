#pragma once

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "data/data_errors.hpp"

namespace ns_2f2d
{
    /**
     * Reads one JSON object with typed, range-checked getters. Every problem (missing key,
     * wrong type, value out of range, unknown key) is added to DataErrors with the exact file
     * and JSON pointer, and the getter returns a safe value so parsing carries on and reports
     * everything in one pass.
     *
     *     RecordReader reader(json, "cats.json", "/3", errors);
     *     int hp = static_cast<int>(reader.integer("hp", 1, 9999));
     *     float speed = static_cast<float>(reader.number("speed", 0.0, 50.0, 2.0));  // optional
     *     reader.finish();   // unread keys are typos: reported as errors
     *
     * Required getters take no fallback; the overloads with a fallback make the key optional
     * (absent is fine, present but wrong is still an error). The json document must outlive
     * the reader.
     */
    class RecordReader
    {
        public:

            RecordReader(const nlohmann::json& object, std::string file, std::string path, DataErrors& errors);

            const std::string& file() const
            {
                return file_name;
            }

            // JSON pointer of this object ("/3", "/3/hitbox")
            const std::string& path() const
            {
                return object_path;
            }

            std::string string(std::string_view key);
            std::string string(std::string_view key, const std::string& fallback);

            std::int64_t integer(std::string_view key, std::int64_t min, std::int64_t max);
            std::int64_t integer(std::string_view key, std::int64_t min, std::int64_t max, std::int64_t fallback);

            double number(std::string_view key, double min, double max);
            double number(std::string_view key, double min, double max, double fallback);

            bool boolean(std::string_view key);
            bool boolean(std::string_view key, bool fallback);

            // Nested object; nullopt (and an error, if required) when absent or not an object
            std::optional<RecordReader> object(std::string_view key, bool required = true);

            // Array of objects, one reader per element ("/3/hits/0")
            std::vector<RecordReader> objectArray(std::string_view key, bool required = true);

            // Array of strings
            std::vector<std::string> stringArray(std::string_view key, bool required = true);

            // Reports every key that was never read. Call once, after parsing the object.
            void finish();

            // Adds an error at the given key of this object (for checks the getters cannot do)
            void fail(std::string_view key, std::string message);

        private:

            // The value for key, or nullptr if absent. Marks the key as read.
            const nlohmann::json* take(std::string_view key);
            std::string fieldOf(std::string_view key) const;
            void missing(std::string_view key);
            void wrongType(std::string_view key, const char* expected);

            const nlohmann::json* json = nullptr; // null when the value was not an object
            std::string file_name;
            std::string object_path;
            DataErrors* errors = nullptr;
            std::set<std::string, std::less<>> read_keys;
    };

    // Escapes '~' and '/' in a key for use inside a JSON pointer
    std::string escapePointerToken(std::string_view token);
} // namespace ns_2f2d
