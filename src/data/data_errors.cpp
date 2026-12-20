#include "data/data_errors.hpp"

#include <utility>

#include "logger/logger.hpp"

namespace ns_2f2d
{
    void DataErrors::add(std::string file, std::string field, std::string message)
    {
        errors.push_back({std::move(file), std::move(field), std::move(message)});
    }

    std::string DataErrors::format(const DataError& error)
    {
        std::string text = error.file;
        if (!error.field.empty()) text += ":" + error.field;
        text += ": " + error.message;
        return text;
    }

    void DataErrors::logAll() const
    {
        for (const DataError& error : errors)
        {
            LOG_ERROR("Data " << format(error));
        }
    }
} // namespace ns_2f2d
