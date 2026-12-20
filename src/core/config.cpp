#include "core/config.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    namespace
    {
        std::string_view trim(std::string_view s)
        {
            const auto is_space = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
            while (!s.empty() && is_space(s.front()))
                s.remove_prefix(1);
            while (!s.empty() && is_space(s.back()))
                s.remove_suffix(1);
            return s;
        }

        bool isValidKey(std::string_view key)
        {
            if (key.empty()) return false;
            return std::all_of(
                key.begin(), key.end(), [](char c)
                { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '.' || c == '-'; });
        }

        std::string toLower(std::string_view s)
        {
            std::string out(s);
            std::transform(out.begin(), out.end(), out.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return out;
        }

        /**
         * Value part of "key = value": a quoted string keeps everything inside the quotes;
         * an unquoted value ends at a '#' or ';' that starts a comment.
         * Returns false for an unterminated quote.
         */
        bool parseValue(std::string_view raw, std::string& out)
        {
            raw = trim(raw);
            if (!raw.empty() && raw.front() == '"')
            {
                const std::size_t close = raw.find('"', 1);
                if (close == std::string_view::npos) return false;
                const std::string_view rest = trim(raw.substr(close + 1));
                if (!rest.empty() && rest.front() != '#' && rest.front() != ';') return false;
                out.assign(raw.substr(1, close - 1));
                return true;
            }
            for (std::size_t i = 0; i < raw.size(); ++i)
            {
                if ((raw[i] == '#' || raw[i] == ';') &&
                    (i == 0 || std::isspace(static_cast<unsigned char>(raw[i - 1])) != 0))
                {
                    raw = raw.substr(0, i);
                    break;
                }
            }
            out.assign(trim(raw));
            return true;
        }
    } // namespace

    bool Config::loadFile(const std::filesystem::path& path)
    {
        std::ifstream in(path);
        if (!in)
        {
            LOG_INFO("No config file at '" << path.string() << "', using defaults");
            return false;
        }
        std::stringstream buffer;
        buffer << in.rdbuf();
        loadString(buffer.str(), path.filename().string());
        LOG_INFO("Loaded config '" << path.string() << "' (" << entries.size() << " keys)");
        return true;
    }

    bool Config::loadString(std::string_view text, std::string_view source)
    {
        bool all_good = true;
        std::string section;
        std::size_t line_number = 0;

        while (!text.empty())
        {
            const std::size_t newline = text.find('\n');
            const std::string_view raw_line = text.substr(0, newline);
            text = (newline == std::string_view::npos) ? std::string_view{} : text.substr(newline + 1);
            ++line_number;

            const std::string_view line = trim(raw_line);
            if (line.empty() || line.front() == '#' || line.front() == ';') continue;

            const auto warn = [&](const char* what)
            {
                LOG_WARN("Config " << source << ":" << line_number << ": " << what << ", line skipped: '" << line
                                   << "'");
                all_good = false;
            };

            if (line.front() == '[')
            {
                const std::size_t close = line.find(']');
                const std::string_view name = (close == std::string_view::npos) ? "" : trim(line.substr(1, close - 1));
                if (close == std::string_view::npos || !isValidKey(name))
                {
                    warn("bad section header");
                    continue;
                }
                section.assign(name);
                continue;
            }

            const std::size_t equals = line.find('=');
            if (equals == std::string_view::npos)
            {
                warn("expected 'key = value'");
                continue;
            }
            const std::string_view key = trim(line.substr(0, equals));
            if (!isValidKey(key))
            {
                warn("bad key (letters, digits, '_', '.', '-' only)");
                continue;
            }
            std::string value;
            if (!parseValue(line.substr(equals + 1), value))
            {
                warn("bad quoted value");
                continue;
            }

            std::string full_key = section.empty() ? std::string(key) : section + "." + std::string(key);
            entries[std::move(full_key)] =
                Entry{std::move(value), std::string(source) + ":" + std::to_string(line_number)};
        }
        return all_good;
    }

    void Config::applyArgs(int argc, const char* const* argv)
    {
        for (int i = 1; i < argc; ++i)
        {
            const std::string_view arg = argv[i];
            if (arg.size() <= 2 || arg.substr(0, 2) != "--")
            {
                LOG_DEBUG("Ignoring command-line argument '" << arg << "'");
                continue;
            }
            const std::string_view body = arg.substr(2);
            const std::size_t equals = body.find('=');
            const std::string_view key = body.substr(0, equals);
            const std::string_view value = (equals == std::string_view::npos) ? "true" : body.substr(equals + 1);
            if (!isValidKey(key))
            {
                LOG_WARN("Ignoring command-line argument with a bad key: '" << arg << "'");
                continue;
            }
            entries[std::string(key)] = Entry{std::string(value), "command line"};
        }
    }

    void Config::set(const std::string& key, const std::string& value)
    {
        entries[key] = Entry{value, "code"};
    }

    bool Config::has(const std::string& key) const
    {
        return find(key) != nullptr;
    }

    const Config::Entry* Config::find(const std::string& key) const
    {
        const auto it = entries.find(key);
        return it == entries.end() ? nullptr : &it->second;
    }

    int Config::getInt(const std::string& key, int fallback) const
    {
        const Entry* entry = find(key);
        if (entry == nullptr) return fallback;
        int value = 0;
        const char* first = entry->value.data();
        const char* last = first + entry->value.size();
        const auto [ptr, ec] = std::from_chars(first, last, value);
        if (ec != std::errc{} || ptr != last)
        {
            LOG_WARN("Config " << entry->origin << ": '" << key << " = " << entry->value
                               << "' is not an integer, using " << fallback);
            return fallback;
        }
        return value;
    }

    float Config::getFloat(const std::string& key, float fallback) const
    {
        const Entry* entry = find(key);
        if (entry == nullptr) return fallback;
        // strtof is portable everywhere (float from_chars is not); the game never changes the C locale
        const char* first = entry->value.c_str();
        char* end = nullptr;
        errno = 0;
        const float value = std::strtof(first, &end);
        if (entry->value.empty() || end != first + entry->value.size() || errno == ERANGE || !std::isfinite(value))
        {
            LOG_WARN("Config " << entry->origin << ": '" << key << " = " << entry->value << "' is not a number, using "
                               << fallback);
            return fallback;
        }
        return value;
    }

    bool Config::getBool(const std::string& key, bool fallback) const
    {
        const Entry* entry = find(key);
        if (entry == nullptr) return fallback;
        const std::string v = toLower(entry->value);
        if (v == "true" || v == "1" || v == "yes" || v == "on") return true;
        if (v == "false" || v == "0" || v == "no" || v == "off") return false;
        LOG_WARN("Config " << entry->origin << ": '" << key << " = " << entry->value
                           << "' is not a boolean (true/false/yes/no/on/off/1/0), using " << std::boolalpha
                           << fallback);
        return fallback;
    }

    std::string Config::getString(const std::string& key, const std::string& fallback) const
    {
        const Entry* entry = find(key);
        return entry == nullptr ? fallback : entry->value;
    }

    std::size_t Config::size() const
    {
        return entries.size();
    }
} // namespace ns_2f2d
