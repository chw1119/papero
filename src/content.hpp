#pragma once
#include <string>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

// Loads the static course catalogue (papers -> lessons -> questions) from a
// JSON file and answers lookups against it. Content is read-only at runtime.
class Content {
public:
    explicit Content(const std::string& path) {
        std::ifstream f(path);
        if (!f) throw std::runtime_error("cannot open content file: " + path);
        std::stringstream ss;
        ss << f.rdbuf();
        data_ = json::parse(ss.str());
    }

    // Catalogue trimmed to what the course-list screen needs (no questions).
    json catalogue() const {
        json out = json::array();
        for (const auto& c : data_["courses"]) {
            json lessons = json::array();
            for (const auto& l : c["lessons"]) {
                lessons.push_back({
                    {"id",        l["id"]},
                    {"title",     l["title"]},
                    {"xp",        l.value("xp", 10)},
                    {"numQ",      l.value("questions", json::array()).size()},
                });
            }
            out.push_back({
                {"id",          c["id"]},
                {"title",       c["title"]},
                {"authors",     c.value("authors", "")},
                {"field",       c.value("field", "")},
                {"icon",        c.value("icon", "📄")},
                {"description", c.value("description", "")},
                {"lessons",     lessons},
            });
        }
        return out;
    }

    // Full lesson payload (summary + questions w/ answers for instant feedback).
    // Returns null json if the course/lesson pair is unknown.
    json lesson(const std::string& courseId, const std::string& lessonId) const {
        const json* l = find_lesson(courseId, lessonId);
        if (!l) return json(nullptr);
        return *l;
    }

    // Authoritative answer key: the correct option index per question.
    // Empty vector if the lesson is unknown.
    std::vector<int> answer_key(const std::string& courseId,
                                const std::string& lessonId) const {
        std::vector<int> keys;
        const json* l = find_lesson(courseId, lessonId);
        if (!l) return keys;
        for (const auto& q : (*l)["questions"])
            keys.push_back(q.value("answer", -1));
        return keys;
    }

    int lesson_xp(const std::string& courseId, const std::string& lessonId) const {
        const json* l = find_lesson(courseId, lessonId);
        return l ? l->value("xp", 10) : 0;
    }

    bool lesson_exists(const std::string& courseId,
                       const std::string& lessonId) const {
        return find_lesson(courseId, lessonId) != nullptr;
    }

private:
    const json* find_lesson(const std::string& courseId,
                            const std::string& lessonId) const {
        for (const auto& c : data_["courses"]) {
            if (c["id"] != courseId) continue;
            for (const auto& l : c["lessons"])
                if (l["id"] == lessonId) return &l;
        }
        return nullptr;
    }

    json data_;
};
